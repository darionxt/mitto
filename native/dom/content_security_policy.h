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
// The Content-Security-Policies of a document or a worker, as Blink's
// ContentSecurityPolicy holds them: the policies that its response's header
// lines, its meta elements or its creator gave it, as the network service's
// parser makes them (mitto/content_security_policy.h). Adding policies writes
// what the parser found wrong to the console of the document or worker that
// they are bound to, or keeps it until they are bound, as Blink's
// LogToConsole() does. Their require-trusted-types-for holds the sinks of
// Trusted Types (trusted_types_util.h) and their trusted-types the names of
// policies, and a violation goes to the console and fires
// securitypolicyviolation, as Blink's ReportViolation() does; no report goes
// to report-uri or report-to. Nothing else holds a request or a script to
// them yet.
//
// Upstream: third_party/blink/renderer/core/frame/csp/content_security_policy.h
// Upstream: third_party/blink/renderer/core/frame/csp/csp_directive_list.cc
// Upstream: third_party/blink/renderer/core/frame/csp/trusted_types_directive.cc

#ifndef MITTO_DOM_CONTENT_SECURITY_POLICY_H_
#define MITTO_DOM_CONTENT_SECURITY_POLICY_H_

#include <string>
#include <string_view>
#include <vector>

#include "mitto/content_security_policy.h"
#include "v8/include/cppgc/garbage-collected.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

class ExecutionContext;

class ContentSecurityPolicy final
    : public cppgc::GarbageCollected<ContentSecurityPolicy> {
 public:
  // Why a policy may not have a name, as Blink's
  // AllowTrustedTypePolicyDetails has it.
  enum class AllowTrustedTypePolicyDetails {
    kAllowed,
    kDisallowedName,
    kDisallowedDuplicateName,
  };

  ContentSecurityPolicy();
  ContentSecurityPolicy(const ContentSecurityPolicy&) = delete;
  ContentSecurityPolicy& operator=(const ContentSecurityPolicy&) = delete;
  ~ContentSecurityPolicy();

  void Trace(cppgc::Visitor* visitor) const;

  // Whether a document or a worker holds these policies, whose console hears
  // what the policies say.
  bool IsBound() const { return delegate_; }
  // Binds them to `context`, whose console then hears what was kept.
  void BindToDelegate(ExecutionContext& context);

  // Adds policies, writing what their parser found wrong to the console.
  void AddPolicies(std::vector<network::ContentSecurityPolicy> policies);
  const std::vector<network::ContentSecurityPolicy>& GetParsedPolicies() const {
    return policies_;
  }

  // Whether a response's header lines gave one of the policies, which hides
  // the nonces of elements.
  bool HasHeaderDeliveredPolicy() const { return header_delivered_; }
  // Whether a policy, enforced or report-only, has require-trusted-types-for
  // 'script'.
  bool TrustedTypesRequired() const { return require_trusted_types_; }

  // What the console says of a meta element's policy that it ignores.
  void ReportReportOnlyInMeta(std::u16string_view header);
  void ReportMetaOutsideHead(std::u16string_view header);

  // Writes `message` to the console as an error, or keeps it until bound.
  void LogToConsole(std::string message);
  // Writes `message` to the console as information, as Blink's
  // recommendations, once bound.
  void LogInfoToConsole(std::string message);

  // Blink's ShouldCheckEval(): whether a policy, enforced or report-only,
  // checks what code a script compiles from strings, which requiring Trusted
  // Types does, and EvalDisabledErrorMessage(), the message of the EvalError
  // that a refusal throws.
  bool ShouldCheckEval() const;
  std::u16string EvalDisabledErrorMessage() const;

  // Blink's AllowTrustedTypeAssignmentFailure(): reports a sink's failed
  // Trusted Type assignment, which `message` describes, of `sample` at the
  // sink `sample_prefix`, such as "Element innerHTML", to each policy that
  // requires Trusted Types, and gives whether each of them is report-only.
  bool AllowTrustedTypeAssignmentFailure(std::string_view message,
                                         std::u16string_view sample,
                                         std::u16string_view sample_prefix);

  // Blink's AllowTrustedTypePolicy(): whether each policy's trusted-types
  // lets createPolicy() make a policy named `policy_name`, which
  // `is_duplicate` says one already has, reporting a violation of each that
  // does not. `violation_details` tells why of the first enforced policy that
  // refused it, or else of the first report-only one, or that none did.
  bool AllowTrustedTypePolicy(std::u16string_view policy_name,
                              bool is_duplicate,
                              AllowTrustedTypePolicyDetails& violation_details);

 private:
  // Blink's ReportViolation() of `policy` for Trusted Types, of the directive
  // `directive` and the blockedURI `blocked_uri`: the console's line, an
  // error or for a report-only policy information, and the
  // securitypolicyviolation event that a networking task fires at the
  // document or the worker.
  void ReportTrustedTypesViolation(const network::ContentSecurityPolicy& policy,
                                   std::u16string_view directive,
                                   std::u16string_view blocked_uri,
                                   std::string_view console_message,
                                   std::u16string_view sample,
                                   std::u16string_view sample_prefix);

  // CSPDirectiveListAllowTrustedTypePolicy() of `policy`.
  bool CSPDirectiveListAllowTrustedTypePolicy(
      const network::ContentSecurityPolicy& policy,
      std::u16string_view policy_name,
      bool is_duplicate,
      AllowTrustedTypePolicyDetails& violation_details);

  void ComputeInternalStateForParsedPolicy(
      const network::ContentSecurityPolicy& policy);
  // Gives the delegate's context ShouldCheckEval(), as Blink's
  // LocalWindowProxy::Initialize() and ApplyPolicySideEffectsToDelegate()'s
  // DisableEval() do, if these are its policies, and not, for a worker, those
  // of its creator.
  void UpdateCodeGenerationOfDelegate();

  // The document's window or the worker, whose console hears what the
  // policies say, which the policies of a document that its window left do
  // not keep alive.
  cppgc::WeakMember<ExecutionContext> delegate_;
  std::vector<network::ContentSecurityPolicy> policies_;
  // What the console hears once the policies are bound.
  std::vector<std::string> console_messages_;
  bool header_delivered_ = false;
  bool require_trusted_types_ = false;
};

}  // namespace mitto

#endif  // MITTO_DOM_CONTENT_SECURITY_POLICY_H_
