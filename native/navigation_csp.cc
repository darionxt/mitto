// Copyright 2021 The Chromium Authors
// Copyright 2014 The Chromium Authors
// Copyright 2023 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: content/browser/renderer_host/navigation_request.cc
// Upstream: content/browser/renderer_host/render_frame_host_csp_context.cc
// Upstream: content/browser/loader/keep_alive_url_loader.cc

#include "mitto/navigation_csp.h"

#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "base/memory/raw_ref.h"
#include "base/strings/strcat.h"
#include "mitto/content_security_policy.h"
#include "url/gurl.h"
#include "url/url_constants.h"

namespace mitto {

namespace {

using network::CSPContext;
using network::CSPDirectiveName;

// RenderFrameHostCSPContext: the document that hears of the violations that
// a navigation's check finds, whose frame Chrome's browser reports them to.
class DocumentCSPContext final : public CSPContext {
 public:
  DocumentCSPContext(const NavigationCspDocument& document,
                     std::vector<NavigationCspViolation>& violations)
      : document_(document), violations_(violations) {}

  void ReportContentSecurityPolicyViolation(
      network::CSPViolation violation) override {
    NavigationCspViolation& found = violations_->emplace_back();
    found.document = document_->document;
    found.violation = std::move(violation);
  }

  // RenderFrameHostCSPContext::SanitizeDataForUseInCspViolation(): a frame's
  // URL and a source location of another origin than the document's show
  // their origin alone, at no line. Every other directive reports the URL
  // that the navigation started at, which the document knows.
  void SanitizeDataForUseInCspViolation(
      CSPDirectiveName directive,
      GURL* blocked_url,
      network::SourceLocation* source_location) const override {
    const GURL source_location_url(source_location->url);
    if ((directive == CSPDirectiveName::kFrameSrc ||
         directive == CSPDirectiveName::kFencedFrameSrc) &&
        !document_->origin.IsSameOriginWith(*blocked_url)) {
      *blocked_url = blocked_url->DeprecatedGetOriginAsURL();
    }
    if (!document_->origin.IsSameOriginWith(source_location_url)) {
      source_location->url =
          source_location_url.DeprecatedGetOriginAsURL().spec();
      source_location->line = 0;
      source_location->column = 0;
    }
  }

