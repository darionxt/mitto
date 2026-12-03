// Copyright (C) 2011 Google, Inc. All rights reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions
// are met:
// 1. Redistributions of source code must retain the above copyright
//    notice, this list of conditions and the following disclaimer.
// 2. Redistributions in binary form must reproduce the above copyright
//    notice, this list of conditions and the following disclaimer in the
//    documentation and/or other materials provided with the distribution.
//
// THIS SOFTWARE IS PROVIDED BY GOOGLE INC. ``AS IS'' AND ANY
// EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
// IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
// PURPOSE ARE DISCLAIMED.  IN NO EVENT SHALL APPLE COMPUTER, INC. OR
// CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL,
// EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO,
// PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR
// PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY
// OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
//
// Copyright 2014 The Chromium Authors
// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/frame/csp/content_security_policy.cc
// Upstream: third_party/blink/renderer/core/frame/csp/csp_directive_list.cc
// Upstream: third_party/blink/renderer/core/frame/csp/trusted_types_directive.cc

#include "mitto/dom/content_security_policy.h"

#include <algorithm>
#include <iterator>
#include <string>
#include <utility>
#include <vector>

#include "base/functional/bind.h"
#include "base/strings/strcat.h"
#include "base/strings/string_util.h"
#include "base/strings/utf_string_conversions.h"
#include "mitto/bindings/dictionaries.h"
#include "mitto/dom/document.h"
#include "mitto/dom/execution_context.h"
#include "mitto/dom/security_policy_violation_event.h"
#include "mitto/dom/window.h"
#include "mitto/dom/window_task.h"
#include "mitto/page_messages.h"
#include "third_party/icu/source/common/unicode/uchar.h"
#include "url/gurl.h"
#include "v8/include/cppgc/persistent.h"
#include "v8/include/v8-debug.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-local-handle.h"
#include "v8/include/v8-primitive.h"

