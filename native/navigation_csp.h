// Copyright 2021 The Chromium Authors
// Copyright 2020 The Chromium Authors
// Copyright 2014 The Chromium Authors
// Copyright 2023 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The Content-Security-Policy checks that Chrome's browser holds a frame's
// navigations to: form-action and frame-src as a navigation starts, at each of
// its redirects and at its response, with the violations that they report,
// and connect-src at each redirect of a keepalive request that the browser
// follows. The library makes them of a Page's navigations, and the Page of
// those to data: and blob: URLs, which it answers itself. And the policy that
// CSP Embedded Enforcement requires a frame's documents to enforce, which both
// make of each frame's navigation.

#ifndef MITTO_NAVIGATION_CSP_H_
#define MITTO_NAVIGATION_CSP_H_

#include <stdint.h>

#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "base/containers/span.h"
#include "base/memory/ref_counted.h"
#include "mitto/content_security_policy.h"
#include "url/gurl.h"
#include "url/origin.h"

namespace mitto {

// A document's Content-Security-Policies, as the policy container that
// Chrome's browser keeps for it holds them (PolicyContainerHost): those of
// its response, or those it took from the document it inherits them from, and
// each that a meta element added since. A keepalive request reads them as
// they are at each of its redirects, after the document has gone too, as
// KeepAliveURLLoader holds the container.
// Upstream: content/browser/renderer_host/policy_container_host.h
using PolicyContainer =
    base::RefCountedData<std::vector<network::ContentSecurityPolicy>>;

// A document whose policies a navigation is held to, as they were when the
// navigation started, as NavigationPolicyContainerBuilder keeps a copy of
// its parent's and its initiator's.
struct NavigationCspDocument {
  NavigationCspDocument();
  NavigationCspDocument(const NavigationCspDocument&);
  NavigationCspDocument(NavigationCspDocument&&);
  NavigationCspDocument& operator=(const NavigationCspDocument&);
  NavigationCspDocument& operator=(NavigationCspDocument&&);
  ~NavigationCspDocument();

  // The document that hears of each violation, while it is its frame's.
  uint64_t document = 0;
  // The origin that it last committed, which RenderFrameHostCSPContext hides
  // the URLs of other origins from.
  url::Origin origin;
  std::vector<network::ContentSecurityPolicy> policies;
};

// What NavigationRequest::CheckContentSecurityPolicy() holds a navigation to.
struct NavigationCsp {
  NavigationCsp();
  NavigationCsp(const NavigationCsp&);
  NavigationCsp(NavigationCsp&&);
  NavigationCsp& operator=(const NavigationCsp&);
  NavigationCsp& operator=(NavigationCsp&&);
  ~NavigationCsp();

  // A frame's navigation: its parent's document, whose frame-src it is held
  // to.
  std::optional<NavigationCspDocument> parent;
  // A form's submission: the document that started it, whose form-action it
  // is held to.
  std::optional<NavigationCspDocument> initiator;
  // Where the navigation began, as Blink's FrameLoadRequest captured it.
  network::SourceLocation source_location;
};

// A violation that a navigation's check found, for `document`.
struct NavigationCspViolation {
  NavigationCspViolation();
  NavigationCspViolation(const NavigationCspViolation&);
  NavigationCspViolation(NavigationCspViolation&&);
  NavigationCspViolation& operator=(const NavigationCspViolation&);
  NavigationCspViolation& operator=(NavigationCspViolation&&);
  ~NavigationCspViolation();

  uint64_t document = 0;
  network::CSPViolation violation;
};

// What a check of a navigation makes of it.
enum class NavigationCspResult {
  kAllowed,
  // form-action refused it: it ends with ERR_ABORTED, with no error page.
  kAborted,
  // frame-src refused it: it ends with ERR_BLOCKED_BY_CSP, with an error page,
  // which takes the place of form-action's end.
  kBlocked,
};

// What a check found: its result, and the violations, in the order that
// Chrome's browser reports them.
struct NavigationCspCheck {
  NavigationCspCheck();
  NavigationCspCheck(NavigationCspCheck&&);
  NavigationCspCheck& operator=(NavigationCspCheck&&);
  ~NavigationCspCheck();