 private:
  const raw_ref<const NavigationCspDocument> document_;
  const raw_ref<std::vector<NavigationCspViolation>> violations_;
};

// KeepAliveURLLoaderCSPContext: no renderer hears of a violation.
class SilentCSPContext final : public CSPContext {
 public:
  void ReportContentSecurityPolicyViolation(network::CSPViolation) override {}
};

// NavigationRequest::IsAllowedByCSPDirective().
bool IsAllowedByCspDirective(const NavigationCspDocument& document,
                             std::vector<NavigationCspViolation>& violations,
                             CSPDirectiveName directive,
                             const NavigationCsp& csp,
                             const GURL& url,
                             const GURL& url_before_redirects,
                             bool has_followed_redirect,
                             CSPContext::CheckCSPDisposition disposition) {
  DocumentCSPContext context(document, violations);
  return static_cast<bool>(context.IsAllowedByCsp(
      document.policies, directive, url, url_before_redirects,
      has_followed_redirect, csp.source_location, disposition));
}

// NavigationRequest::CheckCSPDirectives(): form-action, then frame-src,
// whose end takes the place of form-action's.
NavigationCspResult CheckCspDirectives(
    const NavigationCsp& csp,
    std::vector<NavigationCspViolation>& violations,
    const GURL& url,
    const GURL& url_before_redirects,
    bool has_followed_redirect,
    bool is_response_check,
    CSPContext::CheckCSPDisposition disposition) {
  NavigationCspResult result = NavigationCspResult::kAllowed;
  if (csp.initiator && !is_response_check &&
      !IsAllowedByCspDirective(
          *csp.initiator, violations, CSPDirectiveName::kFormAction, csp, url,
          url_before_redirects, has_followed_redirect, disposition)) {
    result = NavigationCspResult::kAborted;
  }
  if (csp.parent &&
      !IsAllowedByCspDirective(
          *csp.parent, violations, CSPDirectiveName::kFrameSrc, csp, url,
          url_before_redirects, has_followed_redirect, disposition)) {
    result = NavigationCspResult::kBlocked;
  }
  return result;
}

}  // namespace

NavigationCspDocument::NavigationCspDocument() = default;
NavigationCspDocument::NavigationCspDocument(const NavigationCspDocument&) =
    default;
NavigationCspDocument::NavigationCspDocument(NavigationCspDocument&&) = default;
NavigationCspDocument& NavigationCspDocument::operator=(
    const NavigationCspDocument&) = default;
NavigationCspDocument& NavigationCspDocument::operator=(
    NavigationCspDocument&&) = default;
NavigationCspDocument::~NavigationCspDocument() = default;

NavigationCsp::NavigationCsp() = default;
NavigationCsp::NavigationCsp(const NavigationCsp&) = default;
NavigationCsp::NavigationCsp(NavigationCsp&&) = default;
NavigationCsp& NavigationCsp::operator=(const NavigationCsp&) = default;
NavigationCsp& NavigationCsp::operator=(NavigationCsp&&) = default;
NavigationCsp::~NavigationCsp() = default;

NavigationCspViolation::NavigationCspViolation() = default;
NavigationCspViolation::NavigationCspViolation(const NavigationCspViolation&) =
    default;
NavigationCspViolation::NavigationCspViolation(NavigationCspViolation&&) =
    default;
NavigationCspViolation& NavigationCspViolation::operator=(
    const NavigationCspViolation&) = default;
NavigationCspViolation& NavigationCspViolation::operator=(
    NavigationCspViolation&&) = default;
NavigationCspViolation::~NavigationCspViolation() = default;

NavigationCspCheck::NavigationCspCheck() = default;
NavigationCspCheck::NavigationCspCheck(NavigationCspCheck&&) = default;
NavigationCspCheck& NavigationCspCheck::operator=(NavigationCspCheck&&) =
    default;
NavigationCspCheck::~NavigationCspCheck() = default;

NavigationCspCheck CheckNavigationCsp(const NavigationCsp& csp,
                                      const GURL& url,
                                      const GURL& url_before_redirects,
                                      bool has_followed_redirect,
                                      bool url_upgraded_after_redirect,
                                      bool is_response_check) {
  NavigationCspCheck check;
  // NavigationRequest::CheckContentSecurityPolicy(): the report-only
  // policies, which allow what they report, then the enforced ones. No about:
  // URL comes here, as none does there. IsAllowedByCSPDirective() puts back
  // the http: of a URL that the network upgraded at a redirect for the
  // report-only ones.
  GURL report_only_url = url;
  if (url_upgraded_after_redirect && url.SchemeIs(url::kHttpsScheme)) {
    GURL::Replacements replacements;
    replacements.SetSchemeStr(url::kHttpScheme);
    report_only_url = url.ReplaceComponents(replacements);
  }
  CheckCspDirectives(csp, check.violations, report_only_url,
                     url_before_redirects, has_followed_redirect,
                     is_response_check,
                     CSPContext::CheckCSPDisposition::kCheckReportOnlyCsp);
  // Then, as a frame's navigation starts, the upgrade that its parent's
  // policies ask for, after which the navigation starts at its new URL. A
  // redirect's is the network's.
  GURL enforced_url = url;
  GURL enforced_url_before_redirects = url_before_redirects;
  if (!has_followed_redirect && csp.parent &&
      network::ShouldUpgradeInsecureRequest(csp.parent->policies)) {
    network::UpgradeInsecureRequest(&enforced_url);
    enforced_url_before_redirects = enforced_url;
    check.upgraded_url = enforced_url;
  }
  check.result = CheckCspDirectives(
      csp, check.violations, enforced_url, enforced_url_before_redirects,
      has_followed_redirect, is_response_check,
      CSPContext::CheckCSPDisposition::kCheckEnforcedCsp);
  return check;
}

bool IsKeepaliveRedirectAllowedByCsp(
    const std::vector<network::ContentSecurityPolicy>& policies,
    const GURL& url,
    const GURL& url_before_redirects,
    bool has_followed_redirect) {
  SilentCSPContext context;
  return static_cast<bool>(context.IsAllowedByCsp(
      policies, CSPDirectiveName::kConnectSrc, url, url_before_redirects,
      has_followed_redirect, network::SourceLocation(),
      CSPContext::CheckCSPDisposition::kCheckAllCsp));
}

RequiredCspSetup::RequiredCspSetup() = default;
RequiredCspSetup::RequiredCspSetup(RequiredCspSetup&&) = default;
RequiredCspSetup& RequiredCspSetup::operator=(RequiredCspSetup&&) = default;
RequiredCspSetup::~RequiredCspSetup() = default;

RequiredCspSetup SetupCSPEmbeddedEnforcement(
    std::string_view csp_attribute,
    const network::ContentSecurityPolicy* parent_required_csp,
    const GURL& url) {
  // HTMLIFrameElement::DidChangeAttributes(): Blink's parse of the attribute,
  // with no URL, as its 'self' is the frame's, at most one policy.
  std::vector<network::ContentSecurityPolicy> parsed =
      network::ParseContentSecurityPolicies(
          csp_attribute, network::ContentSecurityPolicyType::kEnforce,
          network::ContentSecurityPolicySource::kHTTP, GURL());
  std::optional<network::ContentSecurityPolicy> frame_csp_attribute;
  if (!parsed.empty()) {
    frame_csp_attribute = std::move(parsed[0]);
    frame_csp_attribute->self_origin =
        network::CSPSource(url.GetScheme(), url.GetHost(),
                           url.EffectiveIntPort(), "", false, false);
  }

  RequiredCspSetup setup;
  std::string error_message;
  if (network::IsValidRequiredCSPAttr(frame_csp_attribute, parent_required_csp,
                                      error_message)) {
    setup.required_csp = std::move(frame_csp_attribute);
    return setup;
  }

  if (frame_csp_attribute) {
    setup.console_error =
        base::StrCat({"The frame 'csp' attribute ('",
                      frame_csp_attribute->header.header_value,
                      "') is invalid and will be discarded: ", error_message});
  }

  if (parent_required_csp) {
    setup.required_csp = *parent_required_csp;
  }
  return setup;
}

EmbeddedEnforcementCheck::EmbeddedEnforcementCheck() = default;
EmbeddedEnforcementCheck::EmbeddedEnforcementCheck(EmbeddedEnforcementCheck&&) =
    default;
EmbeddedEnforcementCheck& EmbeddedEnforcementCheck::operator=(
    EmbeddedEnforcementCheck&&) = default;
EmbeddedEnforcementCheck::~EmbeddedEnforcementCheck() = default;

EmbeddedEnforcementCheck CheckCSPEmbeddedEnforcement(
    network::ContentSecurityPolicy required_csp,
    const url::Origin& parent_origin,
    const GURL& url,
    const GURL& first_url,
    const std::optional<network::OriginOrWildcardHeaderValue>& allow_csp_from,
    base::span<const network::ContentSecurityPolicy> response_policies) {
  EmbeddedEnforcementCheck check;
  check.required_csp = std::move(required_csp);
  if (network::AllowsBlanketEnforcementOfRequiredCSP(
          parent_origin, url, allow_csp_from ? &*allow_csp_from : nullptr,
          check.required_csp)) {
    check.blanket = true;
    return check;
  }

  const std::string sanitized_blocked_url =
      first_url.DeprecatedGetOriginAsURL().spec();
  if (allow_csp_from && allow_csp_from->is_error_message()) {
    check.deferred_console.push_back(base::StrCat(
        {"The value of the 'Allow-CSP-From' response header returned by ",
         sanitized_blocked_url,
         " is invalid: ", allow_csp_from->error_message}));
  }

  if (network::Subsumes(check.required_csp, response_policies)) {
    return check;
  }

  check.blocked = true;
  check.deferred_console.push_back(base::StrCat(
      {"Refused to display '", sanitized_blocked_url,
       "' in a frame. The embedder requires it to enforce the following "
       "Content Security Policy: '",
       check.required_csp.header.header_value,
       "'. However, the frame neither accepts that policy using the "
       "Allow-CSP-From header nor delivers a Content Security Policy which is "
       "at least as strong as that one."}));
  return check;
}

}  // namespace mitto