namespace mitto {

namespace {

// Blink's kMaxSampleLength.
constexpr size_t kMaxSampleLength = 40;

// Blink's StringView::StripWhiteSpace(), with IsSpaceOrNewline(): ASCII
// whitespace with the vertical tab, and beyond ASCII each character whose
// bidirectional class is white space.
std::u16string_view StripWhiteSpace(std::u16string_view text) {
  const auto is_space = [](char16_t c) {
    return c <= 0x7F ? c == u' ' || (c >= u'\t' && c <= u'\r')
                     : u_charDirection(c) == U_WHITE_SPACE_NEUTRAL;
  };
  while (!text.empty() && is_space(text.front())) {
    text.remove_prefix(1);
  }
  while (!text.empty() && is_space(text.back())) {
    text.remove_suffix(1);
  }
  return text;
}

// Blink's StripURLForUseInReport() for a directive other than frame-src,
// object-src or fenced-frame-src: the scheme of a URL that is not http, https,
// ws or wss, and any other without its fragment and credentials.
std::u16string StripURLForUseInReport(const GURL& url) {
  if (!url.is_valid()) {
    return std::u16string();
  }
  if (!url.SchemeIsHTTPOrHTTPS() && !url.SchemeIsWSOrWSS()) {
    return base::UTF8ToUTF16(url.scheme());
  }
  GURL::Replacements stripped;
  stripped.ClearRef();
  stripped.ClearUsername();
  stripped.ClearPassword();
  return base::UTF8ToUTF16(url.ReplaceComponents(stripped).spec());
}

// The sample of a violation, as Blink's
// GatherSecurityPolicyViolationEventData() makes it: the start of the sink's
// name and of the value, apart.
std::u16string ViolationSample(std::u16string_view sample_prefix,
                               std::u16string_view sample) {
  std::u16string result;
  if (!sample_prefix.empty()) {
    result += StripWhiteSpace(sample_prefix).substr(0, kMaxSampleLength);
    result += u'|';
  }
  if (!sample.empty()) {
    result += StripWhiteSpace(sample).substr(0, kMaxSampleLength);
  }
  return result;
}

// Where the running script is, as Blink's CaptureSourceLocation() takes it of
// the top of its stack: its script's URL, line and column, or nothing.
void SetSourceLocation(bindings::SecurityPolicyViolationEventInit& init) {
  v8::Isolate* const isolate = v8::Isolate::GetCurrent();
  if (!isolate || !isolate->InContext()) {
    return;
  }
  v8::HandleScope scope(isolate);
  const v8::Local<v8::StackTrace> trace =
      v8::StackTrace::CurrentStackTrace(isolate, 1);
  if (trace->GetFrameCount() == 0) {
    return;
  }
  const v8::Local<v8::StackFrame> frame = trace->GetFrame(isolate, 0);
  if (frame->GetLineNumber() <= 0) {
    return;
  }
  std::u16string script_url;
  const v8::Local<v8::String> name = frame->GetScriptNameOrSourceURL();
  if (!name.IsEmpty()) {
    script_url.resize(name->Length());
    name->WriteV2(isolate, 0, name->Length(),
                  reinterpret_cast<uint16_t*>(script_url.data()));
  }
  GURL source_url(script_url);
  GURL::Replacements without_query;
  without_query.ClearQuery();
  init.source_file =
      StripURLForUseInReport(source_url.ReplaceComponents(without_query));
  init.line_number = frame->GetLineNumber();
  init.column_number = frame->GetColumn();
}

bool IsNotPolicyNameChar(char16_t c) {
  // This implements the negation of one char of tt-policy-name from
  // https://w3c.github.io/trusted-types/dist/spec/#trusted-types-csp-directive
  bool is_name_char = base::IsAsciiAlphaNumeric(c) || c == '-' || c == '#' ||
                      c == '=' || c == '_' || c == '/' || c == '@' ||
                      c == '.' || c == '%';
  return !is_name_char;
}

bool IsPolicyName(std::u16string_view name) {
  // This implements tt-policy-name from
  // https://w3c.github.io/trusted-types/dist/spec/#trusted-types-csp-directive
  return std::ranges::none_of(name, &IsNotPolicyNameChar);
}

bool CSPTrustedTypesAllows(
    const network::CSPTrustedTypes& trusted_types,
    std::u16string_view value,
    bool is_duplicate,
    ContentSecurityPolicy::AllowTrustedTypePolicyDetails& violation_details) {
  using Details = ContentSecurityPolicy::AllowTrustedTypePolicyDetails;
  if (is_duplicate && !trusted_types.allow_duplicates) {
    violation_details = Details::kDisallowedDuplicateName;
  } else if (is_duplicate && value == u"default") {
    violation_details = Details::kDisallowedDuplicateName;
  } else if (!IsPolicyName(value)) {
    violation_details = Details::kDisallowedName;
  } else if (!(trusted_types.allow_any ||
               std::ranges::find(trusted_types.list,
                                 base::UTF16ToASCII(value)) !=
                   trusted_types.list.end())) {
    violation_details = Details::kDisallowedName;
  } else {
    violation_details = Details::kAllowed;
  }
  return violation_details == Details::kAllowed;
}

}  // namespace

ContentSecurityPolicy::ContentSecurityPolicy() = default;
ContentSecurityPolicy::~ContentSecurityPolicy() = default;

void ContentSecurityPolicy::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(delegate_);
}

void ContentSecurityPolicy::BindToDelegate(ExecutionContext& context) {
  delegate_ = &context;
  // ApplyPolicySideEffectsToDelegate(): what was kept goes to the console.
  for (std::string& message : std::exchange(console_messages_, {})) {
    delegate_->AddConsoleMessage(ConsoleLevel::kError, std::move(message));
  }
  UpdateCodeGenerationOfDelegate();
}

void ContentSecurityPolicy::AddPolicies(
    std::vector<network::ContentSecurityPolicy> policies) {
  for (network::ContentSecurityPolicy& policy : policies) {
    ComputeInternalStateForParsedPolicy(policy);
    // What the parser found wrong goes to the console. A message that quotes
    // bytes of a header line that are not UTF-8 is the empty string, as
    // Blink's String::FromUTF8() makes it of the network service's.
    for (const std::string& message : policy.parsing_errors) {
      LogToConsole(base::IsStringUTF8AllowingNoncharacters(message)
                       ? message
                       : std::string());
    }
    policies_.push_back(std::move(policy));
  }
  UpdateCodeGenerationOfDelegate();
}

