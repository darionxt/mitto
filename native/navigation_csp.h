// Copyright 2021 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The Content-Security-Policy checks that Chrome's browser holds a frame's
// navigations to: form-action and frame-src as a navigation starts, at each of
// its redirects and at its response, with the violations that they report,
// and connect-src at each redirect of a keepalive request that the browser
// follows. The library makes them of a Page's navigations, and the Page of
// those to data: and blob: URLs, which it answers itself.

#ifndef MITTO_NAVIGATION_CSP_H_
#define MITTO_NAVIGATION_CSP_H_

#include <stdint.h>

#include <optional>
#include <vector>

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
};

// NavigationRequest::CheckContentSecurityPolicy() of a navigation to `url`,
// one that is not to an about: URL, which started at `url_before_redirects`:
// as it starts, with `has_followed_redirect` false, at each redirect, and at
// its response (`is_response_check`), which form-action no longer holds. The
// report-only policies first, then the enforced ones. The upgrade that the
// parent's upgrade-insecure-requests makes between them is not made here.
// Upstream: content/browser/renderer_host/navigation_request.cc
NavigationCspCheck CheckNavigationCsp(const NavigationCsp& csp,
                                      const GURL& url,
                                      const GURL& url_before_redirects,
                                      bool has_followed_redirect,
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

}  // namespace mitto

#endif  // MITTO_NAVIGATION_CSP_H_
