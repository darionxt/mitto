// Copyright 2013 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Copyright (C) 2010 Google Inc. All rights reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions are
// met:
//
//     * Redistributions of source code must retain the above copyright
// notice, this list of conditions and the following disclaimer.
//     * Redistributions in binary form must reproduce the above
// copyright notice, this list of conditions and the following disclaimer
// in the documentation and/or other materials provided with the
// distribution.
//     * Neither the name of Google Inc. nor the names of its
// contributors may be used to endorse or promote products derived from
// this software without specific prior written permission.
//
// THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS
// "AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT
// LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR
// A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT
// OWNER OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL,
// SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT
// LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE,
// DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
// THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
//
// Copyright (C) 2009, 2012 Ericsson AB. All rights reserved.
// Copyright (C) 2010 Apple Inc. All rights reserved.
// Copyright (C) 2011, Code Aurora Forum. All rights reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions
// are met:
//
// 1. Redistributions of source code must retain the above copyright
//    notice, this list of conditions and the following disclaimer.
// 2. Redistributions in binary form must reproduce the above copyright
//    notice, this list of conditions and the following disclaimer
//    in the documentation and/or other materials provided with the
//    distribution.
// 3. Neither the name of Ericsson nor the names of its contributors
//    may be used to endorse or promote products derived from this
//    software without specific prior written permission.
//
// THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS
// "AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT
// LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR
// A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT
// OWNER OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL,
// SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT
// LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE,
// DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
// THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.

#include "mitto/fetch_rules.h"

#include <algorithm>
#include <array>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "base/containers/span.h"
#include "base/strings/string_util.h"
#include "mitto/cors_preflight.h"
#include "mitto/header_rules.h"
#include "mitto/http_header_map.h"
#include "mitto/sec_header_helpers.h"
#include "mitto/sri_message_signatures.h"
#include "net/base/is_potentially_trustworthy.h"
#include "net/base/isolation_info.h"
#include "net/base/load_flags.h"
#include "net/base/schemeful_site.h"
#include "net/cookies/site_for_cookies.h"
#include "net/http/http_response_headers.h"
#include "net/http/http_status_code.h"
#include "net/http/http_util.h"
#include "net/url_request/redirect_info.h"
#include "net/url_request/referrer_policy.h"
#include "net/url_request/url_request.h"
#include "net/url_request/url_request_job.h"

