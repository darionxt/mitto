// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/dom/trusted_types_util.h"

#include <vector>

#include "base/check.h"
#include "base/notreached.h"
#include "base/strings/strcat.h"
#include "base/strings/utf_string_conversions.h"
#include "mitto/bindings/dictionaries.h"
#include "mitto/bindings/exception_state.h"
#include "mitto/bindings/per_isolate_data.h"
#include "mitto/bindings/runtime_features.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/bindings/trusted_string.h"
#include "mitto/bindings/v8_conversions.h"
#include "mitto/dom/content_security_policy.h"
#include "mitto/dom/document.h"
#include "mitto/dom/execution_context.h"
#include "mitto/dom/fragment_parser.h"
#include "mitto/dom/sanitizer.h"
#include "mitto/dom/trusted_html_parser_options.h"
#include "mitto/dom/trusted_type_policy.h"
#include "mitto/dom/trusted_type_policy_factory.h"
#include "mitto/dom/window.h"
#include "v8/include/v8-local-handle.h"
#include "v8/include/v8-value.h"

namespace mitto {

namespace {

enum TrustedTypeViolationKind {
  kTrustedHTMLAssignment,
  kTrustedHTMLAssignmentAndDefaultPolicyFailed,
  kTrustedHTMLAssignmentAndNoDefaultPolicyExisted,
  kTrustedHTMLParserOptionsTransform,
  kTrustedHTMLParserOptionsTransformAndNoDefaultPolicyExisted,
  kTrustedHTMLParserOptionsTransformAndDefaultPolicyFailed,
};

const char* GetMessage(TrustedTypeViolationKind kind) {
  switch (kind) {
    case kTrustedHTMLAssignment:
      return "This document requires 'TrustedHTML' assignment.";
    case kTrustedHTMLAssignmentAndDefaultPolicyFailed:
      return "This document requires 'TrustedHTML' assignment and the "
             "'default' policy failed to execute.";
    case kTrustedHTMLAssignmentAndNoDefaultPolicyExisted:
      return "This document requires 'TrustedHTML' assignment and no "
             "'default' policy for 'TrustedHTML' has been defined.";
    case kTrustedHTMLParserOptionsTransform:
      return "This document requires 'TrustedHTMLParserOptions' assignment.";
    case kTrustedHTMLParserOptionsTransformAndNoDefaultPolicyExisted:
      return "The TrustedHTMLParserOptions parser options transform failed and "
             "no "
             "'default' policy for 'TrustedHTMLParserOptions' has been "
             "defined.";
    case kTrustedHTMLParserOptionsTransformAndDefaultPolicyFailed:
      return "The TrustedHTMLParserOptions parser options transform failed and "
             "the "
             "'default' policy failed to execute.";
  }
  NOTREACHED();
}

// The sample's prefix of an assignment to a sink, such as "Element innerHTML".
std::u16string GetSamplePrefix(std::string_view interface_name,
                               std::string_view property_name) {
  if (interface_name.empty() || property_name.empty()) {
    return std::u16string();
  }
  return base::UTF8ToUTF16(base::StrCat({interface_name, " ", property_name}));
}

// What the default policy's callback gets after its input: the trusted type's
// name and the sink.
std::vector<v8::Local<v8::Value>> GetDefaultCallbackArgs(
    v8::Isolate* isolate,
    std::string_view type,
    std::string_view interface_name,
    std::string_view property_name) {
  return {bindings::ToV8String(isolate, base::UTF8ToUTF16(type)),
          bindings::ToV8String(isolate,
                               GetSamplePrefix(interface_name, property_name))};
}

// Handles the failure of a Trusted Type assignment: reports the violation to
// the policies, and throws the error if one of them enforces it. Returns
// whether one did.
bool TrustedTypeFail(TrustedTypeViolationKind kind,
                     ExecutionContext* context,
                     std::string_view interface_name,
                     std::string_view property_name,
                     bindings::ExceptionState& exception_state,
                     const std::u16string& value) {
  if (!context) {
    return true;
  }
  const bool allow =
      context->GetContentSecurityPolicy()->AllowTrustedTypeAssignmentFailure(
          GetMessage(kind), value,
          GetSamplePrefix(interface_name, property_name));
  if (!allow) {
    exception_state.ThrowTypeError(GetMessage(kind));
  }
  return !allow;
}

// Whether the Persona's runtime features have TrustedTypesCreateParserOptions,
// off for Chrome 155 and 156, as Blink's RuntimeEnabledFeatures ask.
bool CreateParserOptionsEnabled(v8::Isolate* isolate) {
  return bindings::PerIsolateData::From(isolate)->features().IsEnabled(
      bindings::RuntimeFeature::kTrustedTypesCreateParserOptions);
}

TrustedTypePolicy* GetDefaultPolicy(ExecutionContext* context) {
  DCHECK(context);
  TrustedTypePolicyFactory* const factory = context->GetTrustedTypes();
  return factory ? factory->DefaultPolicy() : nullptr;
}

// Blink's TrustedTypesCheckForParserOptions(): `options` as they are, or what
// the default policy's createParserOptions() vetted them as; nothing once it
// threw.
std::optional<HtmlSettingOptions> TrustedTypesCheckForParserOptions(
    HtmlSettingOptions options,
    bool fail_if_default_policy_is_missing,
    ExecutionContext* context,
    std::string_view interface_name,
    std::string_view property_name,
    bindings::ExceptionState& exception_state) {
  if (options.trusted) {
    return options;
  }
  if (!RequireTrustedTypesCheck(context)) {
    return options;
  }
  const bool require_policy =
      fail_if_default_policy_is_missing || options.requires_default_policy;
  TrustedTypePolicy* const default_policy = GetDefaultPolicy(context);
  if (!default_policy) {
    if (require_policy &&
        TrustedTypeFail(kTrustedHTMLParserOptionsTransform, context,
                        interface_name, property_name, exception_state,
                        std::u16string())) {
      return std::nullopt;
    }
    return options;
  }
  if (!default_policy->HasCreateParserOptions()) {
    if (require_policy &&
        TrustedTypeFail(
            kTrustedHTMLParserOptionsTransformAndNoDefaultPolicyExisted,
            context, interface_name, property_name, exception_state,
            std::u16string())) {
      return std::nullopt;
    }
    return options;
  }
  // A page's Sanitizer is snapshotted first, so that what the options fall
  // back to is the configuration that the policy saw, as Blink's clone is.
  if (options.sanitizer_init) {
    if (Sanitizer* const* const sanitizer =
            std::get_if<Sanitizer*>(&*options.sanitizer_init)) {
      options.sanitizer_init = bindings::MakeGarbageCollected<Sanitizer>(
          (*sanitizer)->configuration());
    }
  }
  bindings::SetHTMLUnsafeOptions unsafe_options_for_policy;
  unsafe_options_for_policy.run_scripts = options.run_scripts;
  unsafe_options_for_policy.sanitizer = options.sanitizer_init;
  const std::optional<TrustedHTMLParserOptions*> result =
      default_policy->CreateParserOptionsInternal(
          unsafe_options_for_policy,
          GetDefaultCallbackArgs(exception_state.GetIsolate(),
                                 "TrustedHTMLParserOptions", interface_name,
                                 property_name),
          exception_state);
  if (!result) {
    return std::nullopt;
  }
  if (!*result) {
    if (TrustedTypeFail(
            kTrustedHTMLParserOptionsTransformAndDefaultPolicyFailed, context,
            interface_name, property_name, exception_state, std::u16string())) {
      return std::nullopt;
    }
    return options;
  }
  return HtmlSettingOptions(**result);
}

}  // namespace

ExecutionContext* TrustedTypesContextOf(Document& document) {
  // A document that its window shows has that window as long as it has its
  // context, as Blink's Document::Shutdown() clears it.
  if (Window* const window = document.DefaultView()) {
    return window->HasContext() && window->Document() == &document ? window
                                                                   : nullptr;
  }
  return document.ContextWindow();
}

bool RequireTrustedTypesCheck(ExecutionContext* context) {
  return context && context->GetContentSecurityPolicy() &&
         context->GetContentSecurityPolicy()->TrustedTypesRequired();
}

const std::u16string& TrustedTypesCheckForHTML(
    const std::u16string& html,
    ExecutionContext* context,
    std::string_view interface_name,
    std::string_view property_name,
    std::u16string& compliant,
    bindings::ExceptionState& exception_state) {
  // https://w3c.github.io/trusted-types/dist/spec/#abstract-opdef-process-value-with-a-default-policy
  if (!RequireTrustedTypesCheck(context)) {
    return html;
  }
  compliant.clear();
  TrustedTypePolicy* const default_policy = GetDefaultPolicy(context);
  if (!default_policy) {
    if (TrustedTypeFail(kTrustedHTMLAssignment, context, interface_name,
                        property_name, exception_state, html)) {
      return compliant;
    }
    return html;
  }
  if (!default_policy->HasCreateHTML()) {
    if (TrustedTypeFail(kTrustedHTMLAssignmentAndNoDefaultPolicyExisted,
                        context, interface_name, property_name, exception_state,
                        html)) {
      return compliant;
    }
    return html;
  }
  std::optional<std::optional<std::u16string>> result =
      default_policy->CreateHTMLInternal(
          html,
          GetDefaultCallbackArgs(exception_state.GetIsolate(), "TrustedHTML",
                                 interface_name, property_name),
          exception_state);
  if (!result) {
    return compliant;
  }
  // Step 4: Handle null-ish string result.
  if (!*result) {
    if (TrustedTypeFail(kTrustedHTMLAssignmentAndDefaultPolicyFailed, context,
                        interface_name, property_name, exception_state, html)) {
      return compliant;
    }
    return html;
  }
  compliant = **std::move(result);
  return compliant;
}

const std::u16string& TrustedTypesCheckForHTML(
    const bindings::TrustedString& html,
    ExecutionContext* context,
    std::string_view interface_name,
    std::string_view property_name,
    std::u16string& compliant,
    bindings::ExceptionState& exception_state) {
  if (html.is_trusted) {
    return html.value;
  }
  return TrustedTypesCheckForHTML(html.value, context, interface_name,
                                  property_name, compliant, exception_state);
}

const std::u16string& TrustedTypesCheckForFragment(
    const bindings::TrustedString& html,
    HtmlSettingOptions& resolved_options,
    ExecutionContext* context,
    std::string_view interface_name,
    std::string_view property_name,
    bool is_xml_document,
    std::u16string& compliant,
    bindings::ExceptionState& exception_state) {
  const bool parser_options =
      !is_xml_document &&
      CreateParserOptionsEnabled(exception_state.GetIsolate());
  if (parser_options) {
    std::optional<HtmlSettingOptions> trusted_options =
        TrustedTypesCheckForParserOptions(
            resolved_options, /*fail_if_default_policy_is_missing=*/false,
            context, interface_name, property_name, exception_state);
    if (!trusted_options) {
      compliant.clear();
      return compliant;
    }
    resolved_options = *std::move(trusted_options);
  }
  if (html.is_trusted) {
    return html.value;
  }
  if (parser_options && resolved_options.trusted) {
    return html.value;
  }
  return TrustedTypesCheckForHTML(html.value, context, interface_name,
                                  property_name, compliant, exception_state);
}

const std::u16string& TrustedTypesCheckForLegacyFragment(
    const bindings::TrustedString& html,
    HtmlSettingOptions& resolved_options,
    ExecutionContext* context,
    std::string_view interface_name,
    std::string_view property_name,
    bool is_xml_document,
    std::u16string& compliant,
    bindings::ExceptionState& exception_state) {
  resolved_options = HtmlSettingOptions();
  const std::u16string& result = TrustedTypesCheckForFragment(
      html, resolved_options, context, interface_name, property_name,
      is_xml_document, compliant, exception_state);
  if (exception_state.HadException()) {
    resolved_options = HtmlSettingOptions();
  }
  return result;
}

std::optional<HtmlSettingOptions> TrustedTypesCheckForStreaming(
    HtmlSettingOptions options,
    ExecutionContext* context,
    std::string_view interface_name,
    std::string_view property_name,
    bindings::ExceptionState& exception_state) {
  std::optional<HtmlSettingOptions> result = TrustedTypesCheckForParserOptions(
      std::move(options), /*fail_if_default_policy_is_missing=*/true, context,
      interface_name, property_name, exception_state);
  CHECK_EQ(result.has_value(), !exception_state.HadException());
  return result;
}

}  // namespace mitto
