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
// Upstream: third_party/blink/renderer/core/frame/csp/content_security_policy.cc

#include "mitto/dom/content_security_policy.h"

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
    ReportTrustedTypesSinkViolation(policy, message, sample, sample_prefix);
    allow &= policy.header.type == network::ContentSecurityPolicyType::kReport;
  }
  return allow;
}

void ContentSecurityPolicy::ReportTrustedTypesSinkViolation(
    const network::ContentSecurityPolicy& policy,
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
  // GatherSecurityPolicyViolationEventData() for kTrustedTypesSinkViolation.
  bindings::SecurityPolicyViolationEventInit init;
  init.document_uri = StripURLForUseInReport(GURL(delegate_->Url()));
  init.blocked_uri = u"trusted-types-sink";
  init.violated_directive = u"require-trusted-types-for";
  init.effective_directive = u"require-trusted-types-for";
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
