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
// to report-uri or report-to. Inline scripts, handlers, javascript: URLs,
// code compiled from strings, WebAssembly, style elements and style
// attributes are held to them as Blink's AllowInline(), AllowEval() and
// AllowWasmCodeGeneration() check them, a base element's URL to base-uri,
// and the requests of a Page as they start to the fetch directives, as
// AllowRequest() checks them.
//
// Upstream: third_party/blink/renderer/core/frame/csp/content_security_policy.h
// Upstream: third_party/blink/renderer/core/frame/csp/csp_directive_list.cc
// Upstream: third_party/blink/renderer/core/frame/csp/trusted_types_directive.cc

#ifndef MITTO_DOM_CONTENT_SECURITY_POLICY_H_
#define MITTO_DOM_CONTENT_SECURITY_POLICY_H_

#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <vector>

#include "base/memory/raw_ptr_exclusion.h"
#include "mitto/content_security_policy.h"
#include "mitto/dom/subresource_integrity.h"
#include "url/gurl.h"
#include "v8/include/cppgc/garbage-collected.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

class Element;
class ExecutionContext;
class Window;

// The HTML Standard's parser metadata, as Blink's ParserDisposition:
// 'strict-dynamic' lets a script whose element no parser inserted load.
enum class ParserDisposition {
  kParserInserted,
  kNotParserInserted,
};