void ContentSecurityPolicy::ReportReportOnlyInMeta(std::u16string_view header) {
  LogToConsole(base::StrCat({"The report-only Content Security Policy '",
                             base::UTF16ToUTF8(header),
                             "' was delivered via a <meta> element, which is "
                             "disallowed. The policy has been ignored."}));
}

void ContentSecurityPolicy::ReportMetaOutsideHead(std::u16string_view header) {
  LogToConsole(
      base::StrCat({"The Content Security Policy '", base::UTF16ToUTF8(header),
                    "' was delivered via a <meta> element outside the "
                    "document's <head>, which is disallowed. The policy has "
                    "been ignored."}));
}

void ContentSecurityPolicy::LogToConsole(std::string message) {
  if (delegate_) {
    delegate_->AddConsoleMessage(ConsoleLevel::kError, std::move(message));
  } else {
    console_messages_.push_back(std::move(message));
  }
}

void ContentSecurityPolicy::LogInfoToConsole(std::string message) {
  if (delegate_) {
    delegate_->AddConsoleMessage(ConsoleLevel::kInfo, std::move(message));
  }
}

bool ContentSecurityPolicy::ShouldCheckEval() const {
  // CSPDirectiveListShouldCheckEval() of each policy is part 3's
  // (script-src), which leaves requiring Trusted Types.
  return TrustedTypesRequired();
}

std::u16string ContentSecurityPolicy::EvalDisabledErrorMessage() const {
  // CSPDirectiveListShouldDisableEval() of the first policy that requires
  // Trusted Types.
  if (!TrustedTypesRequired()) {
    return std::u16string();
  }
  return u"Evaluating a string as JavaScript violates this document's Trusted "
         u"Type assignment requirements.";
}

void ContentSecurityPolicy::UpdateCodeGenerationOfDelegate() {
  if (!delegate_ || delegate_->GetContentSecurityPolicy() != this) {
    return;
  }
  delegate_->SetCodeGenerationFromStrings(!ShouldCheckEval(),
                                          EvalDisabledErrorMessage());
}

bool ContentSecurityPolicy::AllowTrustedTypeAssignmentFailure(
    std::string_view message,
    std::u16string_view sample,
    std::u16string_view sample_prefix) {
  bool allow = true;
  for (const network::ContentSecurityPolicy& policy : policies_) {
    // CSPDirectiveListAllowTrustedTypeAssignmentFailure().
    if (policy.require_trusted_types_for !=
        network::CSPRequireTrustedTypesFor::kScript) {
      continue;
    }
    ReportTrustedTypesViolation(policy, u"require-trusted-types-for",
                                u"trusted-types-sink", message, sample,
                                sample_prefix);
    allow &= policy.header.type == network::ContentSecurityPolicyType::kReport;
  }
  return allow;
}

bool ContentSecurityPolicy::AllowTrustedTypePolicy(
    std::u16string_view policy_name,
    bool is_duplicate,
    AllowTrustedTypePolicyDetails& violation_details) {
  bool is_allowed = true;
  violation_details = AllowTrustedTypePolicyDetails::kAllowed;
  for (const network::ContentSecurityPolicy& policy : policies_) {
    auto new_violation_details = AllowTrustedTypePolicyDetails::kAllowed;
    bool new_allowed = CSPDirectiveListAllowTrustedTypePolicy(
        policy, policy_name, is_duplicate, new_violation_details);
    // Report the first violation that is enforced.
    // If there is none, report the first violation that is report-only.
    if ((is_allowed && !new_allowed) ||
        violation_details == AllowTrustedTypePolicyDetails::kAllowed) {
      violation_details = new_violation_details;
    }
    is_allowed &= new_allowed;
  }
  return is_allowed;
}

