// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/dom/trusted_types_util.h"

#include <vector>

#include "base/check.h"
#include "base/notreached.h"
#include "base/strings/strcat.h"
#include "base/strings/string_util.h"
#include "base/strings/utf_string_conversions.h"
#include "mitto/bindings/dictionaries.h"
#include "mitto/bindings/exception_state.h"
#include "mitto/bindings/per_isolate_data.h"
#include "mitto/bindings/runtime_features.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/bindings/trusted_string.h"
#include "mitto/bindings/v8_conversions.h"
#include "mitto/bindings/v8_trusted_script.h"
#include "mitto/dom/content_security_policy.h"
#include "mitto/dom/document.h"
#include "mitto/dom/element.h"
#include "mitto/dom/execution_context.h"
#include "mitto/dom/fragment_parser.h"
#include "mitto/dom/html_names.h"
#include "mitto/dom/qualified_name.h"
#include "mitto/dom/sanitizer.h"
#include "mitto/dom/trusted_html_parser_options.h"
#include "mitto/dom/trusted_script.h"
#include "mitto/dom/trusted_type_policy.h"
#include "mitto/dom/trusted_type_policy_factory.h"
#include "mitto/dom/window.h"
#include "url/gurl.h"
#include "v8/include/v8-context.h"
#include "v8/include/v8-exception.h"
#include "v8/include/v8-local-handle.h"
#include "v8/include/v8-value.h"