// Whether `source_list` allows `url`, as Blink has it, `self_source` standing
// for 'self'.
network::CSPCheckResult CSPSourceListAllows(
    const network::CSPSourceList& source_list,
    const network::CSPSource& self_source,
    const GURL& url,
    bool followed_redirect);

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

  // ReportMixedContent(): reports a violation of each policy, enforced or
  // report-only, that has block-all-mixed-content, of a request that started
  // at `blocked_url` and is mixed content, with no line in the console.
  // Blink takes the redirect's status too, which its report leaves out.
  void ReportMixedContent(const GURL& blocked_url);

  // Writes `message` to the console as an error, or keeps it until bound.
  void LogToConsole(std::string message);
  // Writes `message` to the console as information, as Blink's
  // recommendations, once bound.
  void LogInfoToConsole(std::string message);

  // Blink's ShouldCheckEval(): whether a policy, enforced or report-only,
  // checks what code a script compiles from strings, which a script-src
  // without 'unsafe-eval' and requiring Trusted Types do, and
  // EvalDisabledErrorMessage(), the message of the EvalError that a refusal
  // throws: the first such policy's, as Blink's
  // CSPDirectiveListShouldDisableEval() words it.
  bool ShouldCheckEval() const;
  std::u16string EvalDisabledErrorMessage() const;
  // WasmEvalDisabledErrorMessage(): the message of the CompileError that a
  // refusal to compile WebAssembly throws, empty while every policy allows
  // it.
  std::u16string WasmEvalDisabledErrorMessage() const;

  // What an inline check is of, as Blink's InlineType has it.
  enum class InlineType {
    kNavigation,
    kScriptSpeculationRules,
    kScriptAttribute,
    kScript,
    kStyleAttribute,
    kStyle,
  };
  // Whether a refusal reports a violation, as Blink's ReportingDisposition.
  enum class ReportingDisposition { kReport, kSuppressReporting };
  // Which of the policies a check asks, as Blink's CheckHeaderType: a request
  // is held to its report-only ones before the enforced ones.
  enum class CheckHeaderType { kCheckAll, kCheckEnforce, kCheckReportOnly };
  // Whether a request's URL is the one that it started with or one that a
  // redirect gave it, as Blink's RedirectStatus: after a redirect, any path
  // of a source's host matches.
  enum class RedirectStatus { kNoRedirect, kFollowedRedirect };
  // What a request of a Page's is for, as Blink's RequestContextType, of the
  // contexts that a Page's requests have.
  enum class RequestContext {
    kBeacon,
    kEventSource,
    kFetch,
    kJson,
    kPing,
    kSubresource,
    kText,
    kXmlHttpRequest,
    kEmbed,
    kObject,
    kFavicon,
    kImage,
    // An image that a srcset or a picture element chose.
    kImageSet,
    kFont,
    kScript,
    kXslt,
    kWorker,
    kStyle,
    kPrefetch,
    // A text track, which media-src governs.
    kTrack,
  };
  // Whether the caller throws for a refusal, whose message the console then
  // does not repeat, as Blink's ExceptionStatus.
  enum class ExceptionStatus { kWillThrowException, kWillNotThrowException };
  // Where inline content is, as Blink's context URL and one-based
  // TextPosition give it, which a violation names while no script runs.
  // Line 0 is none. The URL is the caller's, which outlives the check, so
  // that a check that reports nothing copies none.
  struct ContextLocation {
    std::u16string_view url;
    int line = 0;
    int column = 0;
  };

  static bool IsScriptInlineType(InlineType inline_type);
  // Blink's IsNonceableElement(): whether `element`'s nonce counts, which it
  // does not for an element whose tag had an attribute twice, or one of
  // whose attributes names or holds "<script", "<style" or "<link".
  static bool IsNonceableElement(const Element& element);
  // ContainsDanglingMarkupSignal(): whether an attribute's name or value holds
  // "<script", "<style" or "<link", in any case.
  static bool ContainsDanglingMarkupSignal(std::u16string_view attribute_name,
                                           std::u16string_view attribute_value);

  // Blink's AllowInline(): whether each policy lets `content` of `element`,
  // an inline script, handler, javascript: URL or style, run or apply, by
  // 'unsafe-inline', `nonce`, its hash, which 'unsafe-hashes' lets a handler
  // or attribute match, or 'strict-dynamic' for a script that no parser
  // inserted, reporting a violation of each policy that refuses it unless
  // `reporting` suppresses that.
  bool AllowInline(
      InlineType inline_type,
      Element* element,
      std::u16string_view content,
      std::u16string_view nonce,
      const ContextLocation& location,
      ReportingDisposition reporting = ReportingDisposition::kReport);
  // Blink's AllowBaseURI(): whether each policy's base-uri, enforced or
  // report-only, lets `url` be the document's base URL, reporting a
  // violation of each that does not.
  bool AllowBaseURI(const GURL& url);
  // The same of `policies`, reporting nothing, as the preload scanner asks
  // it of the policies that its document had when it started.
  static bool AllowBaseURI(
      const GURL& url,
      const std::vector<network::ContentSecurityPolicy>& policies);
  // Blink's AllowRequest(): whether each policy of `check_header_type` lets
  // a request of `request_context` go to `url`, by the directive for its
  // context, or for a prefetch by any, as "Does resource hint request violate
  // policy?" asks: a script's by `nonce`, by the hashes of all of its
  // `integrity_metadata`, or by 'strict-dynamic' for one that no parser
  // inserted, and a worker's by 'strict-dynamic' too. `url_before_redirects`
  // is what a violation reports. A context that no directive holds goes.
  bool AllowRequest(RequestContext request_context,
                    const GURL& url,
                    std::u16string_view nonce,
                    const IntegrityMetadataSet& integrity_metadata,
                    ParserDisposition parser_disposition,
                    const GURL& url_before_redirects,
                    RedirectStatus redirect_status,
                    ReportingDisposition reporting,
                    CheckHeaderType check_header_type);
  // AllowConnectToSource(), AllowScriptFromSource(),
  // AllowWorkerContextFromSource() and AllowObjectFromSource(): the same of
  // connect-src, script-src-elem, worker-src and object-src.
  bool AllowConnectToSource(
      const GURL& url,
      const GURL& url_before_redirects,
      RedirectStatus redirect_status,
      ReportingDisposition reporting = ReportingDisposition::kReport,
      CheckHeaderType check_header_type = CheckHeaderType::kCheckAll);
  bool AllowScriptFromSource(
      const GURL& url,
      std::u16string_view nonce,
      const IntegrityMetadataSet& integrity_metadata,
      ParserDisposition parser_disposition,
      const GURL& url_before_redirects,
      RedirectStatus redirect_status,
      ReportingDisposition reporting = ReportingDisposition::kReport,
      CheckHeaderType check_header_type = CheckHeaderType::kCheckAll);
  bool AllowWorkerContextFromSource(const GURL& url);
  bool AllowObjectFromSource(const GURL& url);
  // AllowFormAction(): the same of form-action, which a form's submission to
  // a javascript: URL asks in the document, as Blink's renderer asks it; the
  // browser asks it of every other URL (navigation_csp.h).
  bool AllowFormAction(const GURL& url);
  // LocalFrameMojoHandler::ReportContentSecurityPolicyViolation(): a
  // violation that Chrome's browser found, the console's line as the network
  // service wrote it, and the securitypolicyviolation event.
  void ReportBrowserViolation(const network::CSPViolation& violation);
  // Blink's CaptureSourceLocation() of `window`: the running script's URL,
  // line and column, or else where the window's document's parser is, or
  // nothing.
  static network::SourceLocation CaptureSourceLocation(const Window& window);
  // AllowImageFromSource(): the same of img-src.
  bool AllowImageFromSource(
      const GURL& url,
      const GURL& url_before_redirects,
      RedirectStatus redirect_status,
      ReportingDisposition reporting = ReportingDisposition::kReport,
      CheckHeaderType check_header_type = CheckHeaderType::kCheckAll);

  // AllowEval(): whether each policy lets a script compile `content`, a
  // string that eval(), Function() or a timer takes, reporting a violation
  // of each that refuses it.
  bool AllowEval(ReportingDisposition reporting,
                 ExceptionStatus exception_status,
                 std::u16string_view content);
  // AllowWasmCodeGeneration(): the same for compiling WebAssembly.
  bool AllowWasmCodeGeneration(ReportingDisposition reporting,
                               ExceptionStatus exception_status,
                               std::u16string_view content);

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
  // What a violation reports, as Blink's ReportViolation() takes it.
  struct Violation {
    // The effective directive, which the event names as the violated one too.
    std::u16string_view directive;
    std::u16string_view blocked_uri;
    // The console's message, before the policy's disposition is added.
    std::string_view console_message;
    // Whether the console hears of it: not of an enforced refusal whose
    // message the caller's exception holds.
    bool log_to_console = true;
    std::u16string_view sample;
    std::u16string_view sample_prefix;
    // The element whose inline content the policy refused, at which the event
    // fires while it is in the document, as Blink's DispatchViolationEvent()
    // targets it.
    RAW_PTR_EXCLUSION Element* element = nullptr;
    // Where the content is, which the event names while no script runs.
    RAW_PTR_EXCLUSION const ContextLocation* location = nullptr;
    // Where a violation that the browser found took place, which the event
    // names in place of the running script's.
    RAW_PTR_EXCLUSION const network::SourceLocation* browser_location = nullptr;
  };
  // Blink's ReportViolation() of `policy`: the console's line, an error or for
  // a report-only policy information, and the securitypolicyviolation event
  // that a networking task fires at the element, the document or the worker.
  void ReportViolation(const network::ContentSecurityPolicy& policy,
                       const Violation& violation);

  // CSPDirectiveListAllowInline(), CheckInlineAndReportViolation(),
  // CSPDirectiveListAllowEval(), CheckEvalAndReportViolation() and
  // CSPDirectiveListAllowWasmCodeGeneration() of `policy`.
  bool CSPDirectiveListAllowInline(const network::ContentSecurityPolicy& policy,
                                   InlineType inline_type,
                                   Element* element,
                                   std::u16string_view content,
                                   std::u16string_view nonce,
                                   const ContextLocation& location,
                                   ReportingDisposition reporting);
  bool CheckInlineAndReportViolation(
      const network::ContentSecurityPolicy& policy,
      network::CSPDirectiveName directive_type,
      const network::CSPSourceList* source_list,
      Element* element,
      std::u16string_view source,
      const ContextLocation& location,
      InlineType inline_type,
      network::CSPDirectiveName effective_type);
  // Blink's AllowFromSource() of directive `type` and the policies of
  // `check_header_type`.
  bool AllowFromSource(network::CSPDirectiveName type,
                       const GURL& url,
                       const GURL& url_before_redirects,
                       RedirectStatus redirect_status,
                       ReportingDisposition reporting,
                       CheckHeaderType check_header_type,
                       std::u16string_view nonce,
                       const IntegrityMetadataSet* integrity_metadata,
                       ParserDisposition parser_disposition);
  // AllowResourceHintRequestForPolicy() of `policy`: any of its fetch
  // directives, an enforced one's, lets a prefetch go, or else its
  // default-src.
  bool AllowResourceHintRequestForPolicy(
      const network::ContentSecurityPolicy& policy,
      const GURL& url,
      std::u16string_view nonce,
      const IntegrityMetadataSet& integrity_metadata,
      ParserDisposition parser_disposition,
      const GURL& url_before_redirects,
      RedirectStatus redirect_status,
      ReportingDisposition reporting);
  // CSPDirectiveListAllowFromSource(), CheckSource() and
  // ReportViolationForCheckSource() of `policy`, reporting a violation to
  // `reporter` unless it is null or `reporting` suppresses it. Without
  // `integrity_metadata`, a script has none.
  static network::CSPCheckResult CSPDirectiveListAllowFromSource(
      const network::ContentSecurityPolicy& policy,
      ContentSecurityPolicy* reporter,
      network::CSPDirectiveName type,
      const GURL& url,
      const GURL& url_before_redirects,
      RedirectStatus redirect_status = RedirectStatus::kNoRedirect,
      ReportingDisposition reporting = ReportingDisposition::kReport,
      std::u16string_view nonce = std::u16string_view(),
      const IntegrityMetadataSet* integrity_metadata = nullptr,
      ParserDisposition parser_disposition =
          ParserDisposition::kParserInserted);
  static network::CSPCheckResult CheckSource(
      const network::ContentSecurityPolicy& policy,
      ContentSecurityPolicy* reporter,
      network::CSPDirectiveName directive_type,
      const network::CSPSourceList* source_list,
      const GURL& url,
      network::CSPDirectiveName effective_type,
      const GURL& url_before_redirects,
      RedirectStatus redirect_status,
      ReportingDisposition reporting);
  void ReportViolationForCheckSource(
      const network::ContentSecurityPolicy& policy,
      network::CSPDirectiveName directive_type,
      const network::CSPSourceList& source_list,
      const GURL& url,
      network::CSPDirectiveName effective_type,
      const GURL& url_before_redirects,
      std::string_view suffix);
  bool CSPDirectiveListAllowEval(const network::ContentSecurityPolicy& policy,
                                 ReportingDisposition reporting,
                                 ExceptionStatus exception_status,
                                 std::u16string_view content,
                                 bool trusted_types_enforced);
  bool CSPDirectiveListAllowWasmCodeGeneration(
      const network::ContentSecurityPolicy& policy,
      ReportingDisposition reporting,
      ExceptionStatus exception_status,
      std::u16string_view content);

  // CSPDirectiveListAllowTrustedTypePolicy() of `policy`.
  bool CSPDirectiveListAllowTrustedTypePolicy(
      const network::ContentSecurityPolicy& policy,
      std::u16string_view policy_name,
      bool is_duplicate,
      AllowTrustedTypePolicyDetails& violation_details);

  void ComputeInternalStateForParsedPolicy(
      const network::ContentSecurityPolicy& policy);
  // ApplyPolicySideEffectsToDelegate()'s ApplyInsecureRequestPolicy(): gives
  // the delegate's context the bits of upgrade-insecure-requests and of an
  // enforced block-all-mixed-content, if these are its policies.
  void ApplyInsecureRequestPolicyToDelegate();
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
  // The bits of Blink's insecure_request_policy_ (kUpgradeInsecureRequests).
  uint8_t insecure_request_policy_ = 0;
  // Whether a policy's directive for scripts lacks 'unsafe-eval'.
  bool should_check_eval_ = false;
  // The messages of the first policy that disables eval, or WebAssembly, as
  // Blink's disable_eval_error_message_ and disable_wasm_eval_error_message_.
  std::optional<std::u16string> disable_eval_error_message_;
  std::optional<std::u16string> disable_wasm_eval_error_message_;
  // The algorithms of the hashes of the script and style directives, whose
  // digests of inline content an inline check computes.
  std::set<network::IntegrityAlgorithm> hash_algorithms_used_;
};

}  // namespace mitto

#endif  // MITTO_DOM_CONTENT_SECURITY_POLICY_H_
