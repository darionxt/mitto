// Copyright 2021 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: content/browser/renderer_host/navigation_request.cc
// Upstream: content/browser/renderer_host/render_frame_host_csp_context.cc
// Upstream: content/browser/loader/keep_alive_url_loader.cc

#include "mitto/navigation_csp.h"

#include <utility>
#include <vector>

#include "base/memory/raw_ref.h"
#include "mitto/content_security_policy.h"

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
NavigationCspResult CheckCspDirectives(const NavigationCsp& csp,
                       std::vector<NavigationCspViolation>& violations,
                       const GURL& url,
                       const GURL& url_before_redirects,
                       bool has_followed_redirect,
                       bool is_response_check,
                       CSPContext::CheckCSPDisposition disposition) {
  NavigationCspResult result = NavigationCspResult::kAllowed;
  if (csp.initiator && !is_response_check &&
      !IsAllowedByCspDirective(*csp.initiator, violations,
                               CSPDirectiveName::kFormAction, csp, url,
                               url_before_redirects, has_followed_redirect,
                               disposition)) {
    result = NavigationCspResult::kAborted;
  }
  if (csp.parent &&
      !IsAllowedByCspDirective(*csp.parent, violations,
                               CSPDirectiveName::kFrameSrc, csp, url,
                               url_before_redirects, has_followed_redirect,
                               disposition)) {
    result = NavigationCspResult::kBlocked;
  }
  return result;
}

}  // namespace

NavigationCspDocument::NavigationCspDocument() = default;
NavigationCspDocument::NavigationCspDocument(const NavigationCspDocument&) =
    default;
NavigationCspDocument::NavigationCspDocument(NavigationCspDocument&&) =
    default;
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
                                      bool is_response_check) {
  NavigationCspCheck check;
  // NavigationRequest::CheckContentSecurityPolicy(): the report-only
  // policies, which allow what they report, then the enforced ones. No about:
  // URL comes here, as none does there.
  CheckCspDirectives(
      csp, check.violations, url, url_before_redirects, has_followed_redirect,
      is_response_check, CSPContext::CheckCSPDisposition::kCheckReportOnlyCsp);
  check.result = CheckCspDirectives(
      csp, check.violations, url, url_before_redirects, has_followed_redirect,
      is_response_check, CSPContext::CheckCSPDisposition::kCheckEnforcedCsp);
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

}  // namespace mitto