namespace mitto {

namespace {

enum TrustedTypeViolationKind {
  kTrustedHTMLAssignment,
  kTrustedScriptAssignment,
  kTrustedScriptURLAssignment,
  kTrustedScriptAssignmentAndDefaultPolicyFailed,
  kTrustedScriptAssignmentAndNoDefaultPolicyExisted,
  kTrustedScriptURLAssignmentAndDefaultPolicyFailed,
  kTrustedScriptURLAssignmentAndNoDefaultPolicyExisted,
  kTrustedHTMLAssignmentAndDefaultPolicyFailed,
  kTrustedHTMLAssignmentAndNoDefaultPolicyExisted,
  kNavigateToJavascriptURL,
  kNavigateToJavascriptURLAndDefaultPolicyFailed,
  kNavigateToJavascriptURLAndDefaultPolicyCreatedInvalidURL,
  kScriptExecution,
  kScriptExecutionAndDefaultPolicyFailed,
  kTrustedHTMLParserOptionsTransform,
  kTrustedHTMLParserOptionsTransformAndNoDefaultPolicyExisted,
  kTrustedHTMLParserOptionsTransformAndDefaultPolicyFailed,
};

const char* kFunctionAnonymousPrefix = "(function anonymous";
const char* kAsyncFunctionAnonymousPrefix = "(async function anonymous";
const char* kGeneratorAnonymousPrefix = "(function* anonymous";
const char* kAsyncGeneratorAnonymousPrefix = "(async function* anonymous";

const char kFunctionConstructorFailureConsoleMessage[] =
    "The JavaScript Function constructor does not accept TrustedString "
    "arguments. See https://github.com/w3c/webappsec-trusted-types/wiki/"
    "Trusted-Types-for-function-constructor for more information.";

const char kScriptExecutionTrustedTypeFailConsoleMessage[] =
    "This document requires 'TrustedScript' assignment. "
    "An HTMLScriptElement was directly modified and will not be executed.";

const char* GetMessage(TrustedTypeViolationKind kind) {
  switch (kind) {
    case kTrustedHTMLAssignment:
      return "This document requires 'TrustedHTML' assignment.";
    case kTrustedScriptAssignment:
      return "This document requires 'TrustedScript' assignment.";
    case kNavigateToJavascriptURL:
      return "This document requires 'TrustedScript' assignment. "
             "Navigating to a javascript:-URL is equivalent to a "
             "'TrustedScript' assignment.";
    case kNavigateToJavascriptURLAndDefaultPolicyFailed:
      return "This document requires 'TrustedScript' assignment. "
             "Navigating to a javascript:-URL is equivalent to a "
             "'TrustedScript' assignment and the 'default' policy failed to"
             "execute.";
    case kNavigateToJavascriptURLAndDefaultPolicyCreatedInvalidURL:
      return "This document requires 'TrustedScript' assignment. "
             "Navigating to a javascript:-URL is equivalent to a "
             "'TrustedScript' assignment and the 'default' policy created an "
             "invalid URL.";
    case kScriptExecution:
      return "This document requires 'TrustedScript' assignment. "
             "This script element was modified without use of TrustedScript "
             "assignment.";
    case kScriptExecutionAndDefaultPolicyFailed:
      return "This document requires 'TrustedScript' assignment. "
             "This script element was modified without use of TrustedScript "
             "assignment and the 'default' policy failed to execute.";
    case kTrustedScriptURLAssignment:
      return "This document requires 'TrustedScriptURL' assignment.";
    case kTrustedScriptAssignmentAndDefaultPolicyFailed:
      return "This document requires 'TrustedScript' assignment and the "
             "'default' policy failed to execute.";
    case kTrustedScriptAssignmentAndNoDefaultPolicyExisted:
      return "This document requires 'TrustedScript' assignment and no "
             "'default' policy for 'TrustedScript' has been defined.";
    case kTrustedScriptURLAssignmentAndDefaultPolicyFailed:
      return "This document requires 'TrustedScriptURL' assignment and the "
             "'default' policy failed to execute.";
    case kTrustedScriptURLAssignmentAndNoDefaultPolicyExisted:
      return "This document requires 'TrustedScriptURL' assignment and no "
             "'default' policy for 'TrustedScriptURL' has been defined.";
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

bool StartsWith(std::u16string_view value, const char* prefix) {
  return base::StartsWith(value, base::ASCIIToUTF16(prefix));
}

// The sample's prefix of an assignment to a sink, such as "Element innerHTML":
// "eval", or "Function" for the source that the Function constructor makes,
// for a dynamic compilation, and "Worker constructor" for a worker's URL.
std::u16string GetSamplePrefix(std::string_view interface_name,
                               std::string_view property_name,
                               std::u16string_view value = {}) {
  if (interface_name.empty()) {
    return std::u16string();
  }
  if (interface_name == "eval") {
    const bool is_function = StartsWith(value, kFunctionAnonymousPrefix) ||
                             StartsWith(value, kAsyncFunctionAnonymousPrefix) ||
                             StartsWith(value, kGeneratorAnonymousPrefix) ||
                             StartsWith(value, kAsyncGeneratorAnonymousPrefix);
    return is_function ? u"Function" : u"eval";
  }
  if (property_name.empty()) {
    return std::u16string();
  }
  if (interface_name == "Worker" || interface_name == "SharedWorker") {
    return base::UTF8ToUTF16(base::StrCat({interface_name, " constructor"}));
  }
  return base::UTF8ToUTF16(base::StrCat({interface_name, " ", property_name}));
}

// What the default policy's callback gets after its input: the trusted type's
// name and the sink.
std::vector<v8::Local<v8::Value>> GetDefaultCallbackArgs(
    v8::Isolate* isolate,
    std::string_view type,
    std::string_view interface_name,
    std::string_view property_name,
    std::u16string_view value = {}) {
  return {bindings::ToV8String(isolate, base::UTF8ToUTF16(type)),
          bindings::ToV8String(
              isolate, GetSamplePrefix(interface_name, property_name, value))};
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
  const std::u16string prefix =
      GetSamplePrefix(interface_name, property_name, value);
  // https://www.w3.org/TR/trusted-types/#should-block-sink-type-mismatch step 3
  size_t strip = 0;
  if (prefix == u"Function") {
    for (const char* function_prefix :
         {kFunctionAnonymousPrefix, kAsyncFunctionAnonymousPrefix,
          kGeneratorAnonymousPrefix, kAsyncGeneratorAnonymousPrefix}) {
      if (StartsWith(value, function_prefix)) {
        strip = strlen(function_prefix);
        break;
      }
    }
  }
  const bool allow =
      context->GetContentSecurityPolicy()->AllowTrustedTypeAssignmentFailure(
          GetMessage(kind), std::u16string_view(value).substr(strip), prefix);
  // What Blink says of the Function constructor, which takes no trusted
  // types while TrustedTypesUseCodeLike is off, as it is for stable.
  if (prefix == u"Function" && !allow) {
    context->GetContentSecurityPolicy()->LogInfoToConsole(
        kFunctionConstructorFailureConsoleMessage);
  }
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

// What a trusted type's check of a string asks of the default policy, and the
// failures it reports, as Blink's TrustedTypesCheckForHTML(),
// TrustedTypesCheckForScript() and TrustedTypesCheckForScriptURL() have them.
struct TypeCheck {
  const char* type_name;
  TrustedTypeViolationKind assignment;
  TrustedTypeViolationKind no_default_policy_method;
  TrustedTypeViolationKind default_policy_failed;
  bool (TrustedTypePolicy::*has_method)() const;
  std::optional<std::optional<std::u16string>> (TrustedTypePolicy::*create)(
      const std::u16string&,
      const std::vector<v8::Local<v8::Value>>&,
      bindings::ExceptionState&);
};

constexpr TypeCheck kHTMLCheck = {
    "TrustedHTML",
    kTrustedHTMLAssignment,
    kTrustedHTMLAssignmentAndNoDefaultPolicyExisted,
    kTrustedHTMLAssignmentAndDefaultPolicyFailed,
    &TrustedTypePolicy::HasCreateHTML,
    &TrustedTypePolicy::CreateHTMLInternal};
constexpr TypeCheck kScriptCheck = {
    "TrustedScript",
    kTrustedScriptAssignment,
    kTrustedScriptAssignmentAndNoDefaultPolicyExisted,
    kTrustedScriptAssignmentAndDefaultPolicyFailed,
    &TrustedTypePolicy::HasCreateScript,
    &TrustedTypePolicy::CreateScriptInternal};
constexpr TypeCheck kScriptURLCheck = {
    "TrustedScriptURL",
    kTrustedScriptURLAssignment,
    kTrustedScriptURLAssignmentAndNoDefaultPolicyExisted,
    kTrustedScriptURLAssignmentAndDefaultPolicyFailed,
    &TrustedTypePolicy::HasCreateScriptURL,
    &TrustedTypePolicy::CreateScriptURLInternal};

// https://w3c.github.io/trusted-types/dist/spec/#abstract-opdef-process-value-with-a-default-policy
// of the trusted type `check`: `value` while no policy requires Trusted
// Types, or what the default policy gives for it, which goes to `compliant`;
// empty once it failed or threw.
const std::u16string& CheckForType(const TypeCheck& check,
                                   const std::u16string& value,
                                   ExecutionContext* context,
                                   std::string_view interface_name,
                                   std::string_view property_name,
                                   std::u16string& compliant,
                                   bindings::ExceptionState& exception_state) {
  if (!RequireTrustedTypesCheck(context)) {
    return value;
  }
  compliant.clear();
  TrustedTypePolicy* const default_policy = GetDefaultPolicy(context);
  if (!default_policy) {
    if (TrustedTypeFail(check.assignment, context, interface_name,
                        property_name, exception_state, value)) {
      return compliant;
    }
    return value;
  }
  if (!(default_policy->*check.has_method)()) {
    if (TrustedTypeFail(check.no_default_policy_method, context, interface_name,
                        property_name, exception_state, value)) {
      return compliant;
    }
    return value;
  }
  std::optional<std::optional<std::u16string>> result =
      (default_policy->*check.create)(
          value,
          GetDefaultCallbackArgs(exception_state.GetIsolate(), check.type_name,
                                 interface_name, property_name, value),
          exception_state);
  if (!result) {
    return compliant;
  }
  // Step 4: Handle null-ish string result.
  if (!*result) {
    if (TrustedTypeFail(check.default_policy_failed, context, interface_name,
                        property_name, exception_state, value)) {
      return compliant;
    }
    return value;
  }
  compliant = **std::move(result);
  return compliant;
}

// Blink's GetStringFromScriptHelper(): the script that runs where no script
// calls a sink, a script element's text or a javascript: URL's: `script`
// while no policy requires Trusted Types, or what the default policy's
// createScript() gives for it; nothing once the assignment failed and a
// policy enforces it, or once the policy threw, whose error goes nowhere, as
// no script is there to take it.
std::optional<std::u16string> GetStringFromScriptHelper(
    const std::u16string& script,
    ExecutionContext* context,
    std::string_view interface_name,
    std::string_view property_name,
    TrustedTypeViolationKind violation_kind,
    TrustedTypeViolationKind violation_kind_when_default_policy_failed,
    bool do_javascript_url_check) {
  if (!context || !RequireTrustedTypesCheck(context)) {
    return script;
  }
  v8::Isolate* const isolate = v8::Isolate::GetCurrent();
  const v8::HandleScope handle_scope(isolate);
  v8::Local<v8::Context> v8_context;
  if (!ExecutionContext::V8ContextOf(isolate, context).ToLocal(&v8_context)) {
    return std::nullopt;
  }
  const v8::Context::Scope context_scope(v8_context);
  const v8::TryCatch try_catch(isolate);
  bindings::ExceptionState exception_state(isolate);
  TrustedTypePolicy* const default_policy = GetDefaultPolicy(context);
  if (!default_policy) {
    if (TrustedTypeFail(violation_kind, context, interface_name, property_name,
                        exception_state, script)) {
      return std::nullopt;
    }
    return script;
  }
  std::optional<std::optional<std::u16string>> result =
      default_policy->CreateScriptInternal(
          script,
          GetDefaultCallbackArgs(isolate, "TrustedScript", interface_name,
                                 property_name, script),
          exception_state);
  if (!result) {
    return std::nullopt;
  }
  if (!*result) {
    if (TrustedTypeFail(violation_kind_when_default_policy_failed, context,
                        interface_name, property_name, exception_state,
                        script)) {
      return std::nullopt;
    }
    return script;
  }
  // https://w3c.github.io/trusted-types/dist/spec/#require-trusted-types-for-pre-navigation-check
  // steps 5 + 6, with the URL's scheme put back.
  if (do_javascript_url_check &&
      !GURL(base::StrCat({u"javascript:", **result})).is_valid()) {
    if (TrustedTypeFail(
            kNavigateToJavascriptURLAndDefaultPolicyCreatedInvalidURL, context,
            interface_name, property_name, exception_state, script)) {
      return std::nullopt;
    }
    return script;
  }
  return **std::move(result);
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

AttributeTrustedType TrustedTypeOfAttribute(const Element& element,
                                            const QualifiedName& name) {
  using Type = bindings::TrustedString::Type;
  const std::u16string_view element_namespace =
      element.NamespaceURI() ? std::u16string_view(*element.NamespaceURI())
                             : std::u16string_view();
  const std::u16string_view local_name = name.local_name;
  // A QualifiedName of an empty namespace has none.
  const bool no_namespace = !name.namespace_uri;
  if (no_namespace && local_name.starts_with(u"on") &&
      (element_namespace == html_names::kXhtmlNamespace ||
       element_namespace == html_names::kSvgNamespace ||
       element_namespace == html_names::kMathMlNamespace) &&
      TrustedTypePolicyFactory::IsEventHandlerAttributeName(local_name)) {
    return {Type::kScript, "Element"};
  }
  if (!no_namespace && !(*name.namespace_uri == html_names::kXlinkNamespace &&
                         local_name == u"href")) {
    return {};
  }
  // GetCheckedAttributeTypes() of the elements that have one.
  const std::u16string_view tag = element.LocalName();
  if (element_namespace == html_names::kXhtmlNamespace) {
    if (tag == u"script" && local_name == u"src") {
      return {Type::kScriptURL, "HTMLScriptElement"};
    }
    if (tag == u"embed" && local_name == u"src") {
      return {Type::kScriptURL, "HTMLEmbedElement"};
    }
    if (tag == u"object" &&
        (local_name == u"data" || local_name == u"codebase")) {
      return {Type::kScriptURL, "HTMLObjectElement"};
    }
    if (tag == u"iframe" && local_name == u"srcdoc") {
      return {Type::kHTML, "HTMLIFrameElement"};
    }
  } else if (element_namespace == html_names::kSvgNamespace &&
             tag == u"script" && local_name == u"href") {
    return {Type::kScriptURL, "SVGScriptElement"};
  }
  return {};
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
  return CheckForType(kHTMLCheck, html, context, interface_name, property_name,
                      compliant, exception_state);
}

const std::u16string& TrustedTypesCheckForScript(
    const std::u16string& script,
    ExecutionContext* context,
    std::string_view interface_name,
    std::string_view property_name,
    std::u16string& compliant,
    bindings::ExceptionState& exception_state) {
  return CheckForType(kScriptCheck, script, context, interface_name,
                      property_name, compliant, exception_state);
}

const std::u16string& TrustedTypesCheckForScriptURL(
    const std::u16string& script_url,
    ExecutionContext* context,
    std::string_view interface_name,
    std::string_view property_name,
    std::u16string& compliant,
    bindings::ExceptionState& exception_state) {
  return CheckForType(kScriptURLCheck, script_url, context, interface_name,
                      property_name, compliant, exception_state);
}

const std::u16string& TrustedTypesCheckFor(
    bindings::TrustedString::Type type,
    const bindings::TrustedString& value,
    ExecutionContext* context,
    std::string_view interface_name,
    std::string_view property_name,
    std::u16string& compliant,
    bindings::ExceptionState& exception_state) {
  // Blink's TrustedTypesCheckFor(): a value of the type the sink takes passes
  // as its data, and one of another trusted type is checked as its data.
  if (type == bindings::TrustedString::Type::kNone ||
      (value.is_trusted && value.type == type)) {
    return value.value;
  }
  switch (type) {
    case bindings::TrustedString::Type::kHTML:
      return CheckForType(kHTMLCheck, value.value, context, interface_name,
                          property_name, compliant, exception_state);
    case bindings::TrustedString::Type::kScript:
      return CheckForType(kScriptCheck, value.value, context, interface_name,
                          property_name, compliant, exception_state);
    case bindings::TrustedString::Type::kScriptURL:
      return CheckForType(kScriptURLCheck, value.value, context, interface_name,
                          property_name, compliant, exception_state);
    case bindings::TrustedString::Type::kNone:
      break;
  }
  NOTREACHED();
}

std::optional<std::u16string> GetStringForScriptExecution(
    const std::u16string& script,
    std::string_view element_name,
    ExecutionContext* context) {
  std::optional<std::u16string> value = GetStringFromScriptHelper(
      script, context, element_name, "text", kScriptExecution,
      kScriptExecutionAndDefaultPolicyFailed,
      /*do_javascript_url_check=*/false);
  if (!value) {
    context->AddConsoleMessage(ConsoleLevel::kError,
                               kScriptExecutionTrustedTypeFailConsoleMessage);
  }
  return value;
}

std::optional<std::u16string> TrustedTypesCheckForJavascriptURLinNavigation(
    const std::u16string& javascript_url,
    ExecutionContext* context) {
  return GetStringFromScriptHelper(
      javascript_url, context, "Location", "href", kNavigateToJavascriptURL,
      kNavigateToJavascriptURLAndDefaultPolicyFailed,
      /*do_javascript_url_check=*/true);
}

std::pair<bool, v8::MaybeLocal<v8::String>> TrustedTypesCodeGenerationCheck(
    v8::Local<v8::Context> context,
    v8::Local<v8::Value> source) {
  v8::Isolate* const isolate = v8::Isolate::GetCurrent();
  TrustedScript* const trusted_script =
      bindings::V8TrustedScript::ToWrappable(isolate, source);
  // If the input is not a string or TrustedScript, pass it through.
  if (!source->IsString() && !trusted_script) {
    return {true, v8::MaybeLocal<v8::String>()};
  }
  const v8::TryCatch try_catch(isolate);
  bindings::TrustedString value;
  if (trusted_script) {
    value.value = trusted_script->Data();
    value.is_trusted = true;
    value.type = bindings::TrustedString::Type::kScript;
  } else if (!bindings::FromV8String(isolate, source, &value.value)) {
    // The input was a string but the conversion failed. Block, just in case.
    return {false, v8::MaybeLocal<v8::String>()};
  }
  bindings::ExceptionState exception_state(isolate);
  std::u16string compliant;
  const std::u16string& stringified_source =
      TrustedTypesCheckFor(bindings::TrustedString::Type::kScript, value,
                           ExecutionContext::From(isolate, context), "eval", "",
                           compliant, exception_state);
  if (exception_state.HadException() || try_catch.HasCaught()) {
    return {false, v8::MaybeLocal<v8::String>()};
  }
  // This check implements steps 1.2.8 of
  // https://w3c.github.io/webappsec-csp/#can-compile-strings
  if (stringified_source != value.value) {
    return {false, v8::MaybeLocal<v8::String>()};
  }
  return {true, bindings::ToV8String(isolate, stringified_source)};
}

const std::u16string& TrustedTypesCheckForAttribute(
    Element& element,
    const QualifiedName& name,
    const bindings::TrustedString& value,
    std::u16string& compliant,
    bindings::ExceptionState& exception_state) {
  return TrustedTypesCheckForAttribute(element, name,
                                       TrustedTypeOfAttribute(element, name),
                                       value, compliant, exception_state);
}

const std::u16string& TrustedTypesCheckForAttribute(
    Element& element,
    const QualifiedName& name,
    const AttributeTrustedType& data,
    const bindings::TrustedString& value,
    std::u16string& compliant,
    bindings::ExceptionState& exception_state) {
  if (data.type == bindings::TrustedString::Type::kNone) {
    return value.value;
  }
  return TrustedTypesCheckFor(
      data.type, value, TrustedTypesContextOf(element.GetDocument()),
      data.interface_name, base::UTF16ToUTF8(name.local_name), compliant,
      exception_state);
}

const std::u16string& TrustedTypesCheckForHTML(
    const bindings::TrustedString& html,
    ExecutionContext* context,
    std::string_view interface_name,
    std::string_view property_name,
    std::u16string& compliant,
    bindings::ExceptionState& exception_state) {
  return TrustedTypesCheckFor(bindings::TrustedString::Type::kHTML, html,
                              context, interface_name, property_name, compliant,
                              exception_state);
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