namespace mitto {
namespace {

// Chrome's default strict-origin-when-cross-origin, which no Baseline's page
// changes, in the words of //net.
constexpr net::ReferrerPolicy kDefaultReferrerPolicy =
    net::ReferrerPolicy::REDUCE_GRANULARITY_ON_TRANSITION_CROSS_ORIGIN;

// The method-based part of NeedsHTTPOrigin() in NavigationRequest, which is the
// same as in CorsURLLoader::ShouldIncludeOriginHeader().
bool NeedsHTTPOrigin(std::string_view method) {
  return method != net::HttpRequestHeaders::kGetMethod &&
         method != net::HttpRequestHeaders::kHeadMethod;
}

// The lines of a subresource that Blink holds in its HTTPHeaderMap, in the
// order they go in: Origin, for an element in cors mode, and Content-Type come
// with the request, then FrameFetchContext::AddClientHintsIfNecessary() adds
// hints in this order, and PrepareRequest() adds User-Agent. The rest come
// later, from outside the map.
constexpr auto kHTTPHeaderMapInsertionOrder = std::to_array<std::string_view>({
    "origin",
    "content-type",
    "device-memory",
    "sec-ch-device-memory",
    "rtt",
    "downlink",
    "ect",
    "sec-ch-ua",
    "sec-ch-ua-mobile",
    "sec-ch-ua-arch",
    "sec-ch-ua-platform",
    "sec-ch-ua-platform-version",
    "sec-ch-ua-model",
    "sec-ch-ua-full-version",
    "sec-ch-ua-full-version-list",
    "sec-ch-ua-bitness",
    "sec-ch-ua-wow64",
    "sec-ch-ua-form-factors",
    "save-data",
    "sec-ch-prefers-reduced-transparency",
    "sec-ch-prefers-reduced-motion",
    "sec-ch-prefers-color-scheme",
    "dpr",
    "sec-ch-dpr",
    "viewport-width",
    "sec-ch-viewport-width",
    "sec-ch-viewport-height",
    "width",
    "sec-ch-width",
    "user-agent",
});

// The lines of a hyperlink's ping that say where the link goes and where it
// was followed from.
constexpr char kPingToHeader[] = "Ping-To";
constexpr char kPingFromHeader[] = "Ping-From";
// The line of an EventSource's request that says the last event's ID.
constexpr char kLastEventIdHeader[] = "Last-Event-ID";
// The line of an EventSource's request that Blink holds in its HTTPHeaderMap.
constexpr auto kEventSourceLines = std::to_array<std::string_view>({"accept"});

// A hyperlink's own lines, which Blink sets on its ResourceRequest in this
// order, and so holds in its HTTPHeaderMap.
constexpr auto kPingLines = std::to_array<std::string_view>({
    "content-type",
    "cache-control",
    "ping-to",
    "ping-from",
});

// Whether Blink holds a line of this name in its HTTPHeaderMap. Origin is
// there only where Blink sets it.
bool IsInHTTPHeaderMap(std::string_view name, bool origin_in_map) {
  if (base::EqualsCaseInsensitiveASCII(name, net::HttpRequestHeaders::kOrigin)) {
    return origin_in_map;
  }
  return std::ranges::any_of(
      kHTTPHeaderMapInsertionOrder, [name](std::string_view listed) {
        return base::EqualsCaseInsensitiveASCII(listed, name);
      });
}

// Puts what Blink holds in its HTTPHeaderMap in the order the map gives it,
// ahead of everything else, which keeps its order: the headers of
// `script_headers`, which come with the request, and what Blink adds.
void SortAsHTTPHeaderMap(net::URLRequest& request,
                         bool origin_in_map,
                         base::span<const std::string> script_headers) {
  const net::HttpRequestHeaders& headers = request.extra_request_headers();
  std::vector<std::string_view> names;
  const auto is_in_map = [&names](std::string_view name) {
    return std::ranges::any_of(names, [name](std::string_view held) {
      return base::EqualsCaseInsensitiveASCII(held, name);
    });
  };
  for (const std::string& name : script_headers) {
    if (headers.HasHeader(name)) {
      names.push_back(name);
    }
  }
  for (std::string_view listed : kHTTPHeaderMapInsertionOrder) {
    if (headers.HasHeader(listed) && IsInHTTPHeaderMap(listed, origin_in_map) &&
        !is_in_map(listed)) {
      names.push_back(listed);
    }
  }

  net::HttpRequestHeaders sorted;
  for (const std::string& name : HTTPHeaderMapOrder(names)) {
    for (const net::HttpRequestHeaders::HeaderKeyValuePair& header :
         headers.GetHeaderVector()) {
      if (base::EqualsCaseInsensitiveASCII(header.key, name)) {
        sorted.SetHeader(header.key, header.value);
      }
    }
  }
  for (const net::HttpRequestHeaders::HeaderKeyValuePair& header :
       headers.GetHeaderVector()) {
    if (!is_in_map(header.key)) {
      sorted.SetHeader(header.key, header.value);
    }
  }
  request.SetExtraRequestHeaders(sorted);
}

// A frame's navigation, whichever element holds the frame, as Chrome's
// browser takes any frame but the top-level one's for a subframe's.
bool IsFrameDestination(std::string_view destination) {
  return destination == "iframe" || destination == "frame" ||
         destination == "object" || destination == "embed";
}

// A navigation's request before the network service sees it has no Fetch
// Metadata, which it adds after what is there. So what a restart adds goes
// ahead of those lines.
bool IsFetchMetadataHeader(std::string_view name) {
  return base::StartsWith(name, "sec-fetch-",
                          base::CompareCase::INSENSITIVE_ASCII);
}

// content::Referrer::SanitizeOriginForRequest(): the origin that a referrer
// of `initiator` under `policy` leaves, opaque where it leaves none.
url::Origin SanitizeOriginForRequest(const GURL& url,
                                     const url::Origin& initiator,
                                     net::ReferrerPolicy policy) {
  return url::Origin::Create(net::URLRequestJob::ComputeReferrerForPolicy(
      policy, initiator.GetURL(), url));
}

}  // namespace

GURL ReferrerSourceOfUpgraded(const FetchParams& params, const GURL& source) {
  // So an https: page's Referer to its frame's http: URL stays dropped once
  // the URL is upgraded.
  if (!params.url_before_upgrade || !source.is_valid()) {
    return source;
  }
  return net::URLRequestJob::ComputeReferrerForPolicy(
      params.referrer_policy.value_or(kDefaultReferrerPolicy), source,
      *params.url_before_upgrade);
}

void SetUpTopLevelNavigation(net::URLRequest& request) {
  // What NavigationRequest gives a navigation in the top frame. //net then
  // moves all three to the next URL on each hop, and takes a kMainFrame request
  // as a main frame navigation for SameSite cookies. So this needs no
  // set_force_main_frame_for_same_site_cookies(), which Chrome only sets for a
  // navigation that a service worker passes on.
  const url::Origin origin = url::Origin::Create(request.url());
  const net::SiteForCookies site_for_cookies =
      net::SiteForCookies::FromOrigin(origin);
  request.set_site_for_cookies(site_for_cookies);
  request.set_first_party_url_policy(
      net::RedirectInfo::FirstPartyURLPolicy::UPDATE_URL_ON_REDIRECT);
  request.set_isolation_info(
      net::IsolationInfo::Create(net::IsolationInfo::RequestType::kMainFrame,
                                 origin, origin, site_for_cookies));
}

FetchRules::Restart::Restart() = default;
FetchRules::Restart::Restart(Restart&&) = default;
FetchRules::Restart& FetchRules::Restart::operator=(Restart&&) = default;
FetchRules::Restart::~Restart() = default;

FetchRules::FetchRules(FetchParams params,
                       const GURL& url,
                       ClientHintsStore& client_hints_store,
                       const NetworkQuality* network_quality)
    : params_(std::move(params)),
      client_hints_store_(client_hints_store),
      network_quality_(network_quality),
      original_url_(url) {
  if (params_.opaque_initiator) {
    initiator_ = *params_.opaque_initiator;
  } else if (params_.initiator) {
    page_ = *params_.initiator;
    initiator_ = url::Origin::Create(page_);
  } else if (params_.mode != RequestMode::kNavigate || IsSubframeNavigation()) {
    initiator_ = url::Origin::Create(url);
    page_ = initiator_->GetURL();
  }
}

bool FetchRules::IsSubframeNavigation() const {
  return params_.mode == RequestMode::kNavigate &&
         IsFrameDestination(params_.destination);
}

bool FetchRules::OriginIsBlinksLine() const {
  return params_.mode == RequestMode::kCors &&
         (params_.destination != "empty" ||
          params_.request_context == RequestContext::kPrefetch);
}

FetchRules::~FetchRules() = default;

void FetchRules::ConfigureSiteAndReferrer(net::URLRequest& request) {
  const GURL& url = request.url();

  if (IsSubframeNavigation()) {
    // What NavigationRequest gives a frame's navigation:
    // RenderFrameHostImpl::ComputeIsolationInfoForNavigation(), from the
    // parent up, which for a caller's request is a top-level page. The site
    // for cookies stays the parent's on each hop, and //net moves only the
    // frame's origin, so a frame of another site gets no SameSite cookie but
    // None.
    // Upstream: content/browser/renderer_host/render_frame_host_impl.cc
    const net::SiteForCookies site_for_cookies = FrameSiteForCookies();
    request.set_site_for_cookies(site_for_cookies);
    request.set_isolation_info(net::IsolationInfo::Create(
        net::IsolationInfo::RequestType::kSubFrame, TopFrameOrigin(),
        url::Origin::Create(url), site_for_cookies, params_.nonce));
  } else if (params_.mode == RequestMode::kNavigate) {
    SetUpTopLevelNavigation(request);
  } else {
    // A subresource has its frame's site for cookies and partitioning, as
    // RenderFrameHostImpl::GetIsolationInfoForSubresources() gives it,
    // whatever its own URL and wherever a redirect takes it. A caller's page
    // counts as a top-level one, since nothing says it has a parent.
    const net::SiteForCookies site_for_cookies = FrameSiteForCookies();
    request.set_site_for_cookies(site_for_cookies);
    request.set_isolation_info(net::IsolationInfo::Create(
        net::IsolationInfo::RequestType::kOther, TopFrameOrigin(),
        params_.isolation_frame_origin.value_or(*initiator_), site_for_cookies,
        params_.nonce));
  }
  request.set_initiator(initiator_);
  SetRequestCredentials(request, url);

  if (!IsFixed(net::HttpRequestHeaders::kReferer)) {
    // Blink's SecurityPolicy::GenerateReferrer(), and //net from there on. A
    // ping has a policy of its own, never, as PingLoader gives it.
    const net::ReferrerPolicy policy =
        params_.request_context == RequestContext::kPing
            ? net::ReferrerPolicy::NO_REFERRER
            : params_.referrer_policy.value_or(kDefaultReferrerPolicy);
    request.set_referrer_policy(policy);
    request.SetReferrer(
        params_.no_referrer_source
            ? std::string()
            : net::URLRequestJob::ComputeReferrerForPolicy(
                  policy,
                  ReferrerSourceOfUpgraded(
                      params_, params_.referrer_source.value_or(page_)),
                  url)
                  .spec());
  }
}

void FetchRules::ConfigureRequest(net::URLRequest& request) {
  const GURL& url = request.url();
  ConfigureSiteAndReferrer(request);
  // content::CreateContentBrowserURLLoaderThrottles(), for the outermost main
  // frame only.
  has_critical_client_hints_throttle_ =
      params_.mode == RequestMode::kNavigate && !IsSubframeNavigation() &&
      net::HttpUtil::IsMethodSafe(request.method());

  // Whether the request leaves its page's origin counts whatever a caller
  // does to Origin: it decides the CORS rules and what mode same-origin
  // refuses.
  if (params_.mode != RequestMode::kNavigate) {
    SetCorsFlagIfNeeded(url);
  }
  if (!IsFixed(net::HttpRequestHeaders::kOrigin)) {
    std::optional<std::string> origin;
    if (params_.mode == RequestMode::kNavigate) {
      // AddAdditionalRequestHeaders() in NavigationRequest, under the
      // navigation's referrer policy, for the URL that it started with, before
      // any upgrade of its parent's: a form's POST from a document of
      // no-referrer sends `null`. A navigation that the browser started has
      // an opaque origin.
      if (NeedsHTTPOrigin(request.method())) {
        origin =
            initiator_
                ? SanitizeOriginForRequest(
                      params_.url_before_upgrade.value_or(url), *initiator_,
                      params_.referrer_policy.value_or(kDefaultReferrerPolicy))
                      .Serialize()
                : url::Origin().Serialize();
      }
    } else {
      // CorsURLLoader::MaybeSetOriginHeader() writes over Blink's line where
      // it needs one, and leaves it alone elsewhere.
      if (ShouldIncludeOriginHeader(request.method()) || OriginIsBlinksLine()) {
        origin = OriginHeaderValue();
      }
    }
    if (origin) {
      request.SetExtraRequestHeaderByName(net::HttpRequestHeaders::kOrigin,
                                          *origin, /*overwrite=*/true);
    } else {
      request.RemoveRequestHeaderByName(net::HttpRequestHeaders::kOrigin);
    }
  }

  ConfigurePingFrom(request);
  if (params_.request_context == RequestContext::kEventSource) {
    // EventSource::Connect(): cache mode no-store, whose flags //net's
    // network transaction sends Pragma: no-cache and Cache-Control: no-cache
    // for, ahead of everything else.
    request.SetLoadFlags(request.load_flags() | net::LOAD_DISABLE_CACHE |
                         net::LOAD_BYPASS_CACHE);
    if (!IsFixed(kLastEventIdHeader)) {
      request.RemoveRequestHeaderByName(kLastEventIdHeader);
    }
  }
  ConfigureClientHints(request);

  // SetFetchMetadataHeaders() adds nothing for a URL that is not potentially
  // trustworthy. Here a Persona's lines are already there, to hold their
  // places.
  if (!net::IsUrlPotentiallyTrustworthy(url)) {
    RemoveSecHeaders(request, params_);
  }
  SetFetchMetadataHeaders(request, params_,
                          /*pending_redirect=*/std::nullopt);
  // ConfigureUrlRequest(): then the Accept-Signature line, after the others,
  // which a redirect leaves where it is, or in the place of one that the
  // request had.
  own_accept_signature_ =
      request.extra_request_headers().HasHeader(kAcceptSignatureHeader);
  MaybeSetAcceptSignatureHeader(request, params_.expected_public_keys);
}

void FetchRules::ConfigurePingFrom(net::URLRequest& request) const {
  // PingLoader::SendLinkAuditPing(): a ping says where its link was followed
  // from, its page's URL, only from an http: page or to a URL of its page's
  // origin. A caller's line, or a Page's, which knows its document's URL
  // better than the Initiator says it, stays as given.
  // Upstream: third_party/blink/renderer/core/loader/ping_loader.cc
  if (params_.request_context != RequestContext::kPing) {
    return;
  }
  // Ping-To goes only where a caller or a Page gives it.
  if (!IsFixed(kPingToHeader)) {
    request.RemoveRequestHeaderByName(kPingToHeader);
  }
  if (IsFixed(kPingFromHeader) ||
      !request.extra_request_headers().HasHeader(kPingFromHeader)) {
    return;
  }
  if (page_.SchemeIs(url::kHttpScheme) ||
      (initiator_ && initiator_->IsSameOriginWith(request.url()))) {
    request.SetExtraRequestHeaderByName(kPingFromHeader, page_.spec(),
                                        /*overwrite=*/true);
  } else {
    request.RemoveRequestHeaderByName(kPingFromHeader);
  }
}

void FetchRules::ConfigureClientHints(net::URLRequest& request) {
  const GURL& url = request.url();
  const EnabledClientHints no_additional_hints;

  // A Persona's lines are all there, to hold their places, so this removes
  // those that this request should not have.
  bool added_a_hint_that_is_not_sent_by_default = false;
  bool has_a_hint_of_the_caller = false;
  const net::HttpRequestHeaders::HeaderVector headers =
      request.extra_request_headers().GetHeaderVector();
  for (const net::HttpRequestHeaders::HeaderKeyValuePair& header : headers) {
    if (!IsClientHintHeader(header.key)) {
      continue;
    }
    if (IsFixed(header.key)) {
      has_a_hint_of_the_caller = true;
      continue;
    }
    if (params_.mode == RequestMode::kNavigate) {
      client_hints_.emplace_back(header.key, header.value);
    }
    if (!ShouldAddClientHint(url, header.key, no_additional_hints)) {
      request.RemoveRequestHeaderByName(header.key);
      continue;
    }
    if (params_.mode == RequestMode::kNavigate) {
      initial_client_hints_.insert(base::ToLowerASCII(header.key));
      request.SetExtraRequestHeaderByName(
          header.key, NavigationClientHintValue(header.key, header.value, url),
          /*overwrite=*/true);
      continue;
    }
    if (!IsClientHintSentByDefault(header.key)) {
      added_a_hint_that_is_not_sent_by_default = true;
    }
    // A subresource's page has a renderer process of its own site.
    if (network_quality_ && IsNetworkQualityHint(header.key)) {
      request.SetExtraRequestHeaderByName(
          header.key,
          GetSubresourceNetworkQualityHint(*network_quality_, header.key,
                                           net::SchemefulSite(*initiator_),
                                           url),
          /*overwrite=*/true);
    }
  }

  // With no hint added and no line of a page's script, the Persona's order is
  // what the map gives, and leaving it alone keeps a caller's lines where they
  // are, but for a hint, which is in the map of a fetch or an xhr.
  const std::vector<std::string> script_headers = ScriptHeadersInMap(request);
  if (added_a_hint_that_is_not_sent_by_default || !script_headers.empty() ||
      (has_a_hint_of_the_caller &&
       params_.header_order != HeaderOrder::kGiven)) {
    SortAsHTTPHeaderMap(request, OriginIsBlinksLine(), script_headers);
  }
}

std::vector<std::string> FetchRules::ScriptHeadersInMap(
    const net::URLRequest& request) const {
  std::vector<std::string> names;
  // PingLoader::SendLinkAuditPing() sets a ping's own lines in this order,
  // before the hints and User-Agent go in, whoever gives their values.
  // Upstream: third_party/blink/renderer/core/loader/ping_loader.cc
  // EventSource::Connect() sets its Accept the same way.
  // Upstream: third_party/blink/renderer/modules/eventsource/event_source.cc
  if (params_.request_context == RequestContext::kPing ||
      params_.request_context == RequestContext::kEventSource) {
    const net::HttpRequestHeaders& headers = request.extra_request_headers();
    for (std::string_view name :
         params_.request_context == RequestContext::kPing
             ? base::span<const std::string_view>(kPingLines)
             : base::span<const std::string_view>(kEventSourceLines)) {
      if (headers.HasHeader(name)) {
        names.emplace_back(name);
      }
    }
    return names;
  }
  if (params_.header_order == HeaderOrder::kGiven) {
    return names;
  }
  // A script sets none of the forbidden ones, and in mode no-cors only those
  // that need no preflight, but for the lines that a request of cache.keys()
  // keeps, which a page sends. A caller may set any.
  const net::HttpRequestHeaders& headers = request.extra_request_headers();
  for (const std::string& name : params_.script_headers) {
    const std::optional<std::string> line = headers.GetHeader(name);
    if (!line) {
      continue;
    }
    const std::string_view value = NormalizeHeaderValue(*line);
    if (!IsForbiddenRequestHeader(name, value) &&
        (params_.mode != RequestMode::kNoCors ||
         params_.script_headers_of_a_page ||
         IsNoCorsSafelistedHeader(name, value))) {
      names.push_back(name);
    }
  }
  if (names.empty()) {
    return names;
  }
  // Blink adds a body's type to them.
  if (headers.HasHeader(net::HttpRequestHeaders::kContentType) &&
      !std::ranges::contains(names, "content-type")) {
    names.emplace_back("content-type");
  }
  if (params_.header_order == HeaderOrder::kFetch) {
    // FetchManager::Loader::PerformHTTPFetch() goes through a FetchHeaderList,
    // which holds them by their names.
    std::ranges::sort(names);
    return names;
  }
  // XMLHttpRequest::CreateRequest() goes through a map of its own, which they
  // went into as they were set.
  return HTTPHeaderMapOrder(
      std::vector<std::string_view>(names.begin(), names.end()));
}

bool FetchRules::ShouldAddClientHint(
    const GURL& url,
    std::string_view name,
    const EnabledClientHints& additional_hints) const {
  const bool sent_by_default = IsClientHintSentByDefault(name);
  if (params_.mode == RequestMode::kNavigate && !IsSubframeNavigation()) {
    // ShouldAddClientHints() and ClientHintsExtendedData, where a navigation's
    // page is the top frame that is about to commit.
    const url::Origin origin = url::Origin::Create(url);
    return net::IsOriginPotentiallyTrustworthy(origin) &&
           (sent_by_default || client_hints_store_->IsEnabled(origin, name) ||
            additional_hints.contains(base::ToLowerASCII(name)));
  }
  // A dedicated worker sends none, as #265 recorded Chrome's.
  if (params_.from_worker) {
    return false;
  }
  // FrameFetchContext::ShouldSendClientHint(), and for a frame's navigation
  // ClientHintsExtendedData, whose main frame is the top-level one. Its origin
  // decides, and with no permissions policy of its own the page only lets its
  // own origin have anything but what goes by default, through frames of that
  // origin alone.
  const url::Origin& top_frame_origin = TopFrameOrigin();
  return net::IsUrlPotentiallyTrustworthy(url) &&
         (sent_by_default ||
          (!params_.cross_origin_ancestor &&
           top_frame_origin.IsSameOriginWith(url) &&
           client_hints_store_->IsEnabled(top_frame_origin, name)));
}

std::string FetchRules::NavigationClientHintValue(std::string_view name,
                                                  const std::string& value,
                                                  const GURL& url) const {
  if (!network_quality_ || !IsNetworkQualityHint(name)) {
    return value;
  }
  return GetNavigationNetworkQualityHint(*network_quality_, name, url);
}

void FetchRules::ParseAndPersistAcceptCHForNavigation(
    const url::Origin& origin,
    const ParsedClientHintsHeaders& parsed) {
  if (parsed.accept_ch) {
    client_hints_store_->PersistClientHints(origin, *parsed.accept_ch);
  }
}

bool FetchRules::MaybeRestartWithHints(const GURL& url,
                                       const ParsedClientHintsHeaders& parsed) {
  if (!has_critical_client_hints_throttle_ || !parsed.accept_ch ||
      !parsed.critical_ch) {
    return false;
  }
  const url::Origin response_origin = url::Origin::Create(url);
  if (restarted_origins_.contains(response_origin) ||
      !net::IsOriginPotentiallyTrustworthy(response_origin)) {
    return false;
  }

  // Only hints in Accept-CH count. GetCriticalHintsMissingStatus() then wants
  // one that the origin has not asked for yet.
  const bool missing =
      std::ranges::any_of(*parsed.critical_ch, [&](const std::string& hint) {
        return parsed.accept_ch->contains(hint) &&
               !IsClientHintSentByDefault(hint) &&
               !client_hints_store_->IsEnabled(response_origin, hint);
      });
  if (!missing) {
    return false;
  }

  ParseAndPersistAcceptCHForNavigation(response_origin, parsed);
  restarted_origins_.insert(response_origin);

  // If a client hint header is not in the original request, restart the
  // request.
  const EnabledClientHints no_additional_hints;
  return std::ranges::any_of(client_hints_, [&](const auto& line) {
    return ShouldAddClientHint(url, line.first, no_additional_hints) &&
           !initial_client_hints_.contains(base::ToLowerASCII(line.first));
  });
}

std::optional<FetchRules::Restart> FetchRules::OnConnected(
    const net::URLRequest& request,
    std::string_view accept_ch_frame) {
  // A frame's hints follow its page's origin, which the frame in ALPS does not
  // speak for.
  if (params_.mode != RequestMode::kNavigate || IsSubframeNavigation() ||
      accept_ch_frame.empty()) {
    return std::nullopt;
  }
  const std::optional<EnabledClientHints> frame_hints =
      ParseClientHintsHeader(std::string(accept_ch_frame));
  if (!frame_hints) {
    return std::nullopt;
  }

  // AcceptCHFrameInterceptor and then GetCriticalHintsMissingStatus(): a hint
  // that the origin has asked for already needs nothing more. The two widths
  // are only for images.
  const net::HttpRequestHeaders& headers = request.extra_request_headers();
  const url::Origin origin = url::Origin::Create(request.url());
  const bool missing =
      std::ranges::any_of(*frame_hints, [&](const std::string& hint) {
        return !headers.HasHeader(hint) && hint != "width" &&
               hint != "sec-ch-width" && !IsClientHintSentByDefault(hint) &&
               !client_hints_store_->IsEnabled(origin, hint);
      });
  if (!missing) {
    return std::nullopt;
  }

  // AddNavigationRequestClientHintsHeaders() with these as additional hints,
  // for this start only. Each line that is there already keeps its place, and
  // the others go last. Only restart if new headers are actually added.
  Restart restart;
  restart.url = request.url();
  restart.keeps_url_chain = true;
  for (const net::HttpRequestHeaders::HeaderKeyValuePair& header :
       headers.GetHeaderVector()) {
    if (!IsFetchMetadataHeader(header.key)) {
      restart.headers.SetHeader(header.key, header.value);
    }
  }
  bool adds_a_hint = false;
  for (const auto& [name, value] : client_hints_) {
    if (ShouldAddClientHint(request.url(), name, *frame_hints) &&
        !headers.HasHeader(name)) {
      restart.headers.SetHeader(
          name, NavigationClientHintValue(name, value, request.url()));
      adds_a_hint = true;
    }
  }
  if (!adds_a_hint) {
    return std::nullopt;
  }
  for (const net::HttpRequestHeaders::HeaderKeyValuePair& header :
       headers.GetHeaderVector()) {
    if (IsFetchMetadataHeader(header.key)) {
      restart.headers.SetHeader(header.key, header.value);
    }
  }

  // A server can present another ALPS at each handshake, which makes a loop.
  --accept_ch_restart_limit_;
  return restart;
}

void FetchRules::OnHeadersReceived(const net::URLRequest& request) {
  const net::HttpResponseHeaders* const response_headers =
      request.response_headers();
  if (!response_headers) {
    return;
  }
  const url::Origin origin = url::Origin::Create(request.url());
  // SiteDataClearer: the store is only read in first-party contexts, so a
  // third-party context cannot clear it, nor a credentialless document, whose
  // storage key's nonce makes it third-party (ClearSiteDataHandler).
  if (ClearsClientHints(*response_headers) && !params_.nonce &&
      (params_.mode == RequestMode::kNavigate ||
       net::SchemefulSite(TopFrameOrigin()) == net::SchemefulSite(origin))) {
    client_hints_store_->ClearClientHints(origin);
  }
}

std::optional<FetchRules::Restart> FetchRules::OnResponseHeaders(
    const net::URLRequest& request) {
  const net::HttpResponseHeaders* const response_headers =
      request.response_headers();
  if (!response_headers) {
    return std::nullopt;
  }
  if (params_.mode != RequestMode::kNavigate) {
    return std::nullopt;
  }
  const ParsedClientHintsHeaders parsed =
      ParseClientHintsHeaders(*response_headers);
  const url::Origin origin = url::Origin::Create(request.url());

  if (!MaybeRestartWithHints(request.url(), parsed)) {
    // NavigationRequest::OnResponseStarted() commits nothing for these, and it
    // is at the commit that a final response counts.
    // Only the outermost main frame parses Accept-CH.
    const int response_code = response_headers->response_code();
    if (!IsSubframeNavigation() && response_code != net::HTTP_NO_CONTENT &&
        response_code != net::HTTP_RESET_CONTENT) {
      ParseAndPersistAcceptCHForNavigation(origin, parsed);
    }
    return std::nullopt;
  }

  // ThrottlingURLLoader::RestartWithURLResetNow() makes this a redirect to
  // where the navigation started. So NavigationRequest::OnRequestRedirected()
  // takes every hint away and adds those of that URL, ahead of the Fetch
  // Metadata that the next loader adds.
  const EnabledClientHints no_additional_hints;
  const net::HttpRequestHeaders& headers = request.extra_request_headers();
  Restart restart;
  restart.url = original_url_;
  restart.for_critical_ch = true;
  for (const net::HttpRequestHeaders::HeaderKeyValuePair& header :
       headers.GetHeaderVector()) {
    const bool is_ours = IsClientHintHeader(header.key) && !IsFixed(header.key);
    if (!is_ours && !IsFetchMetadataHeader(header.key)) {
      restart.headers.SetHeader(header.key, header.value);
    }
  }
  client_hints_of_restart_.clear();
  for (const auto& [name, value] : client_hints_) {
    if (ShouldAddClientHint(original_url_, name, no_additional_hints)) {
      std::string sent = NavigationClientHintValue(name, value, original_url_);
      restart.headers.SetHeader(name, sent);
      client_hints_of_restart_.emplace_back(name, std::move(sent));
    }
  }
  for (const net::HttpRequestHeaders::HeaderKeyValuePair& header :
       headers.GetHeaderVector()) {
    if (IsFetchMetadataHeader(header.key)) {
      restart.headers.SetHeader(header.key, header.value);
    }
  }
  return restart;
}

void FetchRules::ConfigureRestartedRequest(net::URLRequest& request,
                                           const net::URLRequest& old_request,
                                           bool keeps_url_chain) {
  ConfigureSiteAndReferrer(request);
  // ThrottlingURLLoader and NavigationURLLoaderImpl keep the Referer that the
  // navigation has come to, so one that has shrunk stays that way.
  if (!IsFixed(net::HttpRequestHeaders::kReferer)) {
    request.SetReferrer(old_request.referrer());
  }
  // A restart for Critical-CH has only the chain that the loader started with,
  // so Sec-Fetch-Site knows nothing of where the navigation went before it.
  if (keeps_url_chain) {
    request.SetURLChain(old_request.url_chain());
  }
  // As at a start. The lines came from a hop that may have been trustworthy.
  if (!net::IsUrlPotentiallyTrustworthy(request.url())) {
    RemoveSecHeaders(request, params_);
  }
  SetFetchMetadataHeaders(request, params_,
                          /*pending_redirect=*/std::nullopt);
}

void FetchRules::WillFollowRedirect(net::URLRequest& request,
                                    const net::RedirectInfo& redirect_info,
                                    std::vector<std::string>& removed_headers,
                                    net::HttpRequestHeaders& modified_headers) {
  const GURL& new_url = redirect_info.new_url;

  // The order of CorsURLLoader::OnReceiveRedirect() and FollowRedirect().
  if (initiator_ && !url::IsSameOriginWith(new_url, request.url()) &&
      !initiator_->IsSameOriginWith(request.url())) {
    tainted_ = true;
  }
  if (params_.mode == RequestMode::kCors ||
      params_.mode == RequestMode::kSameOrigin) {
    SetCorsFlagIfNeeded(new_url);
    if (ShouldIncludeOriginHeader(redirect_info.new_method) &&
        !IsFixed(net::HttpRequestHeaders::kOrigin)) {
      modified_headers.SetHeader(net::HttpRequestHeaders::kOrigin,
                                 OriginHeaderValue());
    }
  }

  // NavigationRequest::OnRequestRedirected() in the browser process: every
  // client hint goes, and those that the next URL should have come back through
  // `modified_headers`, which //net merges last, so they land after the rest.
  // rtt and downlink are worked out again, for the next URL's host.
  const EnabledClientHints no_additional_hints;
  if (params_.mode == RequestMode::kNavigate) {
    // ThrottlingURLLoader::FollowRedirect() goes on from a restart with what
    // that said still in `headers_update_params_`, which it clears only after
    // the next real redirect. So on that hop those hints come first, and go
    // whether or not the next URL's origin has asked for them. Real Chrome
    // shows this. What the redirect says merges over them, so a hint that
    // both have keeps the place of the restart's and takes the value of the
    // redirect's.
    if (net::IsUrlPotentiallyTrustworthy(new_url)) {
      for (const auto& [name, value] : client_hints_of_restart_) {
        modified_headers.SetHeader(name, value);
      }
    }
    client_hints_of_restart_.clear();
    for (const auto& [name, value] : client_hints_) {
      removed_headers.push_back(name);
      if (ShouldAddClientHint(new_url, name, no_additional_hints)) {
        modified_headers.SetHeader(
            name, NavigationClientHintValue(name, value, new_url));
      }
    }
  } else {
    // A subresource's hints come from Blink at its start only, with rtt and
    // downlink for the host it started at. blink::FindClientHintsToRemove()
    // in ResourceLoader::WillFollowRedirect() takes away what the page's
    // permissions policy does not allow the next URL, which by default leaves
    // its own origin everything, and any other what goes by default.
    // MaybeRemoveSecHeaders() below takes those at a URL that is not
    // potentially trustworthy.
    for (const net::HttpRequestHeaders::HeaderKeyValuePair& header :
         request.extra_request_headers().GetHeaderVector()) {
      if (IsClientHintHeader(header.key) && !IsFixed(header.key) &&
          !IsClientHintSentByDefault(header.key) &&
          !initiator_->IsSameOriginWith(new_url)) {
        removed_headers.push_back(header.key);
      }
    }
  }

  // URLLoader::FollowRedirect() and what comes before it.
  SetRequestCredentials(request, new_url);
  MaybeRemoveSecHeaders(request, params_, new_url);
  SetFetchMetadataHeaders(request, params_, redirect_info);
}

void FetchRules::SetRequestCredentials(net::URLRequest& request,
                                       const GURL& url) const {
  // WebPoliciesAllowCredentials(): a client whose embedder policy is
  // "credentialless", or whose document isolation policy is
  // "isolate-and-credentialless", sends and keeps none on a request of mode
  // no-cors to another origin, and takes nothing from the cache for it, whose
  // entries do not tell one with credentials from one without.
  const bool policies_allow_credentials =
      !params_.credentialless_client || params_.mode != RequestMode::kNoCors ||
      (initiator_ && initiator_->IsSameOriginWith(url));
  if (params_.credentials_mode == CredentialsMode::kOmit ||
      (params_.credentials_mode == CredentialsMode::kSameOrigin && initiator_ &&
       !initiator_->IsSameOriginWith(url)) ||
      !policies_allow_credentials) {
    request.set_disallow_credentials();
  }
  // ShouldSendClientCertificates() holds for every mode but the one no
  // renderer asks for while features::kOmitCorsClientCert is off, as in
  // Chrome 157. So only those policies keep a client certificate back, which
  // puts the request in a socket pool of its own.
  if (!policies_allow_credentials) {
    request.set_send_client_certs(false);
    request.SetLoadFlags(request.load_flags() | net::LOAD_BYPASS_CACHE);
  }
}

bool FetchRules::NeedsPreflight(std::string_view method,
                                const net::HttpRequestHeaders& headers) const {
  if (params_.mode != RequestMode::kCors || !fetch_cors_flag_) {
    return false;
  }
  return params_.force_preflight ||
         mitto::NeedsPreflight(method, HeadersForCors(headers));
}

net::HttpRequestHeaders FetchRules::HeadersForCors(
    const net::HttpRequestHeaders& headers) const {
  net::HttpRequestHeaders before_url_loader = headers;
  if (!own_accept_signature_) {
    before_url_loader.RemoveHeader(kAcceptSignatureHeader);
  }
  // An EventSource's Last-Event-ID is one of the lines that CORS takes no
  // notice of, which goes beside the others, as its preflight policy
  // prevents a preflight for what Blink sets.
  if (params_.request_context == RequestContext::kEventSource) {
    before_url_loader.RemoveHeader(kLastEventIdHeader);
  }
  return before_url_loader;
}

void FetchRules::SetCorsFlagIfNeeded(const GURL& url) {
  if ((params_.mode == RequestMode::kCors ||
       params_.mode == RequestMode::kSameOrigin) &&
      !initiator_->IsSameOriginWith(url)) {
    fetch_cors_flag_ = true;
  }
}

bool FetchRules::ShouldIncludeOriginHeader(std::string_view method) const {
  return fetch_cors_flag_ || NeedsHTTPOrigin(method);
}

const url::Origin& FetchRules::TopFrameOrigin() const {
  return params_.top_frame_origin ? *params_.top_frame_origin : *initiator_;
}

net::SiteForCookies FetchRules::FrameSiteForCookies() const {
  // The top-level frame's, unless a frame on the way up is of another site,
  // as RenderFrameHostImpl::ComputeSiteForCookies() walks the frame tree.
  return params_.cross_site_ancestor
             ? net::SiteForCookies()
             : net::SiteForCookies::FromOrigin(TopFrameOrigin());
}

std::string FetchRules::OriginHeaderValue() const {
  return tainted_ ? url::Origin().Serialize() : initiator_->Serialize();
}

bool FetchRules::IsFixed(std::string_view name) const {
  return IsFixedHeader(params_, name);
}

}  // namespace mitto