  NavigationCspResult result = NavigationCspResult::kAllowed;
  std::vector<NavigationCspViolation> violations;
  // As a frame's navigation starts under a parent whose policies upgrade
  // insecure requests: the URL that the upgrade made of it between the
  // report-only and the enforced checks, the same for one that was not
  // http:, which the navigation goes to from then on and starts at, with
  // upgrade_if_insecure set, so that the network upgrades its redirects too.
  std::optional<GURL> upgraded_url;
};

// NavigationRequest::CheckContentSecurityPolicy() of a navigation to `url`,
// one that is not to an about: URL, which started at `url_before_redirects`:
// as it starts, with `has_followed_redirect` false, at each redirect, and at
// its response (`is_response_check`), which form-action no longer holds. The
// report-only policies first, then the enforced ones. Between them, as a
// frame's navigation starts, its parent's upgrade-insecure-requests upgrades
// it. At a redirect whose http: URL the network upgraded for that
// (`url_upgraded_after_redirect`), the report-only policies see it as http:.
// Upstream: content/browser/renderer_host/navigation_request.cc
NavigationCspCheck CheckNavigationCsp(const NavigationCsp& csp,
                                      const GURL& url,
                                      const GURL& url_before_redirects,
                                      bool has_followed_redirect,
                                      bool url_upgraded_after_redirect,
                                      bool is_response_check);

// KeepAliveURLLoader's IsRedirectAllowedByCSP(): whether the policies of the
// document that asked for a keepalive request allow its redirect to `url`
// under connect-src, all of them at once and with no violation, which no
// renderer hears of. Its first redirect matches a source's path, as
// `has_followed_redirect` is false for it.
// Upstream: content/browser/loader/keep_alive_url_loader.cc
bool IsKeepaliveRedirectAllowedByCsp(
    const std::vector<network::ContentSecurityPolicy>& policies,
    const GURL& url,
    const GURL& url_before_redirects,
    bool has_followed_redirect);

// What NavigationRequest::SetupCSPEmbeddedEnforcement() makes of a frame's
// navigation as it starts: the policy that the frame's documents are required
// to enforce, if any, and the console error that the parent hears of a csp
// attribute that it discards.
struct RequiredCspSetup {
  RequiredCspSetup();
  RequiredCspSetup(RequiredCspSetup&&);
  RequiredCspSetup& operator=(RequiredCspSetup&&);
  ~RequiredCspSetup();

  std::optional<network::ContentSecurityPolicy> required_csp;
  std::string console_error;
};

// The required policy of a frame's navigation to `url`, from `csp_attribute`,
// the value of the frame element's csp attribute that Blink last told the
// browser of, empty for none, and `parent_required_csp`, the parent
// document's required policy or null. The attribute's 'self' is `url`'s
// origin. One that IsValidRequiredCSPAttr() refuses is discarded for the
// parent's.
// Upstream: content/browser/renderer_host/navigation_request.cc
RequiredCspSetup SetupCSPEmbeddedEnforcement(
    std::string_view csp_attribute,
    const network::ContentSecurityPolicy* parent_required_csp,
    const GURL& url);

// What NavigationRequest::CheckCSPEmbeddedEnforcement() makes of the response
// of a frame's navigation that has a required policy.
struct EmbeddedEnforcementCheck {
  EmbeddedEnforcementCheck();
  EmbeddedEnforcementCheck(EmbeddedEnforcementCheck&&);
  EmbeddedEnforcementCheck& operator=(EmbeddedEnforcementCheck&&);
  ~EmbeddedEnforcementCheck();

  // The response ends with ERR_BLOCKED_BY_CSP: the frame commits an error
  // page.
  bool blocked = false;
  // The document enforces the required policy too, first among its policies:
  // a local scheme's, or one whose Allow-CSP-From allows the parent.
  bool blanket = false;
  // The required policy, with the self_origin that blanket enforcement gives
  // it, which the document that commits keeps as its own required policy.
  network::ContentSecurityPolicy required_csp;
  // What NavigationRequest defers to the console of the document that
  // commits, an error page's if `blocked`.
  std::vector<std::string> deferred_console;
};

// The check of the response at `url` of a frame's navigation that started at
// `first_url`, whose parent last committed `parent_origin`. `allow_csp_from`
// is the response's Allow-CSP-From, and `response_policies` the policies of
// its Content-Security-Policy lines and their report-only ones. A response
// that neither lets the parent enforce the required policy nor delivers
// policies that Subsumes() it is blocked.
// Upstream: content/browser/renderer_host/navigation_request.cc
EmbeddedEnforcementCheck CheckCSPEmbeddedEnforcement(
    network::ContentSecurityPolicy required_csp,
    const url::Origin& parent_origin,
    const GURL& url,
    const GURL& first_url,
    const std::optional<network::OriginOrWildcardHeaderValue>& allow_csp_from,
    base::span<const network::ContentSecurityPolicy> response_policies);

}  // namespace mitto

#endif  // MITTO_NAVIGATION_CSP_H_