bool ContentSecurityPolicy::CSPDirectiveListAllowTrustedTypePolicy(
    const network::ContentSecurityPolicy& policy,
    std::u16string_view policy_name,
    bool is_duplicate,
    AllowTrustedTypePolicyDetails& violation_details) {
  if (!policy.trusted_types ||
      CSPTrustedTypesAllows(*policy.trusted_types, policy_name, is_duplicate,
                            violation_details)) {
    return true;
  }
  // GetRawDirectiveForMessage().
  const auto raw =
      policy.raw_directives.find(network::CSPDirectiveName::kTrustedTypes);
  const std::string raw_directive = base::StrCat(
      {"trusted-types ",
       raw != policy.raw_directives.end() ? raw->second : std::string()});
  const std::string name = base::UTF16ToUTF8(policy_name);
  const std::string message =
      (violation_details ==
       AllowTrustedTypePolicyDetails::kDisallowedDuplicateName)
          ? base::StrCat(
                {"Creating a TrustedTypePolicy named '", name,
                 "' violates the following Content Security Policy "
                 "directive because a TrustedTypePolicy with that name "
                 "already exists and the directive does not contain"
                 "'allow-duplicates': \"",
                 raw_directive, "\"."})
          : base::StrCat({"Creating a TrustedTypePolicy named '", name,
                          "' violates the following Content Security policy "
                          "directive: \"",
                          raw_directive, "\"."});
  ReportTrustedTypesViolation(policy, u"trusted-types", u"trusted-types-policy",
                              message, policy_name, std::u16string_view());
  return policy.header.type == network::ContentSecurityPolicyType::kReport;
}

void ContentSecurityPolicy::ReportTrustedTypesViolation(
    const network::ContentSecurityPolicy& policy,
    std::u16string_view directive,
    std::u16string_view blocked_uri,
    std::string_view console_message,
    std::u16string_view sample,
    std::u16string_view sample_prefix) {
  const bool report_only =
      policy.header.type == network::ContentSecurityPolicyType::kReport;
  if (!delegate_) {
    return;
  }
  delegate_->AddConsoleMessage(
      report_only ? ConsoleLevel::kInfo : ConsoleLevel::kError,
      base::StrCat({console_message,
                    report_only
                        ? " The policy is report-only, so the violation has "
                          "been logged but no further action has been taken."
                        : " The action has been blocked."}));
  // GatherSecurityPolicyViolationEventData() for kTrustedTypesSinkViolation
  // and kTrustedTypesPolicyViolation.
  bindings::SecurityPolicyViolationEventInit init;
  init.document_uri = StripURLForUseInReport(GURL(delegate_->Url()));
  init.blocked_uri = std::u16string(blocked_uri);
  init.violated_directive = std::u16string(directive);
  init.effective_directive = std::u16string(directive);
  // A header line of bytes that are not UTF-8 gives the empty string, as
  // Blink's WebString::FromUTF8() of the network service's.
  init.original_policy =
      base::IsStringUTF8AllowingNoncharacters(policy.header.header_value)
          ? base::UTF8ToUTF16(policy.header.header_value)
          : std::u16string();
  init.disposition = report_only ? u"report" : u"enforce";
  init.status_code = 0;
  if (delegate_->IsWindow()) {
    if (Document* const document =
            static_cast<Window*>(delegate_.Get())->Document()) {
      init.referrer = document->Referrer();
      init.status_code = static_cast<uint16_t>(document->HttpStatusCode());
    }
  }
  SetSourceLocation(init);
  init.sample = ViolationSample(sample_prefix, sample);
  // ExecutionContextCSPDelegate::DispatchViolationEvent(): from a networking
  // task, at the window's document or at the worker.
  PostTaskInContext(
      delegate_.Get(), TaskType::kNetworking,
      base::BindOnce(
          [](cppgc::WeakPersistent<ExecutionContext> context,
             bindings::SecurityPolicyViolationEventInit init) {
            if (!context) {
              return;
            }
            EventTarget* const target =
                context->IsWindow()
                    ? static_cast<Window*>(context.Get())->Document()
                    : context->ErrorEventTarget();
            if (!target) {
              return;
            }
            SecurityPolicyViolationEvent* const event =
                SecurityPolicyViolationEvent::Create(u"securitypolicyviolation",
                                                     init);
            event->SetTrusted(true);
            target->DispatchEvent(event);
          },
          cppgc::WeakPersistent<ExecutionContext>(delegate_.Get()),
          std::move(init)));
}

void ContentSecurityPolicy::ComputeInternalStateForParsedPolicy(
    const network::ContentSecurityPolicy& policy) {
  if (policy.header.source == network::ContentSecurityPolicySource::kHTTP) {
    header_delivered_ = true;
  }
  // CSPDirectiveListRequiresTrustedTypes(): enforcing or not.
  if (policy.require_trusted_types_for ==
      network::CSPRequireTrustedTypesFor::kScript) {
    require_trusted_types_ = true;
  }
}

}  // namespace mitto
