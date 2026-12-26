// Copyright 2023 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/dom/mixed_content_checker.h"

#include <string>
#include <string_view>

#include "base/memory/raw_ptr_exclusion.h"
#include "base/notreached.h"
#include "base/strings/strcat.h"
#include "mitto/dom/execution_context.h"
#include "mitto/dom/frame.h"
#include "mitto/dom/pending_script.h"
#include "mitto/dom/remote_window.h"
#include "mitto/dom/window.h"
#include "mitto/dom/worker_global_scope.h"
#include "mitto/ip_address_space.h"
#include "mitto/is_potentially_trustworthy.h"
#include "url/url_constants.h"

namespace mitto {

namespace {

using RequestContext = ContentSecurityPolicy::RequestContext;

// MixedContent::ContextTypeFromRequestContext(), of the contexts of a Page's
// requests, with Chrome's lax check of plugins: an image is optionally
// blockable, but for one that a srcset or a picture chose, and so are audio
// and video, which a Page does not fetch. Every other is blockable.
bool IsOptionallyBlockable(RequestContext request_context) {
  return request_context == RequestContext::kImage;
}

// RequestContextName(): what the console calls a request of the context.
std::string_view RequestContextName(RequestContext request_context) {
  switch (request_context) {
    case RequestContext::kBeacon:
      return "Beacon endpoint";
    case RequestContext::kEventSource:
      return "EventSource endpoint";
    case RequestContext::kFetch:
    case RequestContext::kSubresource:
      return "resource";
    case RequestContext::kJson:
      return "json";
    case RequestContext::kPing:
      return "hyperlink auditing endpoint";
    case RequestContext::kText:
      return "text";
    case RequestContext::kXmlHttpRequest:
      return "XMLHttpRequest endpoint";
    case RequestContext::kEmbed:
    case RequestContext::kObject:
      return "plugin resource";
    case RequestContext::kFavicon:
      return "favicon";
    case RequestContext::kImage:
    case RequestContext::kImageSet:
      return "image";
    case RequestContext::kFont:
      return "font";
    case RequestContext::kScript:
      return "script";
    case RequestContext::kXslt:
      return "XSLT";
    case RequestContext::kWorker:
      return "Worker script";
    case RequestContext::kStyle:
      return "stylesheet";
    case RequestContext::kPrefetch:
      return "prefetch resource";
    case RequestContext::kTrack:
      return "Text Track";
  }
  NOTREACHED();
}

// IsInsecureUrl().
bool IsInsecureUrl(const GURL& url) {
  return !network::IsUrlPotentiallyTrustworthy(url);
}

// IsMixedContentRestrictedInFrameContext()'s test of a frame: whether its
// document's origin, or the one an opaque origin was made for, is HTTPS's.
bool RestrictsMixedContent(const Window& window) {
  return window.GetSecurityOrigin()
             .GetTupleOrPrecursorTupleIfOpaque()
             .scheme() == url::kHttpsScheme;
}

// InWhichFrameIsContentMixed(): the window of the frame that makes a request
// of `window` to `url` mixed content: the top-level frame's, else the
// window's own, but never a frame between them. None for a window of no
// frame, as a detached one is.
Window* InWhichFrameIsContentMixed(Window& window, const GURL& url) {
  Frame* const frame = window.GetFrame();
  if (!frame || !IsInsecureUrl(url)) {
    return nullptr;
  }
  Window* const top = frame->Top().DomWindow();
  if (top &&
      MixedContentChecker::IsMixedContent(top->GetSecurityOrigin(), url)) {
    return top;
  }
  if (MixedContentChecker::IsMixedContent(window.GetSecurityOrigin(), url)) {
    return &window;
  }
  return nullptr;
}

// MainResourceUrlForFrame(): what the console calls the page of the mixed
// frame in `window`'s: its document's URL, or for a frame in another process,
// a RemoteFrame there, its origin's.
std::string MainResourceUrlForFrame(const Window& mixed, const Window& window) {
  if (IsInSameProcess(mixed.Process(), window.Process())) {
    return ElidedUrl(GURL(mixed.Url()));
  }
  // KURL(NullURL(), origin.ToString()).
  return ElidedUrl(GURL(mixed.GetSecurityOrigin().Serialize()));
}

// CreateConsoleMessageAboutFetch(), of a request that the console calls
// `context_name`.
std::string MessageAboutFetch(std::string_view main_resource_url,
                              const GURL& url,
                              std::string_view context_name,
                              bool allowed) {
  return base::StrCat(
      {"Mixed Content: The page at '", main_resource_url,
       "' was loaded over HTTPS, but requested an insecure ", context_name,
       " '", ElidedUrl(url), "'. ",
       allowed ? "This content should also be served over HTTPS."
               : "This request has been blocked; the content must be served "
                 "over HTTPS."});
}
std::string MessageAboutFetch(std::string_view main_resource_url,
                              const GURL& url,
                              RequestContext request_context,
                              bool allowed) {
  return MessageAboutFetch(main_resource_url, url,
                           RequestContextName(request_context), allowed);
}

// CreateConsoleMessageAboutWebSocket().
std::string MessageAboutWebSocket(std::string_view main_resource_url,
                                  const GURL& url,
                                  bool allowed) {
  return base::StrCat(
      {"Mixed Content: The page at '", main_resource_url,
       "' was loaded over HTTPS, but attempted to connect to the insecure "
       "WebSocket endpoint '",
       ElidedUrl(url), "'. ",
       allowed ? "This endpoint should be available via WSS. Insecure access "
                 "is deprecated."
               : "This request has been blocked; this endpoint must be "
                 "available over WSS."});
}

// What a worker's request goes through: its own fetch client settings, or
// its outside settings, its creator's, which its top-level module graph is
// fetched with. Made on the stack for one check, it borrows what the worker
// holds.
struct WorkerSettings {
  bool https_state_modern = false;
  uint8_t insecure_request_policy = 0;
  // A garbage-collected object.
  RAW_PTR_EXCLUSION ContentSecurityPolicy* csp = nullptr;
  // FetchClientSettingsObject::GlobalObjectUrl(): the worker's URL, or its
  // creator's, which a data: worker's script makes long.
  RAW_PTR_EXCLUSION const GURL* url = nullptr;
};

WorkerSettings SettingsOf(WorkerGlobalScope& worker, bool outside_settings) {
  if (outside_settings) {
    return {.https_state_modern = worker.OutsideHttpsStateModern(),
            .insecure_request_policy = worker.OutsideInsecureRequestPolicy(),
            .csp = worker.OutsideContentSecurityPolicy(),
            .url = &worker.OutsideUrl()};
  }
  return {.https_state_modern = worker.HttpsStateModern(),
          .insecure_request_policy = worker.InsecureRequestPolicy(),
          .csp = worker.GetContentSecurityPolicy(),
          .url = &worker.GetUrl()};
}

// ShouldBlockFetch() of a window's request.
bool ShouldBlockFetchInFrame(
    Window& window,
    RequestContext request_context,
    const GURL& url_before_redirects,
    const GURL& url,
    ContentSecurityPolicy::ReportingDisposition reporting) {
  Window* const mixed = InWhichFrameIsContentMixed(window, url);
  if (!mixed) {
    return false;
  }
  // A scheme that does not support CORS, such as a blob: URL's, which is no
  // web URL.
  if (!url.SchemeIsHTTPOrHTTPS()) {
    return false;
  }
  if (ContentSecurityPolicy* const csp = window.GetContentSecurityPolicy()) {
    csp->ReportMixedContent(url_before_redirects);
  }
  const bool strict_mode =
      (mixed->InsecureRequestPolicy() & kBlockAllMixedContent) != 0;
  // Optionally blockable content, an image, loads unless the checks are
  // strict or its host is an IP address. Blockable content does not, as no
  // insecure content runs.
  bool allowed = IsOptionallyBlockable(request_context) && !strict_mode &&
                 !url.HostIsIPAddress();
  // A Local Network Access request loads, which its own checks hold.
  if (network::IsUrlLocalNetworkRequest(url)) {
    allowed = true;
  }
  if (reporting == ContentSecurityPolicy::ReportingDisposition::kReport) {
    window.AddConsoleMessage(
        allowed ? ConsoleLevel::kWarning : ConsoleLevel::kError,
        MessageAboutFetch(MainResourceUrlForFrame(*mixed, window), url,
                          request_context, allowed));
  }
  return !allowed;
}

// ShouldBlockFetchOnWorker(): a worker blocks each mixed request, as if
// blockable, with no exception for an image or a local network.
bool ShouldBlockFetchOnWorker(
    WorkerGlobalScope& worker,
    const GURL& url_before_redirects,
    const GURL& url,
    ContentSecurityPolicy::ReportingDisposition reporting,
    RequestContext request_context,
    bool outside_settings) {
  const WorkerSettings settings = SettingsOf(worker, outside_settings);
  if (!settings.https_state_modern || !IsInsecureUrl(url)) {
    return false;
  }
  if (settings.csp) {
    settings.csp->ReportMixedContent(url_before_redirects);
  }
  if (reporting == ContentSecurityPolicy::ReportingDisposition::kReport) {
    worker.AddConsoleMessage(
        ConsoleLevel::kError,
        MessageAboutFetch(ElidedUrl(*settings.url), url, request_context,
                          /*allowed=*/false));
  }
  return true;
}

// ShouldAutoupgrade(): whether Chrome upgrades a request of `request_context`
// to `url` of itself, of a window whose top-level or own frame restricts
// mixed content, or of a worker whose settings do: an image's, whatever its
// scheme, but for one of an IP address or a local network, of which the
// console of a window says so for an insecure URL.
bool ShouldAutoupgrade(ExecutionContext& context,
                       RequestContext request_context,
                       const GURL& url,
                       bool outside_settings) {
  bool restricts_mixed_content = false;
  Window* window = nullptr;
  if (context.IsWindow()) {
    window = static_cast<Window*>(&context);
    Frame* const frame = window->GetFrame();
    if (frame) {
      const Window* const top = frame->Top().DomWindow();
      restricts_mixed_content = (top && RestrictsMixedContent(*top)) ||
                                RestrictsMixedContent(*window);
    } else {
      restricts_mixed_content = context.HttpsStateModern();
    }
  } else {
    restricts_mixed_content =
        SettingsOf(static_cast<WorkerGlobalScope&>(context), outside_settings)
            .https_state_modern;
  }
  if (!restricts_mixed_content || !IsOptionallyBlockable(request_context)) {
    return false;
  }
  if (url.HostIsIPAddress()) {
    if (window && !url.SchemeIs(url::kHttpsScheme)) {
      window->AddConsoleMessage(
          ConsoleLevel::kWarning,
          base::StrCat({"Mixed Content: The page at '",
                        ElidedUrl(GURL(window->Url())),
                        "' was loaded over HTTPS, but requested an insecure "
                        "element '",
                        ElidedUrl(url),
                        "'. This request was not upgraded to HTTPS because "
                        "its URL's host is an IP address."}));
    }
    return false;
  }
  if (network::IsUrlLocalNetworkRequest(url)) {
    if (window && !url.SchemeIs(url::kHttpsScheme)) {
      window->AddConsoleMessage(
          ConsoleLevel::kWarning,
          base::StrCat({"Mixed Content: The page at '",
                        ElidedUrl(GURL(window->Url())),
                        "' was loaded over HTTPS, but requested an insecure "
                        "element '",
                        ElidedUrl(url),
                        "'. This request was not upgraded to HTTPS because "
                        "it is a local network request."}));
    }
    return false;
  }
  return true;
}

// The rewrite of UpgradeInsecureRequest(): https:, and 443 for port 80, of an
// http: URL that is not potentially trustworthy.
GURL UpgradedUrl(const GURL& url) {
  if (!url.SchemeIs(url::kHttpScheme) ||
      network::IsUrlPotentiallyTrustworthy(url)) {
    return url;
  }
  GURL::Replacements replacements;
  replacements.SetSchemeStr(url::kHttpsScheme);
  if (url.IntPort() == 80) {
    replacements.SetPortStr("443");
  }
  return url.ReplaceComponents(replacements);
}

}  // namespace

// static
bool MixedContentChecker::IsMixedContent(const url::Origin& origin,
                                         const GURL& url) {
  return origin.GetTupleOrPrecursorTupleIfOpaque().scheme() ==
             url::kHttpsScheme &&
         IsInsecureUrl(url);
}

// static
bool MixedContentChecker::ShouldBlockFetch(ExecutionContext& context,
                                           RequestContext request_context,
                                           const GURL& url_before_redirects,
                                           const GURL& url,
                                           ReportingDisposition reporting,
                                           bool outside_settings) {
  if (context.IsWindow()) {
    return ShouldBlockFetchInFrame(static_cast<Window&>(context),
                                   request_context, url_before_redirects, url,
                                   reporting);
  }
  return ShouldBlockFetchOnWorker(static_cast<WorkerGlobalScope&>(context),
                                  url_before_redirects, url, reporting,
                                  request_context, outside_settings);
}

// static
bool MixedContentChecker::UpgradeInsecureRequest(ExecutionContext& context,
                                                 RequestContext request_context,
                                                 GURL& url,
                                                 bool outside_settings) {
  const uint8_t policy = outside_settings && !context.IsWindow()
                             ? static_cast<WorkerGlobalScope&>(context)
                                   .OutsideInsecureRequestPolicy()
                             : context.InsecureRequestPolicy();
  if ((policy & kUpgradeInsecureRequests) == 0) {
    if (!ShouldAutoupgrade(context, request_context, url, outside_settings)) {
      return false;
    }
    // Redirects are upgraded whatever the URL's scheme.
    if (!url.SchemeIs(url::kHttpScheme)) {
      return true;
    }
    if (context.IsWindow()) {
      context.AddConsoleMessage(
          ConsoleLevel::kWarning,
          base::StrCat(
              {"Mixed Content: The page at '", ElidedUrl(GURL(context.Url())),
               "' was loaded over HTTPS, but requested an insecure element '",
               ElidedUrl(url),
               "'. This request was automatically upgraded to HTTPS, For more "
               "information see "
               "https://blog.chromium.org/2019/10/"
               "no-more-mixed-messages-about-https.html"}));
    }
  }
  url = UpgradedUrl(url);
  return true;
}

// static
bool MixedContentChecker::ShouldBlockFetchOfWorklet(
    const Window& window,
    ContentSecurityPolicy& csp,
    const GURL& url_before_redirects,
    const GURL& url) {
  if (!window.HttpsStateModern() || !IsInsecureUrl(url)) {
    return false;
  }
  csp.ReportMixedContent(url_before_redirects);
  return true;
}

// static
bool MixedContentChecker::UpgradeInsecureRequestOfWorklet(
    uint8_t insecure_request_policy,
    GURL& url) {
  if ((insecure_request_policy & kUpgradeInsecureRequests) == 0) {
    return false;
  }
  url = UpgradedUrl(url);
  return true;
}

// static
bool MixedContentChecker::IsWebSocketAllowed(ExecutionContext& context,
                                             const GURL& url) {
  bool allowed = false;
  std::string main_resource_url;
  if (context.IsWindow()) {
    Window& window = static_cast<Window&>(context);
    Window* const mixed = InWhichFrameIsContentMixed(window, url);
    if (!mixed) {
      return true;
    }
    if (ContentSecurityPolicy* const csp = window.GetContentSecurityPolicy()) {
      csp->ReportMixedContent(url);
    }
    main_resource_url = MainResourceUrlForFrame(*mixed, window);
  } else {
    WorkerGlobalScope& worker = static_cast<WorkerGlobalScope&>(context);
    if (!worker.HttpsStateModern() || !IsInsecureUrl(url)) {
      return true;
    }
    if (ContentSecurityPolicy* const csp = worker.GetContentSecurityPolicy()) {
      csp->ReportMixedContent(url);
    }
    main_resource_url = ElidedUrl(worker.GetUrl());
  }
  // IsWebSocketLNAAllowed().
  if (network::IsUrlLocalNetworkRequest(url)) {
    allowed = true;
  }
  context.AddConsoleMessage(
      allowed ? ConsoleLevel::kWarning : ConsoleLevel::kError,
      MessageAboutWebSocket(main_resource_url, url, allowed));
  return allowed;
}

// static
void MixedContentChecker::MixedContentFound(Window& window,
                                            const Window& mixed,
                                            const GURL& mixed_url,
                                            const GURL& url,
                                            std::string_view context,
                                            bool allowed,
                                            const GURL& url_before_redirects) {
  // UpdateRendererOnMixedContentFound(): the URL that the browser last
  // committed for the mixed frame's document where the two frames share a
  // process, and otherwise its origin's, Origin::GetURL(), which is empty for
  // an opaque origin, where the renderer's own checks name a remote frame by
  // its origin's serialization (MainResourceUrlForFrame()).
  // Upstream: content/browser/renderer_host/mixed_content_checker.cc
  const std::string main_resource_url =
      IsInSameProcess(mixed.Process(), window.Process())
          ? ElidedUrl(mixed_url)
          : ElidedUrl(mixed.GetSecurityOrigin().GetURL());
  window.AddConsoleMessage(
      allowed ? ConsoleLevel::kWarning : ConsoleLevel::kError,
      MessageAboutFetch(main_resource_url, url, context, allowed));
  if (ContentSecurityPolicy* const csp = window.GetContentSecurityPolicy()) {
    csp->ReportMixedContent(url_before_redirects);
  }
}

// static
bool MixedContentChecker::IsMixedFormAction(Window& window,
                                            const GURL& url,
                                            ReportingDisposition reporting) {
  // A javascript: URL, which some forms submit to, brings in nothing.
  if (url.SchemeIs(url::kJavaScriptScheme)) {
    return false;
  }
  Window* const mixed = InWhichFrameIsContentMixed(window, url);
  if (!mixed) {
    return false;
  }
  if (reporting == ReportingDisposition::kReport) {
    window.AddConsoleMessage(
        ConsoleLevel::kWarning,
        base::StrCat({"Mixed Content: The page at '",
                      MainResourceUrlForFrame(*mixed, window),
                      "' was loaded over a secure connection, but contains a "
                      "form that targets an insecure endpoint '",
                      ElidedUrl(url),
                      "'. This endpoint should be made available over a "
                      "secure connection."}));
  }
  return true;
}

}  // namespace mitto
