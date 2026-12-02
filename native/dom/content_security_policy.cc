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

#include "base/strings/strcat.h"
#include "base/strings/string_util.h"
#include "base/strings/utf_string_conversions.h"
#include "mitto/dom/execution_context.h"
#include "mitto/page_messages.h"

namespace mitto {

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
