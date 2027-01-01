// Copyright (C) 2009 Google Inc. All rights reserved.
// Copyright (C) 2010 Google Inc. All rights reserved.
// Copyright (C) 2013 Google Inc. All rights reserved.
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
// Copyright 2018 The Chromium Authors
// Copyright 2019 The Chromium Authors
// Copyright 2020 The Chromium Authors
// Copyright 2014 The Chromium Authors
// Copyright 2017 The Chromium Authors
// Copyright 2023 The Chromium Authors
// Copyright 2012 The Chromium Authors
// Copyright 2021 The Chromium Authors
// Copyright 2013 The Chromium Authors
// Copyright 2015 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Copyright (C) 2008 Apple Inc. All Rights Reserved.
// Copyright (C) 2009, 2011 Google Inc. All Rights Reserved.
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
// THIS SOFTWARE IS PROVIDED BY APPLE COMPUTER, INC. ``AS IS'' AND ANY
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
// Copyright (C) 2006, 2007, 2010, 2011 Apple Inc. All rights reserved.
//           (C) 2007 Graham Dennis (graham.dennis@gmail.com)
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions
// are met:
//
// 1.  Redistributions of source code must retain the above copyright
//     notice, this list of conditions and the following disclaimer.
// 2.  Redistributions in binary form must reproduce the above copyright
//     notice, this list of conditions and the following disclaimer in the
//     documentation and/or other materials provided with the distribution.
// 3.  Neither the name of Apple Computer, Inc. ("Apple") nor the names of
//     its contributors may be used to endorse or promote products derived
//     from this software without specific prior written permission.
//
// THIS SOFTWARE IS PROVIDED BY APPLE AND ITS CONTRIBUTORS "AS IS" AND ANY
// EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED
// WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE
// DISCLAIMED. IN NO EVENT SHALL APPLE OR ITS CONTRIBUTORS BE LIABLE FOR ANY
// DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES
// (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES;
// LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND
// ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF
// THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.

#include "mitto/page_host.h"

#include <algorithm>
#include <atomic>
#include <optional>
#include <string_view>
#include <utility>
#include <vector>

#include "base/functional/bind.h"
#include "base/functional/callback_helpers.h"
#include "base/json/json_reader.h"
#include "base/json/json_writer.h"
#include "base/location.h"
#include "base/notreached.h"
#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/string_split.h"
#include "base/strings/string_util.h"
#include "base/strings/string_view_util.h"
#include "base/strings/utf_string_conversions.h"
#include "base/task/sequenced_task_runner.h"
#include "base/task/single_thread_task_runner.h"
#include "base/task/thread_pool.h"
#include "base/time/time.h"
#include "base/values.h"
#include "mitto/content_security_policy.h"
#include "mitto/cross_origin_resource_policy.h"
#include "mitto/dom/sandbox_flags.h"
#include "mitto/fetch_rules.h"
#include "mitto/frame_ancestors.h"
#include "mitto/header_rules.h"
#include "mitto/ip_address_space.h"
#include "mitto/mime_types.h"
#include "mitto/mitto.h"
#include "mitto/page_cache_storage.h"
#include "mitto/page_indexed_db.h"
#include "mitto/permissions_policy_header.h"
#include "mitto/preconnect_manager.h"
#include "mitto/ready_requests.h"
#include "mitto/response_padding.h"
#include "mitto/sec_header_helpers.h"
#include "mitto/storage/storage_area_impl.h"
#include "mitto/storage/storage_context.h"
#include "mitto/storage_quota.h"
#include "mitto/unencoded_digests.h"
#include "mitto/url_user_info.h"
#include "mitto/windows_fonts.h"
#include "net/base/io_buffer.h"
#include "net/base/is_potentially_trustworthy.h"
#include "net/base/isolation_info.h"
#include "net/base/load_flags.h"
#include "net/base/mime_sniffer.h"
#include "net/base/net_errors.h"
#include "net/base/request_priority.h"
#include "net/base/schemeful_site.h"
#include "net/base/url_util.h"
#include "net/cookies/cookie_access_delegate.h"
#include "net/cookies/cookie_access_params.h"
#include "net/cookies/cookie_change_dispatcher.h"
#include "net/cookies/cookie_constants.h"
#include "net/cookies/cookie_inclusion_status.h"
#include "net/cookies/cookie_options.h"
#include "net/cookies/cookie_partition_key_collection.h"
#include "net/cookies/cookie_store.h"
#include "net/cookies/cookie_util.h"
#include "net/cookies/site_for_cookies.h"
#include "net/http/http_content_disposition.h"
#include "net/http/http_response_headers.h"
#include "net/http/http_status_code.h"
#include "net/http/http_util.h"
#include "net/http/structured_headers.h"
#include "url/origin.h"
#include "url/scheme_host_port.h"
#include "url/url_constants.h"

namespace mitto {
namespace {

// The net error that ends a navigation that a check of its policies refused.
int NetErrorOf(NavigationCspResult result) {
  switch (result) {
    case NavigationCspResult::kAllowed:
      return net::OK;
    case NavigationCspResult::kAborted:
      return net::ERR_ABORTED;
    case NavigationCspResult::kBlocked:
      return net::ERR_BLOCKED_BY_CSP;
  }
  NOTREACHED();
}

// The load flags of a fetch()'s cache mode, as Blink's
// WebURLRequest::GetLoadFlagsForWebUrlRequest() gives them.
// Upstream: third_party/blink/renderer/platform/exported/web_url_request.cc
int CacheLoadFlags(PageCacheMode cache_mode) {
  switch (cache_mode) {
    case PageCacheMode::kDefault:
      return net::LOAD_NORMAL;
    case PageCacheMode::kNoStore:
      return net::LOAD_DISABLE_CACHE | net::LOAD_BYPASS_CACHE;
    case PageCacheMode::kReload:
      return net::LOAD_BYPASS_CACHE;
    case PageCacheMode::kNoCache:
      return net::LOAD_VALIDATE_CACHE;
    case PageCacheMode::kForceCache:
      return net::LOAD_SKIP_CACHE_VALIDATION;
    case PageCacheMode::kOnlyIfCached:
      return net::LOAD_ONLY_FROM_CACHE | net::LOAD_SKIP_CACHE_VALIDATION;
  }
}

// Whether `key` and `value`, if any, are as Blink's CachedStorageArea writes
// them: for localStorage a byte that says Latin-1 or UTF-16 and then its code
// units, and for sessionStorage a key in UTF-8 and a value in UTF-16. The
// Session's store counts on a localStorage key never being empty.
bool IsStorageAsBlinkWrites(PageStorageKind kind,
                            std::string_view key,
                            std::optional<std::string_view> value) {
  if (kind == PageStorageKind::kSession) {
    return base::IsStringUTF8AllowingNoncharacters(key) &&
           (!value || value->size() % 2 == 0);
  }
  const auto local = [](std::string_view bytes) {
    // 1 for Latin-1, and 0 for UTF-16, two bytes for each code unit.
    return !bytes.empty() &&
           (bytes[0] == 1 || (bytes[0] == 0 && bytes.size() % 2 == 1));
  };
  return local(key) && (!value || local(*value));
}

// Blink's CanChangeToUrlForHistoryApi() for a document at `document_url` of
// `document_origin`: the same scheme, user, password, host and port, any
// path, query and fragment for HTTP and HTTPS, and for a document whose origin
// is opaque only another query or fragment.
bool CanChangeToUrlForHistoryApi(const GURL& url,
                                 const url::Origin& document_origin,
                                 const GURL& document_url) {
  if (!url.is_valid()) {
    return false;
  }
  if (url.scheme() != document_url.scheme() ||
      url.username() != document_url.username() ||
      url.password() != document_url.password() ||
      url.host() != document_url.host() || url.port() != document_url.port()) {
    return false;
  }
  if (url.SchemeIsHTTPOrHTTPS()) {
    return true;
  }
  const bool differ_in_path = url.path() != document_url.path();
  const bool differ_in_query = url.query() != document_url.query();
  if (url.SchemeIsFile() && differ_in_path) {
    return false;
  }
  if (document_origin.opaque()) {
    return !differ_in_path;
  }
  if (url.IsStandard()) {
    return true;
  }
  return !differ_in_path && !differ_in_query;
}

// Whether a document of `document_origin` at `base` may take `url` within
// itself: CanChangeToUrlForHistoryApi(), or one about:blank or about:srcdoc
// URL after another, as a frame's about:blank or srcdoc may have committed at
// another such URL, such as about:blank?v=1, which the library does not hear
// of, and the Page holds the document to its path and query.
bool MayTakeWithinDocument(const GURL& url,
                           const url::Origin& document_origin,
                           const GURL& base) {
  return CanChangeToUrlForHistoryApi(url, document_origin, base) ||
         (base.IsAboutBlank() && url.IsAboutBlank()) ||
         (base.IsAboutSrcdoc() && url.IsAboutSrcdoc());
}

// How many history bases a frame's document keeps: one of each class of URL
// that it may take within itself, which for a document of the network keeps
// to one or two, however many documents of its origin open it.
constexpr size_t kMaxHistoryBases = 8;
// How many bytes of URLs they keep, all of them, the URL that it committed at
// too, as many as of a document's same-document URLs
// (kMaxSameDocumentUrlBytes), counted once for those that documents share.
constexpr size_t kMaxHistoryBaseBytes = 4 * 1024 * 1024;

// What a history base keeps of `url`: what MayTakeWithinDocument() compares
// of it, which for an HTTP or HTTPS URL is its scheme, user, password, host
// and port alone, and for any other all but its fragment, so that a long URL
// costs the bases no more than its class needs.
GURL HistoryBaseOf(const GURL& url) {
  GURL::Replacements replacements;
  replacements.ClearRef();
  if (url.SchemeIsHTTPOrHTTPS()) {
    replacements.SetPathStr("/");
    replacements.ClearQuery();
  }
  return url.ReplaceComponents(replacements);
}

// Whether `url` is in the class of one of `bases` that came from a document
// of `document_origin`.
bool InHistoryBaseClass(const HistoryBases& bases,
                        const url::Origin& document_origin,
                        const GURL& url) {
  return std::ranges::any_of(bases.bases, [&](const HistoryBases::Base& base) {
    return base.origin.IsSameOriginWith(document_origin) &&
           MayTakeWithinDocument(url, document_origin, base.url);
  });
}

// Whether a document of `document_origin` with history bases `bases` may take
// `url` within itself, as an entry of its document may be at it: one in the
// class of one of them. A traversal within a document goes only to an entry
// of its origin, which the Navigation API lists, so `document_origin` is that
// of each entry that it may take. A document of another origin may take the
// bases over at their URL, such as an about:blank that a document of another
// origin started, or one in a sandbox that came since, so each base counts
// only for a document of the origin that it came from, and a URL that has an
// origin of its own only of the document's.
bool HistoryBasesAdmit(const HistoryBases& bases,
                       const url::Origin& document_origin,
                       const GURL& url) {
  if (!document_origin.opaque() && !url.IsAboutBlank() &&
      !url.IsAboutSrcdoc() && !document_origin.IsSameOriginWith(url)) {
    return false;
  }
  return InHistoryBaseClass(bases, document_origin, url);
}

// What AddHistoryBase() did: kept the bases with `url` in them, or left them
// as they were, where it would have made more than kMaxHistoryBases or
// kMaxHistoryBaseBytes.
enum class HistoryBaseAdded { kKept, kTooManyClasses, kTooManyBytes };

// Adds `url` to `bases`, unless they already let a document of
// `document_origin` take it within itself.
HistoryBaseAdded AddHistoryBase(HistoryBases& bases,
                                const url::Origin& document_origin,
                                const GURL& url) {
  if (InHistoryBaseClass(bases, document_origin, url)) {
    return HistoryBaseAdded::kKept;
  }
  if (bases.bases.size() == kMaxHistoryBases) {
    return HistoryBaseAdded::kTooManyClasses;
  }
  GURL base = HistoryBaseOf(url);
  const size_t size = base.possibly_invalid_spec().size();
  if (size > kMaxHistoryBaseBytes ||
      bases.bytes > kMaxHistoryBaseBytes - size) {
    return HistoryBaseAdded::kTooManyBytes;
  }
  bases.bases.push_back({std::move(base), document_origin});
  bases.bytes += size;
  return HistoryBaseAdded::kKept;
}

// How many documents' navigations the library keeps for traversals of each
// window, and as many records of frames' first documents, apart: past each,
// the oldest of them go. A window's session history holds 50 entries, each
// with a record for each of its frames, and the Page releases what none
// holds.
constexpr size_t kMaxNavigationRecords = 100;

// The source of the document that a navigation of type 72 of `kind` commits,
// one that starts a document: about:blank, a data: or blob: URL or a srcdoc.
PageDocumentSource LocalSourceOf(PageLocalNavigationKind kind) {
  switch (kind) {
    case PageLocalNavigationKind::kAboutBlank:
      return PageDocumentSource::kAboutBlank;
    case PageLocalNavigationKind::kDataUrl:
      return PageDocumentSource::kDataUrl;
    case PageLocalNavigationKind::kBlobUrl:
      return PageDocumentSource::kBlob;
    case PageLocalNavigationKind::kSrcdoc:
      return PageDocumentSource::kSrcdoc;
    case PageLocalNavigationKind::kEnded:
    case PageLocalNavigationKind::kDownloaded:
    case PageLocalNavigationKind::kBlobUrlNotFound:
    case PageLocalNavigationKind::kTraversal:
      break;
  }
  NOTREACHED();
}

// FormSubmission's GenerateFormDataIdentifier(): a new identifier for a form's
// POST, from a count that starts at the time, so that one is unlikely to meet
// one that an earlier run left in a cache on disk, and that each Page of the
// process shares, as each of a renderer's frames does.
// Upstream: third_party/blink/renderer/core/loader/form_submission.cc
int64_t GenerateFormDataIdentifier() {
  static std::atomic<int64_t> next_identifier{
      (base::Time::Now() - base::Time::UnixEpoch()).InMicroseconds()};
  return ++next_identifier;
}

// How many documents the Page's back/forward cache keeps, as Chrome's
// BackForwardCacheImpl's "cache_size" says.
constexpr size_t kBackForwardCacheSize = 6;
// How many URLs that navigations within a document gave it the library keeps
// for traversals to its entries, and how many bytes of them: past these, the
// least recent go, and a traversal to one of them goes nowhere.
constexpr size_t kMaxSameDocumentUrls = 200;
constexpr size_t kMaxSameDocumentUrlBytes = 4 * 1024 * 1024;

constexpr std::string_view kVersionKey = "version";
// What net::HttpConnectionInfoToString() and net::NextProtoToString() call a
// protocol that is not known.
constexpr char kUnknownProtocol[] = "unknown";
constexpr std::string_view kStartKey = "start";
constexpr std::string_view kUrlKey = "url";
constexpr std::string_view kRequestsKey = "requests";
// The names of the Request Kinds in "requests", as RequestKind's values are in
// Python, and what follows the name of a kind's template with a body.
constexpr auto kRequestKindNames =
    std::to_array<std::pair<std::string_view, PageRequestKind>>({
        {"navigation", PageRequestKind::kNavigation},
        {"script", PageRequestKind::kScript},
        {"fetch", PageRequestKind::kFetch},
        {"image", PageRequestKind::kImage},
        {"style", PageRequestKind::kStyle},
        {"font", PageRequestKind::kFont},
        {"module", PageRequestKind::kModule},
        {"xhr", PageRequestKind::kXhr},
        {"worker", PageRequestKind::kWorker},
        {"beacon", PageRequestKind::kBeacon},
        {"iframe", PageRequestKind::kIframe},
        {"frame", PageRequestKind::kFrame},
        {"favicon", PageRequestKind::kFavicon},
        {"module_json", PageRequestKind::kModuleJson},
        {"prefetch", PageRequestKind::kPrefetch},
        {"xslt", PageRequestKind::kXslt},
        {"ping", PageRequestKind::kPing},
        {"event_source", PageRequestKind::kEventSource},
        {"object", PageRequestKind::kObject},
        {"embed", PageRequestKind::kEmbed},
        {"object_image", PageRequestKind::kObjectImage},
        {"embed_image", PageRequestKind::kEmbedImage},
        {"track", PageRequestKind::kTrack},
        {"module_css", PageRequestKind::kModuleCss},
        {"paint_worklet", PageRequestKind::kPaintWorklet},
    });
constexpr std::string_view kWithBodySuffix = "_with_body";
// The line of a hyperlink's ping that says where the link was followed from.
constexpr std::string_view kPingFromHeader = "Ping-From";
// The line of a frame's navigation that names the policy that CSP Embedded
// Enforcement requires of its document.
constexpr std::string_view kSecRequiredCspHeader = "Sec-Required-CSP";
constexpr std::string_view kSecFetchMode = "Sec-Fetch-Mode";
// PrefetchURLLoader's Accept for a prefetch in mode cors, in Chrome 155 to 157,
// in place of the frame's, which is longer than CORS safelists, so that it
// needs no preflight.
// Upstream: content/browser/loader/prefetch_url_loader.cc
constexpr std::string_view kCorsPrefetchAccept =
    "application/signed-exchange;v=b3;q=0.7,*/*;q=0.8";
constexpr std::string_view kHeadersKey = "headers";
constexpr std::string_view kOptionsKey = "options";

// The levels of the messages and of the C API are the same numbers.
static_assert(static_cast<int>(ConsoleLevel::kDebug) ==
              MITTO_PAGE_CONSOLE_DEBUG);
static_assert(static_cast<int>(ConsoleLevel::kLog) == MITTO_PAGE_CONSOLE_LOG);
static_assert(static_cast<int>(ConsoleLevel::kInfo) == MITTO_PAGE_CONSOLE_INFO);
static_assert(static_cast<int>(ConsoleLevel::kWarning) ==
              MITTO_PAGE_CONSOLE_WARNING);
static_assert(static_cast<int>(ConsoleLevel::kError) ==
              MITTO_PAGE_CONSOLE_ERROR);

bool IsReport(const PageEvent& event) {
  return event.type == MITTO_PAGE_EVENT_CONSOLE ||
         event.type == MITTO_PAGE_EVENT_UNCAUGHT_ERROR ||
         event.type == MITTO_PAGE_EVENT_KNOWN_GAP;
}

// Returns the bytes that `text` names, one for each character, as the C API's
// headers are Latin-1. Returns nullopt for a character beyond U+00FF.
std::optional<std::string> ToLatin1(const std::string& text) {
  std::u16string characters;
  if (!base::UTF8ToUTF16(text.data(), text.size(), &characters)) {
    return std::nullopt;
  }
  std::string bytes;
  bytes.reserve(characters.size());
  for (const char16_t character : characters) {
    if (character > 0xFF) {
      return std::nullopt;
    }
    bytes.push_back(static_cast<char>(character));
  }
  return bytes;
}

// Reads the header lines of a template: a list of [name, value] pairs, which
// can be sent as mitto_request_start() sends its headers.
std::optional<net::HttpRequestHeaders> ReadTemplateHeaders(
    const base::Value& value) {
  if (!value.is_list()) {
    return std::nullopt;
  }
  net::HttpRequestHeaders headers;
  for (const base::Value& line : value.GetList()) {
    if (!line.is_list() || line.GetList().size() != 2 ||
        !line.GetList()[0].is_string() || !line.GetList()[1].is_string()) {
      return std::nullopt;
    }
    std::optional<std::string> name = ToLatin1(line.GetList()[0].GetString());
    std::optional<std::string> header = ToLatin1(line.GetList()[1].GetString());
    // As mitto_request_start() checks its headers.
    if (!name || !header || !net::HttpUtil::IsValidHeaderName(*name) ||
        !net::HttpUtil::IsValidHeaderValue(*header) ||
        headers.HasHeader(*name) ||
        base::EqualsCaseInsensitiveASCII(*name,
                                         net::HttpRequestHeaders::kReferer)) {
      return std::nullopt;
    }
    headers.SetHeader(*name, *header);
  }
  return headers;
}

// Reads what a request of one Request Kind sends. Its options are what
// mitto_request_start() reads, for a request made for a page, with nothing
// that the library decides for each request of a Page's: no Initiator, no
// caller's headers, body, Referer or timers.
std::optional<PageRequestTemplate> ReadTemplate(const base::Value& value) {
  if (!value.is_dict() || value.GetDict().size() != 2) {
    return std::nullopt;
  }
  const base::Value* const headers = value.GetDict().Find(kHeadersKey);
  const base::DictValue* const options = value.GetDict().FindDict(kOptionsKey);
  if (!headers || !options) {
    return std::nullopt;
  }
  PageRequestTemplate request_template;
  std::optional<net::HttpRequestHeaders> lines = ReadTemplateHeaders(*headers);
  std::optional<RequestOptions> parsed =
      ParseRequestOptions(*base::WriteJson(*options));
  if (!lines || !parsed || !parsed->fetch || parsed->fetch->initiator ||
      !parsed->fetch->fixed_headers.empty() || parsed->stream_body ||
      !parsed->referrer.is_empty() || parsed->connect_timeout ||
      parsed->read_timeout || parsed->total_timeout) {
    return std::nullopt;
  }
  request_template.headers = *std::move(lines);
  request_template.options = *std::move(parsed);
  return request_template;
}

bool ReadTemplates(const base::Value& value, PageOptions& options) {
  if (!value.is_dict()) {
    return false;
  }
  for (const auto [key, item] : value.GetDict()) {
    std::string_view name = key;
    const bool with_body = name.ends_with(kWithBodySuffix);
    if (with_body) {
      name.remove_suffix(kWithBodySuffix.size());
    }
    const auto found =
        std::ranges::find(kRequestKindNames, name,
                          &std::pair<std::string_view, PageRequestKind>::first);
    std::optional<PageRequestTemplate> request_template = ReadTemplate(item);
    if (found == kRequestKindNames.end() || !request_template) {
      return false;
    }
    (with_body ? options.requests_with_body : options.requests)
        .insert_or_assign(found->second, *std::move(request_template));
  }
  return true;
}

// The values of RequestOptions for what a Page's request names.
RequestMode ToRequestMode(PageRequestMode mode) {
  switch (mode) {
    case PageRequestMode::kKindDefault:
    case PageRequestMode::kNavigate:
      return RequestMode::kNavigate;
    case PageRequestMode::kSameOrigin:
      return RequestMode::kSameOrigin;
    case PageRequestMode::kNoCors:
      return RequestMode::kNoCors;
    case PageRequestMode::kCors:
      return RequestMode::kCors;
  }
}

CredentialsMode ToCredentialsMode(PageCredentialsMode credentials) {
  switch (credentials) {
    case PageCredentialsMode::kOmit:
      return CredentialsMode::kOmit;
    case PageCredentialsMode::kSameOrigin:
      return CredentialsMode::kSameOrigin;
    case PageCredentialsMode::kKindDefault:
    case PageCredentialsMode::kInclude:
      return CredentialsMode::kInclude;
  }
}

// Blink's mapping of a referrer policy to //net's, in
// network::ReferrerPolicyForUrlRequest().
// Upstream: services/network/public/cpp/request_destination.cc
// Upstream: net/url_request/referrer_policy.h
net::ReferrerPolicy ToNetReferrerPolicy(PageReferrerPolicy policy) {
  switch (policy) {
    case PageReferrerPolicy::kNoReferrer:
      return net::ReferrerPolicy::NO_REFERRER;
    case PageReferrerPolicy::kNoReferrerWhenDowngrade:
      return net::ReferrerPolicy::CLEAR_ON_TRANSITION_FROM_SECURE_TO_INSECURE;
    case PageReferrerPolicy::kOrigin:
      return net::ReferrerPolicy::ORIGIN;
    case PageReferrerPolicy::kOriginWhenCrossOrigin:
      return net::ReferrerPolicy::ORIGIN_ONLY_ON_TRANSITION_CROSS_ORIGIN;
    case PageReferrerPolicy::kSameOrigin:
      return net::ReferrerPolicy::CLEAR_ON_TRANSITION_CROSS_ORIGIN;
    case PageReferrerPolicy::kStrictOrigin:
      return net::ReferrerPolicy::
          ORIGIN_CLEAR_ON_TRANSITION_FROM_SECURE_TO_INSECURE;
    case PageReferrerPolicy::kUnsafeUrl:
      return net::ReferrerPolicy::NEVER_CLEAR;
    case PageReferrerPolicy::kDocument:
    case PageReferrerPolicy::kStrictOriginWhenCrossOrigin:
      return net::ReferrerPolicy::REDUCE_GRANULARITY_ON_TRANSITION_CROSS_ORIGIN;
  }
}

// Puts what a Page's request names in place of what its kind sends: its mode,
// in the place of the kind's Sec-Fetch-Mode line, with an Origin line first
// for an element in cors mode, where Blink puts it, and PrefetchURLLoader's
// Accept for a prefetch in cors mode, its credentials mode, its referrer policy
// and the URL that Referer starts from, and its priority, as Python's
// build_request() does for a caller's credentials and mode.
void ApplyPageRequest(const PageRequest& asked,
                      net::HttpRequestHeaders& headers,
                      RequestOptions& options) {
  FetchParams& fetch = *options.fetch;
  if (asked.mode != PageRequestMode::kKindDefault &&
      ToRequestMode(asked.mode) != fetch.mode) {
    fetch.mode = ToRequestMode(asked.mode);
    if (headers.HasHeader(kSecFetchMode)) {
      headers.SetHeader(kSecFetchMode, RequestModeToString(fetch.mode));
    }
    // A prefetch is a link's, which Blink's SetCrossOriginAccessControl()
    // gives an Origin as any element's, though its destination is empty as
    // that of a fetch(), which gets none here.
    const bool element = fetch.destination != "empty" ||
                         asked.kind == PageRequestKind::kPrefetch;
    if (fetch.mode == RequestMode::kCors && element &&
        !headers.HasHeader(net::HttpRequestHeaders::kOrigin)) {
      net::HttpRequestHeaders with_origin;
      with_origin.SetHeader(net::HttpRequestHeaders::kOrigin, "null");
      with_origin.MergeFrom(headers);
      headers = std::move(with_origin);
    }
  }
  if (asked.kind == PageRequestKind::kPrefetch &&
      fetch.mode == RequestMode::kCors) {
    headers.SetHeader(net::HttpRequestHeaders::kAccept, kCorsPrefetchAccept);
  }
  if (asked.credentials != PageCredentialsMode::kKindDefault) {
    fetch.credentials_mode = ToCredentialsMode(asked.credentials);
  }
  if (asked.no_referrer) {
    fetch.referrer_policy = net::ReferrerPolicy::NO_REFERRER;
  } else if (asked.referrer_policy != PageReferrerPolicy::kDocument) {
    fetch.referrer_policy = ToNetReferrerPolicy(asked.referrer_policy);
  }
  if (asked.synchronous) {
    // ResourceFetcher::ComputeLoadPriority(): a synchronous request is very
    // high. XMLHttpRequest::CreateRequest() lets it past the limits, which only
    // a request of that priority may go past.
    options.priority = net::HIGHEST;
    options.ignore_limits = true;
  } else if (asked.priority != 0) {
    options.priority = static_cast<net::RequestPriority>(asked.priority - 1);
  }
  if (asked.incremental != 0) {
    options.priority_incremental = asked.incremental == 2;
  }
  options.upgrade_if_insecure = asked.upgrade_if_insecure;
}

// NavigationRequest::SetRequestHeader() of a line that the browser adds to a
// navigation's request after its own, as Sec-Required-CSP goes: Chrome sends
// it right after User-Agent, or after the Origin that follows User-Agent, a
// POST's, as AddAdditionalRequestHeaders() set that before, or last where
// there is no User-Agent.
void SetHeaderAfterUserAgent(net::HttpRequestHeaders& headers,
                             std::string_view name,
                             std::string_view value) {
  headers.RemoveHeader(name);
  net::HttpRequestHeaders placed;
  bool after_user_agent = false;
  bool set = false;
  for (const net::HttpRequestHeaders::HeaderKeyValuePair& line :
       headers.GetHeaderVector()) {
    if (after_user_agent && !base::EqualsCaseInsensitiveASCII(
                                line.key, net::HttpRequestHeaders::kOrigin)) {
      placed.SetHeader(name, value);
      after_user_agent = false;
      set = true;
    }
    placed.SetHeader(line.key, line.value);
    if (after_user_agent) {
      placed.SetHeader(name, value);
      after_user_agent = false;
      set = true;
    } else if (!set && base::EqualsCaseInsensitiveASCII(
                           line.key, net::HttpRequestHeaders::kUserAgent)) {
      after_user_agent = true;
    }
  }
  if (!set) {
    placed.SetHeader(name, value);
  }
  headers = std::move(placed);
}

// Moves Origin to just after User-Agent where it comes before it, as a
// worker's request has them: Chrome 157's worker sends a module script's
// User-Agent, then Origin, where a window's names Origin first.
void PutOriginAfterUserAgent(net::HttpRequestHeaders& headers) {
  const net::HttpRequestHeaders::HeaderVector& lines =
      headers.GetHeaderVector();
  const auto named = [&lines](std::string_view name) {
    return std::ranges::find_if(lines, [name](const auto& line) {
      return base::EqualsCaseInsensitiveASCII(line.key, name);
    });
  };
  const auto origin = named(net::HttpRequestHeaders::kOrigin);
  const auto user_agent = named(net::HttpRequestHeaders::kUserAgent);
  if (origin == lines.end() || user_agent == lines.end() ||
      origin > user_agent) {
    return;
  }
  net::HttpRequestHeaders moved;
  for (auto line = lines.begin(); line != lines.end(); ++line) {
    if (line == origin) {
      continue;
    }
    moved.SetHeader(line->key, line->value);
    if (line == user_agent) {
      moved.SetHeader(origin->key, origin->value);
    }
  }
  headers = std::move(moved);
}

// Returns the header lines of a response that a Page may see: all but those
// that set cookies, so that no HttpOnly cookie reaches a Page's process.
// Blink never shows them to a page's scripts either.
// Upstream: third_party/blink/renderer/platform/loader/fetch/fetch_utils.cc
std::string HeadersForPage(std::string_view lines) {
  std::string kept;
  for (std::string_view line : base::SplitStringPieceUsingSubstr(
           lines, "\r\n", base::KEEP_WHITESPACE, base::SPLIT_WANT_NONEMPTY)) {
    const std::string_view name = line.substr(0, line.find(':'));
    if (base::EqualsCaseInsensitiveASCII(name, "set-cookie") ||
        base::EqualsCaseInsensitiveASCII(name, "set-cookie2")) {
      continue;
    }
    base::StrAppend(&kept, {line, "\n"});
  }
  return kept;
}

// The warning of Chrome's browser on the parent's console for a frame's
// navigation that CheckCredentialedSubresource() blocks.
constexpr std::string_view kCredentialedSubresourceBlocked =
    "Subresource requests whose URLs contain embedded credentials (e.g. "
    "`https://user:pass@host/`) are blocked. See "
    "https://www.chromestatus.com/feature/5669008342777856 for more details.";

// The warning of Chrome's browser for a download that a sandbox withholds,
// which UseCounterPageLoadMetricsObserver gives as it records
// kDownloadInSandbox.
// Upstream: components/page_load_metrics/browser/observers/use_counter_page_load_metrics_observer.cc
constexpr std::string_view kDownloadInSandbox =
    "Download is disallowed. The frame initiating or instantiating the "
    "download is sandboxed, but the flag \u2018allow-downloads\u2019 is not "
    "set. See https://www.chromestatus.com/feature/5706745674465280 for more "
    "details.";

// NavigationRequest::CheckCredentialedSubresource(): whether a frame's
// navigation to `url`, whose parent's document is at `parent_url`, is blocked:
// one with a username or a password, unless the parent's URL is of its origin
// with the same ones.
// Upstream: content/browser/renderer_host/navigation_request.cc
bool BlocksCredentialedSubresource(const GURL& url, const GURL& parent_url) {
  if (!url.has_username() && !url.has_password()) {
    return false;
  }
  return !url::IsSameOriginWith(parent_url, url) ||
         parent_url.username() != url.username() ||
         parent_url.password() != url.password();
}

// The browser's MixedContentChecker: whether a document of `origin` restricts
// mixed content, as one of an https: origin does, or of an opaque origin made
// from one.
// Upstream: content/browser/renderer_host/mixed_content_checker.cc
bool RestrictsMixedContent(const url::Origin& origin) {
  return origin.GetTupleOrPrecursorTupleIfOpaque().scheme() ==
         url::kHttpsScheme;
}

// PermissionUtil::GetLastCommittedOriginAsURL() of a top-level document, whose
// origin is `origin`: that origin, or, for an opaque one, as a sandbox makes
// it, the one that it was made from. One that was made from none stays as it
// is, and has no permissions.
// Upstream: components/permissions/permission_util.cc
url::Origin TopLevelPermissionOrigin(const url::Origin& origin) {
  const url::SchemeHostPort& tuple = origin.GetTupleOrPrecursorTupleIfOpaque();
  return origin.opaque() && tuple.IsValid()
             ? url::Origin::CreateFromNormalizedTuple(
                   tuple.scheme(), tuple.host(), tuple.port())
             : origin;
}

// MixedContentChecker::ShouldBlockNavigation() of a frame's navigation to
// `url`, as it starts or at a redirect, from `frame`, what the frame hears of
// the mixed content that the navigation finds but for the URL: none for a URL
// that is potentially trustworthy. Every frame's navigation is blockable, so
// it is blocked, block-all-mixed-content or not, but for one to a host of a
// local network, which Local Network Access lets go.
// Upstream: content/browser/renderer_host/mixed_content_checker.cc
std::optional<PageMixedContent> MixedContentOfNavigation(
    const std::optional<PageMixedContent>& frame,
    const GURL& url,
    const GURL& url_before_redirects,
    bool for_redirect) {
  if (!frame || !url.SchemeIsHTTPOrHTTPS() ||
      net::IsUrlPotentiallyTrustworthy(url)) {
    return std::nullopt;
  }
  PageMixedContent found = *frame;
  found.allowed = network::IsUrlLocalNetworkRequest(url);
  found.had_redirect = for_redirect;
  found.mixed_content_url = url.spec();
  found.url_before_redirects = url_before_redirects.spec();
  return found;
}

// The security state of a document or a worker of the response that `event`
// describes, with `policies` of its header lines. CalculateClientAddressSpace()
// gives its address space: a policy may say that it counts as public, and never
// that it does not. It is a secure context if its response's URL is potentially
// trustworthy and the document over it, or the worker's creator, is one:
// `under` is that one's, and null for a top-level document.
// Upstream: services/network/public/cpp/ip_address_space_util.cc
// Upstream: content/browser/renderer_host/navigation_policy_container_builder.cc
// Upstream: content/browser/worker_host/dedicated_worker_host.cc
network::ClientSecurityState ClientSecurityStateOf(
    const RequestEvent& event,
    const std::vector<network::ContentSecurityPolicy>& policies,
    const network::ClientSecurityState* under) {
  return {
      .ip_address_space = network::ShouldTreatAsPublicAddress(policies)
                              ? network::IPAddressSpace::kPublic
                              : event.address_space,
      .is_web_secure_context =
          net::IsUrlPotentiallyTrustworthy(GURL(event.url)) &&
          (!under || under->is_web_secure_context),
  };
}

// IsInsecureFormAction(), as Chrome's InsecureFormNavigationThrottle asks it
// of where a top-level navigation of a form's submission from a secure
// document goes: a URL that is not potentially trustworthy, but for a
// javascript:, a blob: or a filesystem: URL, which never reach the network.
// Upstream: components/security_interstitials/core/insecure_form_util.cc
bool IsInsecureFormAction(const GURL& action) {
  if (action.SchemeIs(url::kJavaScriptScheme) ||
      action.SchemeIs(url::kBlobScheme) ||
      action.SchemeIs(url::kFileSystemScheme)) {
    return false;
  }
  return !net::IsUrlPotentiallyTrustworthy(action);
}

// NavigationRequest::IsSelfReferentialURL(): whether a frame's navigation
// goes to the URL of two of the frame's ancestors' documents, but for the
// fragment, which WillStartRequest() and WillRedirectRequest() cancel, so
// that a document that embeds its own URL is in itself once and no more. A
// POST may go there, as some sites build their frames by POSTs to one URL.
bool IsSelfReferential(const std::vector<GURL>& ancestor_urls,
                       const GURL& url,
                       std::string_view method) {
  return method != "POST" &&
         std::ranges::count_if(ancestor_urls, [&url](const GURL& ancestor) {
           return ancestor.EqualsIgnoringRef(url);
         }) >= 2;
}

}  // namespace

PageRequestTemplate::PageRequestTemplate() = default;
PageRequestTemplate::PageRequestTemplate(const PageRequestTemplate&) = default;
PageRequestTemplate& PageRequestTemplate::operator=(
    const PageRequestTemplate&) = default;
PageRequestTemplate::~PageRequestTemplate() = default;

PageOptions::PageOptions() = default;
PageOptions::PageOptions(PageOptions&&) = default;
PageOptions& PageOptions::operator=(PageOptions&&) = default;
PageOptions::~PageOptions() = default;

std::optional<PageOptions> ParsePageOptions(std::string_view json) {
  const std::optional<base::DictValue> dict =
      base::JSONReader::ReadDict(json, base::JSON_PARSE_RFC);
  if (!dict || dict->FindInt(kVersionKey) != MITTO_PAGE_OPTIONS_VERSION) {
    return std::nullopt;
  }
  PageOptions options;
  bool has_start = false;
  for (const auto [key, value] : *dict) {
    if (key == kVersionKey) {
      continue;
    }
    if (key == kUrlKey) {
      if (!value.is_string()) {
        return std::nullopt;
      }
      // One that is not valid fails as a request for it fails, with
      // ERR_INVALID_URL.
      options.url = GURL(value.GetString());
      continue;
    }
    if (key == kRequestsKey) {
      if (!ReadTemplates(value, options)) {
        return std::nullopt;
      }
      continue;
    }
    if (key != kStartKey || !value.is_dict()) {
      return std::nullopt;
    }
    // The Page checks the time zone and the locale, as only it holds ICU's
    // whole data.
    base::expected<PageStart, std::string> start = ReadStart(value.GetDict());
    if (!start.has_value()) {
      return std::nullopt;
    }
    options.start = *std::move(start);
    has_start = true;
  }
  // A navigation sends what the Persona's says.
  if (!has_start || (options.url && !options.requests.contains(
                                        PageRequestKind::kNavigation))) {
    return std::nullopt;
  }
  return options;
}

PageEvent::PageEvent() = default;
PageEvent::PageEvent(PageEvent&&) = default;
PageEvent& PageEvent::operator=(PageEvent&&) = default;
PageEvent::~PageEvent() = default;

PageEvents::PageEvents() = default;
PageEvents::~PageEvents() = default;

uint64_t PageEvents::NewCall() {
  base::AutoLock lock(lock_);
  return next_call_++;
}

int PageEvents::NextEvent(std::optional<base::TimeDelta> timeout,
                          PageEvent& event) {
  base::AutoLock lock(lock_);
  if (timeout) {
    const base::TimeTicks deadline = base::TimeTicks::Now() + *timeout;
    while (events_.empty() && !waits_ended_) {
      const base::TimeDelta left = deadline - base::TimeTicks::Now();
      if (!left.is_positive()) {
        return net::ERR_IO_PENDING;
      }
      event_waiting_.TimedWait(left);
    }
  } else {
    while (events_.empty() && !waits_ended_) {
      event_waiting_.Wait();
    }
  }
  if (events_.empty()) {
    return net::ERR_IO_PENDING;
  }
  event = std::move(events_.front());
  events_.pop_front();
  if (IsReport(event)) {
    --waiting_reports_;
    waiting_report_bytes_ -= event.message.size();
  }
  return net::OK;
}

void PageEvents::EndWaits() {
  base::AutoLock lock(lock_);
  waits_ended_ = true;
  event_waiting_.Broadcast();
}

void PageEvents::Push(PageEvent event) {
  base::AutoLock lock(lock_);
  if (event.type == MITTO_PAGE_EVENT_WINDOW_OPENED) {
    last_window_ = event.window;
  }
  events_.push_back(std::move(event));
  event_waiting_.Signal();
}

uint64_t PageEvents::LastWindow() {
  base::AutoLock lock(lock_);
  return last_window_;
}

int PageEvents::PushReport(PageEvent event) {
  base::AutoLock lock(lock_);
  std::optional<PageEvent> note;
  if (dropped_reports_ > 0) {
    note.emplace();
    note->type = MITTO_PAGE_EVENT_CONSOLE;
    note->level = MITTO_PAGE_CONSOLE_WARNING;
    note->message = base::StrCat(
        {"the library dropped ", base::NumberToString(dropped_reports_),
         " console messages and uncaught errors of this Page, because too "
         "many waited untaken"});
  }
  const size_t pushed = note ? 2 : 1;
  const size_t bytes = event.message.size() + (note ? note->message.size() : 0);
  // Neither sum can wrap: what waits stays within the limits, and one
  // message is at most a frame.
  if (waiting_reports_ + pushed > kMaxWaitingReports ||
      waiting_report_bytes_ + bytes > kMaxWaitingReportBytes) {
    ++dropped_reports_;
    return 0;
  }
  if (note) {
    AddReport(*std::move(note));
    dropped_reports_ = 0;
  }
  AddReport(std::move(event));
  event_waiting_.Signal();
  return static_cast<int>(pushed);
}

void PageEvents::CountDroppedReports(uint64_t count) {
  base::AutoLock lock(lock_);
  dropped_reports_ += count;
}

void PageEvents::AddReport(PageEvent event) {
  ++waiting_reports_;
  waiting_report_bytes_ += event.message.size();
  events_.push_back(std::move(event));
}

void PageEvents::PushEnded(int32_t error, std::string message) {
  base::AutoLock lock(lock_);
  ended_error_ = error;
  ended_message_ = message;
  PageEvent event;
  event.type = MITTO_PAGE_EVENT_ENDED;
  event.error = error;
  event.message = std::move(message);
  events_.push_back(std::move(event));
  event_waiting_.Signal();
}

void PageEvents::PushCallAfterEnd(int32_t type,
                                  uint64_t call,
                                  uint64_t window) {
  base::AutoLock lock(lock_);
  PageEvent event;
  event.type = type;
  event.error = ended_error_;
  event.call = call;
  event.window = window;
  event.message = ended_message_;
  events_.push_back(std::move(event));
  event_waiting_.Signal();
}

namespace {

// A time of base::TimeTicks as the messages carry it, 0 for a null one.
int64_t Microseconds(base::TimeTicks time) {
  return time.is_null() ? 0 : (time - base::TimeTicks()).InMicroseconds();
}

PageLoadTiming PageLoadTimingOf(const net::LoadTimingInfo& info) {
  PageLoadTiming timing;
  timing.request_start = Microseconds(info.request_start);
  timing.domain_lookup_start =
      Microseconds(info.connect_timing.domain_lookup_start);
  timing.domain_lookup_end =
      Microseconds(info.connect_timing.domain_lookup_end);
  timing.connect_start = Microseconds(info.connect_timing.connect_start);
  timing.connect_end = Microseconds(info.connect_timing.connect_end);
  timing.ssl_start = Microseconds(info.connect_timing.ssl_start);
  timing.send_start = Microseconds(info.send_start);
  timing.receive_headers_start = Microseconds(info.receive_headers_start);
  timing.receive_headers_end = Microseconds(info.receive_headers_end);
  timing.receive_non_informational_headers_start =
      Microseconds(info.receive_non_informational_headers_start);
  timing.socket_reused = info.socket_reused;
  return timing;
}

// The values of a response's `name` lines, joined as
// net::HttpResponseHeaders::GetNormalizedHeader() joins them, or nullopt for
// none.
std::optional<std::string> HeaderValue(std::string_view lines,
                                       std::string_view name) {
  std::optional<std::string> value;
  for (const std::string_view line : base::SplitStringPieceUsingSubstr(
           lines, "\r\n", base::KEEP_WHITESPACE, base::SPLIT_WANT_NONEMPTY)) {
    const size_t colon = line.find(':');
    if (colon == std::string_view::npos ||
        !base::EqualsCaseInsensitiveASCII(line.substr(0, colon), name)) {
      continue;
    }
    // HttpUtil::TrimLWS(), which takes spaces and tabs alone for white space.
    const std::string_view item =
        base::TrimString(line.substr(colon + 1), " \t", base::TRIM_ALL);
    // In place, so that many lines of a name take linear time.
    if (value) {
      base::StrAppend(&*value, {", ", item});
    } else {
      value.emplace(item);
    }
  }
  return value;
}

// network::PopulateParsedHeaders() and ParseOriginAgentCluster(): what a
// response's Origin-Agent-Cluster lines ask of its document's agent cluster, a
// Structured Field Item that is a Boolean, with any parameters, and nothing
// for anything else, two lines too, which their join makes no Item.
// Upstream: services/network/public/cpp/origin_agent_cluster_parser.cc
OriginAgentClusterValue OriginAgentClusterOf(std::string_view lines) {
  const std::optional<std::string> value =
      HeaderValue(lines, "Origin-Agent-Cluster");
  if (!value) {
    return OriginAgentClusterValue::kAbsent;
  }
  const std::optional<net::structured_headers::ParameterizedItem> item =
      net::structured_headers::ParseItem(*value);
  const bool* const boolean = item ? item->item.GetIfBoolean() : nullptr;
  if (!boolean) {
    return OriginAgentClusterValue::kAbsent;
  }
  return *boolean ? OriginAgentClusterValue::kTrue
                  : OriginAgentClusterValue::kFalse;
}

// The lines of a response that its cross-origin policies come from.
PolicyHeaders PolicyHeadersOf(std::string_view lines) {
  PolicyHeaders headers;
  headers.coep = HeaderValue(lines, "Cross-Origin-Embedder-Policy");
  headers.coep_report_only =
      HeaderValue(lines, "Cross-Origin-Embedder-Policy-Report-Only");
  headers.coop = HeaderValue(lines, "Cross-Origin-Opener-Policy");
  headers.coop_report_only =
      HeaderValue(lines, "Cross-Origin-Opener-Policy-Report-Only");
  headers.dip = HeaderValue(lines, "Document-Isolation-Policy");
  headers.dip_report_only =
      HeaderValue(lines, "Document-Isolation-Policy-Report-Only");
  return headers;
}

PageEmbedderPolicy ToPageEmbedderPolicy(CrossOriginEmbedderPolicyValue value) {
  switch (value) {
    case CrossOriginEmbedderPolicyValue::kNone:
      return PageEmbedderPolicy::kNone;
    case CrossOriginEmbedderPolicyValue::kCredentialless:
      return PageEmbedderPolicy::kCredentialless;
    case CrossOriginEmbedderPolicyValue::kRequireCorp:
      return PageEmbedderPolicy::kRequireCorp;
  }
  NOTREACHED();
}

PageOpenerPolicy ToPageOpenerPolicy(CrossOriginOpenerPolicyValue value) {
  switch (value) {
    case CrossOriginOpenerPolicyValue::kUnsafeNone:
      return PageOpenerPolicy::kUnsafeNone;
    case CrossOriginOpenerPolicyValue::kSameOriginAllowPopups:
      return PageOpenerPolicy::kSameOriginAllowPopups;
    case CrossOriginOpenerPolicyValue::kSameOrigin:
      return PageOpenerPolicy::kSameOrigin;
    case CrossOriginOpenerPolicyValue::kSameOriginPlusCoep:
      return PageOpenerPolicy::kSameOriginPlusCoep;
    case CrossOriginOpenerPolicyValue::kNoopenerAllowPopups:
      return PageOpenerPolicy::kNoopenerAllowPopups;
  }
  NOTREACHED();
}

// What the Page hears of the document that the response of navigation
// `navigation` makes: whether its page's agent cluster is isolated, and
// whether a document isolation policy gives it an agent cluster of its own,
// which NavigationRequest's commit takes in place of its page's.
PageIsolation IsolationOf(uint64_t navigation,
                          bool cross_origin_isolated,
                          const CrossOriginEmbedderPolicy& coep,
                          const DocumentIsolationPolicy& dip) {
  PageIsolation isolation;
  isolation.navigation = navigation;
  const bool by_dip = IsolatesByDocumentIsolationPolicy(dip.value);
  if (cross_origin_isolated && by_dip) {
    isolation.isolation =
        PageCrossOriginIsolation::kCoopAndCoepAndDocumentIsolationPolicy;
  } else if (by_dip) {
    isolation.isolation = PageCrossOriginIsolation::kDocumentIsolationPolicy;
  } else if (cross_origin_isolated) {
    isolation.isolation = PageCrossOriginIsolation::kCoopAndCoep;
  }
  isolation.embedder_policy = ToPageEmbedderPolicy(coep.value);
  return isolation;
}

// A response's status line and header lines, as Opaque Response Blocking
// reads them from the network service's response head.
scoped_refptr<net::HttpResponseHeaders> OrbHeadersOf(
    const RequestEvent& event) {
  return base::MakeRefCounted<net::HttpResponseHeaders>(
      net::HttpUtil::AssembleRawHeaders(
          base::StrCat({"HTTP/1.1 ", base::NumberToString(event.status), " ",
                        event.status_text, "\r\n", event.headers})));
}

// The MIME type of a response, lowercased, as HttpResponseHeaders'
// GetMimeTypeAndCharset() reads each value of Content-Type, or "" for none.
std::string MimeTypeOf(const RequestEvent& event) {
  std::string mime_type;
  std::string charset;
  bool had_charset = false;
  if (const std::optional<std::string> content_type =
          HeaderValue(event.headers, "Content-Type")) {
    net::HttpUtil::ValuesIterator values(*content_type, /*delimiter=*/',',
                                         /*ignore_empty_values=*/true);
    while (values.GetNext()) {
      net::HttpUtil::ParseContentType(values.value(), &mime_type, &charset,
                                      &had_charset, nullptr);
    }
  }
  return mime_type;
}

// The characters that separate and trim the parts of a Content-Security-Policy,
// which are not base::kWhitespaceASCII: a vertical tab is not among them.
// Upstream: services/network/public/cpp/content_security_policy/content_security_policy.cc
constexpr std::string_view kCspWhitespace =
    base::as_string_view(base::kInfraAsciiWhitespace);

// content_security_policy.cc's SplitAndTrim().
std::vector<std::string_view> SplitPolicy(std::string_view input,
                                          std::string_view delimiter) {
  std::vector<std::string_view> result;
  for (std::string_view piece :
       base::SplitStringPiece(input, delimiter, base::KEEP_WHITESPACE,
                              base::SPLIT_WANT_NONEMPTY)) {
    piece = base::TrimString(piece, kCspWhitespace, base::TRIM_ALL);
    if (!piece.empty()) {
      result.push_back(piece);
    }
  }
  return result;
}

// Whether a policy of a Content-Security-Policy header has a sandbox directive
// without allow-same-origin, as ParseHeaderValue() and
// AddContentSecurityPolicyFromHeader() read one. The policy's first sandbox
// directive counts, as the parser ignores a duplicate, and one whose value has
// a character that no directive value may have, such as one that is not ASCII,
// sandboxes nothing.
// Upstream: services/network/public/cpp/content_security_policy/content_security_policy.cc
// Upstream: services/network/public/cpp/web_sandbox_flags.cc
bool PolicySandboxesOrigin(std::string_view policy) {
  for (const std::string_view directive : SplitPolicy(policy, ";")) {
    const size_t name_end = directive.find_first_of(kCspWhitespace);
    if (!base::EqualsCaseInsensitiveASCII(directive.substr(0, name_end),
                                          "sandbox")) {
      continue;
    }
    const std::string_view value = name_end == std::string_view::npos
                                       ? std::string_view()
                                       : directive.substr(name_end + 1);
    return std::ranges::all_of(value,
                               [](char c) {
                                 return std::ranges::contains(kCspWhitespace,
                                                              c) ||
                                        base::IsAsciiPrintable(c);
                               }) &&
           std::ranges::none_of(SplitPolicy(value, kCspWhitespace),
                                [](std::string_view token) {
                                  return base::EqualsCaseInsensitiveASCII(
                                      token, "allow-same-origin");
                                });
  }
  return false;
}

// Whether a response's Content-Security-Policy, an enforced one, sandboxes its
// document's origin, which gives Chrome's document of it an opaque origin, as
// the browser's policy container takes the response's sandbox flags. A
// report-only policy sandboxes nothing.
// Upstream: services/network/public/cpp/content_security_policy/content_security_policy.cc
bool SandboxesOrigin(std::string_view headers) {
  for (const std::string_view line : base::SplitStringPieceUsingSubstr(
           headers, "\r\n", base::KEEP_WHITESPACE, base::SPLIT_WANT_NONEMPTY)) {
    const size_t colon = line.find(':');
    if (colon != std::string_view::npos &&
        base::EqualsCaseInsensitiveASCII(
            base::TrimWhitespaceASCII(line.substr(0, colon), base::TRIM_ALL),
            "content-security-policy") &&
        std::ranges::any_of(SplitPolicy(line.substr(colon + 1), ","),
                            PolicySandboxesOrigin)) {
      return true;
    }
  }
  return false;
}

// URLLoader's ShouldSniffContent() for a request that asks for
// kURLLoadOptionSniffMimeType, as a navigation and every request of Blink's
// URLLoader but a fetch()'s do, and a dedicated worker's own script, which the
// browser's WorkerScriptFetcher loads, does not (FetchChecks::sniffs): Chrome's
// network service holds back a response whose MIME type
// net::ShouldSniffMimeType() would sniff, such as text/plain or none, until
// sniffing ends, unless the first value of X-Content-Type-Options is nosniff.
// Upstream: services/network/url_loader.cc
// Upstream: net/base/mime_sniffer.cc
// Upstream: third_party/blink/renderer/platform/loader/fetch/resource_loader.cc
// Upstream: content/browser/worker_host/worker_script_fetcher.cc
bool ShouldSniffContent(const RequestEvent& event,
                        const std::string& mime_type) {
  if (const std::optional<std::string> options =
          HeaderValue(event.headers, "X-Content-Type-Options")) {
    const std::string_view first = base::TrimWhitespaceASCII(
        std::string_view(*options).substr(0, options->find(',')),
        base::TRIM_ALL);
    if (base::EqualsCaseInsensitiveASCII(first, "nosniff")) {
      return false;
    }
  }
  return net::ShouldSniffMimeType(GURL(event.url),
                                  /*http_response_headers=*/nullptr, mime_type);
}

// network::IsSuccessfulStatus(): a status of 2xx.
// Upstream: services/network/public/cpp/header_util.cc
bool IsSuccessfulStatus(int status) {
  return status >= 200 && status <= 299;
}

// Whether Content-Disposition says that `event` is an attachment, which
// download_utils::MustDownload() downloads.
bool IsAttachment(const RequestEvent& event) {
  const std::optional<std::string> disposition =
      HeaderValue(event.headers, "Content-Disposition");
  return disposition && net::HttpContentDisposition(*disposition, std::string())
                            .is_attachment();
}

// NavigationRequest::OnResponseStarted() and download_utils::IsDownload():
// Chrome makes no document of a navigation's response that is a 204 or a 205,
// nor of a download, which is one that Content-Disposition says is an
// attachment, one of MHTML, which MustDownloadMimeType() downloads over HTTP,
// or one whose MIME type Chrome does not show.
// Upstream: content/browser/renderer_host/navigation_request.cc
// Upstream: content/browser/loader/navigation_url_loader_impl.cc
// Upstream: content/browser/loader/download_utils_impl.cc
bool MakesDocument(const RequestEvent& event) {
  if (event.status == 204 || event.status == 205) {
    return false;
  }
  // One that the network service sniffs, of no type, */* or text/plain, is
  // decided by the type that it sniffs, as the browser sees that one, once
  // sniffing ends (FinishSniffing()), an attachment too, which the network
  // service holds as it holds any other.
  const std::string mime_type = MimeTypeOf(event);
  if (ShouldSniffContent(event, mime_type)) {
    return true;
  }
  if (IsAttachment(event)) {
    return false;
  }
  return mime_type.empty() ||
         (!MustDownloadMimeType(mime_type) && IsSupportedMimeType(mime_type));
}

// NavigationURLLoaderImpl::OnReceiveResponse(): whether the loader takes a
// navigation's response for a download, which it decides before
// NavigationRequest asks whether the status makes a document, so a 204 or a
// 205 may be one too: an attachment, MHTML, or a type that Chrome does not
// show. Any other response that the network service sniffs is decided by the
// type that it sniffs (FinishSniffing()); a 204's or a 205's by the type that
// URLLoader::DidRead() sniffs from its empty body at its end, so one of an
// unknown type is text/plain, and application/octet-stream stays.
// Upstream: content/browser/loader/navigation_url_loader_impl.cc
// Upstream: services/network/url_loader.cc
bool IsDownload(const RequestEvent& event) {
  std::string mime_type = MimeTypeOf(event);
  if (ShouldSniffContent(event, mime_type)) {
    if (event.status != 204 && event.status != 205) {
      return false;
    }
    std::string sniffed;
    net::SniffMimeType(std::string_view(), GURL(event.url), mime_type,
                       net::ForceSniffFileUrlsForHtml::kDisabled, &sniffed);
    mime_type = std::move(sniffed);
  }
  return IsAttachment(event) ||
         (!mime_type.empty() &&
          (MustDownloadMimeType(mime_type) || !IsSupportedMimeType(mime_type)));
}

// network::ParseTimingAllowOrigin() and TimingAllowOriginCheck(): whether a
// Timing-Allow-Origin value lets `origin` see the timing.
// Upstream: services/network/public/cpp/timing_allow_origin_parser.cc
bool TimingAllowOriginAllows(const std::string& value,
                             const url::Origin& origin) {
  if (value == "*") {
    return true;
  }
  const std::string serialized = origin.Serialize();
  net::HttpUtil::ValuesIterator values(value, /*delimiter=*/',');
  while (values.GetNext()) {
    if (values.value() == "*" || values.value() == serialized) {
      return true;
    }
  }
  return false;
}

}  // namespace

KeepaliveInFlight::KeepaliveInFlight() = default;
KeepaliveInFlight::~KeepaliveInFlight() = default;

HistoryBases::HistoryBases(const GURL& committed_url,
                           const url::Origin& origin) {
  GURL base = HistoryBaseOf(committed_url);
  const size_t size = base.possibly_invalid_spec().size();
  if (size <= kMaxHistoryBaseBytes) {
    bases.push_back({std::move(base), origin});
    bytes = size;
  }
}

HistoryBases::~HistoryBases() = default;

namespace {

// What a keepalive request counts for among the bytes in flight: its URL and
// its header lines, as URLLoaderFactory counts them.
// Upstream: services/network/url_loader_factory.cc
size_t KeepaliveBytes(const GURL& url, const net::HttpRequestHeaders& headers) {
  size_t bytes = url.spec().size();
  for (const net::HttpRequestHeaders::HeaderKeyValuePair& header :
       headers.GetHeaderVector()) {
    bytes += header.key.size() + header.value.size();
  }
  return bytes;
}

// What a deferred request holds against kMaxDeferredBytesPerPage, as
// FetchLaterUtil::CalculateRequestSize() counts it, with its method, which
// the Session holds too: its URL without the fragment, the referrer that the
// Page names, each header line's name and value, its body, and the public keys
// of its integrity metadata.
size_t DeferredBytes(const PageRequest& asked) {
  size_t bytes =
      std::string_view(asked.url).substr(0, asked.url.find('#')).size();
  for (const std::string_view line :
       base::SplitStringPiece(asked.headers, "\n", base::KEEP_WHITESPACE,
                              base::SPLIT_WANT_NONEMPTY)) {
    const size_t colon = line.find(": ");
    bytes += colon == std::string_view::npos ? line.size() : line.size() - 2;
  }
  for (const std::string& key : asked.expected_public_keys) {
    bytes += key.size();
  }
  return bytes + asked.method.size() + asked.referrer.size() +
         (asked.body ? asked.body->size() : 0);
}

// A keepalive request's place among those in flight of its Session and of its
// Page, which it gives back when it ends.
class KeepaliveShare {
 public:
  KeepaliveShare(scoped_refptr<KeepaliveInFlight> session,
                 scoped_refptr<KeepaliveInFlight> page,
                 size_t bytes)
      : session_(std::move(session)), page_(std::move(page)), bytes_(bytes) {
    ++session_->requests;
    ++page_->requests;
    page_->bytes += bytes_;
  }

  KeepaliveShare(const KeepaliveShare&) = delete;
  KeepaliveShare& operator=(const KeepaliveShare&) = delete;

  ~KeepaliveShare() {
    --session_->requests;
    --page_->requests;
    page_->bytes -= bytes_;
  }

 private:
  const scoped_refptr<KeepaliveInFlight> session_;
  const scoped_refptr<KeepaliveInFlight> page_;
  const size_t bytes_;
};

}  // namespace

// The checks that a Page's request is held to on each of its responses,
// redirects included, before the redirect is followed or any of the response
// goes to the Page, as Chrome's network service and browser hold them: the
// Fetch Standard's CORS check, mode same-origin's, Cross-Origin-Resource-
// Policy, and a worker's embedder policy, and those of Chrome's browser: a
// navigation's Content-Security-Policies and a keepalive request's
// connect-src. A keepalive request takes them along when it outlives its
// Page.
// Upstream: services/network/cors/cors_url_loader.cc
// Upstream: services/network/public/cpp/cors/cors.cc
// Upstream: content/browser/worker_host/dedicated_worker_host.cc
// Upstream: content/browser/renderer_host/navigation_request.cc
// Upstream: content/browser/loader/keep_alive_url_loader.cc
class PageHost::ResponseChecks {
 public:
  ResponseChecks(FetchChecks checks, url::Origin document_origin, GURL url)
      : checks_(checks),
        document_origin_(std::move(document_origin)),
        first_url_(url),
        last_url_(std::move(url)) {}

  const FetchChecks& checks() const { return checks_; }
  // The origin of the document that asked, opaque for a navigation.
  const url::Origin& document_origin() const { return document_origin_; }
  // Whether a hop has gone to another origin than the document's, which
  // makes the response tainting cors.
  bool cors() const { return cors_; }
  // Whether a redirect of a frame's navigation to a URL with credentials
  // ended it.
  bool credentialed_redirect() const { return credentialed_redirect_; }
  // The violations of a navigation's policies that the checks have found
  // since this was last asked, for the documents that hear of them.
  std::vector<NavigationCspViolation> TakeViolations() {
    return std::exchange(violations_, {});
  }
  // The mixed content that a frame's navigation found at the last redirect,
  // for the frame to hear of.
  std::optional<PageMixedContent> TakeMixedContent() {
    return std::exchange(mixed_content_, std::nullopt);
  }
  // The net error that ends the request once the Page lets the redirect that
  // the last check passed go (kFollowRedirect), or net::OK to follow it: the
  // checks that Blink makes of a redirect after its own of the document's
  // policies, and those of Chrome's browser that the renderer hears the end
  // of only once it has let the redirect go.
  int follow_error() const { return follow_error_; }
  // Makes this the copy that a keepalive request takes along when it
  // outlives its Page, which ends a redirect that the checks refuse at once,
  // as no Page lets it go.
  void Detach() { detached_ = true; }

  // Whether the response that `event` describes passes: net::OK, or the net
  // error that ends the request.
  int Check(const RequestEvent& event) {
    if (event.type == MITTO_EVENT_REDIRECT_FOLLOWED) {
      follow_error_ = net::OK;
    }
    // NavigationRequest::OnRequestRedirected(): EnforceCOEP() on each redirect
    // of a frame's navigation, before WillRedirectRequest() looks at where it
    // goes. Its response is held to it, and to its parent's
    // embedder policy, once it is known to make a document
    // (BlocksFrameNavigation()).
    if (event.type == MITTO_EVENT_REDIRECT_FOLLOWED &&
        BlockedByParentResourcePolicy(event)) {
      return net::ERR_BLOCKED_BY_RESPONSE;
    }
    // Then CheckContentSecurityPolicy() of the URL that the redirect goes
    // to: form-action and frame-src, whose violations are reported with the
    // URL that the navigation started at.
    if (event.type == MITTO_EVENT_REDIRECT_FOLLOWED && checks_.navigation_csp) {
      NavigationCspCheck csp = CheckNavigationCsp(
          *checks_.navigation_csp, GURL(event.new_url), first_url_,
          /*has_followed_redirect=*/true,
          /*url_upgraded_after_redirect=*/event.insecure_scheme_was_upgraded,
          /*is_response_check=*/false);
      std::ranges::move(csp.violations, std::back_inserter(violations_));
      if (csp.result != NavigationCspResult::kAllowed) {
        return NetErrorOf(csp.result);
      }
    }
    // NavigationRequest::OnRequestRedirected(): then each redirect of a
    // frame's navigation is held to CheckCredentialedSubresource().
    if (event.type == MITTO_EVENT_REDIRECT_FOLLOWED &&
        checks_.parent_committed_url &&
        BlocksCredentialedSubresource(GURL(event.new_url),
                                      *checks_.parent_committed_url)) {
      credentialed_redirect_ = true;
      return net::ERR_ABORTED;
    }
    // NavigationRequest::WillRedirectRequest(): a frame's navigation that a
    // redirect takes to the URL of two of the frame's ancestors' documents,
    // but for the fragment, is canceled there, and the frame keeps its
    // document. A POST, which a 307 or a 308 keeps, may go there.
    if (event.type == MITTO_EVENT_REDIRECT_FOLLOWED &&
        IsSelfReferential(checks_.frame_ancestor_urls, GURL(event.new_url),
                          event.new_method)) {
      return net::ERR_ABORTED;
    }
    // InsecureFormNavigationThrottle::WillRedirectRequest(): a 307 or a 308
    // that keeps a top-level form's POST, which would send the form's data to
    // an insecure URL, ends the navigation there.
    if (event.type == MITTO_EVENT_REDIRECT_FOLLOWED &&
        checks_.secure_form_submission && event.new_method == "POST" &&
        (event.status == net::HTTP_TEMPORARY_REDIRECT ||
         event.status == net::HTTP_PERMANENT_REDIRECT) &&
        IsInsecureFormAction(GURL(event.new_url))) {
      return net::ERR_BLOCKED_BY_CLIENT;
    }
    // MixedContentNavigationThrottle::WillRedirectRequest(): a frame's
    // navigation that a redirect takes to mixed content is canceled there,
    // once the frame has heard of it, and the frame keeps its document.
    if (event.type == MITTO_EVENT_REDIRECT_FOLLOWED) {
      mixed_content_ = MixedContentOfNavigation(checks_.frame_mixed_content,
                                                GURL(event.new_url), first_url_,
                                                /*for_redirect=*/true);
      if (mixed_content_ && !mixed_content_->allowed) {
        return net::ERR_ABORTED;
      }
    }
    if (!AllowsByCors(event) || !AllowsRedirectLocation(event)) {
      return net::ERR_FAILED;
    }
    // KeepAliveURLLoader::WillFollowRedirect(): Chrome's browser holds each
    // redirect of a document's keepalive request that it follows to the
    // connect-src of the document's policy container as it is then, with no
    // violation, and matches a source's path on the first one. The Page hears
    // of the redirect first, as KeepAliveURLLoader forwards it to a renderer
    // that is still there, and of the end once it lets it go.
    if (event.type == MITTO_EVENT_REDIRECT_FOLLOWED &&
        checks_.keepalive_policies &&
        !IsKeepaliveRedirectAllowedByCsp(checks_.keepalive_policies->data,
                                         GURL(event.new_url), first_url_,
                                         GURL(event.url) != first_url_)) {
      if (detached_) {
        return net::ERR_BLOCKED_BY_CSP;
      }
      follow_error_ = net::ERR_BLOCKED_BY_CSP;
    }
    // Then, while the document lives, ShouldBlockFetchKeepAlive() of where
    // the redirect goes, from the document's top-level document, then its
    // own, as InWhichFrameIsContentMixed() has it, but for a host of a local
    // network, with no word to the document: the request ends with ERR_FAILED
    // once the Page lets the redirect go, or at once for a deferred request,
    // whose redirects no renderer hears of. Once the document has gone, there
    // is no such check.
    if (event.type == MITTO_EVENT_REDIRECT_FOLLOWED &&
        checks_.keepalive_restricts_mixed_content && follow_error_ == net::OK &&
        !net::IsUrlPotentiallyTrustworthy(GURL(event.new_url)) &&
        !network::IsUrlLocalNetworkRequest(GURL(event.new_url)) &&
        checks_.keepalive_document_lives &&
        checks_.keepalive_document_lives.Run()) {
      if (detached_) {
        return net::ERR_FAILED;
      }
      follow_error_ = net::ERR_FAILED;
    }
    // ResourceLoader::WillFollowRedirect(): FetchContext::CanRequest() blocks
    // a redirect of a subresource's as it blocks its first URL, after the
    // Page's check of the document's policies, so the Page hears of the
    // redirect and the request ends once the Page lets it go. A document's
    // keepalive request hears of it with its response.
    if (event.type == MITTO_EVENT_REDIRECT_FOLLOWED &&
        checks_.client_user_info &&
        IsBlockedCredentialedSubresource(
            GURL(event.new_url), *checks_.client_user_info, document_origin_)) {
      redirect_blocked_ = true;
    }
    if (redirect_blocked_ && event.type == MITTO_EVENT_RESPONSE_STARTED) {
      return net::ERR_BLOCKED_BY_CLIENT;
    }
    if (redirect_blocked_ && !checks_.browser_follows_redirects &&
        follow_error_ == net::OK) {
      follow_error_ = net::ERR_BLOCKED_BY_CLIENT;
    }
    // URLLoader::OnReceivedRedirect() and OnResponseStarted(): each response
    // of a request of mode no-cors is held to its
    // Cross-Origin-Resource-Policy, with the embedder policy and the document
    // isolation policy of the context that asked.
    if (checks_.no_cors &&
        IsBlockedByResourcePolicy(
            GURL(event.url), document_origin_,
            HeaderValue(event.headers, "Cross-Origin-Resource-Policy"),
            ResourcePolicyMode::kNoCors, event.included_credentials,
            checks_.embedder_policy, checks_.document_isolation_policy)) {
      return net::ERR_BLOCKED_BY_RESPONSE;
    }
    // DedicatedWorkerHost::DidStartScriptLoad(): a worker's script whose
    // embedder policy is not compatible with its creator's fails, with
    // kCoepFrameResourceNeedsCoepHeader.
    if (event.type == MITTO_EVENT_RESPONSE_STARTED &&
        checks_.creator_embedder_policy &&
        !WorkerEmbedderPolicyAllowed(
            *checks_.creator_embedder_policy,
            EmbedderPolicyOf(PolicyHeadersOf(event.headers)))) {
      return net::ERR_BLOCKED_BY_RESPONSE;
    }
    return net::OK;
  }

  // NavigationRequest::EnforceCOEP(): whether Cross-Origin-Resource-Policy of
  // mode navigate, from the parent's origin and under the parent's embedder
  // policy, blocks a frame navigation's redirect or response that `event`
  // describes. A parent whose policy is none blocks nothing, as
  // IsBlockedInternalWithReporting() returns early for a navigation, and a
  // blob: or data: URL is never held to it. A document isolation policy holds
  // no navigation, as IsNavigationBlocked() passes none.
  bool BlockedByParentResourcePolicy(const RequestEvent& event) const {
    if (!checks_.parent_embedder_policy ||
        checks_.parent_embedder_policy->value ==
            CrossOriginEmbedderPolicyValue::kNone) {
      return false;
    }
    const GURL url(event.url);
    return !url.SchemeIsBlob() && !url.SchemeIs(url::kDataScheme) &&
           IsBlockedByResourcePolicy(
               url, checks_.parent_origin,
               HeaderValue(event.headers, "Cross-Origin-Resource-Policy"),
               ResourcePolicyMode::kNavigate, event.included_credentials,
               *checks_.parent_embedder_policy, DocumentIsolationPolicy())
               .has_value();
  }

 private:
  // The Fetch Standard's CORS check, and mode same-origin's.
  bool AllowsByCors(const RequestEvent& event) {
    if (!checks_.cors && !checks_.same_origin) {
      return true;
    }
    Reach(GURL(event.url));
    // A redirect to another origin of a fetch of mode same-origin is not
    // followed, as in Chrome. The library asks the next origin first for one
    // that would need a CORS preflight there.
    if (event.type == MITTO_EVENT_REDIRECT_FOLLOWED && checks_.same_origin &&
        !document_origin_.IsSameOriginWith(GURL(event.new_url))) {
      return false;
    }
    if (!cors_) {
      return true;
    }
    // Access-Control-Allow-Origin has to name the request's origin, which a
    // tainted one serializes as "null", or be "*" for one without
    // credentials. One with credentials also needs
    // Access-Control-Allow-Credentials: true, in lower case.
    const std::string origin =
        tainted_ ? std::string("null") : document_origin_.Serialize();
    std::optional<std::string> allowed;
    std::optional<std::string> allow_credentials;
    for (const std::string_view line : base::SplitStringPieceUsingSubstr(
             event.headers, "\r\n", base::KEEP_WHITESPACE,
             base::SPLIT_WANT_NONEMPTY)) {
      const size_t colon = line.find(':');
      if (colon == std::string_view::npos) {
        continue;
      }
      const std::string_view name = line.substr(0, colon);
      // Access-Control-Allow-Credentials counts only for a request with
      // credentials, as the CORS check reads it only then.
      std::optional<std::string>* const slot =
          base::EqualsCaseInsensitiveASCII(name, "access-control-allow-origin")
              ? &allowed
          : checks_.credentials && base::EqualsCaseInsensitiveASCII(
                                       name, "access-control-allow-credentials")
              ? &allow_credentials
              : nullptr;
      if (!slot) {
        continue;
      }
      // More than one line is a failure, as a value that lists more than one.
      if (*slot) {
        return false;
      }
      *slot = std::string(
          base::TrimWhitespaceASCII(line.substr(colon + 1), base::TRIM_ALL));
    }
    if (checks_.credentials) {
      return allowed == origin && allow_credentials == "true";
    }
    return allowed && (*allowed == "*" || *allowed == origin);
  }

  // CorsURLLoader's CheckRedirectLocation(): a redirect of a request of mode
  // cors to a URL with a user or a password is followed only within the
  // document's origin.
  bool AllowsRedirectLocation(const RequestEvent& event) const {
    if (event.type != MITTO_EVENT_REDIRECT_FOLLOWED || !checks_.cors) {
      return true;
    }
    const GURL to(event.new_url);
    return (!to.has_username() && !to.has_password()) ||
           (!cors_ && !tainted_ && document_origin_.IsSameOriginWith(to));
  }

  // Follows the request to its response at `url`, a redirect's or the last,
  // and works out its response tainting and its tainted origin as the Fetch
  // Standard does.
  void Reach(const GURL& url) {
    // A redirect from a URL of another origin than the document's to one of
    // yet another origin taints the request's origin.
    if (!url::IsSameOriginWith(url, last_url_) &&
        !document_origin_.IsSameOriginWith(last_url_)) {
      tainted_ = true;
    }
    // Once any hop goes to another origin, the response is a CORS one.
    if (!document_origin_.IsSameOriginWith(url)) {
      cors_ = true;
    }
    last_url_ = url;
  }

  const FetchChecks checks_;
  const url::Origin document_origin_;
  // The URL the request started at, which a navigation's violations report.
  const GURL first_url_;
  // The URL of the hop the request is at.
  GURL last_url_;
  bool cors_ = false;
  bool tainted_ = false;
  bool credentialed_redirect_ = false;
  // Whether the renderer would block a redirect.
  bool redirect_blocked_ = false;
  std::vector<NavigationCspViolation> violations_;
  std::optional<PageMixedContent> mixed_content_;
  int follow_error_ = net::OK;
  bool detached_ = false;
};

// One request of a Page's, which hears how its job goes and sends that to the
// Page, reading the body only as far as the Page has given credit.
class PageHost::Request final : public RequestClient {
 public:
  Request(PageHost& host,
          uint64_t number,
          url::Origin document_origin,
          GURL url,
          FetchChecks checks)
      : host_(host),
        number_(number),
        first_url_(url),
        response_checks_(checks, std::move(document_origin), std::move(url)),
        start_(base::TimeTicks::Now()),
        buffer_(base::MakeRefCounted<net::IOBufferWithSize>(kBodyWindow)) {}

  Request(const Request&) = delete;
  Request& operator=(const Request&) = delete;

  ~Request() override {
    // A job that has not finished would tell a client that has gone.
    if (job_) {
      job_->Abandon();
    }
  }
  // Ends the job once it has read what has come of the body, and returns what
  // was left of a body that had all come, if the Page has room for it
  // (RunningRequest::AbandonAfterReading()).
  std::optional<RestOfBody> AbandonAfterReading() {
    if (!job_) {
      return std::nullopt;
    }
    std::optional<RestOfBody> rest = job_->AbandonAfterReading(credit_);
    job_ = nullptr;
    return rest;
  }

  uint64_t number() const { return number_; }
  bool is_navigation() const { return checks().is_navigation; }
  bool is_top_level_navigation() const { return checks().top_level; }
  // Whether the library follows its redirects, as it does unless a fetch()'s
  // redirect mode says otherwise.
  bool follows_redirects() const { return follows_redirects_; }
  void set_follows_redirects(bool follows_redirects) {
    follows_redirects_ = follows_redirects;
  }
  // The URL the request started at.
  const GURL& first_url() const { return first_url_; }
  // A navigation whose response the Page makes no document of, such as a
  // download, whose body the library reads to its end and drops, as Chrome's
  // download manager reads it.
  bool keeps_document() const { return keeps_document_; }
  void set_keeps_document() { keeps_document_ = true; }
  // Whether the Page has heard what a navigation's final response asks of
  // its agent cluster, which it hears once. True the first time.
  bool TakeAgentClusterRequest() {
    return !std::exchange(agent_cluster_request_sent_, true);
  }
  bool agent_cluster_request_sent() const {
    return agent_cluster_request_sent_;
  }
  // The violations of the response's check against the parent's frame-src
  // that wait for the Page to hear its agent cluster request, which Chrome's
  // browser took in before it checked.
  void HoldViolations(std::vector<NavigationCspViolation> violations) {
    std::ranges::move(violations, std::back_inserter(held_violations_));
  }
  std::vector<NavigationCspViolation> TakeHeldViolations() {
    return std::exchange(held_violations_, {});
  }
  // An object's navigation whose response falls back: the library reads its
  // body to its end and drops it, as Chrome's
  // ObjectNavigationFallbackBodyLoader drains it, then tells the Page.
  bool drains_for_fallback() const { return drains_for_fallback_; }
  void set_drains_for_fallback() { drains_for_fallback_ = true; }
  // What a navigation went as, which a traversal to its document repeats.
  const FetchParams& navigation_fetch() const { return navigation_fetch_; }
  void set_navigation_fetch(const FetchParams& fetch) {
    navigation_fetch_ = fetch;
  }
  // A form's POST that a navigation's last hop sent, which a redirect that
  // turns it into a GET, as a 303 does, ends.
  const std::optional<NavigationPost>& navigation_post() const {
    return navigation_post_;
  }
  // The POST that the navigation's first hop sent, the same that a 307 or a
  // 308 sends again, which the record of a frame's error page, at the URL that
  // the navigation started at, keeps after a redirect that ended it.
  const std::optional<NavigationPost>& first_navigation_post() const {
    return navigation_post_ ? navigation_post_ : first_navigation_post_;
  }
  void set_navigation_post(NavigationPost post) {
    navigation_post_ = std::move(post);
  }

  // A navigation's response that Chrome's network service holds back while
  // it sniffs the MIME type from the start of the body, as URLLoader does.
  struct Sniffing {
    RequestEvent response;
    // The MIME type before sniffing, and the one sniffed so far.
    std::string mime_type;
    std::string sniffed;
    // What has been read of the body.
    std::string body;
  };
  bool sniffing() const { return sniffing_.has_value(); }
  // The response held back while it is sniffed, or null.
  const RequestEvent* held_response() const {
    return sniffing_ ? &sniffing_->response : nullptr;
  }
  void HoldForSniffing(RequestEvent response, std::string mime_type) {
    sniffing_.emplace();
    sniffing_->response = std::move(response);
    sniffing_->mime_type = std::move(mime_type);
  }
  // Sniffs `bytes` that the body went on with, or none at its end, as
  // URLLoader::DidRead() sniffs: until net::SniffMimeType() has decided,
  // net::kMaxBytesToSniff bytes have come or the body has ended. Returns
  // whether sniffing is over.
  bool Sniff(base::span<const uint8_t> bytes, bool ended) {
    sniffing_->body.append(base::as_string_view(bytes));
    const std::string_view data =
        std::string_view(sniffing_->body).substr(0, net::kMaxBytesToSniff);
    const bool decided = net::SniffMimeType(
        data, GURL(sniffing_->response.url), sniffing_->mime_type,
        net::ForceSniffFileUrlsForHtml::kDisabled, &sniffing_->sniffed);
    return decided || ended || sniffing_->body.size() >= net::kMaxBytesToSniff;
  }
  Sniffing TakeSniffing() {
    Sniffing sniffing = *std::move(sniffing_);
    sniffing_.reset();
    return sniffing;
  }

  // Opaque Response Blocking's analysis of the response of a request of mode
  // no-cors, as URLLoader keeps one until it has decided.
  network::orb::ResponseAnalyzer* orb() { return orb_.get(); }
  network::orb::ResponseAnalyzer& StartOrb() {
    orb_ = std::make_unique<network::orb::ResponseAnalyzer>(*orb_state_);
    return *orb_;
  }
  void EndOrb() { orb_.reset(); }
  void set_orb_state(std::shared_ptr<network::orb::PerFactoryState> state) {
    orb_state_ = std::move(state);
  }
  // The response held back while ORB sniffs the start of its body, with what
  // has been read of it.
  struct OrbSniffing {
    RequestEvent response;
    std::string body;
  };
  bool orb_sniffing() const { return orb_sniffing_.has_value(); }
  void HoldForOrbSniffing(RequestEvent response) {
    orb_sniffing_.emplace();
    orb_sniffing_->response = std::move(response);
  }
  // Sniffs `bytes` that the body went on with, or none at its end, as
  // URLLoader::DidRead() has ORB sniff what has come, up to
  // net::kMaxBytesToSniff bytes, and decide at their end or the body's.
  // Returns the decision, or nullopt while ORB sniffs on.
  std::optional<network::orb::ResponseAnalyzer::Decision> SniffForOrb(
      base::span<const uint8_t> bytes,
      bool ended) {
    using Decision = network::orb::ResponseAnalyzer::Decision;
    orb_sniffing_->body.append(base::as_string_view(bytes));
    const std::string_view data =
        std::string_view(orb_sniffing_->body).substr(0, net::kMaxBytesToSniff);
    Decision decision = data.empty() ? Decision::kSniffMore : orb_->Sniff(data);
    if (decision == Decision::kSniffMore &&
        (ended || orb_sniffing_->body.size() >= net::kMaxBytesToSniff)) {
      decision = orb_->HandleEndOfSniffableResponseBody();
    }
    if (decision == Decision::kSniffMore) {
      return std::nullopt;
    }
    return decision;
  }
  OrbSniffing TakeOrbSniffing() {
    OrbSniffing sniffing = *std::move(orb_sniffing_);
    orb_sniffing_.reset();
    return sniffing;
  }
  // A response that ORB blocked, of which nothing more reaches the Page.
  bool orb_blocked() const { return orb_blocked_; }
  void set_orb_blocked() { orb_blocked_ = true; }
  // Ends the job and closes its connection
  // (RunningRequest::AbortAndCloseConnection()).
  void AbortAndCloseConnection() {
    if (job_) {
      job_->AbortAndCloseConnection();
      job_ = nullptr;
    }
  }
  // The origin of the document that asked, opaque for a navigation.
  const url::Origin& document_origin() const {
    return response_checks_.document_origin();
  }
  const FetchChecks& checks() const { return response_checks_.checks(); }
  bool cors() const { return response_checks_.cors(); }
  // The checks that its redirects and response are held to.
  const ResponseChecks& response_checks() const { return response_checks_; }
  base::TimeTicks start() const { return start_; }
  bool started() const { return started_; }
  uint32_t credit() const { return credit_; }

  // What the Performance Timeline needs of the hops so far.
  bool timing_allow_passed() const { return !timing_allow_failed_; }
  // A response whose header lines ORB stripped, Timing-Allow-Origin among
  // them, which Blink's check of it then fails.
  void FailTimingAllowOrigin() { timing_allow_failed_ = true; }
  // Whether the response's tainting is opaque: that of a request of mode
  // no-cors, such as a script's or a fetch() that asks for it, once a hop has
  // left the document's origin. A navigation's is basic.
  bool opaque() const {
    return !is_navigation() && checks().no_cors && timing_cross_origin_;
  }
  uint32_t redirect_count() const { return redirect_count_; }
  bool cross_origin_redirect() const { return cross_origin_redirect_; }
  // Whether the HTTP cache answered a redirect that it followed with a stale
  // response, and asks for a revalidation.
  bool async_revalidation_requested() const {
    return async_revalidation_requested_;
  }
  base::TimeTicks last_redirect_end() const { return last_redirect_end_; }
  const RequestTotals& totals() const { return totals_; }
  // Why the address that it connected to ended it, if it did.
  const std::optional<network::CorsErrorStatus>& cors_error_status() const {
    return cors_error_status_;
  }

  // CorsURLLoader's TAO check of the response that `event` describes, which
  // fails for good once it fails, for a Page's document at
  // `document_origin`. A navigation has no initiator, and a response of its
  // own origin, which it always is to its document, passes.
  // Upstream: services/network/cors/cors_url_loader.cc
  void CheckTimingAllowOrigin(const RequestEvent& event,
                              const url::Origin& document_origin) {
    const GURL url(event.url);
    // The Fetch Standard's response tainting stays once a hop has left the
    // document's origin: cors for a fetch, opaque for a script.
    timing_cross_origin_ =
        timing_cross_origin_ || !document_origin.IsSameOriginWith(url);
    if (timing_allow_failed_ || is_navigation()) {
      return;
    }
    if (std::optional<std::string> value =
            HeaderValue(event.headers, "Timing-Allow-Origin");
        value &&
        TimingAllowOriginAllows(
            *value, timing_tainted_ ? url::Origin() : document_origin)) {
      return;
    }
    timing_allow_failed_ = timing_cross_origin_;
  }

  // A redirect that the request follows: CorsURLLoader taints the origin of
  // a hop from another origin than the document's to yet another, and
  // DocumentLoadTiming::AddRedirect() counts it and whether it crossed
  // origins.
  void FollowRedirect(const RequestEvent& event,
                      const url::Origin& document_origin) {
    const GURL from(event.url);
    const GURL to(event.new_url);
    if (!url::IsSameOriginWith(from, to) &&
        !document_origin.IsSameOriginWith(from)) {
      timing_tainted_ = true;
    }
    ++redirect_count_;
    // Only a frame's navigation keeps the first hop's POST past it, for the
    // record of its error page; the top-level frame's lets it go.
    if (event.new_method != "POST" && navigation_post_) {
      if (is_navigation() && !is_top_level_navigation()) {
        first_navigation_post_ = std::move(navigation_post_);
      }
      navigation_post_.reset();
    }
    cross_origin_redirect_ =
        cross_origin_redirect_ || !url::IsSameOriginWith(from, to);
    async_revalidation_requested_ =
        async_revalidation_requested_ || event.async_revalidation_requested;
    last_redirect_end_ = event.load_timing.receive_headers_end;
    // CrossOriginOpenerPolicyStatus::SanitizeResponse() drops the COOP of
    // each of a navigation's responses at a URL that is not potentially
    // trustworthy, and says so on the console of the document it commits.
    if (is_navigation() && IgnoresCoop(from, PolicyHeadersOf(event.headers))) {
      ++coop_ignored_;
    }
  }
  // How many of the navigation's redirects had a COOP that was ignored.
  int coop_ignored() const { return coop_ignored_; }

  void set_job(base::WeakPtr<RunningRequest> job) { job_ = std::move(job); }
  void set_priority(net::RequestPriority priority) { priority_ = priority; }
  // Has the job go on with `priority`, unless it has that or a higher one, as
  // Blink never lowers one.
  void RaisePriority(net::RequestPriority priority) {
    if (priority <= priority_) {
      return;
    }
    priority_ = priority;
    if (job_) {
      job_->SetPriority(priority);
    }
  }
  // Whether the Page has a redirect of it to answer, which this takes.
  bool TakeHeldRedirect() { return std::exchange(holds_redirect_, false); }
  // Follows the redirect that the Page let go, or ends the request where
  // the checks that come after the Page's refuse it (ResponseChecks::
  // follow_error()), from a later task, as Chrome's browser hears the
  // renderer's FollowRedirect().
  void LetRedirectGo() {
    if (!job_) {
      return;
    }
    if (const int net_error = response_checks_.follow_error();
        net_error != net::OK) {
      base::SingleThreadTaskRunner::GetCurrentDefault()->PostTask(
          FROM_HERE,
          base::BindOnce(&RunningRequest::RefuseRedirect, job_, net_error));
      return;
    }
    job_->FollowRedirect();
  }
  // Lets the job go on without this Request, if it is still running, held to
  // the same checks, and still counting among the keepalive requests in
  // flight until it ends.
  // A body that streams from the document, of which the library does not
  // have all yet, fails from a later task, as Blink's BytesUploader answers
  // GetSize() with ERR_FAILED once its context is destroyed.
  void DetachJob() {
    if (job_) {
      // A response of mode no-cors that has yet to start is held to Opaque
      // Response Blocking's check of its head too, as the network service's
      // URLLoader goes on holding it there. One that it blocks fails with
      // ERR_BLOCKED_BY_ORB, on which the job closes its connection, as
      // URLLoader::BlockResponseForOrb() does. One that ORB would block only
      // once it had sniffed the body is read to its end, a Known Gap. It
      // keeps to its context's state, as a keepalive request's
      // URLLoaderFactory is a clone of its frame's.
      const bool orb = checks().no_cors && !is_navigation();
      job_->Detach(
          base::BindRepeating(
              [](ResponseChecks* checks,
                 const std::shared_ptr<network::orb::PerFactoryState>& state,
                 bool orb, const KeepaliveShare*, const RequestEvent& event) {
                if (const int net_error = checks->Check(event);
                    net_error != net::OK) {
                  return net_error;
                }
                if (orb && event.type == MITTO_EVENT_RESPONSE_STARTED) {
                  const scoped_refptr<net::HttpResponseHeaders> headers =
                      OrbHeadersOf(event);
                  network::orb::ResponseAnalyzer analyzer(*state);
                  if (analyzer.Init(
                          GURL(event.url), checks->document_origin(),
                          /*no_cors=*/true, checks->checks().empty_destination,
                          *headers, network::orb::ContentLengthOf(*headers)) ==
                      network::orb::ResponseAnalyzer::Decision::kBlock) {
                    return static_cast<int>(net::ERR_BLOCKED_BY_ORB);
                  }
                }
                return static_cast<int>(net::OK);
              },
              base::Owned(DetachedChecks()), orb_state_, orb,
              base::Owned(std::move(keepalive_share_))),
          response_checks_.follow_error());
      if (body_channel_ && !end_written_) {
        base::SingleThreadTaskRunner::GetCurrentDefault()->PostTask(
            FROM_HERE, base::BindOnce(&RunningRequest::FailBody, job_));
      }
      job_.reset();
    }
  }
  // The copy of the checks that the job takes along without the Page.
  std::unique_ptr<ResponseChecks> DetachedChecks() const {
    auto checks = std::make_unique<ResponseChecks>(response_checks_);
    checks->Detach();
    return checks;
  }
  // Lets the job end once //net has sent its request, as a dedicated worker's
  // that ends (RunningRequest::AbandonOnceSent()), with its share of the
  // keepalive limits until then, and returns it while it goes on.
  base::WeakPtr<RunningRequest> AbandonJobOnceSent() {
    base::WeakPtr<RunningRequest> job = std::move(job_);
    job_.reset();
    if (job) {
      job->AbandonOnceSent(base::ScopedClosureRunner(
          base::BindOnce([](std::unique_ptr<KeepaliveShare>) {},
                         std::move(keepalive_share_))));
    }
    return job;
  }
  void set_keepalive_share(std::unique_ptr<KeepaliveShare> share) {
    keepalive_share_ = std::move(share);
  }
  // The context that asked, or kNoDocument for the Session's navigation.
  uint64_t context() const { return context_; }
  void set_context(uint64_t context) { context_ = context; }
  // The window that a top-level navigation navigates.
  uint64_t window() const { return window_; }
  void set_window(uint64_t window) { window_ = window; }
  // A top-level navigation's COOP status, which each of its responses moves
  // on, as Chrome's NavigationRequest keeps its coop_status_.
  const std::optional<CoopStatus>& coop_status() const { return coop_status_; }
  void set_coop_status(CoopStatus status) { coop_status_ = std::move(status); }
  void set_started() { started_ = true; }
  // The URL of the response, after any redirects, once it has started.
  const GURL& response_url() const { return response_url_; }
  void set_response_url(GURL url) { response_url_ = std::move(url); }
  void AddCredit(uint32_t bytes) { credit_ += bytes; }
  base::span<const uint8_t> TakeRead(size_t size) {
    credit_ -= static_cast<uint32_t>(size);
    return buffer_->first(size);
  }
  base::WeakPtr<RunningRequest> job() const { return job_; }
  // How many reads have given a piece of the body.
  uint64_t pieces_read() const { return pieces_read_; }
  // What the reads of a navigation's body have given at once, which waits for
  // what the next read gives at once (PageHost::OnBodyRead()).
  void HoldPiece(base::span<const uint8_t> bytes) {
    if (!held_piece_) {
      held_piece_.emplace();
    }
    held_piece_->append(base::as_string_view(bytes));
  }
  std::optional<std::string> TakeHeldPiece() {
    return std::exchange(held_piece_, std::nullopt);
  }
  // How many of the body's bytes wait to go, which the Page has not had.
  size_t held_size() const { return held_piece_ ? held_piece_->size() : 0; }

  // Reads more of the body, unless a read is under way or the Page has given
  // no credit. A read that completes at once comes back from a later task, so
  // that a body in the cache does not read itself on the stack. A navigation's
  // read goes through PageHost::ReadNavigationBody(), which sends what waits
  // for it if it waits; with no read to come, what waits goes now.
  void ReadIfCredited() {
    // A response that ORB blocked reads no more, so that its connection
    // closes with what is left of it.
    if (!started_ || reading_ || credit_ == 0 || !job_ || orb_blocked_) {
      if (!reading_) {
        host_->SendHeldPiece(*this);
      }
      return;
    }
    reading_ = true;
    if (is_navigation()) {
      base::SingleThreadTaskRunner::GetCurrentDefault()->PostTask(
          FROM_HERE, base::BindOnce(&PageHost::ReadNavigationBody,
                                    host_->GetWeakPtr(), number_));
      return;
    }
    base::SingleThreadTaskRunner::GetCurrentDefault()->PostTask(
        FROM_HERE, base::BindOnce(&RunningRequest::ReadBody, job_));
  }

  // A body that streams from the Page, which the job reads from `channel` as
  // //net asks for it, as Chrome's network service reads a fetch()'s stream
  // from the data pipe that Blink's BytesUploader writes.
  void set_body_channel(scoped_refptr<RequestChannel> channel) {
    body_channel_ = std::move(channel);
  }
  // The Page has taken the last report of the upload.
  void TakeUploadProgress() {
    if (job_) {
      base::SingleThreadTaskRunner::GetCurrentDefault()->PostTask(
          FROM_HERE,
          base::BindOnce(&RunningRequest::UploadProgressTaken, job_));
    }
  }

  bool streams_body() const { return body_channel_ != nullptr; }
  // An XHR of whose upload the Page hears.
  bool reports_upload() const { return reports_upload_; }
  void set_reports_upload() { reports_upload_ = true; }
  // Whether the Page has ended the body that streams.
  bool page_ended_body() const { return page_ended_body_; }
  // Whether `size` more bytes of the body fit in the credit that the library
  // gave the Page.
  bool BodyPartFits(size_t size) const { return size <= body_credit_; }
  // Bytes of the body that the Page sent, which wait for room in the channel.
  void AddBodyPart(std::string_view bytes) {
    body_credit_ -= static_cast<uint32_t>(bytes.size());
    body_waiting_.append(bytes);
    WriteBody();
  }
  // The Page's end of the body: all of it has come, or its stream errored,
  // which fails the request with ERR_FAILED from a later task, as
  // BytesUploader's answer of ERR_FAILED to GetSize() fails it in Chrome.
  // Upstream: third_party/blink/renderer/core/fetch/bytes_uploader.cc
  void EndBody(bool errored) {
    page_ended_body_ = true;
    if (errored) {
      body_waiting_.clear();
      if (job_) {
        base::SingleThreadTaskRunner::GetCurrentDefault()->PostTask(
            FROM_HERE, base::BindOnce(&RunningRequest::FailBody, job_));
      }
      return;
    }
    WriteBody();
  }

  // RequestClient:
  int CheckResponse(const RequestEvent& event) override {
    // NavigationRequest's OnRequestRedirected() and OnResponseStarted()
    // sanitize a top-level navigation's COOP and enforce it before the
    // throttles see a redirect, and before anything else of a response.
    if (coop_status_) {
      if (const int error = host_->EnforceCoop(*coop_status_, window_, event);
          error != net::OK) {
        return error;
      }
    }
    const int net_error = response_checks_.Check(event);
    // The violations that a navigation's redirect found go to their
    // documents before the navigation's end.
    host_->SendViolations(response_checks_.TakeViolations());
    host_->SendMixedContent(response_checks_.TakeMixedContent());
    // Chrome's browser warns the parent's console of it.
    if (response_checks_.credentialed_redirect()) {
      host_->WarnOfCredentialedSubresource();
    }
    return net_error;
  }
  void OnResponseEvent(RequestEvent event) override {
    CheckTimingAllowOrigin(event, document_origin());
    // The job follows each redirect, and the Page sees only where it ends.
    if (event.type == MITTO_EVENT_REDIRECT_FOLLOWED) {
      FollowRedirect(event, document_origin());
    }
    if (event.type == MITTO_EVENT_RESPONSE_STARTED) {
      host_->OnResponseStarted(*this, std::move(event));
    }
  }
  // The Page checks each redirect of its own request against its
  // Content-Security-Policies before the request follows it, as Blink's
  // ResourceLoader::WillFollowRedirect() does while the network service
  // waits for the renderer. A navigation's redirects are Chrome's browser's
  // to check.
  bool HoldsRedirect(const GURL& new_url,
                     bool insecure_scheme_was_upgraded) override {
    if (is_navigation()) {
      return false;
    }
    holds_redirect_ = true;
    host_->SendRedirect(number_, new_url, insecure_scheme_was_upgraded);
    return true;
  }
  net::IOBuffer* read_buffer() override { return buffer_.get(); }
  int read_size() const override { return static_cast<int>(credit_); }
  void OnBodyRead(size_t size) override {
    reading_ = false;
    ++pieces_read_;
    host_->OnBodyRead(*this, size);
  }
  void OnUploadProgress(uint64_t position, uint64_t size) override {
    PageUploadProgress progress;
    progress.number = number_;
    progress.position = position;
    progress.size = size;
    host_->channel_->Send(EncodeUploadProgress(progress));
  }
  void OnCorsError(const network::CorsErrorStatus& status) override {
    cors_error_status_ = status;
  }
  void OnTotals(const RequestTotals& totals) override { totals_ = totals; }
  void OnBodyWanted() override {
    // The channel's events are for a caller on another thread, and this one
    // has heard of its own.
    RequestEvent event;
    while (body_channel_->NextEvent(base::TimeDelta(), event) == net::OK) {
    }
    // //net's first read of the body is where Chrome's network service asks
    // the renderer to start reading the stream, with StartReading(), which
    // here is the Page's first credit, of one window.
    if (!body_started_) {
      body_started_ = true;
      GiveBodyCredit(kBodyWindow);
    }
    WriteBody();
  }
  void OnFinished(int net_error) override {
    // The job goes after this, and so does this Request.
    job_ = nullptr;
    host_->OnRequestFinished(*this, net_error);
  }

 private:
  // Writes what waits of the body into the channel, all at once as far as
  // the channel has room, as ChunkedDataPipeUploadDataStream reads what its
  // data pipe holds, then the end once the Page has ended it, and gives the
  // Page credit for what went. What the job no longer wants, as after a 303,
  // goes as well.
  // Upstream: services/network/chunked_data_pipe_upload_data_stream.cc
  void WriteBody() {
    bool wake = false;
    size_t taken = 0;
    if (!body_waiting_.empty()) {
      const int result =
          body_channel_->WriteBody(base::as_byte_span(body_waiting_), wake);
      // ERR_IO_PENDING: //net has yet to take the last write, and
      // OnBodyWanted() says when it has.
      DCHECK_NE(result, net::ERR_INVALID_ARGUMENT);
      if (result == 0) {
        taken = body_waiting_.size();
      } else if (result > 0) {
        taken = static_cast<size_t>(result);
      }
      body_waiting_.erase(0, taken);
    }
    if (body_waiting_.empty() && page_ended_body_ && !end_written_) {
      end_written_ = true;
      bool wake_for_end = false;
      body_channel_->EndBody(wake_for_end);
      wake = wake || wake_for_end;
    }
    if (taken > 0) {
      GiveBodyCredit(static_cast<uint32_t>(taken));
    }
    // //net's read of the body that waits goes on from a later task, since
    // this may run within it.
    if (wake && job_) {
      base::SingleThreadTaskRunner::GetCurrentDefault()->PostTask(
          FROM_HERE, base::BindOnce(&RunningRequest::SendBody, job_));
    }
  }

  void GiveBodyCredit(uint32_t bytes) {
    body_credit_ += bytes;
    PageCredit credit;
    credit.number = number_;
    credit.bytes = bytes;
    host_->channel_->Send(EncodeRequestBodyCredit(credit));
  }

  const raw_ref<PageHost> host_;
  const uint64_t number_;
  const GURL first_url_;
  FetchParams navigation_fetch_;
  std::optional<NavigationPost> navigation_post_;
  std::optional<NavigationPost> first_navigation_post_;
  bool keeps_document_ = false;
  bool agent_cluster_request_sent_ = false;
  std::vector<NavigationCspViolation> held_violations_;
  // Whether the job holds a redirect for the Page to answer.
  bool holds_redirect_ = false;
  bool drains_for_fallback_ = false;
  std::optional<Sniffing> sniffing_;
  // The state of its context's ORB, as its URLLoaderFactory keeps it, which
  // the request holds from its start, as a URLLoader its factory, and the
  // analyzer, while ORB decides.
  std::shared_ptr<network::orb::PerFactoryState> orb_state_;
  std::unique_ptr<network::orb::ResponseAnalyzer> orb_;
  std::optional<OrbSniffing> orb_sniffing_;
  bool orb_blocked_ = false;
  ResponseChecks response_checks_;
  net::RequestPriority priority_ = net::DEFAULT_PRIORITY;
  // A keepalive request's place among those in flight.
  bool follows_redirects_ = true;
  std::unique_ptr<KeepaliveShare> keepalive_share_;
  uint64_t context_ = kNoDocument;
  uint64_t window_ = kOwnWindow;
  std::optional<CoopStatus> coop_status_;
  GURL response_url_;
  const base::TimeTicks start_;
  const scoped_refptr<net::IOBufferWithSize> buffer_;
  base::WeakPtr<RunningRequest> job_;
  // How many more bytes of the body the Page has room for.
  uint32_t credit_ = kBodyWindow;
  bool started_ = false;
  bool reading_ = false;
  uint64_t pieces_read_ = 0;
  std::optional<std::string> held_piece_;
  bool reports_upload_ = false;
  // For the Performance Timeline.
  bool timing_allow_failed_ = false;
  bool timing_cross_origin_ = false;
  bool timing_tainted_ = false;
  uint32_t redirect_count_ = 0;
  bool cross_origin_redirect_ = false;
  bool async_revalidation_requested_ = false;
  int coop_ignored_ = 0;
  base::TimeTicks last_redirect_end_;
  RequestTotals totals_;
  std::optional<network::CorsErrorStatus> cors_error_status_;
  // A body that streams from the Page: its channel, what the Page sent that
  // waits for room there, how much more the Page may send, whether //net has
  // started reading it, and whether the Page, and then the channel, has ended
  // it.
  scoped_refptr<RequestChannel> body_channel_;
  std::string body_waiting_;
  uint32_t body_credit_ = 0;
  bool body_started_ = false;
  bool page_ended_body_ = false;
  bool end_written_ = false;
};

// One storage area that the Page has bound, and its observer, which the Page
// numbers: Chrome's StorageArea receiver and StorageAreaObserver remote for a
// renderer. A new observer takes the place of the old one, whose events the
// Page no longer reads, as a new Mojo pipe would.
class PageHost::StorageArea {
 public:
  // `window` is the window whose sessionStorage holds the area, or nullopt
  // for an area that no window's holds.
  StorageArea(PageHost& host,
              StorageAreaImpl& area,
              PageStorageKind kind,
              std::optional<uint64_t> window)
      : host_(host), area_(area), kind_(kind), window_(window) {
    area_->Bind();
  }

  StorageArea(const StorageArea&) = delete;
  StorageArea& operator=(const StorageArea&) = delete;

  ~StorageArea() {
    observer_.reset();
    area_->Unbind();
  }

  StorageAreaImpl& area() { return *area_; }
  PageStorageKind kind() const { return kind_; }
  std::optional<uint64_t> window() const { return window_; }

  // Puts an observer numbered `number` in the place of the one before, and
  // returns it for the area to add when it should. An area of sessionStorage
  // has none: Chrome's SessionStorageAreaImpl tells a renderer of no change,
  // since the renderer is the source of truth for its own, and only of a
  // deletion that the browser starts, which a Session never does.
  base::WeakPtr<StorageAreaObserver> ReplaceObserver(uint64_t number) {
    observer_.reset();
    if (kind_ == PageStorageKind::kSession) {
      return nullptr;
    }
    observer_ = std::make_unique<Observer>(*host_, *area_, number);
    return observer_->GetWeakPtr();
  }

 private:
  class Observer final : public StorageAreaObserver {
   public:
    Observer(PageHost& host, StorageAreaImpl& area, uint64_t number)
        : host_(host), area_(area), number_(number) {}

    ~Observer() override { area_->RemoveObserver(this); }

    base::WeakPtr<StorageAreaObserver> GetWeakPtr() {
      return weak_factory_.GetWeakPtr();
    }

    // StorageAreaObserver:
    void KeyChanged(const std::string& key,
                    const std::string& new_value,
                    const std::optional<std::string>& old_value,
                    const PageStorageSource& source) override {
      PageStorageEvent event = Event(source);
      event.key = key;
      event.new_value = new_value;
      event.old_value = old_value;
      Send(PageMessage::kStorageKeyChanged, event);
    }
    void KeyChangeFailed(const std::string& key,
                         const PageStorageSource& source) override {
      PageStorageEvent event = Event(source);
      event.key = key;
      Send(PageMessage::kStorageKeyChangeFailed, event);
    }
    void KeyDeleted(const std::string& key,
                    const std::optional<std::string>& old_value,
                    const PageStorageSource& source) override {
      PageStorageEvent event = Event(source);
      event.key = key;
      event.old_value = old_value;
      Send(PageMessage::kStorageKeyDeleted, event);
    }
    void AllDeleted(bool was_nonempty,
                    const PageStorageSource& source) override {
      PageStorageEvent event = Event(source);
      event.was_nonempty = was_nonempty;
      Send(PageMessage::kStorageAllDeleted, event);
    }

   private:
    PageStorageEvent Event(const PageStorageSource& source) const {
      PageStorageEvent event;
      event.observer = number_;
      event.source = source;
      return event;
    }

    void Send(PageMessage type, const PageStorageEvent& event) {
      // An event fits, in parts if it is larger than a frame, since the area
      // holds no more than its quota and the writer's URL came in a frame.
      if (!host_->channel_ || !StorageEventFits(event)) {
        return;
      }
      for (std::string& frame : EncodeStorageEvent(type, event)) {
        host_->channel_->Send(std::move(frame));
      }
    }

    const raw_ref<PageHost> host_;
    const raw_ref<StorageAreaImpl> area_;
    const uint64_t number_;
    base::WeakPtrFactory<Observer> weak_factory_{this};
  };

  const raw_ref<PageHost> host_;
  const raw_ref<StorageAreaImpl> area_;
  const PageStorageKind kind_;
  const std::optional<uint64_t> window_;
  std::unique_ptr<Observer> observer_;
};

PageHost::PageHost(scoped_refptr<PageEvents> events,
                   scoped_refptr<PageProcess> process,
                   ReadyRequests& ready,
                   uintptr_t handle,
                   PageNetwork& network)
    : events_(std::move(events)),
      process_(std::move(process)),
      ready_(ready),
      handle_(handle),
      network_(network) {
  windows_.emplace(kOwnWindow, WindowScope());
}

PageHost::~PageHost() {
  indexed_db_.reset();
  cache_storage_.reset();
  AbandonRequests();
  ReleaseStorage();
}

bool PageHost::Start(PageChannelEnd ours, PageOptions options) {
  channel_ = PageChannel::Start(std::move(ours), *this);
  if (!channel_) {
    return false;
  }
  options_ = std::move(options);
  options_.start.connection = ConnectionOf(GURL(url::kAboutBlankURL));
  options_.start.windows_fonts = network_->windows_fonts() != nullptr;
  // The Page reads these in order, so nothing waits for its hello.
  channel_->Send(EncodeHello());
  channel_->Send(EncodeStart(options_.start));
  if (options_.url) {
    // What session.get(url) sends: a navigation that the browser started, from
    // no page.
    const PageRequestTemplate& navigation =
        options_.requests.at(PageRequestKind::kNavigation);
    RequestOptions navigation_options = navigation.options;
    navigation_options.fetch->initiator = std::nullopt;
    StartRequest(kNavigationRequest, kNoDocument, kOwnWindow, url::Origin(),
                 *options_.url, navigation.headers,
                 std::move(navigation_options), std::nullopt, nullptr,
                 FetchChecks{.is_navigation = true, .top_level = true});
  }
  return true;
}

void PageHost::StartRequest(uint64_t number,
                            uint64_t context_id,
                            uint64_t window,
                            const url::Origin& document_origin,
                            GURL url,
                            net::HttpRequestHeaders headers,
                            RequestOptions options,
                            std::optional<std::vector<char>> body,
                            scoped_refptr<RequestChannel> body_channel,
                            FetchChecks checks) {
  if (checks.top_level) {
    // Nothing holds a top-level navigation, a popup's too, whoever starts it:
    // kLocalNetworkAccessForNavigations is off in Chrome 157.
    options.client_security_state.reset();
  } else if (!options.client_security_state) {
    // No other request of a Page's goes unheld, so one whose document or
    // worker the library does not know is held as one of the internet's.
    options.client_security_state.emplace();
  }
  auto request =
      std::make_unique<Request>(*this, number, document_origin, url, checks);
  request->set_context(context_id);
  request->set_window(window);
  if (checks.top_level) {
    request->set_coop_status(CoopStatusOf(window));
  }
  // Its context's ORB state, or one of its own if its context has gone.
  Context* const context = FindContext(context_id);
  request->set_orb_state(
      context ? context->orb_state
              : std::make_shared<network::orb::PerFactoryState>());
  request->set_follows_redirects(options.follow_redirects);
  request->set_priority(options.priority);
  if (body_channel) {
    request->set_body_channel(body_channel);
  }
  if (checks.keepalive) {
    request->set_keepalive_share(std::make_unique<KeepaliveShare>(
        network_->keepalive_in_flight(), keepalive_in_flight_,
        KeepaliveBytes(url, headers)));
  }
  if (checks.is_navigation && options.fetch) {
    FetchParams fetch = *options.fetch;
    if (checks.entry_has_user_activation) {
      fetch.has_user_activation = *checks.entry_has_user_activation;
    }
    request->set_navigation_fetch(fetch);
  }
  // A form's POST, whose response the cache keeps by a new identifier, or a
  // traversal's to its entry, which takes it again.
  if (checks.is_navigation && body && options.method == "POST") {
    if (options.upload_identifier == 0) {
      options.upload_identifier = GenerateFormDataIdentifier();
    }
    request->set_navigation_post(NavigationPost{
        .body = base::MakeRefCounted<HeldPostBody>(*body, held_post_count_),
        .content_type = headers.GetHeader(net::HttpRequestHeaders::kContentType)
                            .value_or(std::string()),
        .upload_identifier = options.upload_identifier});
  }
  if (options.report_upload_progress) {
    request->set_reports_upload();
  }
  Request& client = *request;
  requests_.emplace(number, std::move(request));
  client.set_job(network_->StartPageRequest(
      client, std::move(url), std::move(headers), std::move(options),
      std::move(body), std::move(body_channel)));
}

void PageHost::OnRequest(PageRequest asked, uint64_t context_id) {
  if (asked.number <= last_request_number_) {
    Refuse(base::StrCat(
        {"a request numbered ", base::NumberToString(asked.number),
         ", after one numbered ", base::NumberToString(last_request_number_)}));
    return;
  }
  last_request_number_ = asked.number;
  if (RequestsInFlight() >= kMaxPageRequests) {
    Refuse(base::StrCat({"more than ", base::NumberToString(kMaxPageRequests),
                         " requests at once"}));
    return;
  }
  const Context& context = contexts_.at(context_id);
  // fetchLater() is a window's, to a potentially trustworthy URL, as Blink's
  // FetchLaterManager checks before it queues a request.
  if (asked.deferred && context.is_worker) {
    Refuse("a deferred request of a worker");
    return;
  }
  if (asked.deferred && !net::IsUrlPotentiallyTrustworthy(GURL(asked.url))) {
    Refuse("a deferred request to a URL that is not potentially trustworthy");
    return;
  }
  // Only a document navigates, and a frame's navigation names the frame's
  // document that the new one replaces, whose parent the frame tree counts
  // from.
  if (context.is_worker && (asked.kind == PageRequestKind::kNavigation ||
                            IsFrameNavigationKind(asked.kind))) {
    Refuse("a navigation that a worker starts");
    return;
  }
  // Only a document's links ping.
  if (context.is_worker && asked.kind == PageRequestKind::kPing) {
    Refuse("a ping that a worker sends");
    return;
  }
  // Only a document's links preload.
  if (context.is_worker && asked.link_preload) {
    Refuse("a link's preload that a worker makes");
    return;
  }
  // A worker's FetchContext gives its requests no frame's cache mode, so only
  // its fetch()'s RequestInit sets one.
  if (context.is_worker && asked.kind != PageRequestKind::kFetch &&
      asked.cache_mode != PageCacheMode::kDefault) {
    Refuse("a worker's request with its frame's cache mode");
    return;
  }
  // A top-level navigation navigates its document's window, or the one whose
  // current top-level document it names, such as a window that a page
  // opened, whose first navigation takes the place of its initial
  // about:blank, or one whose name a page found.
  uint64_t navigation_window = context.window;
  if (asked.kind == PageRequestKind::kNavigation &&
      asked.target != kNoDocument) {
    const auto target = contexts_.find(asked.target);
    if (target == contexts_.end() || target->second.is_worker ||
        target->second.parent != kNoDocument) {
      Refuse(
          "a top-level navigation whose target is no window's top-level "
          "document");
      return;
    }
    navigation_window = target->second.window;
  }
  uint64_t frame_parent = kNoDocument;
  // IsDocumentToCommitAnonymous(): a frame's navigation makes a credentialless
  // document where its frame's element is credentialless as it starts, or its
  // parent's document is.
  bool credentialless_navigation = false;
  // A navigation downloads nothing where the sandbox of the document that
  // starts it withholds downloads, as Chrome's renderer has it: its frame's,
  // which the Page says, or the sandbox directive of its policies, which the
  // library keeps. Nor does a top-level one where the window took a sandbox
  // that withholds them from its opener, as ComputeDownloadPolicy() reads
  // the target frame's policy, whoever starts it.
  bool downloads_withheld =
      ContextWithholdsDownloads(context) ||
      (asked.kind == PageRequestKind::kNavigation &&
       windows_.at(navigation_window).downloads_sandboxed);
  if (IsFrameNavigationKind(asked.kind)) {
    const auto target = contexts_.find(asked.target);
    if (target == contexts_.end() || target->second.is_worker ||
        target->second.parent == kNoDocument) {
      Refuse("a frame's navigation whose target is not a frame's document");
      return;
    }
    frame_parent = target->second.parent;
    navigation_window = target->second.window;
    credentialless_navigation = target->second.frame_credentialless ||
                                contexts_.at(frame_parent).credentialless;
    // The frame's sandbox holds its parent's, which the library knows.
    downloads_withheld = downloads_withheld ||
                         target->second.frame_downloads_sandboxed ||
                         ContextWithholdsDownloads(contexts_.at(frame_parent));
  }
  // The URLs that the frame's ancestors' documents last committed, which
  // document.open() does not change, and which IsSelfReferentialURL()
  // compares the navigation's URL with as it starts and at each redirect.
  std::vector<GURL> frame_ancestor_urls;
  for (uint64_t ancestor = frame_parent; ancestor != kNoDocument;
       ancestor = contexts_.at(ancestor).parent) {
    frame_ancestor_urls.push_back(contexts_.at(ancestor).LastCommittedUrl());
  }
  // A module of a module worker's top-level graph is of destination worker in
  // mode cors, where the worker's own script, which its creator asks for, is
  // of mode same-origin. The worker asks for it, and Blink fetches it through
  // the worker's outside settings, its creator's: from the creator's origin,
  // with the creator's site for cookies, and with a module script's lines.
  // The creator stays while the worker does.
  // Upstream: third_party/blink/renderer/core/workers/worker_global_scope.cc
  const bool outside_settings = asked.kind == PageRequestKind::kWorker &&
                                asked.mode == PageRequestMode::kCors;
  if (outside_settings && !context.is_worker) {
    Refuse("a module of a worker's graph that no worker asks for");
    return;
  }
  const uint64_t settings_id = outside_settings ? context.parent : context_id;
  const url::Origin& document_origin = contexts_.at(settings_id).origin;
  // A frame's navigation is a navigation too, as Chrome's browser makes a
  // NavigationRequest of it, but the caller hears only of the top-level
  // frame's.
  const bool top_level = asked.kind == PageRequestKind::kNavigation;
  const bool is_navigation = top_level || IsFrameNavigationKind(asked.kind);
  // The policies that NavigationRequest holds a navigation to, as they are
  // as it starts: its frame's parent's frame-src, and for a form's
  // submission, the form-action of the document that started it, with where
  // the navigation began. Any other navigation has no check.
  std::optional<NavigationCsp> navigation_csp;
  if (is_navigation && (frame_parent != kNoDocument || asked.form_submission)) {
    navigation_csp.emplace();
    if (frame_parent != kNoDocument) {
      navigation_csp->parent = NavigationCspDocumentOf(frame_parent);
    }
    if (asked.form_submission) {
      navigation_csp->initiator = NavigationCspDocumentOf(context_id);
    }
    navigation_csp->source_location.url = asked.source_url;
    navigation_csp->source_location.line = asked.source_line;
    navigation_csp->source_location.column = asked.source_column;
  }
  if (top_level) {
    PageEvent started;
    started.type = MITTO_PAGE_EVENT_NAVIGATION_STARTED;
    started.url = asked.url;
    PushOfWindow(navigation_window, std::move(started));
  }
  const PageRequestKind template_kind =
      outside_settings ? PageRequestKind::kModule : asked.kind;
  const auto with_body = options_.requests_with_body.find(template_kind);
  const auto without_body = options_.requests.find(template_kind);
  const bool has_body = asked.body || asked.streams_body;
  const PageRequestTemplate* const request_template =
      has_body && with_body != options_.requests_with_body.end()
          ? &with_body->second
      : without_body != options_.requests.end() ? &without_body->second
                                                : nullptr;
  GURL url(asked.url);
  // The Page names only a referrer of its document's origin, as Fetch makes
  // any other the document's own URL, or the final URL of an earlier request
  // of the context that has finished, as for what a module or a style sheet
  // of another origin imports.
  GURL referrer;
  if (!asked.referrer.empty()) {
    referrer = GURL(asked.referrer);
    // A module's base URL may be one of the origin that its document's opaque
    // origin, which a sandbox or a data: URL gives it, is made for.
    // Only an HTTP or HTTPS one, of a precursor that there is.
    const url::SchemeHostPort& precursor =
        document_origin.GetTupleOrPrecursorTupleIfOpaque();
    const bool own = document_origin.IsSameOriginWith(referrer) ||
                     (!context.is_worker && document_origin.opaque() &&
                      (asked.kind == PageRequestKind::kModule ||
                       asked.kind == PageRequestKind::kModuleJson ||
                       asked.kind == PageRequestKind::kModuleCss ||
                       asked.kind == PageRequestKind::kPaintWorklet) &&
                      precursor.IsValid() && referrer.SchemeIsHTTPOrHTTPS() &&
                      precursor == url::SchemeHostPort(referrer));
    if (!referrer.is_valid() ||
        (!own && !context.response_urls.contains(referrer))) {
      Refuse(
          "a request whose referrer is neither a URL of its document's origin "
          "nor that of a response it has had");
      return;
    }
  }
  // InsecureFormNavigationThrottle holds a top-level navigation of a form's
  // submission from a document of an https: origin, an opaque one's made from
  // one included, as it starts and at each redirect
  // (IsInsecureFormActionOnSecureSource()).
  const bool secure_form_submission = top_level && asked.form_submission &&
                                      RestrictsMixedContent(document_origin);
  // NavigationRequest::BeginNavigationImpl(): CheckContentSecurityPolicy() as
  // the navigation starts, before CheckCredentialedSubresource(), whose
  // violations go to their documents before the navigation's end. A frame's
  // navigation that its parent's policies upgrade goes on at the new URL, as
  // if it had started there, and the network upgrades its redirects.
  int csp_error = net::OK;
  std::optional<GURL> url_before_upgrade;
  if (navigation_csp && url.is_valid() && url.SchemeIsHTTPOrHTTPS()) {
    NavigationCspCheck check =
        CheckNavigationCsp(*navigation_csp, url, url,
                           /*has_followed_redirect=*/false,
                           /*url_upgraded_after_redirect=*/false,
                           /*is_response_check=*/false);
    SendViolations(std::move(check.violations));
    csp_error = NetErrorOf(check.result);
    if (check.upgraded_url) {
      url_before_upgrade = std::exchange(url, *std::move(check.upgraded_url));
    }
  }
  // These fail as such a request fails in Chrome, and the Page goes on.
  int net_error = net::OK;
  if (!url.is_valid()) {
    net_error = net::ERR_INVALID_URL;
  } else if (!url.SchemeIsHTTPOrHTTPS()) {
    net_error = net::ERR_UNKNOWN_URL_SCHEME;
  } else if (csp_error != net::OK) {
    // form-action's ERR_ABORTED leaves the frame its document, and
    // frame-src's ERR_BLOCKED_BY_CSP commits Chrome's error page in a frame.
    net_error = csp_error;
  } else if (frame_parent != kNoDocument &&
             BlocksCredentialedSubresource(
                 url, contexts_.at(frame_parent).LastCommittedUrl())) {
    // NavigationRequest::BeginNavigationImpl(): a frame's navigation to a URL
    // with credentials ends before it starts, and the frame keeps its
    // document, as the parent's console is warned.
    WarnOfCredentialedSubresource();
    net_error = net::ERR_ABORTED;
  } else if (secure_form_submission && IsInsecureFormAction(url)) {
    // InsecureFormNavigationThrottle::WillStartRequest(), whose request never
    // goes, as Chrome's browser commits its warning in its place.
    net_error = net::ERR_BLOCKED_BY_CLIENT;
  } else if (!request_template) {
    net_error = net::ERR_NOT_IMPLEMENTED;
  } else if (document_origin.opaque() && !context.is_worker &&
             context.parent == kNoDocument &&
             !ContextSandboxesOrigin(context)) {
    // The Page's first document, about:blank, which the Session did not load,
    // has no Initiator that a request can name. A frame's document of an
    // opaque origin, such as a data: URL's or Chrome's error page, asks as
    // that origin, as a worker of a data: URL does, and so does a document
    // whose policies sandbox the origin of its URL, or a document of a window
    // that a sandboxed document opened.
    net_error = net::ERR_ACCESS_DENIED;
  } else if (asked.mode == PageRequestMode::kSameOrigin &&
             !document_origin.IsSameOriginWith(url)) {
    // A cross-origin fetch of mode same-origin fails, as in Chrome. Another
    // has the CORS check held to its response, after the preflight that the
    // library makes when it needs one.
    net_error = net::ERR_FAILED;
  }
  if (net_error != net::OK) {
    // A frame's navigation that fails so commits Chrome's error page, whose
    // entry the library has no request of to repeat: one to it goes nowhere.
    if (IsFrameNavigationKind(asked.kind) &&
        asked.kind != PageRequestKind::kObject &&
        net_error != net::ERR_ABORTED) {
      NavigationRecord record;
      record.parent = frame_parent;
      record.kind = asked.kind;
      failed_frame_navigations_.insert_or_assign(asked.target,
                                                 std::move(record));
    }
    PageResponseEnded ended;
    ended.number = asked.number;
    ended.net_error = net_error;
    channel_->Send(EncodeResponseEnded(ended));
    if (top_level) {
      PushNavigated(navigation_window, asked.url, 0, net_error);
    }
    return;
  }
  // NavigationRequest::SetupCSPEmbeddedEnforcement(), once a frame's
  // navigation has passed the checks of its start: the policy that the
  // frame's document is required to enforce, which Sec-Required-CSP names.
  std::optional<network::ContentSecurityPolicy> required_csp;
  if (frame_parent != kNoDocument) {
    required_csp = SetUpRequiredCsp(asked.target, frame_parent, url,
                                    /*tells_parent=*/true);
  }
  // Then WillStartRequest(), which cancels a frame's navigation to the URL
  // of two of its ancestors' documents, the one that the parent's policies
  // upgraded it to, after the checks of CheckContentSecurityPolicy() have
  // reported what they found, and the frame keeps its document. The Page
  // checks a URL that it answers itself.
  if (frame_parent != kNoDocument &&
      IsSelfReferential(frame_ancestor_urls, url, asked.method)) {
    PageResponseEnded ended;
    ended.number = asked.number;
    ended.net_error = net::ERR_ABORTED;
    channel_->Send(EncodeResponseEnded(ended));
    return;
  }
  // Then its MixedContentNavigationThrottle cancels a frame's navigation to
  // mixed content, which the frame hears of first, and the frame keeps its
  // document.
  std::optional<PageMixedContent> frame_mixed_content;
  if (frame_parent != kNoDocument) {
    frame_mixed_content = FrameMixedContentOf(
        asked.target, frame_parent, asked.number, asked.source_url,
        asked.source_line, asked.source_column);
  }
  if (BlocksMixedContentNavigation(frame_mixed_content, url)) {
    PageResponseEnded ended;
    ended.number = asked.number;
    ended.net_error = net::ERR_ABORTED;
    channel_->Send(EncodeResponseEnded(ended));
    return;
  }
  // A deferred request that would take what the Session holds past its cap,
  // as a long method, which no quota counts, may, is dropped without a word,
  // as if it went, before the Session copies it into a request of its own:
  // the Page may have sent or forgotten it before an answer came, and expects
  // none to a cancel of it.
  const size_t deferred_size = asked.deferred ? DeferredBytes(asked) : 0;
  const auto of_context = deferred_bytes_of_context_.find(context_id);
  const size_t held_by_document =
      of_context != deferred_bytes_of_context_.end() ? of_context->second : 0;
  if (asked.deferred &&
      (deferred_bytes_ + deferred_size > kMaxDeferredBytesPerPage ||
       held_by_document + deferred_size > kMaxDeferredBytesPerDocument)) {
    return;
  }
  // The script's own lines, each name once, with its values joined, in the
  // order the names first come, as Fetch combines them.
  std::vector<std::pair<std::string, std::string>> lines;
  for (const std::string_view line :
       base::SplitStringPiece(asked.headers, "\n", base::KEEP_WHITESPACE,
                              base::SPLIT_WANT_NONEMPTY)) {
    const size_t colon = line.find(": ");
    const std::string_view name = line.substr(0, colon);
    const std::string_view value = line.substr(colon + 2);
    const auto same = std::ranges::find_if(lines, [&name](const auto& entry) {
      return base::EqualsCaseInsensitiveASCII(entry.first, name);
    });
    if (same == lines.end()) {
      lines.emplace_back(name, value);
    } else {
      base::StrAppend(&same->second, {", ", value});
    }
  }
  // Blink's TrimLWSAndCRLF(), for values that a combination leaves with a space
  // at their end. An EventSource's last event ID goes as its bytes, as Blink
  // puts it among the lines that CORS takes no notice of.
  if (asked.kind != PageRequestKind::kEventSource) {
    for (auto& [name, value] : lines) {
      value = std::string(net::HttpUtil::TrimLWS(value));
    }
  }
  // The script's lines take the places of the Persona's lines of their names,
  // and the rest follow, until FetchRules puts a fetch()'s in the order of
  // Blink's HTTPHeaderMap. A Content-Type that the script does not give goes,
  // as a caller's body without one does.
  net::HttpRequestHeaders headers = request_template->headers;
  RequestOptions options = request_template->options;
  options.method = asked.method;
  FillContextFetch(settings_id, frame_parent, *options.fetch);
  // Its IsolationInfo has the nonce of the top-level document's credentialless
  // frames, as RenderFrameHostImpl::ComputeNonce() gives it.
  if (credentialless_navigation) {
    options.fetch->nonce = CredentiallessNonce(TopDocumentOf(frame_parent));
  }
  if (outside_settings) {
    options.fetch->destination = "worker";
    options.fetch->from_worker = true;
  }
  // A navigation that the document starts sends Sec-Fetch-User only with the
  // user's activation, which the browser checks the renderer's word for.
  options.fetch->has_user_activation = asked.user_activation;
  options.cache_load_flags = asked.reload ? net::LOAD_VALIDATE_CACHE
                                          : CacheLoadFlags(asked.cache_mode);
  // GetLoadFlagsForWebUrlRequest(): a request that allows a stale response
  // lets the HTTP cache answer it with one that its stale-while-revalidate
  // allows, and ask for the revalidation, which the Page sends.
  if (asked.allows_stale) {
    options.cache_load_flags |= net::LOAD_SUPPORT_ASYNC_REVALIDATION;
  }
  // UpdateLoadFlagsWithCacheFlags(): a navigation's POST validates what the
  // cache holds too.
  if (has_body && (asked.kind == PageRequestKind::kNavigation ||
                   IsFrameNavigationKind(asked.kind))) {
    options.cache_load_flags |= net::LOAD_VALIDATE_CACHE;
  }
  // A window's request of the default cache mode with a conditional line
  // validates what the cache holds, as FrameFetchContext's
  // ResourceRequestCachePolicy() makes it kValidateCache, so //net sends
  // Cache-Control: max-age=0, or the script's line in its place. A worker's
  // FetchContext leaves the default.
  // Upstream: third_party/blink/renderer/core/loader/frame_fetch_context.cc
  if (!context.is_worker && !asked.reload &&
      asked.cache_mode == PageCacheMode::kDefault &&
      std::ranges::any_of(lines, [](const auto& entry) {
        return IsConditionalHeader(entry.first);
      })) {
    options.cache_load_flags |= net::LOAD_VALIDATE_CACHE;
  }
  // A redirect that is not followed is the response, which the Page makes a
  // network error of, or an opaque-redirect filtered response, as Chrome's
  // CorsURLLoader and Blink's FetchManager split the work.
  if (asked.redirect_mode != PageRedirectMode::kFollow) {
    options.follow_redirects = false;
  }
  ApplyPageRequest(asked, headers, options);
  if (url_before_upgrade) {
    options.upgrade_if_insecure = true;
    options.fetch->url_before_upgrade = std::move(url_before_upgrade);
  }
  if (context.is_worker) {
    PutOriginAfterUserAgent(headers);
  }
  if (!asked.referrer.empty()) {
    options.fetch->referrer_source = referrer;
    options.fetch->no_referrer_source = false;
  }
  if (has_body && !std::ranges::any_of(lines, [](const auto& entry) {
        return base::EqualsCaseInsensitiveASCII(
            entry.first, net::HttpRequestHeaders::kContentType);
      })) {
    headers.RemoveHeader(net::HttpRequestHeaders::kContentType);
  }
  options.fetch->script_headers_of_a_page = true;
  for (const auto& [name, value] : lines) {
    // A line that Blink's map holds goes by the name that the script wrote.
    if (options.fetch->header_order != HeaderOrder::kGiven) {
      headers.RemoveHeader(name);
    }
    headers.SetHeader(name, value);
    options.fetch->fixed_headers.insert(base::ToLowerASCII(name));
    options.fetch->script_headers.push_back(base::ToLowerASCII(name));
  }
  // PingLoader::SendLinkAuditPing(): a ping says where the link was followed
  // from, the window's URL, only from an http: window or to a URL of an origin
  // that the window can access, which the Page decides of the URL before any
  // upgrade. The library knows that URL, as the document's, or what a
  // navigation within it or document.open() gave it, so the Page never names
  // it, and from a window that is not http: sends it only to a URL of the
  // window's origin, whatever the Page says, as the Page's yes there is for
  // a URL of that origin, or, as an about:srcdoc window of an http: origin
  // has, for an http: one that upgrade-insecure-requests made https:, with
  // port 443 for 80.
  // Upstream: third_party/blink/renderer/core/loader/ping_loader.cc
  if (asked.kind == PageRequestKind::kPing) {
    const url::Origin& origin = context.origin;
    const bool of_origin =
        origin.IsSameOriginWith(url) ||
        (asked.upgrade_if_insecure && origin.scheme() == url::kHttpScheme &&
         url::Origin::CreateFromNormalizedTuple(
             url::kHttpsScheme, origin.host(),
             origin.port() == 80 ? 443 : origin.port())
             .IsSameOriginWith(url));
    if (asked.ping_from &&
        (context.url.SchemeIs(url::kHttpScheme) || of_origin)) {
      headers.SetHeader(kPingFromHeader, context.url.spec());
    } else {
      headers.RemoveHeader(kPingFromHeader);
    }
    options.fetch->fixed_headers.insert(base::ToLowerASCII(kPingFromHeader));
  }
  // It goes with each of the navigation's requests, its redirects' too.
  if (required_csp) {
    SetHeaderAfterUserAgent(headers, kSecRequiredCspHeader,
                            required_csp->header.header_value);
  }
  // One keepalive request too many, or too large, fails as in Chrome. A
  // deferred one counts once it goes, as its FetchLaterLoader waits apart.
  if (asked.keepalive && !asked.deferred) {
    if (IsPastKeepaliveLimits(url, headers)) {
      PageResponseEnded ended;
      ended.number = asked.number;
      ended.net_error = net::ERR_INSUFFICIENT_RESOURCES;
      channel_->Send(EncodeResponseEnded(ended));
      return;
    }
  }
  const RequestMode options_mode = options.fetch->mode;
  // CorsURLLoader::Start(): a request of mode cors to another origin goes
  // without the URL's user and password.
  if (options_mode == RequestMode::kCors &&
      !document_origin.IsSameOriginWith(url) &&
      (url.has_username() || url.has_password())) {
    GURL::Replacements replacements;
    replacements.ClearUsername();
    replacements.ClearPassword();
    url = url.ReplaceComponents(replacements);
  }
  const CredentialsMode options_credentials = options.fetch->credentials_mode;
  std::optional<std::vector<char>> body;
  if (asked.body) {
    body.emplace(asked.body->begin(), asked.body->end());
  }
  // FrameLoader::ResourceRequestForReload(): a reload of a form's POST sends
  // the entry's form data again, which keeps its identifier, as Blink's
  // HistoryItem keeps the EncodedFormData, so the cache keys its response as
  // it did the first one's. The identifier goes with the body alone, whatever
  // Content-Type goes with it, which the reload of a javascript: URL's or an
  // XSLT result's document leaves out.
  if (asked.reload && is_navigation && body && asked.method == "POST") {
    const auto record = records_.find(top_level && asked.target == kNoDocument
                                          ? TopDocumentOf(context_id)
                                          : asked.target);
    if (record != records_.end() && record->second.post &&
        record->second.post->body->bytes() == *body) {
      options.upload_identifier = record->second.post->upload_identifier;
    }
  }
  // A fetch() whose body is a stream: a chunked upload, which //net makes
  // only over HTTP/2 or HTTP/3, as Chrome's ChunkedDataPipeUploadDataStream
  // allows no HTTP/1.1, of mode cors-with-forced-preflight, as Blink's
  // FetchManager gives it.
  // Upstream: third_party/blink/renderer/core/fetch/fetch_manager.cc
  scoped_refptr<RequestChannel> body_channel;
  if (asked.streams_body) {
    body_channel = base::MakeRefCounted<RequestChannel>();
    body_channel->OpenBody(std::nullopt);
    options.stream_body = true;
    options.fetch->force_preflight = true;
  }
  // An XMLHttpRequest whose upload has listeners is of that mode too, as
  // XMLHttpRequest::CreateRequest() makes it.
  if (asked.force_preflight) {
    options.fetch->force_preflight = true;
  }
  // The public keys of the Page's integrity metadata, as Blink's
  // SetExpectedPublicKeys() hands them to the network service: an empty one
  // stands for keys of another size, which only ask for a signature.
  for (const std::string& key : asked.expected_public_keys) {
    options.fetch->expected_public_keys.emplace_back(key.begin(), key.end());
  }
  options.report_upload_progress = asked.reports_upload;
  // A frame's navigation is held to the document that starts it, not to its
  // frame's parent, as NavigationRequest's
  // BuildClientSecurityStateForNavigationFetch() has it, and a worker's own
  // script to the worker's creator. The modules of a worker's graph are held
  // to the worker, whatever settings they are fetched through, as
  // DedicatedWorkerHost::CreateNetworkFactoryForSubresources() has them.
  // Upstream: content/browser/worker_host/dedicated_worker_host.cc
  options.client_security_state = context.security_state;
  if (IsFrameNavigationKind(asked.kind)) {
    // The frame's newest navigation takes the place of an error page that
    // waits to commit, with what was deferred to its console.
    error_page_console_.erase(asked.target);
    failed_frame_navigations_.erase(asked.target);
    frame_navigation_responses_[asked.number] = {
        .parent = frame_parent,
        .target = asked.target,
        .credentialless = credentialless_navigation,
        .kind = asked.kind,
        .required_csp = std::move(required_csp)};
  }
  // A frame's navigation is held to its parent's embedder policy, from the
  // parent's origin, as NavigationRequest::GetParentFrameOrOuterDocument()
  // has them, but a credentialless one, which EnforceCOEP() and
  // CoepBlockIframe() let through.
  std::optional<CrossOriginEmbedderPolicy> parent_embedder_policy;
  url::Origin parent_origin;
  if (IsFrameNavigationKind(asked.kind) && !credentialless_navigation) {
    parent_embedder_policy = contexts_.at(frame_parent).coep;
    parent_origin = contexts_.at(frame_parent).origin;
  }
  std::optional<CrossOriginEmbedderPolicy> creator_embedder_policy;
  std::optional<UrlUserInfo> client_user_info;
  if (asked.kind == PageRequestKind::kWorker && !outside_settings) {
    worker_scripts_[asked.number] = {.creator = context_id};
    creator_embedder_policy = context.coep;
  } else if (!is_navigation && asked.kind != PageRequestKind::kXhr) {
    // FetchContext leaves an XMLHttpRequest's URL to the CORS check.
    client_user_info = UserInfoOf(contexts_.at(settings_id).url);
  }
  // The URL that the parent's document last committed, which each redirect of
  // a frame's navigation is held to as well.
  std::optional<GURL> parent_committed_url;
  if (frame_parent != kNoDocument) {
    parent_committed_url = contexts_.at(frame_parent).LastCommittedUrl();
  }
  // NavigationControllerImpl gives the entry of a navigation that a document
  // starts the transition of a link or a form and no gesture, whether the user
  // clicked or not. But WebContentsImpl::CreateNewWindow() itself loads the
  // URL of a window with no opener, whose entry takes the gesture. A reload
  // keeps the entry, with what it has of either.
  std::optional<bool> entry_has_user_activation;
  if (top_level) {
    const Context& navigated = contexts_.at(
        asked.target == kNoDocument ? TopDocumentOf(context_id) : asked.target);
    entry_has_user_activation =
        asked.reload
            ? navigated.entry_has_user_activation
            : asked.user_activation && navigated.initial_empty_document &&
                  windows_.at(navigation_window).no_opener;
  }
  FetchChecks checks{
      .cors = options_mode == RequestMode::kCors,
      .same_origin = options_mode == RequestMode::kSameOrigin,
      .no_cors = options_mode == RequestMode::kNoCors,
      .credentials = options_credentials == CredentialsMode::kInclude,
      .keepalive = asked.keepalive,
      .client_user_info = std::move(client_user_info),
      .browser_follows_redirects = asked.keepalive && !context.is_worker,
      .is_navigation = is_navigation,
      .top_level = top_level,
      .entry_has_user_activation = entry_has_user_activation,
      // Blink's URLLoader asks for kURLLoadOptionSniffMimeType for every
      // request but a fetch()'s, a link's preload as fetch and a module of a
      // worker's graph's too, and the browser's WorkerScriptFetcher for no
      // dedicated worker's own script (ShouldSniffContent()).
      .sniffs = (asked.kind != PageRequestKind::kFetch || asked.link_preload) &&
                (asked.kind != PageRequestKind::kWorker || outside_settings),
      .is_image = asked.kind == PageRequestKind::kImage ||
                  asked.kind == PageRequestKind::kObjectImage ||
                  asked.kind == PageRequestKind::kEmbedImage,
      .empty_destination = asked.kind == PageRequestKind::kFetch ||
                           asked.kind == PageRequestKind::kBeacon ||
                           asked.kind == PageRequestKind::kPing ||
                           asked.kind == PageRequestKind::kPrefetch,
      .downloads_withheld = is_navigation && downloads_withheld,
      .creator_embedder_policy = std::move(creator_embedder_policy),
      .embedder_policy = contexts_.at(settings_id).coep,
      .document_isolation_policy = contexts_.at(settings_id).dip,
      .frame_ancestor_urls = std::move(frame_ancestor_urls),
      .parent_embedder_policy = std::move(parent_embedder_policy),
      .parent_origin = std::move(parent_origin),
      .parent_committed_url = std::move(parent_committed_url),
      .navigation_csp = std::move(navigation_csp),
      .secure_form_submission = secure_form_submission,
      .frame_mixed_content = std::move(frame_mixed_content)};
  // KeepAliveURLLoader holds the redirects that Chrome's browser follows of a
  // document's keepalive request, a deferred one's too, to the document's
  // policy container.
  if (checks.browser_follows_redirects) {
    checks.keepalive_policies = context.policy_container;
    checks.keepalive_restricts_mixed_content =
        RestrictsMixedContent(
            LastCommittedOriginOf(TopDocumentOf(context_id))) ||
        RestrictsMixedContent(LastCommittedOriginOf(context_id));
    // While the document lives, as KeepAliveURLLoader::GetInitiator() finds
    // its RenderFrameHost: through a replacement too, which Chrome's browser
    // hears of as no navigation, and after the Page has exited, until it is
    // closed, as a crashed renderer's frame keeps its document's data in the
    // browser until the frame is made again or closed.
    checks.keepalive_document_lives = base::BindRepeating(
        [](const base::WeakPtr<PageHost>& host, uint64_t document) {
          return host && host->BrowserDocumentLives(document);
        },
        GetWeakPtr(), context.replaced_first.value_or(context_id));
  }
  if (asked.deferred) {
    deferred_bytes_ += deferred_size;
    deferred_bytes_of_context_[context_id] += deferred_size;
    DeferredRequest& deferred = deferred_requests_[asked.number];
    deferred.bytes = deferred_size;
    deferred.context_id = context_id;
    deferred.document_origin = document_origin;
    // The fragment, which no request sends, is not held.
    GURL::Replacements no_fragment;
    no_fragment.ClearRef();
    deferred.url = url.ReplaceComponents(no_fragment);
    deferred.headers = std::move(headers);
    deferred.options = std::move(options);
    deferred.body = std::move(body);
    deferred.checks = std::move(checks);
    return;
  }
  StartRequest(asked.number, context_id, navigation_window, document_origin,
               std::move(url), std::move(headers), std::move(options),
               std::move(body), std::move(body_channel), std::move(checks));
}

PageHost::DeferredRequest::DeferredRequest() = default;
PageHost::DeferredRequest::DeferredRequest(DeferredRequest&&) = default;
PageHost::DeferredRequest& PageHost::DeferredRequest::operator=(
    DeferredRequest&&) = default;
PageHost::DeferredRequest::~DeferredRequest() = default;

void PageHost::OnSendDeferredRequest(uint64_t number) {
  if (!deferred_requests_.contains(number)) {
    // It may have been cancelled since the Page asked for it to go.
    if (number > last_request_number_) {
      Refuse(base::StrCat({"a send of deferred request ",
                           base::NumberToString(number),
                           ", which the Page has not asked for"}));
    }
    return;
  }
  SendDeferredRequest(number);
}

void PageHost::OnRequestPriority(const PageRequestPriority& raised) {
  const auto found = requests_.find(raised.number);
  if (found == requests_.end()) {
    // The request may have ended since the Page raised it.
    if (raised.number > last_request_number_) {
      Refuse(base::StrCat({"a priority of request ",
                           base::NumberToString(raised.number),
                           ", which the Page has not asked for"}));
    }
    return;
  }
  // What raises a priority, a layout that finds the box in the view or a use
  // that takes a preload, a Page has for images alone.
  if (!found->second->checks().is_image) {
    Refuse(base::StrCat({"a priority of request ",
                         base::NumberToString(raised.number),
                         ", which is no image's"}));
    return;
  }
  found->second->RaisePriority(
      static_cast<net::RequestPriority>(raised.priority - 1));
}

bool PageHost::IsPastKeepaliveLimits(
    const GURL& url,
    const net::HttpRequestHeaders& headers) const {
  const KeepaliveInFlight& in_session = *network_->keepalive_in_flight();
  return in_session.requests >= kMaxKeepaliveRequests ||
         keepalive_in_flight_->requests >= kMaxKeepaliveRequestsPerPage ||
         keepalive_in_flight_->bytes + KeepaliveBytes(url, headers) >
             kMaxKeepaliveBytesPerPage;
}

void PageHost::SendDeferredRequest(uint64_t number) {
  auto node = deferred_requests_.extract(number);
  if (node.empty()) {
    return;
  }
  DeferredRequest& deferred = node.mapped();
  ForgetDeferredBytes(deferred);
  // The network service fails one past its keepalive limits as the browser's
  // FetchLaterLoader starts it, which no renderer hears of.
  // Upstream: services/network/url_loader_factory.cc
  if (IsPastKeepaliveLimits(deferred.url, deferred.headers)) {
    return;
  }
  // No navigation, so of no window.
  StartRequest(number, deferred.context_id, kOwnWindow,
               deferred.document_origin, std::move(deferred.url),
               std::move(deferred.headers), std::move(deferred.options),
               std::move(deferred.body),
               /*body_channel=*/nullptr, deferred.checks);
  // It may have ended as it started.
  if (const auto found = requests_.find(number); found != requests_.end()) {
    found->second->DetachJob();
    requests_.erase(found);
  }
}

void PageHost::ForgetDeferredBytes(const DeferredRequest& deferred) {
  deferred_bytes_ -= deferred.bytes;
  const auto of_context = deferred_bytes_of_context_.find(deferred.context_id);
  if (of_context != deferred_bytes_of_context_.end()) {
    of_context->second -= deferred.bytes;
    if (of_context->second == 0) {
      deferred_bytes_of_context_.erase(of_context);
    }
  }
}

void PageHost::SendDeferredRequests(const std::set<uint64_t>* ids) {
  std::vector<uint64_t> numbers;
  for (const auto& [number, deferred] : deferred_requests_) {
    if (!ids || ids->contains(deferred.context_id)) {
      numbers.push_back(number);
    }
  }
  for (const uint64_t number : numbers) {
    SendDeferredRequest(number);
  }
}

void PageHost::SendRedirect(uint64_t number,
                            const GURL& new_url,
                            bool insecure_scheme_was_upgraded) {
  PageRedirect redirect;
  redirect.number = number;
  redirect.insecure_scheme_was_upgraded = insecure_scheme_was_upgraded;
  redirect.new_url = new_url.spec();
  channel_->Send(EncodeRedirect(redirect));
}

void PageHost::OnFollowRedirect(uint64_t number) {
  const auto found = requests_.find(number);
  if (found == requests_.end()) {
    // The request may have ended since the Page took its redirect, by its
    // timer or as its context went.
    if (number > last_request_number_) {
      Refuse(base::StrCat({"a follow of request ", base::NumberToString(number),
                           "'s redirect, which the Page has not asked for"}));
    }
    return;
  }
  if (!found->second->TakeHeldRedirect()) {
    Refuse(base::StrCat({"a follow of request ", base::NumberToString(number),
                         "'s redirect, when none waits"}));
    return;
  }
  found->second->LetRedirectGo();
}

void PageHost::OnCancel(uint64_t number) {
  // A traversal that the library answered with a restore, which the Page let
  // go before it came, has ended, and the Page lets the document go.
  for (auto& [window, scope] : windows_) {
    if (!scope.pending_restore || scope.pending_restore->number != number) {
      continue;
    }
    const auto stored = stored_documents_.find(scope.pending_restore->document);
    scope.pending_restore.reset();
    if (stored != stored_documents_.end()) {
      PushNavigated(window, stored->second.context.url.spec(), 0,
                    net::ERR_ABORTED);
    }
    return;
  }
  // fetchLater()'s request, whose signal aborted before it went, of which the
  // Page expects no end.
  if (const auto deferred = deferred_requests_.find(number);
      deferred != deferred_requests_.end()) {
    ForgetDeferredBytes(deferred->second);
    deferred_requests_.erase(deferred);
    return;
  }
  // A navigation that the Page let go after its response came, before it
  // made a document of it, as when another takes its place, has ended too.
  if (const auto pending = navigation_responses_.find(number);
      pending != navigation_responses_.end()) {
    PushNavigated(pending->second.window, pending->second.url.spec(), 0,
                  net::ERR_ABORTED);
    navigation_responses_.erase(pending);
  }
  // So has a frame's, whose response the Page made no document of.
  frame_navigation_responses_.erase(number);
  const auto found = requests_.find(number);
  if (found == requests_.end()) {
    // The request may have ended since the Page let it go.
    if (number > last_request_number_) {
      Refuse(base::StrCat({"a cancel of request ", base::NumberToString(number),
                           ", which the Page has not asked for"}));
    }
    return;
  }
  // A navigation that the Page let go before its response, as when another
  // takes its place, has ended, and so has one whose response is held back
  // while it is sniffed, as one that the Page let go after its response came.
  if (found->second->is_top_level_navigation()) {
    const uint64_t window = found->second->window();
    if (!found->second->started()) {
      PushNavigated(window, found->second->first_url().possibly_invalid_spec(),
                    0, net::ERR_ABORTED);
    } else if (const RequestEvent* const held =
                   found->second->held_response()) {
      PushNavigated(window, held->url, 0, net::ERR_ABORTED);
    }
  }
  // A navigation that keeps its document has told the Page that it ended
  // already, and its download goes on without the frame, as Chrome's
  // download manager takes it over, so the cancel changes nothing.
  if (found->second->keeps_document()) {
    return;
  }
  // Its job reads what has come of the body before it ends, as Chrome's
  // network service, whose URLLoader reads on into the body's pipe from the
  // moment the response starts, has read it when the renderer lets the
  // URLLoader go: a body that has all come reaches the HTTP cache whole, and
  // one that is still coming is cut off
  // (RunningRequest::AbandonAfterReading()).
  Request& request = *found->second;
  std::optional<RestOfBody> rest = request.AbandonAfterReading();
  // URLLoader has told the renderer of the whole body, and of its completion,
  // by then too. So the request ends as it would have, had its job read that
  // far before the cancel came: the Page gets the rest of the body, which its
  // entry counts, and an end with what the request took. A navigation's entry
  // waits for no end, and a response that sniffing or ORB still holds back
  // ends with the cancel.
  if (rest && request.started() && !request.is_navigation() &&
      !request.sniffing() && !request.orb_sniffing() &&
      !request.orb_blocked()) {
    if (!rest->bytes.empty()) {
      channel_->Send(EncodeResponseBody(number, rest->bytes));
    }
    request.OnTotals(rest->totals);
    OnRequestFinished(request, net::OK);
    return;
  }
  requests_.erase(found);
  PageResponseEnded ended;
  ended.number = number;
  ended.net_error = net::ERR_ABORTED;
  channel_->Send(EncodeResponseEnded(ended));
}

void PageHost::OnCredit(const PageCredit& credit) {
  const auto found = requests_.find(credit.number);
  if (found == requests_.end()) {
    // The request may have ended since the Page took those bytes.
    if (credit.number > last_request_number_) {
      Refuse(base::StrCat({"credit for request ",
                           base::NumberToString(credit.number),
                           ", which the Page has not asked for"}));
    }
    return;
  }
  Request& request = *found->second;
  // What waits to go is not the Page's to give credit for.
  if (uint64_t{credit.bytes} + request.credit() + request.held_size() >
      kBodyWindow) {
    Refuse(base::StrCat({"credit for more of request ",
                         base::NumberToString(credit.number),
                         " than the library sent"}));
    return;
  }
  request.AddCredit(credit.bytes);
  request.ReadIfCredited();
}

void PageHost::OnUploadProgressTaken(uint64_t number) {
  const auto found = requests_.find(number);
  if (found == requests_.end()) {
    // The request may have ended since the Page took it.
    if (number > last_request_number_) {
      Refuse(base::StrCat({"upload progress taken of request ",
                           base::NumberToString(number),
                           ", which the Page has not asked for"}));
    }
    return;
  }
  if (!found->second->reports_upload()) {
    Refuse(
        base::StrCat({"upload progress taken of request ",
                      base::NumberToString(number), ", which reports none"}));
    return;
  }
  found->second->TakeUploadProgress();
}

PageHost::Request* PageHost::RequestWithBodyStream(uint64_t number,
                                                   std::string_view what) {
  const auto found = requests_.find(number);
  if (found == requests_.end()) {
    // The request may have ended since the Page sent this.
    if (number > last_request_number_) {
      Refuse(base::StrCat({what, " of request ", base::NumberToString(number),
                           ", which the Page has not asked for"}));
    }
    return nullptr;
  }
  Request& request = *found->second;
  if (!request.streams_body() || request.page_ended_body()) {
    Refuse(base::StrCat({what, " of request ", base::NumberToString(number),
                         ", whose body does not stream or has ended"}));
    return nullptr;
  }
  return &request;
}

void PageHost::OnRequestBodyPart(const PageRequestBodyPart& part) {
  Request* const request =
      RequestWithBodyStream(part.number, "a part of the body");
  if (!request) {
    return;
  }
  if (!request->BodyPartFits(part.bytes.size())) {
    Refuse(base::StrCat({"more of the body of request ",
                         base::NumberToString(part.number),
                         " than the library gave credit for"}));
    return;
  }
  request->AddBodyPart(part.bytes);
}

void PageHost::OnRequestBodyEnded(const PageRequestBodyEnded& ended) {
  if (Request* const request =
          RequestWithBodyStream(ended.number, "the end of the body")) {
    request->EndBody(ended.errored);
  }
}

void PageHost::OnResponseStarted(Request& request, RequestEvent event) {
  request.set_started();
  request.set_response_url(GURL(event.url));
  // NavigationURLLoaderImpl::OnReceiveResponse(): a 304 aborts the
  // navigation, before anything decides whether it is a download, and the
  // browser cancels its loader; one that the network service sniffs reaches
  // the browser once sniffing ends (FinishSniffing()).
  if (request.is_navigation() && event.status == 304 &&
      !ShouldSniffContent(event, MimeTypeOf(event))) {
    AbortNotModifiedNavigation(request, event);
    return;
  }
  // A download warns before anything checks it, a 204's or a 205's too, which
  // makes no document either way; one that the network service sniffs, once
  // it has (FinishSniffing()).
  if (request.is_navigation() && IsDownload(event)) {
    WarnIfDownloadWithheld(request);
  }
  // NavigationRequest::OnResponseStarted() checks CSP Embedded Enforcement
  // first, before it decides whether the response makes a document, as a
  // 204, a 205, a download or an object's fallback content does not: now, or
  // for one that waits for the network service to sniff it, once it has.
  if (request.is_navigation() &&
      (!MakesDocument(event) ||
       !ShouldSniffContent(event, MimeTypeOf(event))) &&
      BlocksNavigationByEmbeddedEnforcement(request, event)) {
    return;
  }
  // A download whose status is not a success fails, an object's too, before
  // the object's fallback content would drain its body, as
  // NavigationRequest::OnResponseStarted() asks IsFailedDownload() first.
  if (request.is_navigation() && !MakesDocument(event)) {
    if (!IsSuccessfulStatus(event.status)) {
      FailDownload(request, event, MimeTypeOf(event));
      return;
    }
    SendAgentClusterRequest(request, event);
    // Once CheckContentSecurityPolicy() has passed the response, as for one
    // that makes a document.
    if (!BlocksNavigationResponseByCsp(request, event)) {
      DropNavigation(request, event);
    }
    return;
  }
  // One whose type the network service sniffs is decided once it has.
  if (RendersObjectFallback(request, event) &&
      !ShouldSniffContent(event, MimeTypeOf(event))) {
    SendAgentClusterRequest(request, event);
    if (!BlocksNavigationResponseByCsp(request, event)) {
      DrainForFallback(request);
    }
    return;
  }
  // URLLoader::OnResponseStarted(): Opaque Response Blocking holds a
  // renderer's request of mode no-cors, after the CORS and CORP checks and
  // before the MIME type is sniffed, to its response's head, and then to the
  // start of its body.
  if (request.checks().no_cors && !request.is_navigation()) {
    using Decision = network::orb::ResponseAnalyzer::Decision;
    const scoped_refptr<net::HttpResponseHeaders> headers = OrbHeadersOf(event);
    const Decision decision = request.StartOrb().Init(
        GURL(event.url), request.document_origin(),
        /*no_cors=*/true, request.checks().empty_destination, *headers,
        network::orb::ContentLengthOf(*headers));
    if (decision == Decision::kBlock) {
      BlockForOrb(request, std::move(event), /*finished=*/false);
      return;
    }
    if (decision == Decision::kSniffMore) {
      request.HoldForOrbSniffing(std::move(event));
      request.ReadIfCredited();
      return;
    }
    request.EndOrb();
  }
  if (request.is_navigation() || request.checks().sniffs) {
    if (std::string mime_type = MimeTypeOf(event);
        ShouldSniffContent(event, mime_type)) {
      request.HoldForSniffing(std::move(event), std::move(mime_type));
      request.ReadIfCredited();
      return;
    }
  }
  StartResponse(request, event);
}

void PageHost::DrainForFallback(Request& request) {
  // No response reaches the Page, which has no record of one to make a
  // document of, and its body stays here.
  frame_navigation_responses_.erase(request.number());
  request.set_drains_for_fallback();
  request.ReadIfCredited();
}

bool PageHost::RendersObjectFallback(const Request& request,
                                     const RequestEvent& event) const {
  // NavigationRequest::ShouldRenderFallbackContentForResponse(): an object's
  // response whose status is not a success makes no document: its body drains
  // and the object shows its fallback content, but for one that would be a
  // download, which fails first (FailDownload()) and shows the
  // fallback content with no body read.
  const auto frame = frame_navigation_responses_.find(request.number());
  return frame != frame_navigation_responses_.end() &&
         frame->second.kind == PageRequestKind::kObject &&
         !IsSuccessfulStatus(event.status);
}

void PageHost::SendAgentClusterRequest(Request& request,
                                       const RequestEvent& event,
                                       bool refused_after_frame_host_picked) {
  if (!request.is_navigation() || !request.TakeAgentClusterRequest() ||
      !channel_) {
    return;
  }
  PageAgentClusterRequest sent;
  sent.navigation = request.number();
  sent.requested = OriginAgentClusterOf(event.headers);
  sent.refused_after_frame_host_picked = refused_after_frame_host_picked;
  sent.url = event.url;
  channel_->Send(EncodeAgentClusterRequest(sent));
  SendViolations(request.TakeHeldViolations());
}

void PageHost::DropNavigation(Request& request, const RequestEvent& event) {
  // NavigationRequest::OnResponseStarted() drops a navigation whose response
  // is no document, and the Page keeps its document. A download goes on
  // without it, but for a frame whose sandbox withholds downloads, as
  // ComputeDownloadPolicy() disallows it from the frame policy: the request
  // ends.
  request.set_keeps_document();
  if (request.is_top_level_navigation()) {
    PushNavigated(request.window(), event.url, event.status, net::ERR_ABORTED);
  }
  frame_navigation_responses_.erase(request.number());
  // The Page's frame lets its navigation go.
  if (channel_) {
    PageResponseEnded ended;
    ended.number = request.number();
    ended.net_error = net::ERR_ABORTED;
    channel_->Send(EncodeResponseEnded(ended));
  }
  request.ReadIfCredited();
  // A 204 or a 205 is no download, nor is a 304, which
  // AbortNotModifiedNavigation() drops before anything decides that.
  if (request.checks().downloads_withheld && event.status != 204 &&
      event.status != 205 && event.status != 304) {
    // The body reads on, as the network service's URLLoader fills its pipe,
    // until the browser's cancel reaches it.
    AbandonFromLaterTask(request.number());
  }
}

void PageHost::FailDownload(Request& request,
                            const RequestEvent& event,
                            std::string_view mime_type) {
  // An object's fallback content gets no frame host, and nothing checks it
  // for one.
  const bool rendered = !RendersObjectFallback(request, event);
  // A frame's MHTML archive, as an MHTML document is never framed into
  // another, then EnforceCOEP() and CheckResponseAdherenceToCoep(), before
  // the frame host is picked.
  if (const auto frame = frame_navigation_responses_.find(request.number());
      rendered && frame != frame_navigation_responses_.end() &&
      (MustDownloadMimeType(mime_type) ||
       BlocksFrameNavigation(
           request, event,
           FrameEmbedderPolicyOf(frame->second.parent, event)))) {
    SendAgentClusterRequest(request, event);
    BlockFrameNavigation(request, net::ERR_BLOCKED_BY_RESPONSE);
    return;
  }
  SendAgentClusterRequest(request, event,
                          /*refused_after_frame_host_picked=*/rendered);
  FailDownloadNavigation(request, event);
}

void PageHost::FailDownloadNavigation(Request& request,
                                      const RequestEvent& event) {
  // NavigationRequest::OnResponseStarted(): IsFailedDownload(), a download
  // whose status is not a success, as the loader decided it before a sandbox
  // could withhold it, goes to OnRequestFailedInternal() with
  // ERR_INVALID_RESPONSE, for Chrome's error page, and never to the download
  // manager. The Page hears it as a navigation that failed before its
  // response: a frame commits Chrome's error page, whose entry asks for it
  // again, and the top-level frame keeps its document, where Chrome shows its
  // error page.
  request.set_keeps_document();
  if (const auto frame = frame_navigation_responses_.find(request.number());
      frame != frame_navigation_responses_.end()) {
    KeepFailedFrameNavigation(request, frame->second);
    DeferToErrorPage(frame->second);
    frame_navigation_responses_.erase(frame);
  }
  if (request.is_top_level_navigation()) {
    PushNavigated(request.window(), event.url, event.status,
                  net::ERR_INVALID_RESPONSE);
  }
  if (channel_) {
    PageResponseEnded ended;
    ended.number = request.number();
    ended.net_error = net::ERR_INVALID_RESPONSE;
    channel_->Send(EncodeResponseEnded(ended));
  }
  // The NavigationRequest goes with its loader, whose cancel reaches the
  // network service from a later task.
  request.ReadIfCredited();
  AbandonFromLaterTask(request.number());
}

void PageHost::AbortNotModifiedNavigation(Request& request,
                                          const RequestEvent& event) {
  DropNavigation(request, event);
  AbandonFromLaterTask(request.number());
}

void PageHost::AbandonFromLaterTask(uint64_t number) {
  base::SingleThreadTaskRunner::GetCurrentDefault()->PostTask(
      FROM_HERE, base::BindOnce(
                     [](base::WeakPtr<PageHost> host, uint64_t number) {
                       if (!host) {
                         return;
                       }
                       if (const auto found = host->requests_.find(number);
                           found != host->requests_.end()) {
                         found->second->AbandonAfterReading();
                         host->requests_.erase(found);
                       }
                     },
                     weak_factory_.GetWeakPtr(), number));
}

void PageHost::FinishSniffing(Request& request) {
  Request::Sniffing sniffing = request.TakeSniffing();
  if (request.is_navigation() && sniffing.response.status == 304) {
    request.AddCredit(static_cast<uint32_t>(sniffing.body.size()));
    AbortNotModifiedNavigation(request, sniffing.response);
    return;
  }
  // An attachment, or a sniffed type that Chrome does not show, such as
  // application/octet-stream for text/plain that holds binary bytes, or
  // MHTML, makes it a download, as download_utils::IsDownload() decides from
  // the type that the network service sniffed. Any other sniffed type reaches
  // the Page as the response's own, which its document takes.
  const bool download =
      request.is_navigation() && (IsAttachment(sniffing.response) ||
                                  MustDownloadMimeType(sniffing.sniffed) ||
                                  !IsSupportedMimeType(sniffing.sniffed));
  // As in OnResponseStarted(), once the response reaches the browser.
  if (download) {
    WarnIfDownloadWithheld(request);
  }
  if (request.is_navigation() &&
      BlocksNavigationByEmbeddedEnforcement(request, sniffing.response)) {
    request.AddCredit(static_cast<uint32_t>(sniffing.body.size()));
    return;
  }
  if (download) {
    // The Page never gets what was read.
    request.AddCredit(static_cast<uint32_t>(sniffing.body.size()));
    if (!IsSuccessfulStatus(sniffing.response.status)) {
      FailDownload(request, sniffing.response, sniffing.sniffed);
      return;
    }
    SendAgentClusterRequest(request, sniffing.response);
    if (!BlocksNavigationResponseByCsp(request, sniffing.response)) {
      DropNavigation(request, sniffing.response);
    }
    return;
  }
  if (RendersObjectFallback(request, sniffing.response)) {
    request.AddCredit(static_cast<uint32_t>(sniffing.body.size()));
    SendAgentClusterRequest(request, sniffing.response);
    if (!BlocksNavigationResponseByCsp(request, sniffing.response)) {
      DrainForFallback(request);
    }
    return;
  }
  if (!StartResponse(request, sniffing.response, sniffing.response.headers,
                     sniffing.sniffed) ||
      sniffing.body.empty()) {
    return;
  }
  // A navigation's piece waits, as in OnBodyRead(), for what the read that
  // StartResponse() asked for gives at once.
  if (request.is_navigation()) {
    request.HoldPiece(base::as_byte_span(sniffing.body));
    request.ReadIfCredited();
  } else if (channel_) {
    channel_->Send(EncodeResponseBody(request.number(), sniffing.body));
  }
}

void PageHost::FinishOrbSniffing(
    Request& request,
    network::orb::ResponseAnalyzer::Decision decision,
    bool finished) {
  Request::OrbSniffing sniffing = request.TakeOrbSniffing();
  if (decision == network::orb::ResponseAnalyzer::Decision::kBlock) {
    BlockForOrb(request, std::move(sniffing.response), finished);
    return;
  }
  request.EndOrb();
  // URLLoader sends the response once neither ORB nor the MIME type's
  // sniffing needs more of the body, so one that ORB allows waits on for the
  // MIME type's, which goes on from what ORB has read.
  if (request.checks().sniffs) {
    if (std::string mime_type = MimeTypeOf(sniffing.response);
        ShouldSniffContent(sniffing.response, mime_type)) {
      request.HoldForSniffing(std::move(sniffing.response),
                              std::move(mime_type));
      if (request.Sniff(base::as_byte_span(sniffing.body), finished)) {
        FinishSniffing(request);
      } else {
        request.ReadIfCredited();
      }
      return;
    }
  }
  if (StartResponse(request, sniffing.response) && channel_ &&
      !sniffing.body.empty()) {
    channel_->Send(EncodeResponseBody(request.number(), sniffing.body));
  }
}

void PageHost::BlockForOrb(Request& request,
                           RequestEvent response,
                           bool finished) {
  // Chrome 157's ORB v0.1: an empty response for an empty destination, and
  // ERR_BLOCKED_BY_ORB for any other.
  const bool empty_response =
      request.orb()->ShouldHandleBlockedResponseAs() ==
      network::orb::ResponseAnalyzer::BlockedResponseHandling::kEmptyResponse;
  request.EndOrb();
  request.set_orb_blocked();
  // orb::SanitizeBlockedResponseHeaders(): no header lines, and no length,
  // so Blink's check of Timing-Allow-Origin fails, but the head keeps what
  // URLLoader parsed of them, its Unencoded-Digest.
  const std::string parsed_lines = std::exchange(response.headers, {});
  request.FailTimingAllowOrigin();
  if (empty_response) {
    StartResponse(request, response, parsed_lines);
  }
  // CompleteBlockedResponse(): it ends now, with none of its body.
  if (channel_) {
    PageResponseEnded ended;
    ended.number = request.number();
    ended.net_error = empty_response ? net::OK : net::ERR_BLOCKED_BY_ORB;
    ended.completion_time = Microseconds(base::TimeTicks::Now());
    channel_->Send(EncodeResponseEnded(ended));
  }
  if (finished) {
    return;
  }
  // The request has ended for the Page, which cancels it no more. It closes
  // its connection, so that nothing more of the response comes over it, and
  // goes, from a later task, as this runs within one of its events.
  const auto found = requests_.find(request.number());
  if (found == requests_.end()) {
    return;
  }
  std::unique_ptr<Request> blocked = std::move(found->second);
  requests_.erase(found);
  base::SingleThreadTaskRunner::GetCurrentDefault()->PostTask(
      FROM_HERE, base::BindOnce(
                     [](std::unique_ptr<Request> blocked) {
                       blocked->AbortAndCloseConnection();
                     },
                     std::move(blocked)));
}

bool PageHost::BlocksFrameNavigation(const Request& request,
                                     const RequestEvent& event,
                                     const CrossOriginEmbedderPolicy& coep) {
  const FetchChecks& checks = request.response_checks().checks();
  if (!checks.parent_embedder_policy) {
    return false;
  }
  // NavigationRequest::OnResponseStarted(), once the response is known to
  // make a document: EnforceCOEP(), and then
  // CheckResponseAdherenceToCoep(), which under a parent whose embedder policy
  // is compatible with cross-origin isolation needs the frame's to be too,
  // with kCoepFrameResourceNeedsCoepHeader.
  return request.response_checks().BlockedByParentResourcePolicy(event) ||
         (CompatibleWithCrossOriginIsolated(
              checks.parent_embedder_policy->value) &&
          !CompatibleWithCrossOriginIsolated(coep.value));
}

std::vector<url::Origin> PageHost::AncestorOrigins(uint64_t parent) const {
  std::vector<const Context*> chain;
  for (uint64_t ancestor = parent; ancestor != kNoDocument;
       ancestor = contexts_.at(ancestor).parent) {
    chain.push_back(&contexts_.at(ancestor));
  }
  // A frame takes its parent's active sandbox flags, so each document under
  // one whose response sandboxes its origin commits opaque too.
  std::vector<url::Origin> origins(chain.size());
  bool sandboxed = false;
  for (size_t i = chain.size(); i-- > 0;) {
    sandboxed = sandboxed || chain[i]->response_sandboxed_origin;
    origins[i] =
        sandboxed ? chain[i]->origin.DeriveNewOpaqueOrigin() : chain[i]->origin;
  }
  return origins;
}

bool PageHost::InheritsResponseSandbox(uint64_t document) const {
  for (uint64_t id = document; id != kNoDocument;
       id = contexts_.at(id).parent) {
    if (contexts_.at(id).response_sandboxed_origin) {
      return true;
    }
  }
  return false;
}

// static
bool PageHost::ContextSandboxesOrigin(const Context& context) {
  return context.sandboxed_origin || context.response_sandboxed_origin;
}

// static
bool PageHost::ContextWithholdsDownloads(const Context& context) {
  return context.downloads_sandboxed ||
         std::ranges::any_of(
             context.policy_container->data,
             [](const network::ContentSecurityPolicy& policy) {
               return (policy.sandbox & SandboxFlags::kDownloads) !=
                      SandboxFlags::kNone;
             });
}

bool PageHost::BrowserDocumentLives(uint64_t document) const {
  const auto counts_as = [document](uint64_t id, const Context& context) {
    return context.replaced_first.value_or(id) == document;
  };
  return std::ranges::any_of(contexts_,
                             [&](const auto& entry) {
                               return counts_as(entry.first, entry.second);
                             }) ||
         std::ranges::any_of(stored_documents_, [&](const auto& entry) {
           return counts_as(entry.first, entry.second.context);
         });
}

void PageHost::PushConsoleError(std::string message) {
  PageEvent event;
  event.type = MITTO_PAGE_EVENT_CONSOLE;
  event.level = static_cast<int32_t>(ConsoleLevel::kError);
  event.message = std::move(message);
  PushReport(std::move(event));
}

void PageHost::PushDeferredConsole(std::vector<std::string> messages) {
  for (std::string& message : messages) {
    PushConsoleError(std::move(message));
  }
}

void PageHost::WarnIfDownloadWithheld(const Request& request) {
  // NavigationRequest::OnResponseStarted() calls
  // RecordDownloadUseCountersPrePolicyCheck() for every response that the
  // loader decided is a download, a failed one too, before CSP Embedded
  // Enforcement, the MHTML and embedder policy checks and the parent's
  // frame-src check of the response, which may refuse it after.
  if (request.checks().downloads_withheld) {
    WarnOfDownloadInSandbox(request.window());
  }
}

void PageHost::WarnOfDownloadInSandbox(uint64_t window) {
  // NavigationRequest records kDownloadInSandbox for a download that the
  // sandbox withholds, and its page's use counters warn of a feature the
  // first time in the page's life, which goes on in the back/forward cache.
  for (auto& [id, context] : contexts_) {
    if (context.parent != kNoDocument || context.is_worker ||
        context.window != window) {
      continue;
    }
    if (!context.warned_download_in_sandbox) {
      context.warned_download_in_sandbox = true;
      PageEvent event;
      event.type = MITTO_PAGE_EVENT_CONSOLE;
      event.level = static_cast<int32_t>(ConsoleLevel::kWarning);
      event.message = std::string(kDownloadInSandbox);
      PushReport(std::move(event));
    }
    return;
  }
}

void PageHost::BlockFrameNavigation(Request& request, int net_error) {
  // OnRequestFailedInternal() with ERR_BLOCKED_BY_RESPONSE or
  // ERR_BLOCKED_BY_CSP: the request goes,
  // and the frame commits Chrome's error page, which the Page makes once it
  // hears that the navigation ended so. The Page has heard the end then, so
  // nothing more of the request reaches it, and the Request goes from a later
  // task, as this runs within its own event.
  if (const auto frame = frame_navigation_responses_.find(request.number());
      frame != frame_navigation_responses_.end()) {
    KeepFailedFrameNavigation(request, frame->second);
    DeferToErrorPage(frame->second);
    frame_navigation_responses_.erase(frame);
  }
  request.set_keeps_document();
  if (channel_) {
    PageResponseEnded ended;
    ended.number = request.number();
    ended.net_error = net_error;
    channel_->Send(EncodeResponseEnded(ended));
  }
  base::SingleThreadTaskRunner::GetCurrentDefault()->PostTask(
      FROM_HERE, base::BindOnce(
                     [](base::WeakPtr<PageHost> host, uint64_t number) {
                       if (host) {
                         host->requests_.erase(number);
                       }
                     },
                     weak_factory_.GetWeakPtr(), request.number()));
}

bool PageHost::BlocksNavigationByEmbeddedEnforcement(
    Request& request,
    const RequestEvent& event) {
  const auto frame = frame_navigation_responses_.find(request.number());
  if (frame == frame_navigation_responses_.end() ||
      !frame->second.required_csp) {
    return false;
  }
  const GURL url(event.url);
  std::vector<network::ContentSecurityPolicy> response_policies;
  network::AddContentSecurityPolicyFromHeaders(event.headers, url,
                                               response_policies);
  EmbeddedEnforcementCheck check = CheckCSPEmbeddedEnforcement(
      *std::move(frame->second.required_csp),
      LastCommittedOriginOf(frame->second.parent), url, request.first_url(),
      network::ParseAllowCSPFromHeader(
          HeaderValue(event.headers, "Allow-CSP-From")),
      response_policies);
  // What it defers goes to the console of the document that commits, the
  // error page's too.
  frame->second.console_errors = std::move(check.deferred_console);
  if (check.blocked) {
    BlockFrameNavigation(request, net::ERR_BLOCKED_BY_CSP);
    return true;
  }
  frame->second.required_csp = std::move(check.required_csp);
  frame->second.blanket = check.blanket;
  return false;
}

bool PageHost::BlocksNavigationResponseByCsp(Request& request,
                                             const RequestEvent& event) {
  const std::optional<NavigationCsp>& csp = request.checks().navigation_csp;
  if (!csp || !csp->parent) {
    return false;
  }
  NavigationCspCheck check = CheckNavigationCsp(
      *csp, GURL(event.url), request.first_url(),
      /*has_followed_redirect=*/event.redirected,
      /*url_upgraded_after_redirect=*/false, /*is_response_check=*/true);
  // The Page hears the agent cluster request before the violations, as
  // CheckForIsolationOptIn() comes before this check: those of a response
  // that it allows, of report-only policies, wait for it, which the Session
  // sends once it knows whether it refuses the response.
  if (check.result == NavigationCspResult::kAllowed) {
    if (request.is_navigation() && !request.agent_cluster_request_sent()) {
      request.HoldViolations(std::move(check.violations));
    } else {
      SendViolations(std::move(check.violations));
    }
    return false;
  }
  // NavigationRequest::SelectFrameHostForOnResponseStarted() checks it after
  // it picked the frame host, for a response that it renders. One that makes
  // no document, for which none is picked, has told the Page already.
  SendAgentClusterRequest(request, event,
                          /*refused_after_frame_host_picked=*/true);
  SendViolations(std::move(check.violations));
  BlockFrameNavigation(request, NetErrorOf(check.result));
  return true;
}

NavigationCspDocument PageHost::NavigationCspDocumentOf(uint64_t id) const {
  const Context& context = contexts_.at(id);
  NavigationCspDocument document;
  document.document = id;
  document.origin = LastCommittedOriginOf(id);
  document.policies = context.policy_container->data;
  return document;
}

url::Origin PageHost::LastCommittedOriginOf(uint64_t id) const {
  // As AncestorOrigins() has it.
  const Context& context = contexts_.at(id);
  return InheritsResponseSandbox(id) ? context.origin.DeriveNewOpaqueOrigin()
                                     : context.origin;
}

std::optional<network::ContentSecurityPolicy> PageHost::SetUpRequiredCsp(
    uint64_t frame_document,
    uint64_t parent,
    const GURL& url,
    bool tells_parent) {
  const std::optional<network::ContentSecurityPolicy>& parent_required =
      contexts_.at(parent).required_csp;
  RequiredCspSetup setup = SetupCSPEmbeddedEnforcement(
      contexts_.at(frame_document).frame_csp_attribute,
      parent_required ? &*parent_required : nullptr, url);
  if (tells_parent && !setup.console_error.empty()) {
    PushConsoleError(std::move(setup.console_error));
  }
  return std::move(setup.required_csp);
}

void PageHost::SendViolations(std::vector<NavigationCspViolation> violations) {
  // A string of the violation that is not UTF-8, such as a header value's,
  // reaches Blink as none, as mojo's String::FromUtf8() makes it, which takes
  // a noncharacter as any other character.
  const auto text = [](std::string& value) {
    return base::IsStringUTF8AllowingNoncharacters(value) ? std::move(value)
                                                          : std::string();
  };
  for (NavigationCspViolation& found : violations) {
    // A document that has gone, or that the back/forward cache keeps, hears
    // nothing, as RenderFrameHostCSPContext reports to no frame then.
    if (!channel_ || !contexts_.contains(found.document)) {
      continue;
    }
    network::CSPViolation& violation = found.violation;
    PageViolation sent;
    sent.document = found.document;
    sent.report_only =
        violation.type == network::ContentSecurityPolicyType::kReport;
    sent.directive = text(violation.directive);
    sent.effective_directive = text(violation.effective_directive);
    sent.console_message = text(violation.console_message);
    sent.blocked_url = violation.blocked_url.is_valid()
                           ? violation.blocked_url.spec()
                           : std::string();
    sent.header = text(violation.header);
    sent.source_url = text(violation.source_location.url);
    sent.source_line = violation.source_location.line;
    sent.source_column = violation.source_location.column;
    if (ViolationFits(sent)) {
      channel_->Send(EncodeViolation(sent));
    }
  }
}

std::optional<PageMixedContent> PageHost::FrameMixedContentOf(
    uint64_t document,
    uint64_t parent,
    uint64_t navigation,
    const std::string& source_url,
    uint32_t source_line,
    uint32_t source_column) const {
  // MixedContentChecker::InWhichFrameIsContentMixed(): the root first, then
  // the parent.
  const uint64_t root = TopDocumentOf(parent);
  PageMixedContent found;
  if (RestrictsMixedContent(LastCommittedOriginOf(root))) {
    found.mixed_content_document = root;
  } else if (RestrictsMixedContent(LastCommittedOriginOf(parent))) {
    found.mixed_content_document = parent;
  } else {
    return std::nullopt;
  }
  found.document = document;
  found.navigation = navigation;
  // UpdateRendererOnMixedContentFound(): where the navigation started, which
  // may be in another process, goes only to a frame of its origin.
  if (LastCommittedOriginOf(document).IsSameOriginWith(GURL(source_url))) {
    found.source_url = source_url;
    found.source_line = source_line;
    found.source_column = source_column;
  }
  return found;
}

bool PageHost::BlocksMixedContentNavigation(
    const std::optional<PageMixedContent>& frame,
    const GURL& url) {
  std::optional<PageMixedContent> found =
      MixedContentOfNavigation(frame, url, url, /*for_redirect=*/false);
  const bool blocked = found && !found->allowed;
  SendMixedContent(std::move(found));
  return blocked;
}

void PageHost::SendMixedContent(std::optional<PageMixedContent> found) {
  if (!found) {
    return;
  }
  // UpdateRendererOnMixedContentFound() tells the frame's current document:
  // one that a javascript: URL's result replaced since the navigation began
  // gives it its place, and one that has gone, or that the back/forward cache
  // keeps, hears nothing.
  if (const auto frame = frame_navigation_responses_.find(found->navigation);
      frame != frame_navigation_responses_.end()) {
    found->document = frame->second.target;
  }
  if (!channel_ || !contexts_.contains(found->document) ||
      !contexts_.contains(found->mixed_content_document)) {
    return;
  }
  // The mixed content frame's GetLastCommittedURL() as the check runs, which
  // the frame's document names it by where it shares its process, and its
  // origin otherwise.
  found->mixed_content_document_url =
      contexts_.at(found->mixed_content_document).LastCommittedUrl().spec();
  if (MixedContentFits(*found)) {
    channel_->Send(EncodeMixedContentFound(*found));
  }
}

void PageHost::OnPolicyAdded(uint64_t document, const std::string& content) {
  // HttpEquiv::ProcessHttpEquivContentSecurityPolicy(): an enforced policy of
  // a meta element, 'self' being the document's origin or, for an opaque one,
  // the origin it was made from, as the Page parses it, which
  // PolicyContainerHost::AddContentSecurityPolicies() appends to the
  // document's, and so to those that a keepalive request of it reads.
  Context& context = contexts_.at(document);
  std::ranges::move(
      network::ParseContentSecurityPolicies(
          content, network::ContentSecurityPolicyType::kEnforce,
          network::ContentSecurityPolicySource::kMeta,
          context.origin.GetTupleOrPrecursorTupleIfOpaque().GetURL()),
      std::back_inserter(context.policy_container->data));
}

bool PageHost::StartResponse(Request& request, const RequestEvent& event) {
  return StartResponse(request, event, event.headers);
}

bool PageHost::StartResponse(Request& request,
                             const RequestEvent& event,
                             std::string_view parsed_lines,
                             std::string_view sniffed_mime_type) {
  // What Chrome's browser makes of a top-level navigation's COOP and COEP.
  std::optional<TopLevelDocumentPolicies> policies;
  if (request.is_top_level_navigation()) {
    const GURL url(event.url);
    const PolicyHeaders headers = PolicyHeadersOf(event.headers);
    policies = TopLevelDocumentPoliciesOf(url, headers);
    const NavigationDocumentIsolationPolicy dip =
        NavigationDocumentIsolationPolicyOf(url, headers);
    // The document that the Page makes of it, which it tells the library of,
    // and the caller hears of then.
    navigation_responses_[request.number()] = {
        .url = url,
        .status = event.status,
        .coep = policies->coep,
        .coop = policies->coop.value,
        .dip = dip.dip,
        .cross_origin_isolated = policies->cross_origin_isolated,
        .coop_ignored =
            request.coop_ignored() + (IgnoresCoop(url, headers) ? 1 : 0),
        .dip_ignored = dip.ignored,
        .fetch = request.navigation_fetch(),
        .referrer = event.referrer,
        .post = request.navigation_post(),
        .no_store = CacheControlContainsNoStore(
            HeaderField(event.headers, "cache-control")),
        .sandboxes_origin = SandboxesOrigin(event.headers),
        .window = request.window()};
    // The Content-Security-Policies that the network service parses from its
    // header lines, 'self' being the response's origin.
    NavigationResponse& response = navigation_responses_[request.number()];
    network::AddContentSecurityPolicyFromHeaders(event.headers, url,
                                                 response.policies);
    response.security_state =
        ClientSecurityStateOf(event, response.policies, /*under=*/nullptr);
  }
  // Where a frame's document, or a worker, that the Page makes of it comes
  // from. A frame's document has its response's embedder policy, as Chrome's
  // browser builds its policy container of it, and its isolation, which the
  // Page commits it with, as a top-level document does its agent cluster's: a
  // frame's is CrossOriginIsolatedCapability().
  std::optional<PageIsolation> isolation;
  if (policies) {
    isolation = IsolationOf(request.number(), policies->cross_origin_isolated,
                            policies->coep,
                            navigation_responses_.at(request.number()).dip);
    // The policy that the document commits with, and whether the response,
    // or one before it, takes its window into a browsing context group of its
    // own.
    isolation->opener_policy = ToPageOpenerPolicy(policies->coop.value);
    if (request.coop_status() && request.coop_status()->swap) {
      isolation->flags |= kIsolationCoopSwap;
    }
  }
  if (const auto frame = frame_navigation_responses_.find(request.number());
      frame != frame_navigation_responses_.end()) {
    const CrossOriginEmbedderPolicy coep =
        FrameEmbedderPolicyOf(frame->second.parent, event);
    if (BlocksFrameNavigation(request, event, coep)) {
      // NavigationRequest::OnResponseStarted(): EnforceCOEP() fails it after
      // CheckForIsolationOptIn(), before a frame host is picked.
      SendAgentClusterRequest(request, event);
      BlockFrameNavigation(request, net::ERR_BLOCKED_BY_RESPONSE);
      return false;
    }
    // NavigationRequest::SelectFrameHostForOnResponseStarted():
    // CheckContentSecurityPolicy() of the response, after the embedder policy
    // and the frame host's pick, and before the throttles.
    if (BlocksNavigationResponseByCsp(request, event)) {
      return false;
    }
    // AncestorThrottle::WillProcessResponse(), after the embedder policy:
    // the response's frame-ancestors, then its X-Frame-Options, against the
    // origins that the frame's ancestors last committed. Chrome writes to the
    // consoles of the ancestor that fails and of the document that commits,
    // which are the page's here.
    FrameAncestorsCheck ancestors_check = CheckFrameAncestors(
        event.headers, GURL(event.url), event.redirected,
        AncestorOrigins(frame->second.parent),
        [this](std::string message) { PushConsoleError(std::move(message)); });
    if (ancestors_check.blocked) {
      std::ranges::move(ancestors_check.document_errors,
                        std::back_inserter(frame->second.console_errors));
      SendAgentClusterRequest(request, event,
                              /*refused_after_frame_host_picked=*/true);
      BlockFrameNavigation(request, net::ERR_BLOCKED_BY_RESPONSE);
      return false;
    }
    // After what CheckCSPEmbeddedEnforcement() deferred.
    std::ranges::move(ancestors_check.document_errors,
                      std::back_inserter(frame->second.console_errors));
    // NavigationPolicyContainerBuilder: a required policy that the response
    // lets the parent enforce goes before the response's own.
    if (frame->second.blanket) {
      frame->second.policies.push_back(*frame->second.required_csp);
    }
    std::vector<network::ContentSecurityPolicy> delivered;
    network::AddContentSecurityPolicyFromHeaders(event.headers, GURL(event.url),
                                                 delivered);
    frame->second.security_state = ClientSecurityStateOf(
        event, delivered, &contexts_.at(frame->second.parent).security_state);
    std::ranges::move(delivered, std::back_inserter(frame->second.policies));
    frame->second.url = GURL(event.url);
    // A redirect leaves nothing of a traversal's entry, as the Page makes its
    // document a new document sequence, also at the URL of the document that
    // it leaves, so it has history bases of its own.
    if (event.redirected && frame->second.traversal) {
      frame->second.history_bases = nullptr;
      frame->second.traversal_redirected = true;
    }
    frame->second.fetch = request.navigation_fetch();
    frame->second.referrer = event.referrer;
    frame->second.post = request.navigation_post();
    frame->second.coep = coep;
    // A frame's document takes its own response's document isolation policy,
    // never its parent's.
    const NavigationDocumentIsolationPolicy dip =
        NavigationDocumentIsolationPolicyOf(frame->second.url,
                                            PolicyHeadersOf(event.headers));
    frame->second.dip = dip.dip;
    frame->second.dip_ignored = dip.ignored;
    frame->second.cross_origin_isolated =
        AgentIsCrossOriginIsolated(frame->second.parent);
    // The Page ANDs the document's cross-origin-isolated feature. It cannot
    // see a response whose Content-Security-Policy sandboxes its origin, which
    // then has none, and hears not isolated for it, as for each document
    // under it. A document isolation policy isolates it whatever its
    // permissions policy says, in an agent cluster of the origin that it
    // commits, which for such a response is an opaque one that the Page would
    // not give it, so the Page hears not isolated by it either, and keeps the
    // document out of the agent cluster of its URL's origin that the policy
    // isolates.
    const bool response_sandboxes_origin =
        SandboxesOrigin(event.headers) ||
        (frame->second.blanket &&
         PolicySandboxesOrigin(
             frame->second.required_csp->header.header_value));
    frame->second.sandboxes_origin = response_sandboxes_origin;
    isolation = IsolationOf(
        request.number(),
        frame->second.cross_origin_isolated && !response_sandboxes_origin, coep,
        response_sandboxes_origin ? DocumentIsolationPolicy() : dip.dip);
  }
  if (const auto script = worker_scripts_.find(request.number());
      script != worker_scripts_.end()) {
    script->second.url = GURL(event.url);
    script->second.redirected = event.redirected;
    script->second.coep = EmbedderPolicyOf(PolicyHeadersOf(event.headers));
    std::vector<network::ContentSecurityPolicy> delivered;
    network::AddContentSecurityPolicyFromHeaders(event.headers,
                                                 script->second.url, delivered);
    const Context* const creator = FindContext(script->second.creator);
    const network::ClientSecurityState gone;
    script->second.security_state = ClientSecurityStateOf(
        event, delivered, creator ? &creator->security_state : &gone);
  }
  if (request.is_navigation()) {
    // Before anything else of the response, as for one that makes no
    // document.
    SendAgentClusterRequest(request, event);
    // What its document's headers declare, which its context keeps too.
    PagePermissionsPolicy policy;
    policy.navigation = request.number();
    policy.headers = ParsePermissionsPolicyHeaders(
        HeaderValue(event.headers, "Feature-Policy"),
        HeaderValue(event.headers, "Permissions-Policy"));
    policy.expects_no_linked_resources =
        ExpectsNoLinkedResources(HeaderValue(event.headers, "Document-Policy"));
    if (channel_ &&
        (!policy.headers.empty() || policy.expects_no_linked_resources)) {
      channel_->Send(EncodePermissionsPolicy(policy));
    }
    policy.headers.DropMessages();
    if (const auto found = navigation_responses_.find(request.number());
        found != navigation_responses_.end()) {
      found->second.policy_headers = std::move(policy.headers);
    } else if (const auto frame =
                   frame_navigation_responses_.find(request.number());
               frame != frame_navigation_responses_.end()) {
      frame->second.policy_headers = std::move(policy.headers);
    }
  }
  if (channel_ && isolation) {
    channel_->Send(EncodeIsolation(*isolation));
  }
  if (channel_) {
    PageResponseStarted response;
    response.number = request.number();
    response.status = event.status;
    response.redirected = event.redirected;
    response.cors = request.cors();
    if (request.is_navigation()) {
      response.navigation_start =
          Microseconds(request.number() == kNavigationRequest &&
                               !options_.navigation_start.is_null()
                           ? options_.navigation_start
                           : request.start());
      response.connection = ConnectionOf(GURL(event.url));
    }
    response.was_fetched_via_spdy = event.was_fetched_via_spdy;
    response.was_alpn_negotiated = event.was_alpn_negotiated;
    response.url = event.url;
    response.status_text = event.status_text;
    // //net names every protocol, but a response that it never set them on,
    // as from a cache entry without them, says so.
    response.connection_info =
        event.protocol.empty() ? kUnknownProtocol : event.protocol;
    response.alpn_negotiated_protocol = event.alpn_negotiated_protocol.empty()
                                            ? kUnknownProtocol
                                            : event.alpn_negotiated_protocol;
    response.headers = HeadersForPage(event.headers);
    response.timing = PageLoadTimingOf(event.load_timing);
    response.timing_allow_passed = request.timing_allow_passed();
    response.opaque = request.opaque();
    // FetchResponseData::InitFromResourceResponse() pads an opaque response
    // and an opaque redirect's.
    if (response.opaque ||
        (!request.follows_redirects() &&
         net::HttpResponseHeaders::IsRedirectResponseCode(event.status))) {
      // One from the HTTP cache came before its request started.
      const bool was_cached =
          !event.load_timing.request_start_time.is_null() &&
          event.response_time < event.load_timing.request_start_time;
      // The fragment, which the HTTP cache does not know, makes no other
      // padding.
      response.padding = was_cached
                             ? ComputeStableResponsePadding(
                                   request.document_origin(),
                                   GURL(event.url).GetWithoutRef().spec(),
                                   event.response_time, event.method)
                             : ComputeRandomResponsePadding();
    }
    response.validated = event.validated;
    response.received_bytes = event.received_bytes;
    response.redirect_count = request.redirect_count();
    response.cross_origin_redirect = request.cross_origin_redirect();
    response.restarted_for_critical_ch = event.restarted_for_critical_ch;
    // Resource::StaleRevalidationRequested() reads each hop.
    response.async_revalidation_requested =
        event.async_revalidation_requested ||
        request.async_revalidation_requested();
    response.first_request_start = Microseconds(event.first_request_start);
    response.last_redirect_end = Microseconds(request.last_redirect_end());
    response.critical_ch_restart = Microseconds(event.critical_ch_restart);
    if (request.is_navigation()) {
      response.referrer = event.referrer;
      response.posted = request.navigation_post().has_value();
    }
    // URLLoader::DidRead() gives the head the type that it sniffed, which
    // net::SniffMimeType() takes from its tables, or from the type before.
    if (std::string sniffed = base::ToLowerASCII(sniffed_mime_type);
        IsSniffedMimeType(sniffed)) {
      response.sniffed_mime_type = std::move(sniffed);
    }
    // URLLoader parses them for every response, and Blink checks the body
    // of what fetch() and a document's resources ask for against them.
    response.unencoded_digests =
        ParseUnencodedDigests(HeaderValue(parsed_lines, "Unencoded-Digest"));
    channel_->Send(EncodeResponseStarted(response));
  }
  request.ReadIfCredited();
  return true;
}

PageConnection PageHost::ConnectionOf(const GURL& url) const {
  const NetworkQuality* const quality = network_->GetNetworkQuality();
  if (!quality) {
    return PageConnection();
  }
  // The document's site, as a subresource of its page takes it
  // (FetchRules::AddClientHints()). about:blank's is opaque.
  const RendererNetworkQuality renderer = GetRendererNetworkQuality(
      *quality, net::SchemefulSite(url::Origin::Create(url)), url);
  return {.rtt = renderer.rtt, .downlink = renderer.downlink};
}

void PageHost::OnBodyRead(Request& request, size_t size) {
  const base::span<const uint8_t> bytes = request.TakeRead(size);
  if (request.orb_blocked()) {
    // Nothing more of a response that ORB blocked reaches the Page.
    return;
  }
  if (request.orb_sniffing()) {
    // What is read while ORB sniffs waits, as for the MIME type's sniffing.
    if (const std::optional<network::orb::ResponseAnalyzer::Decision> decision =
            request.SniffForOrb(bytes, /*ended=*/false)) {
      FinishOrbSniffing(request, *decision, /*finished=*/false);
    } else {
      request.ReadIfCredited();
    }
    return;
  }
  if (request.keeps_document() || request.drains_for_fallback()) {
    // A download's body goes nowhere, nor one that an object drains.
    request.AddCredit(static_cast<uint32_t>(size));
    request.ReadIfCredited();
    return;
  }
  if (request.sniffing()) {
    // What is read while sniffing waits, counted against the Page's credit,
    // until the sniffing decides whether the Page gets it.
    if (request.Sniff(bytes, /*ended=*/false)) {
      FinishSniffing(request);
    } else {
      request.ReadIfCredited();
    }
    return;
  }
  // What a navigation's reads give at once waits for the next read, so that a
  // body that has all come reaches the Page in its end's message.
  // Chrome's browser commits a navigation only after the network service has
  // read on into the body's pipe, closed it and sent its completion, so
  // NavigationBodyLoader::StartLoadingBody() finds all of that in the
  // commit's task, and the completion's task comes before the parser's: the
  // document's parse ends, and its load event fires, in the task that runs
  // its scripts, before anything that they post to it runs. A navigation
  // that such a script starts then counts the document as loaded, and pushes
  // an entry (LocalFrame::NavigationShouldReplaceCurrentHistoryEntry()).
  if (request.is_navigation()) {
    // What waits never passes a window, whatever credit the Page gave.
    if (request.held_size() + bytes.size() > kBodyWindow) {
      SendHeldPiece(request);
    }
    request.HoldPiece(bytes);
  } else if (channel_) {
    channel_->Send(
        EncodeResponseBody(request.number(), base::as_string_view(bytes)));
  }
  request.ReadIfCredited();
}

void PageHost::ReadNavigationBody(uint64_t number) {
  const auto found = requests_.find(number);
  if (found == requests_.end()) {
    return;
  }
  const base::WeakPtr<RunningRequest> job = found->second->job();
  if (!job) {
    SendHeldPiece(*found->second);
    return;
  }
  const uint64_t pieces = found->second->pieces_read();
  // This may end the request, and with it delete the Request.
  job->ReadBody();
  // A read that came at once added to what waits, or sent it in the end.
  // One that waits for the network lets it go now.
  if (const auto again = requests_.find(number);
      again != requests_.end() && again->second->pieces_read() == pieces) {
    SendHeldPiece(*again->second);
  }
}

void PageHost::SendHeldPiece(Request& request) {
  std::optional<std::string> held = request.TakeHeldPiece();
  if (held && channel_) {
    channel_->Send(EncodeResponseBody(request.number(), *held));
  }
}

void PageHost::OnRequestFinished(Request& request, int net_error) {
  const uint64_t number = request.number();
  // A body that ends while ORB sniffs it ends the sniffing, and so does one
  // that fails, as URLLoader::DidRead() takes a failed read for the end of
  // what it sniffs: the Page gets the response if ORB allows it, and then its
  // error.
  if (request.orb_sniffing()) {
    const std::optional<network::orb::ResponseAnalyzer::Decision> decision =
        request.SniffForOrb({}, /*ended=*/true);
    FinishOrbSniffing(request, *decision, /*finished=*/true);
  }
  // BlockForOrb() ended it for the Page.
  if (request.orb_blocked()) {
    requests_.erase(number);
    return;
  }
  // A body that ends, or fails, while sniffing ends the sniffing with what
  // it gave.
  if (request.sniffing()) {
    request.Sniff({}, /*ended=*/true);
    FinishSniffing(request);
  }
  // A frame's navigation, or a worker's script, that ends with no response
  // gives the Page nothing to make a context of. A frame's that fails
  // commits Chrome's error page, whose entry asks for it again.
  if (!request.started()) {
    if (const auto frame = frame_navigation_responses_.find(number);
        frame != frame_navigation_responses_.end()) {
      if (!request.keeps_document() && net_error != net::ERR_ABORTED) {
        KeepFailedFrameNavigation(request, frame->second);
      }
      frame_navigation_responses_.erase(frame);
    }
    worker_scripts_.erase(number);
  }
  if (request.drains_for_fallback()) {
    // The drained body's end, or its failure, as the fallback body loader's
    // OnComplete() or BodyLoadFailed(): the Page's frame hears that the
    // navigation failed, which shows the object's fallback content in place
    // of an error page.
    if (channel_) {
      PageResponseEnded ended;
      ended.number = number;
      ended.net_error = net::ERR_HTTP_RESPONSE_CODE_FAILURE;
      channel_->Send(EncodeResponseEnded(ended));
    }
  } else if (request.keeps_document()) {
    // The Page heard that it ended when its response started.
  } else if (request.is_navigation() && !request.started()) {
    // The Page's frame lets the navigation go: the top-level frame keeps its
    // document, and another commits Chrome's error page.
    if (request.is_top_level_navigation()) {
      PushNavigated(request.window(),
                    request.first_url().possibly_invalid_spec(), 0,
                    net_error == net::OK ? net::ERR_FAILED : net_error);
    }
    if (channel_) {
      SendCorsError(request);
      PageResponseEnded ended;
      ended.number = number;
      ended.net_error = net_error == net::OK ? net::ERR_FAILED : net_error;
      channel_->Send(EncodeResponseEnded(ended));
    }
  } else if (channel_) {
    // A response that has come whole is one the context may name as the
    // referrer of what it imports.
    if (net_error == net::OK && request.started()) {
      if (Context* const context = FindContext(request.context())) {
        context->response_urls.insert(request.response_url());
      }
    }
    PageResponseEnded ended;
    ended.number = number;
    ended.net_error = net_error;
    const RequestTotals& totals = request.totals();
    ended.encoded_body_size = totals.raw_body_bytes;
    ended.received_bytes = totals.received_bytes;
    ended.completion_time = Microseconds(totals.completion_time);
    // What waited of a navigation's body goes in its end, which the Page takes
    // in one task.
    if (std::optional<std::string> held = request.TakeHeldPiece()) {
      ended.body = *std::move(held);
    }
    SendCorsError(request);
    channel_->Send(EncodeResponseEnded(ended));
  }
  requests_.erase(number);
}

void PageHost::SendCorsError(const Request& request) {
  if (request.cors_error_status()) {
    channel_->Send(EncodeCorsError(
        {.number = request.number(), .status = *request.cors_error_status()}));
  }
}

void PageHost::AbandonRequests() {
  // The Page's deferred requests go as it ends, as the browser sends a
  // FetchLaterLoader's when its renderer's pipe closes.
  SendDeferredRequests(nullptr);
  // A document's keepalive request goes on without its Page, and the Session
  // finishes it. Each other Request abandons its job as it goes, and so does a
  // gone worker's that //net has yet to send.
  for (auto& [number, request] : requests_) {
    if (request->checks().keepalive && !IsOfWorker(*request)) {
      request->DetachJob();
    }
  }
  requests_.clear();
  for (const base::WeakPtr<RunningRequest>& job : sending_jobs_) {
    if (job) {
      job->Abandon();
    }
  }
  sending_jobs_.clear();
}

PageHost::HeldPostCount::HeldPostCount() = default;

PageHost::HeldPostCount::~HeldPostCount() = default;

PageHost::HeldPostBody::HeldPostBody(std::vector<char> bytes,
                                     scoped_refptr<HeldPostCount> count)
    : bytes_(std::move(bytes)), count_(std::move(count)) {
  count_->Add();
}

PageHost::HeldPostBody::~HeldPostBody() {
  count_->Remove();
}

size_t PageHost::RequestsInFlight() {
  std::erase_if(sending_jobs_,
                [](const base::WeakPtr<RunningRequest>& job) { return !job; });
  return requests_.size() + sending_jobs_.size() + held_post_count_->value();
}

// static
bool PageHost::DocumentHasCookies(const GURL& document_url) {
  return document_url.is_valid() && document_url.SchemeIsHTTPOrHTTPS();
}

// static
std::optional<net::CookiePartitionKey> PageHost::FramePartitionKey(
    const url::Origin& top_frame_origin,
    const url::Origin& frame_origin,
    const net::SiteForCookies& site_for_cookies,
    const std::optional<base::UnguessableToken>& nonce) {
  // RenderFrameHostImpl::GetIsolationInfoForSubresources(), which a frame's
  // RestrictedCookieManager gets. A nonce's partition holds none of the
  // cookies outside it, and keeps those set in it, as //net has them.
  // Upstream: content/browser/renderer_host/render_frame_host_impl.cc
  const net::IsolationInfo isolation_info = net::IsolationInfo::Create(
      net::IsolationInfo::RequestType::kOther, top_frame_origin, frame_origin,
      site_for_cookies, nonce);
  return net::CookiePartitionKey::FromNetworkIsolationKey(
      isolation_info.network_isolation_key(), isolation_info.site_for_cookies(),
      net::SchemefulSite(frame_origin), isolation_info.IsMainFrameRequest());
}

// What RestrictedCookieManager does for document.cookie, with the SCRIPT role
// and always for the document that the Session loaded, never for a URL that
// the Page names.
// Upstream: services/network/restricted_cookie_manager.cc
void PageHost::OnGetCookies(uint64_t question, const CookieContext& context) {
  if (!DocumentHasCookies(context.url)) {
    channel_->Send(EncodeCookies(question, ""));
    return;
  }
  const net::SiteForCookies& site_for_cookies = context.site_for_cookies;
  net::CookieOptions options;
  options.set_exclude_httponly();
  options.set_same_site_cookie_context(
      net::cookie_util::ComputeSameSiteContextForScriptGet(
          context.url, site_for_cookies, /*initiator=*/std::nullopt,
          /*force_ignore_site_for_cookies=*/false));
  network_->cookie_store().GetCookieListWithOptionsAsync(
      context.url, options,
      net::CookiePartitionKeyCollection(context.partition_key),
      base::BindOnce(&PageHost::SendCookies, weak_factory_.GetWeakPtr(),
                     question));
}

void PageHost::SendCookies(uint64_t question,
                           const net::CookieAccessResultList& cookies,
                           const net::CookieAccessResultList& excluded) {
  if (channel_) {
    channel_->Send(EncodeCookies(
        question, net::CanonicalCookie::BuildCookieLine(cookies)));
  }
}

void PageHost::OnSetCookie(const std::string& line,
                           const CookieContext& context) {
  if (!DocumentHasCookies(context.url)) {
    return;
  }
  const std::optional<net::CookiePartitionKey> partition_key =
      context.partition_key;
  net::CookieInclusionStatus status;
  std::unique_ptr<net::CanonicalCookie> cookie = net::CanonicalCookie::Create(
      context.url, line, base::Time::Now(), /*server_time=*/std::nullopt,
      partition_key, net::CookieSourceType::kScript, &status);
  if (!cookie) {
    return;
  }
  const net::SiteForCookies& site_for_cookies = context.site_for_cookies;
  net::CookieOptions options;
  options.set_exclude_httponly();
  options.set_same_site_cookie_context(
      net::cookie_util::ComputeSameSiteContextForScriptSet(
          context.url, site_for_cookies,
          /*force_ignore_site_for_cookies=*/false));
  network_->cookie_store().SetCanonicalCookieAsync(
      std::move(cookie), context.url, options, base::DoNothing(),
      /*cookie_access_result=*/std::nullopt);
}

namespace {

// CookieChangeEvent::ToCookieListItem()'s same-site mode: the access's
// effective one, or else the cookie's own, and none for an unspecified one.
PageCookieSameSite SameSiteOf(const net::CanonicalCookie& cookie,
                              net::CookieEffectiveSameSite effective) {
  switch (effective) {
    case net::CookieEffectiveSameSite::STRICT_MODE:
      return PageCookieSameSite::kStrict;
    case net::CookieEffectiveSameSite::LAX_MODE:
    case net::CookieEffectiveSameSite::LAX_MODE_ALLOW_UNSAFE:
      return PageCookieSameSite::kLax;
    case net::CookieEffectiveSameSite::NO_RESTRICTION:
      return PageCookieSameSite::kNoRestriction;
    case net::CookieEffectiveSameSite::UNDEFINED:
    case net::CookieEffectiveSameSite::COUNT:
      break;
  }
  switch (cookie.SameSite()) {
    case net::CookieSameSite::STRICT_MODE:
      return PageCookieSameSite::kStrict;
    case net::CookieSameSite::LAX_MODE:
      return PageCookieSameSite::kLax;
    case net::CookieSameSite::NO_RESTRICTION:
      return PageCookieSameSite::kNoRestriction;
    case net::CookieSameSite::UNSPECIFIED:
      return PageCookieSameSite::kNone;
  }
}

PageCookie ToPageCookie(const net::CanonicalCookie& cookie,
                        net::CookieEffectiveSameSite effective) {
  PageCookie page_cookie;
  page_cookie.name = cookie.Name();
  page_cookie.value = cookie.Value();
  page_cookie.domain = cookie.Domain();
  page_cookie.path = cookie.Path();
  if (!cookie.ExpiryDate().is_null()) {
    page_cookie.expires =
        (cookie.ExpiryDate() - base::Time::UnixEpoch()).InMicroseconds();
  }
  page_cookie.secure = cookie.SecureAttribute();
  page_cookie.same_site = SameSiteOf(cookie, effective);
  page_cookie.partitioned = cookie.IsPartitioned();
  return page_cookie;
}

net::CookieSameSite ToNetSameSite(PageCookieSameSite same_site) {
  switch (same_site) {
    case PageCookieSameSite::kLax:
      return net::CookieSameSite::LAX_MODE;
    case PageCookieSameSite::kNoRestriction:
      return net::CookieSameSite::NO_RESTRICTION;
    case PageCookieSameSite::kStrict:
    case PageCookieSameSite::kNone:
      return net::CookieSameSite::STRICT_MODE;
  }
}

// MakeOptionsForGet() and MakeOptionsForSet() for the SCRIPT role.
net::CookieOptions ScriptOptions(const GURL& url,
                                 const net::SiteForCookies& site_for_cookies,
                                 bool set) {
  net::CookieOptions options;
  options.set_exclude_httponly();
  options.set_same_site_cookie_context(
      set ? net::cookie_util::ComputeSameSiteContextForScriptSet(
                url, site_for_cookies,
                /*force_ignore_site_for_cookies=*/false)
          : net::cookie_util::ComputeSameSiteContextForScriptGet(
                url, site_for_cookies, /*initiator=*/std::nullopt,
                /*force_ignore_site_for_cookies=*/false));
  return options;
}

}  // namespace

// RestrictedCookieManager::GetAllForUrl(): the document's cookies that a
// script may read, of the name asked for, or all of them.
void PageHost::OnCookieStoreGet(PageCookieStoreGet get,
                                const CookieContext& context) {
  if (!DocumentHasCookies(context.url)) {
    SendCookieStoreCookies(get, {}, {});
    return;
  }
  network_->cookie_store().GetCookieListWithOptionsAsync(
      context.url,
      ScriptOptions(context.url, context.site_for_cookies, /*set=*/false),
      net::CookiePartitionKeyCollection(context.partition_key),
      base::BindOnce(&PageHost::SendCookieStoreCookies,
                     weak_factory_.GetWeakPtr(), std::move(get)));
}

void PageHost::SendCookieStoreCookies(
    const PageCookieStoreGet& get,
    const net::CookieAccessResultList& cookies,
    const net::CookieAccessResultList& excluded) {
  if (!channel_) {
    return;
  }
  PageCookieStoreCookies answer;
  answer.question = get.question;
  for (const net::CookieWithAccessResult& item : cookies) {
    if (!item.access_result.status.IsInclude() ||
        (!get.all && item.cookie.Name() != get.name)) {
      continue;
    }
    answer.cookies.push_back(
        ToPageCookie(item.cookie, item.access_result.effective_same_site));
  }
  channel_->Send(EncodeCookieStoreCookies(answer));
}

// RestrictedCookieManager::SetCanonicalCookie(), both halves: the cookie is
// made as the Page asked, made again from storage with the times of now, and
// stored if the store takes it.
void PageHost::OnCookieStoreSet(PageCookieStoreSet set,
                                const CookieContext& context) {
  const uint64_t question = set.question;
  const auto answer = [this, question](bool stored) {
    if (channel_) {
      channel_->Send(EncodeCookieStoreStored(question, stored));
    }
  };
  if (!DocumentHasCookies(context.url)) {
    answer(false);
    return;
  }
  // RestrictedCookieManager::SetCanonicalCookie(): a credentialless
  // document's nonce partition holds each cookie that it sets, partitioned or
  // not, and so does each that it deletes.
  const std::optional<net::CookiePartitionKey> partition_key =
      set.partitioned ||
              net::CookiePartitionKey::HasNonce(context.partition_key)
          ? context.partition_key
          : std::nullopt;
  const base::Time expiry =
      base::Time::FromDeltaSinceWindowsEpoch(base::Microseconds(set.expiry));
  net::CookieInclusionStatus status;
  std::unique_ptr<net::CanonicalCookie> cookie =
      net::CanonicalCookie::CreateSanitizedCookie(
          context.url, set.name, set.value, set.domain, set.path,
          /*creation_time=*/base::Time(), expiry,
          /*last_access_time=*/base::Time(), /*secure=*/true,
          /*http_only=*/false, ToNetSameSite(set.same_site),
          net::COOKIE_PRIORITY_MEDIUM, partition_key, &status);
  // IsCookieDomainValid(): the Page checks the domain first, so one that
  // fails here comes from a Page that does not.
  if ((cookie && !cookie->IsDomainMatch(context.url.host())) ||
      status.HasExclusionReason(net::CookieInclusionStatus::ExclusionReason::
                                    EXCLUDE_DOMAIN_MISMATCH)) {
    Refuse("a CookieStore cookie for another domain");
    return;
  }
  if (!cookie) {
    answer(false);
    return;
  }
  // A URL with a leading dot, which no document has.
  if (!net::cookie_util::DomainIsHostOnly(context.url.host())) {
    status.AddExclusionReason(
        net::CookieInclusionStatus::ExclusionReason::EXCLUDE_INVALID_DOMAIN);
  }
  if (!status.IsInclude()) {
    answer(false);
    return;
  }
  const url::Origin origin = url::Origin::Create(context.url);
  const base::Time now = base::Time::Now();
  std::unique_ptr<net::CanonicalCookie> sanitized =
      net::CanonicalCookie::FromStorage(
          cookie->Name(), cookie->Value(), cookie->Domain(), cookie->Path(),
          now, cookie->ExpiryDate(), now, now, cookie->SecureAttribute(),
          cookie->IsHttpOnly(), cookie->SameSite(), cookie->Priority(),
          cookie->PartitionKey(),
          GURL::SchemeIsCryptographic(origin.scheme())
              ? net::CookieSourceScheme::kSecure
              : net::CookieSourceScheme::kNonSecure,
          origin.port(), cookie->SourceType(),
          net::CanonicalCookieFromStorageCallSite::kRestrictedCookieManager);
  // FromStorage() checks less than IsCanonical() does.
  if (!sanitized || !sanitized->IsCanonical()) {
    answer(false);
    return;
  }
  network_->cookie_store().SetCanonicalCookieAsync(
      std::move(sanitized), origin.GetURL(),
      ScriptOptions(context.url, context.site_for_cookies, /*set=*/true),
      base::BindOnce(
          [](base::WeakPtr<PageHost> host, uint64_t question,
             net::CookieAccessResult result) {
            if (host && host->channel_) {
              host->channel_->Send(
                  EncodeCookieStoreStored(question, result.status.IsInclude()));
            }
          },
          weak_factory_.GetWeakPtr(), question),
      net::CookieAccessResult(status));
}

// RestrictedCookieManager::AddChangeListener() on a new pipe, which takes the
// place of the one before it, and dropping the listener's pipe, for 0.
void PageHost::OnCookieStoreListen(uint64_t subscription,
                                   uint64_t document,
                                   const CookieContext& context) {
  if (subscription != 0) {
    if (subscription <= last_cookie_store_subscription_) {
      Refuse("a CookieStore subscription numbered as one before it");
      return;
    }
    last_cookie_store_subscription_ = subscription;
  }
  cookie_store_listeners_.erase(document);
  if (subscription == 0 || !DocumentHasCookies(context.url)) {
    return;
  }
  CookieStoreListener& listener = cookie_store_listeners_[document];
  listener.context = context;
  // The dispatcher stops calling once the subscription goes, which this
  // owns, and each change names the Page's subscription that heard of it.
  listener.subscription =
      network_->cookie_store().GetChangeDispatcher().AddCallbackForUrl(
          context.url, context.partition_key,
          base::BindRepeating(&PageHost::OnCookieStoreChange,
                              base::Unretained(this), document, subscription));
}

// RestrictedCookieManager::Listener::OnCookieChange() and
// CookieChangeEvent::ToEventInfo(): a change that the document's script may
// see, but for an overwrite, which the insertion after it stands for.
void PageHost::OnCookieStoreChange(uint64_t document,
                                   uint64_t subscription,
                                   const net::CookieChangeInfo& change) {
  const auto listener = cookie_store_listeners_.find(document);
  if (!channel_ || listener == cookie_store_listeners_.end()) {
    return;
  }
  const CookieContext& context = listener->second.context;
  const net::CookieAccessDelegate* const delegate =
      network_->cookie_store().cookie_access_delegate();
  const bool trustworthy =
      delegate && delegate->ShouldTreatUrlAsTrustworthy(context.url);
  if (!change.cookie
           .IncludeForRequestURL(
               context.url,
               ScriptOptions(context.url, context.site_for_cookies,
                             /*set=*/false),
               net::CookieAccessParams(change.access_result.access_semantics,
                                       change.access_result.scope_semantics,
                                       trustworthy))
           .status.IsInclude()) {
    return;
  }
  PageCookieStoreChange page_change;
  page_change.document = document;
  page_change.subscription = subscription;
  switch (change.cause) {
    case net::CookieChangeCause::INSERTED:
    case net::CookieChangeCause::INSERTED_NO_VALUE_CHANGE_OVERWRITE:
      page_change.deleted = false;
      break;
    case net::CookieChangeCause::EXPLICIT:
    case net::CookieChangeCause::UNKNOWN_DELETION:
    case net::CookieChangeCause::EXPIRED:
    case net::CookieChangeCause::EVICTED:
    case net::CookieChangeCause::EXPIRED_OVERWRITE:
      page_change.deleted = true;
      break;
    case net::CookieChangeCause::OVERWRITE:
    case net::CookieChangeCause::INSERTED_NO_CHANGE_OVERWRITE:
      return;
  }
  page_change.cookie =
      ToPageCookie(change.cookie, change.access_result.effective_same_site);
  channel_->Send(EncodeCookieStoreChange(page_change));
}

void PageHost::OnBroadcast(const PageBroadcast& broadcast,
                           uint64_t context_id) {
  // Only a context of an origin that is not opaque sends one: one of an opaque
  // origin shares its channels with no other Page's.
  const Context& context = contexts_.at(context_id);
  if (!DocumentHasCookies(ContextUrl(context)) || context.origin.opaque()) {
    Refuse(
        "a broadcast from a Page with no document of an origin that "
        "another can share");
    return;
  }
  // Nor does one under a top-level document of an opaque origin, or a
  // credentialless one, whose key no other Page's context has.
  if (context.storage_key) {
    network_->BroadcastFromPage(*this, *context.storage_key, broadcast);
  }
}

void PageHost::OnCacheStorage(PageCacheStorageCall call,
                              uint64_t context_id,
                              const GURL& document_url) {
  // A document that the back/forward cache keeps only goes on with what it
  // began before: the parts of a put's body, and its stored bodies' and
  // caches' credit and release. What else it asks goes unheard, as its frozen
  // scripts ask nothing, so that the Page of another origin by now reaches no
  // more of its storage.
  if (stored_documents_.contains(context_id)) {
    switch (call.op) {
      case CacheStorageCallOp::kBodyPart:
      case CacheStorageCallOp::kReadBody:
      case CacheStorageCallOp::kBodyCredit:
      case CacheStorageCallOp::kReleaseBody:
      case CacheStorageCallOp::kReleaseCache:
        break;
      default:
        return;
    }
  }
  if (!cache_storage_) {
    cache_storage_ = std::make_unique<PageCacheStorage>(
        network_->cache_storage(), network_->storage_quota(),
        base::BindRepeating(
            [](base::WeakPtr<PageHost> host, std::string frame) {
              if (host && host->channel_ && !host->refused_by_library_) {
                host->channel_->Send(std::move(frame));
              }
            },
            weak_factory_.GetWeakPtr()),
        base::BindRepeating(
            [](base::WeakPtr<PageHost> host, std::string why) {
              if (host && !host->refused_by_library_) {
                host->Refuse(std::move(why));
              }
            },
            weak_factory_.GetWeakPtr()));
  }
  // A kept document's policy stays its own while it is kept, as its pipe's
  // does in Chrome, for what it began before.
  const Context& context = *FindContext(context_id);
  cache_storage_->SetContextPolicy(context_id, context.origin, context.coep,
                                   context.dip);
  std::optional<std::string> storage_key =
      SecureContextStorageKey(context_id, document_url);
  bool bucket_live = true;
  switch (call.op) {
    case CacheStorageCallOp::kOpen:
    case CacheStorageCallOp::kHas:
    case CacheStorageCallOp::kDelete:
    case CacheStorageCallOp::kKeys:
    case CacheStorageCallOp::kMatch:
      // CacheStorage's calls go to the bucket they name.
      if (storage_key) {
        std::optional<PageStorageBuckets::Target> target =
            LocateBucket(call.bucket, context_id, *storage_key);
        if (!target) {
          return;
        }
        storage_key = std::move(target->bucket_key);
        bucket_live = target->live;
      }
      break;
    default:
      break;
  }
  cache_storage_->OnCall(std::move(call), context_id, storage_key, bucket_live);
}

std::optional<std::string> PageHost::SecureContextStorageKey(
    uint64_t context_id,
    const GURL& url) {
  // GlobalCacheStorage::CanCreateCacheStorage(), and the [SecureContext] of
  // caches and of the Storage Buckets API: an origin that is not opaque, of a
  // potentially trustworthy URL.
  if (!url.SchemeIs(url::kHttpsScheme) && !net::IsLocalhost(url)) {
    return std::nullopt;
  }
  return ContextSerializedStorageKey(context_id);
}

std::optional<PageStorageBuckets::Target> PageHost::LocateBucket(
    uint64_t bucket,
    uint64_t context_id,
    const std::string& storage_key) {
  if (bucket == 0) {
    network_->storage_quota().EnsureDefaultBucket(storage_key);
    return PageStorageBuckets::Target{storage_key, true};
  }
  if (!storage_buckets_) {
    Refuse(base::StrCat({"a call of the storage of bucket ",
                         base::NumberToString(bucket),
                         ", which the Page was not given"}));
    return std::nullopt;
  }
  return storage_buckets_->Locate(bucket, context_id);
}

void PageHost::OnStorageBuckets(PageStorageBucketCall call,
                                uint64_t context_id,
                                const GURL& document_url) {
  // The same for its buckets, whose release only goes on.
  if (stored_documents_.contains(context_id) &&
      call.op != StorageBucketCallOp::kRelease) {
    return;
  }
  if (!storage_buckets_) {
    storage_buckets_ = std::make_unique<PageStorageBuckets>(
        network_->storage_quota(),
        base::BindRepeating(
            [](base::WeakPtr<PageHost> host, std::string frame) {
              if (host && host->channel_ && !host->refused_by_library_) {
                host->channel_->Send(std::move(frame));
              }
            },
            weak_factory_.GetWeakPtr()),
        base::BindRepeating(
            [](base::WeakPtr<PageHost> host, std::string why) {
              if (host && !host->refused_by_library_) {
                host->Refuse(std::move(why));
              }
            },
            weak_factory_.GetWeakPtr()));
  }
  storage_buckets_->OnCall(std::move(call), context_id,
                           SecureContextStorageKey(context_id, document_url));
}

void PageHost::OnIndexedDb(PageIndexedDbCall call,
                           uint64_t context_id,
                           const GURL& document_url) {
  // A document that the back/forward cache keeps only lets go of its
  // connections and cursors, as its collector does; what else it asks goes
  // unheard, as for its Cache API.
  if (stored_documents_.contains(context_id) &&
      call.op != IndexedDbCallOp::kCloseConnection &&
      call.op != IndexedDbCallOp::kCloseCursor) {
    return;
  }
  if (!indexed_db_) {
    indexed_db_ = std::make_unique<PageIndexedDb>(
        network_->indexed_db(),
        base::BindRepeating(
            [](base::WeakPtr<PageHost> host, std::string frame) {
              if (host && host->channel_ && !host->refused_by_library_) {
                host->channel_->Send(std::move(frame));
              }
            },
            weak_factory_.GetWeakPtr()),
        base::BindRepeating(
            [](base::WeakPtr<PageHost> host, std::string why) {
              if (host && !host->refused_by_library_) {
                host->Refuse(std::move(why));
              }
            },
            weak_factory_.GetWeakPtr()),
        base::BindRepeating(
            [](base::WeakPtr<PageHost> host, uint64_t context) {
              return host && host->DisallowInactiveContext(context);
            },
            weak_factory_.GetWeakPtr()));
  }
  // IDBFactory's check that the origin may reach databases: not an opaque
  // one, which a Page's documents only have outside HTTP and HTTPS.
  std::optional<std::string> storage_key =
      ContextSerializedStorageKey(context_id);
  bool bucket_live = true;
  switch (call.op) {
    case IndexedDbCallOp::kGetDatabaseInfo:
    case IndexedDbCallOp::kOpen:
    case IndexedDbCallOp::kDeleteDatabase:
      // A factory's calls go to the bucket they name.
      if (storage_key) {
        std::optional<PageStorageBuckets::Target> target =
            LocateBucket(call.bucket, context_id, *storage_key);
        if (!target) {
          return;
        }
        storage_key = std::move(target->bucket_key);
        bucket_live = target->live;
      }
      break;
    default:
      break;
  }
  indexed_db_->OnCall(std::move(call), context_id, storage_key, bucket_live);
}

std::optional<std::string> PageHost::ContextSerializedStorageKey(uint64_t id) {
  // A document that the back/forward cache keeps is a top-level one.
  if (const auto stored = stored_documents_.find(id);
      stored != stored_documents_.end()) {
    const Context& context = stored->second.context;
    if (!DocumentHasCookies(ContextUrl(context)) || context.origin.opaque()) {
      return std::nullopt;
    }
    return StorageKey::CreateFirstParty(context.origin).Serialize();
  }
  const Context& context = contexts_.at(id);
  if (!DocumentHasCookies(ContextUrl(context)) || context.origin.opaque()) {
    return std::nullopt;
  }
  if (context.storage_key) {
    return context.storage_key->Serialize();
  }
  // A credentialless document's, StorageKey::CreateWithNonce(), which no
  // document under another top-level one has.
  if (context.frame_tree.nonce) {
    return SerializeWithNonce(context.origin, *context.frame_tree.nonce);
  }
  // A frame under a top-level document of an opaque origin, such as a data:
  // URL's, whose key has that origin's nonce, which no other top-level
  // document has, so that what it keeps stays among the frames under that one
  // document.
  uint64_t top = id;
  while (contexts_.at(top).parent != kNoDocument) {
    top = contexts_.at(top).parent;
  }
  const auto [nonce, added] = opaque_top_nonces_.try_emplace(top);
  if (added) {
    nonce->second = base::UnguessableToken::Create();
  }
  return SerializeUnderOpaqueTop(context.origin, nonce->second);
}

// static
std::optional<StorageKey> PageHost::CalculateStorageKey(
    const Context& context) {
  // RenderFrameHostImpl::CalculateStorageKey(), with
  // net::features::kThirdPartyStoragePartitioning on, as in Chrome.
  // Upstream: content/browser/renderer_host/render_frame_host_impl.cc
  if (!DocumentHasCookies(ContextUrl(context)) || context.origin.opaque()) {
    return std::nullopt;
  }
  const FrameTree& tree = context.frame_tree;
  if (tree.is_top_level) {
    return StorageKey::CreateFirstParty(context.origin);
  }
  // A credentialless document's has its nonce (CalculateStorageKey()'s
  // StorageKey::CreateWithNonce()), and so does one under an opaque origin,
  // which ContextSerializedStorageKey() and OnStorageBind() give.
  if (tree.nonce || tree.top_frame_origin.opaque()) {
    return std::nullopt;
  }
  return StorageKey::Create(
      context.origin, net::SchemefulSite(tree.top_frame_origin),
      tree.cross_site ? StorageKey::AncestorChainBit::kCrossSite
                      : StorageKey::AncestorChainBit::kSameSite);
}

void PageHost::ReleaseStorage() {
  storage_areas_.clear();
  for (auto& [id, window] : windows_) {
    window.session_storage.reset();
  }
  if (opening_window_) {
    opening_window_->session_storage.reset();
  }
  opaque_top_storage_.clear();
  credentialless_storage_.clear();
}

// What Chrome's browser checks when a renderer binds an area, in
// DOMStorageContextWrapper, and the binding, in LocalStorageImpl or the
// renderer's session storage namespace.
// Upstream: content/browser/dom_storage/dom_storage_context_wrapper.cc
void PageHost::OnStorageBind(const PageStorageBind& bind, uint64_t document) {
  if (bind.area <= last_storage_area_ ||
      bind.observer <= last_storage_observer_) {
    Refuse("a storage area or observer numbered as one before it");
    return;
  }
  last_storage_area_ = bind.area;
  last_storage_observer_ = bind.observer;
  if (storage_areas_.size() >= kMaxPageStorageAreas) {
    Refuse(
        base::StrCat({"more than ", base::NumberToString(kMaxPageStorageAreas),
                      " storage areas at once"}));
    return;
  }
  // A document of an opaque origin throws before it asks.
  const Context& context = contexts_.at(document);
  if (!DocumentHasCookies(ContextUrl(context)) || context.origin.opaque()) {
    Refuse("a storage area of a document that has no storage key");
    return;
  }
  StorageAreaImpl* area = nullptr;
  std::optional<uint64_t> window;
  if (const std::optional<StorageKey>& storage_key = context.storage_key) {
    if (bind.kind == PageStorageKind::kLocal) {
      area = &network_->storage_context().LocalStorageArea(*storage_key);
    } else {
      // The window's, as each tab and popup has a namespace of its own.
      std::unique_ptr<SessionStorageNamespace>& session_storage =
          windows_.at(context.window).session_storage;
      if (!session_storage) {
        session_storage = std::make_unique<SessionStorageNamespace>();
      }
      area = &session_storage->Area(*storage_key);
      window = context.window;
    }
  } else if (const std::optional<base::UnguessableToken>& nonce =
                 context.frame_tree.nonce) {
    // A credentialless document. Chrome keys its storage by the nonce of the
    // top-level document's credentialless frames, so that what it writes
    // stays among them, across their reloads. Here it stays in memory, for as
    // long as the Page.
    std::unique_ptr<SessionStorageNamespace>& storage =
        credentialless_storage_[{*nonce, bind.kind}];
    if (!storage) {
      storage = std::make_unique<SessionStorageNamespace>();
    }
    area = &storage->Area(StorageKey::CreateFirstParty(context.origin));
  } else {
    // A frame under a top-level document of an opaque origin, such as a data:
    // URL's. Chrome keys its storage by that origin, which no other top-level
    // document has, so that what it writes stays among the frames under that
    // one document. Here it stays in memory, for as long as the Page.
    uint64_t top = document;
    while (contexts_.at(top).parent != kNoDocument) {
      top = contexts_.at(top).parent;
    }
    std::unique_ptr<SessionStorageNamespace>& storage =
        opaque_top_storage_[{top, bind.kind}];
    if (!storage) {
      storage = std::make_unique<SessionStorageNamespace>();
    }
    area = &storage->Area(StorageKey::CreateFirstParty(context.origin));
  }
  auto storage_area =
      std::make_unique<StorageArea>(*this, *area, bind.kind, window);
  if (base::WeakPtr<StorageAreaObserver> observer =
          storage_area->ReplaceObserver(bind.observer)) {
    area->AddObserver(observer.get());
  }
  storage_areas_.emplace(bind.area, std::move(storage_area));
}

void PageHost::OnStorageGetAll(const PageStorageGetAll& get_all) {
  const auto found = storage_areas_.find(get_all.area);
  if (found == storage_areas_.end()) {
    Refuse("a question for a storage area that is not bound");
    return;
  }
  if (get_all.observer <= last_storage_observer_) {
    Refuse("a storage observer numbered as one before it");
    return;
  }
  last_storage_observer_ = get_all.observer;
  StorageArea& area = *found->second;
  area.area().GetAll(
      area.ReplaceObserver(get_all.observer),
      base::BindOnce(
          [](base::WeakPtr<PageHost> host, uint64_t area,
             std::vector<std::pair<std::string, std::string>> entries) {
            if (!host || !host->channel_) {
              return;
            }
            for (std::string& frame : EncodeStorageEntries(area, entries)) {
              host->channel_->Send(std::move(frame));
            }
          },
          weak_factory_.GetWeakPtr(), get_all.area));
}

void PageHost::OnGetFontTables(const fonts::FaceFile& face) {
  WindowsFonts* const windows_fonts = network_->windows_fonts();
  if (!windows_fonts) {
    Refuse("a question for a font's tables without copies of the fonts");
    return;
  }
  if (!WindowsFonts::IsWindowsFace(face)) {
    Refuse("a question for the tables of a font that no Machine has");
    return;
  }
  // The Page program keeps each answer for as long as its process lives
  // (page/session_fonts.h).
  if (!asked_faces_.insert(face).second) {
    Refuse("a second question for the tables of a font");
    return;
  }
  windows_fonts->GetTables(
      face, base::BindOnce(
                [](base::WeakPtr<PageHost> host, const std::string& frame) {
                  if (host && host->channel_) {
                    host->channel_->Send(frame);
                  }
                },
                weak_factory_.GetWeakPtr()));
}

void PageHost::OnStorageMutation(PageMessage type,
                                 PageStorageMutation mutation) {
  const auto found = storage_areas_.find(mutation.area);
  if (found == storage_areas_.end()) {
    Refuse("a change to a storage area that is not bound");
    return;
  }
  StorageArea& area = *found->second;
  if (type != PageMessage::kStorageDeleteAll &&
      !IsStorageAsBlinkWrites(
          area.kind(), mutation.key,
          type == PageMessage::kStoragePut
              ? std::optional<std::string_view>(mutation.value)
              : std::nullopt)) {
    Refuse("a change to storage of a key or value that Blink does not write");
    return;
  }
  switch (type) {
    case PageMessage::kStoragePut:
      area.area().Put(mutation.key, mutation.value, mutation.source);
      return;
    case PageMessage::kStorageDelete:
      area.area().Delete(mutation.key, mutation.source);
      return;
    case PageMessage::kStorageDeleteAll: {
      base::WeakPtr<StorageAreaObserver> new_observer;
      if (mutation.observer != 0) {
        if (mutation.observer <= last_storage_observer_) {
          Refuse("a storage observer numbered as one before it");
          return;
        }
        last_storage_observer_ = mutation.observer;
        new_observer = area.ReplaceObserver(mutation.observer);
      }
      area.area().DeleteAll(mutation.source, std::move(new_observer));
      return;
    }
    default:
      NOTREACHED();
  }
}

void PageHost::OnStorageUnbind(uint64_t area) {
  const auto found = storage_areas_.find(area);
  if (found == storage_areas_.end()) {
    Refuse("a storage area that is not bound");
    return;
  }
  const std::optional<uint64_t> window = found->second->window();
  storage_areas_.erase(found);
  if (window) {
    ReleaseSessionStorageOfClosedWindow(*window);
  }
}

void PageHost::ReleaseSessionStorageOfClosedWindow(uint64_t window_id) {
  // As Chrome's session storage namespace goes with its tab, but for the
  // areas that the Page still binds, which last until it unbinds them.
  WindowScope& window = windows_.at(window_id);
  if (window.closed &&
      std::ranges::none_of(storage_areas_, [window_id](const auto& entry) {
        return entry.second->window() == window_id;
      })) {
    window.session_storage.reset();
  }
}

void PageHost::OnNetworkHint(const PageNetworkHint& hint, uint64_t document) {
  // The Page names an origin, as Blink's WebPrescientNetworkingImpl hands the
  // browser a url::SchemeHostPort, and only of HTTP or HTTPS, the only ones
  // that PreconnectManager takes.
  const GURL url(hint.url);
  if (!url.is_valid() || !url.SchemeIsHTTPOrHTTPS() ||
      url != url.DeprecatedGetOriginAsURL()) {
    Refuse("a network hint that is not an HTTP or HTTPS origin");
    return;
  }
  // GetPendingIsolationInfoForSubresources() of the document's frame.
  const Context& context = contexts_.at(document);
  const FrameTree& tree = context.frame_tree;
  const net::SiteForCookies site_for_cookies =
      tree.cross_site ? net::SiteForCookies()
                      : net::SiteForCookies::FromOrigin(tree.top_frame_origin);
  const net::NetworkAnonymizationKey key =
      net::IsolationInfo::Create(net::IsolationInfo::RequestType::kOther,
                                 tree.top_frame_origin, context.origin,
                                 site_for_cookies, tree.nonce)
          .network_anonymization_key();
  PreconnectManager& preconnect_manager = network_->preconnect_manager();
  switch (hint.type) {
    case PageNetworkHintType::kPrefetchDns:
      preconnect_manager.StartPreresolveHost(url, key);
      return;
    case PageNetworkHintType::kPreconnect:
      preconnect_manager.StartPreconnectUrl(url, hint.allow_credentials, key);
      return;
  }
  NOTREACHED();
}

void PageHost::DeliverBroadcast(const StorageKey& storage_key,
                                const PageBroadcast& broadcast) {
  // The Page hands it to the channels of its contexts of that storage key, if
  // it has one. A message too large for a frame with its key stays out, as one
  // too large for a frame stays in the Page that posts it.
  if (!channel_ || ended_ || refused_by_library_ ||
      (std::ranges::none_of(contexts_,
                            [&storage_key](const auto& entry) {
                              return entry.second.storage_key == storage_key;
                            }) &&
       std::ranges::none_of(
           stored_documents_, [&storage_key](const auto& entry) {
             return entry.second.context.storage_key == storage_key;
           }))) {
    return;
  }
  PageBroadcast received = broadcast;
  received.storage_key = storage_key.Serialize();
  if (!BroadcastReceivedFits(received)) {
    return;
  }
  channel_->Send(EncodeBroadcastReceived(received));
}

void PageHost::OnGetLocalNetworkPermissions(
    const PageLocalNetworkQuestion& question,
    uint64_t context_id) {
  if (!question.asked_for) {
    FindContext(context_id)->asked_local_network_permissions = true;
    SendLocalNetworkPermissions(context_id, question.number);
    return;
  }
  // StoragePartitionImpl::OnLocalNetworkAccessPermissionRequired(), which asks
  // in the name of the document, or of the one that a worker is under, whose
  // refusal the top-level origin keeps, as GetCanonicalOrigin() has it. The
  // Page says only that the document's permissions policy does not withhold
  // the permission: who asks, where from, and under which page is the
  // library's own. It lets nothing through, as no check of a request reads
  // what is kept. A document that the back/forward cache keeps asks nothing.
  const auto context = contexts_.find(context_id);
  if (context != contexts_.end()) {
    network_->RefuseLocalNetwork(
        TopLevelPermissionOrigin(
            contexts_.at(TopDocumentOf(context_id)).origin),
        context->second.security_state, *question.asked_for);
  }
}

void PageHost::SendLocalNetworkPermissions(uint64_t id, uint64_t question) {
  PageLocalNetworkPermissions permissions;
  permissions.context = id;
  permissions.question = question;
  permissions.refusals =
      network_->LocalNetworkRefusalsOf(PermissionOriginOf(id));
  channel_->Send(EncodeLocalNetworkPermissions(permissions));
}

url::Origin PageHost::PermissionOriginOf(uint64_t id) {
  const Context& context = *FindContext(id);
  if (context.is_worker) {
    return context.origin;
  }
  // One that the back/forward cache keeps is a top-level one.
  return TopLevelPermissionOrigin(context.parent == kNoDocument
                                      ? context.origin
                                      : contexts_.at(TopDocumentOf(id)).origin);
}

void PageHost::DeliverLocalNetworkPermissions(const url::Origin& origin) {
  if (!channel_ || ended_ || refused_by_library_) {
    return;
  }
  // A document that the back/forward cache keeps hears once it is back.
  for (const auto& [id, context] : contexts_) {
    if (context.asked_local_network_permissions &&
        PermissionOriginOf(id) == origin) {
      SendLocalNetworkPermissions(id, /*question=*/0);
    }
  }
}

void PageHost::Evaluate(uint64_t call, uint64_t window, std::string script) {
  if (ended_) {
    events_->PushCallAfterEnd(MITTO_PAGE_EVENT_EVALUATED, call, window);
    ready_->Add(handle_, MITTO_READY_PAGE);
    return;
  }
  // The window that the caller numbered, which a WINDOW_OPENED event gave.
  const auto found = std::ranges::find(
      windows_, window, [](const auto& entry) { return entry.second.number; });
  // One that has closed has no context to run in, as the Page answers a call
  // that reaches it after the window closed. mitto_page_evaluate() takes no
  // number that no event gave.
  if (found == windows_.end() || found->second.closed) {
    PageEvent event;
    event.type = MITTO_PAGE_EVENT_EVALUATED;
    event.call = call;
    event.window = window;
    event.error = MITTO_PAGE_ERROR_SCRIPT;
    event.message = std::string(kContextDestroyed);
    Push(std::move(event));
    return;
  }
  calls_.emplace(call,
                 Call{.event = MITTO_PAGE_EVENT_EVALUATED, .window = window});
  // Once the channel has closed, the call fails when the Page ends.
  if (channel_) {
    channel_->Send(EncodeEvaluate(call, found->first, script));
  }
}

void PageHost::PlayInput(PageInput input) {
  const std::optional<uint64_t> window =
      BeginInputCall(MITTO_PAGE_EVENT_INPUT_PLAYED, input.call, input.window);
  // Once the channel has closed, the call fails when the Page ends.
  if (window && channel_) {
    input.window = *window;
    windows_allowed_ += CountActivatingSamples(input.samples);
    channel_->Send(EncodeInput(input));
  }
}

void PageHost::Locate(PageLocate locate) {
  const std::optional<uint64_t> window =
      BeginInputCall(MITTO_PAGE_EVENT_LOCATED, locate.call, locate.window);
  if (window && channel_) {
    locate.window = *window;
    channel_->Send(EncodeLocate(locate));
  }
}

std::optional<uint64_t> PageHost::BeginInputCall(int32_t type,
                                                 uint64_t call,
                                                 uint64_t window) {
  if (ended_) {
    events_->PushCallAfterEnd(type, call, window);
    ready_->Add(handle_, MITTO_READY_PAGE);
    return std::nullopt;
  }
  // As Evaluate() finds the window.
  const auto found = std::ranges::find(
      windows_, window, [](const auto& entry) { return entry.second.number; });
  if (found == windows_.end() || found->second.closed) {
    PageEvent event;
    event.type = type;
    event.call = call;
    event.window = window;
    event.outcome = MITTO_PAGE_INPUT_WINDOW_CLOSED;
    event.message = std::string(kContextDestroyed);
    Push(std::move(event));
    return std::nullopt;
  }
  calls_.emplace(call, Call{.event = type, .window = window});
  return found->first;
}

void PageHost::EndWithSession() {
  if (ended_) {
    return;
  }
  // Nothing sends the deferred requests of a Page whose Session goes.
  deferred_requests_.clear();
  deferred_bytes_ = 0;
  deferred_bytes_of_context_.clear();
  AbandonRequests();
  ReleaseStorage();
  channel_.reset();
  // A put that waits for the rest of its body from the Page fails, so that
  // its cache, and the Session's storage, may close.
  cache_storage_.reset();
  // Its databases' connections close before the Session's storage does.
  indexed_db_.reset();
  End(MITTO_PAGE_ERROR_SESSION_DESTROYED, "the Session was destroyed");
}

PageHost::NavigationRecord::NavigationRecord() = default;
PageHost::NavigationRecord::NavigationRecord(const NavigationRecord&) = default;
PageHost::NavigationRecord& PageHost::NavigationRecord::operator=(
    const NavigationRecord&) = default;
PageHost::NavigationRecord::NavigationRecord(NavigationRecord&&) = default;
PageHost::NavigationRecord& PageHost::NavigationRecord::operator=(
    NavigationRecord&&) = default;
PageHost::NavigationRecord::~NavigationRecord() = default;

void PageHost::OnDocumentCommitted(const PageDocumentCommitted& committed) {
  if (committed.document <= last_context_id_) {
    Refuse(base::StrCat({"a document numbered ",
                         base::NumberToString(committed.document),
                         ", after a context numbered ",
                         base::NumberToString(last_context_id_)}));
    return;
  }
  const bool top_level = committed.parent == kNoDocument;
  // The initial about:blank of a window that message 340 told of is the next
  // document that the Page tells of.
  if (opening_window_ &&
      (committed.document != opening_window_->opened.window || !top_level ||
       committed.source != PageDocumentSource::kInitialEmpty)) {
    Refuse("a document before the initial about:blank of a window that opened");
    return;
  }
  if (!top_level) {
    const auto parent = contexts_.find(committed.parent);
    if (parent == contexts_.end() || parent->second.is_worker) {
      Refuse(
          "a frame's document whose parent is not one of the Page's documents");
      return;
    }
  }
  Context context;
  context.parent = committed.parent;
  // NavigationRequest's is_credentialless_, fixed as the navigation started:
  // a navigation's response takes it from its request, and a document of no
  // network from the Page, as a synchronous about:blank keeps its frame's
  // initial one's, which the library holds to its parent's below. An error
  // page has the default policies of ComputePoliciesForError(), and so none.
  if (committed.credentialless &&
      (committed.source == PageDocumentSource::kNavigationResponse ||
       committed.source == PageDocumentSource::kErrorPage)) {
    Refuse("a document whose flags its source does not take");
    return;
  }
  context.credentialless = committed.credentialless;
  context.downloads_sandboxed = committed.downloads_sandboxed;
  std::optional<int32_t> navigated_status;
  bool navigated_no_store = false;
  // How many of its navigation's responses had a COOP that was ignored, and
  // whether the last one's Document-Isolation-Policy was.
  int coop_ignored = 0;
  bool dip_ignored = false;
  // What a traversal to the document repeats.
  std::optional<NavigationRecord> record;
  // The frame's document that the new one replaces, if any.
  uint64_t replaced = kNoDocument;
  // What NavigationRequest defers to the console of the document that it
  // commits: an error page's of a navigation that the frame's ancestors
  // blocked, whichever commits in place of that frame's document.
  std::vector<std::string> deferred_console;
  // A replacement leaves it for the error page that commits after it.
  if (const auto blocked = error_page_console_.find(committed.replaces);
      blocked != error_page_console_.end() &&
      committed.source != PageDocumentSource::kReplacement) {
    if (committed.source == PageDocumentSource::kErrorPage) {
      deferred_console = std::move(blocked->second);
    }
    error_page_console_.erase(blocked);
  }
  // A frame's error page takes the record of the navigation that failed,
  // which any other document that takes the frame's document's place ends,
  // but a replacement, which leaves it to the error page after it.
  std::optional<NavigationRecord> failed_navigation;
  if (committed.source != PageDocumentSource::kReplacement) {
    if (auto failed = failed_frame_navigations_.extract(committed.replaces)) {
      failed_navigation = std::move(failed.mapped());
    }
  }
  // A traversal to the entry of a document that the Page made commits one of
  // that document's source, which may share the history bases of the record
  // that it named, as may a frame's document that a traversal of the Session
  // makes again, unless a redirect took it elsewhere.
  bool traversal_document = false;
  bool traversal_redirected = false;
  scoped_refptr<HistoryBases> remade_bases;
  if (const auto started = about_blank_navigations_.find(committed.replaces);
      started != about_blank_navigations_.end() && started->second.traversal &&
      (committed.source == PageDocumentSource::kAboutBlank ||
       committed.source == PageDocumentSource::kSrcdoc ||
       committed.source == PageDocumentSource::kDataUrl ||
       committed.source == PageDocumentSource::kBlob)) {
    if (committed.source != LocalSourceOf(started->second.kind)) {
      Refuse(
          "a local traversal's document of another source than its record's");
      return;
    }
    traversal_document = true;
    remade_bases = started->second.history_bases;
  }
  switch (committed.source) {
    case PageDocumentSource::kInitialEmpty:
      if (top_level && opening_window_) {
        // The first document of a window that a page opened.
        if (!OpenWindow(committed, context)) {
          return;
        }
      } else if (top_level) {
        // The Page's first document, before any other, whose origin is
        // opaque.
        if (last_context_id_ != kNoDocument) {
          Refuse("an initial about:blank after another document");
          return;
        }
        context.initial_empty_document = true;
        // RenderFrameHostImpl::InitializePolicyContainerHost(): a window
        // that no page opened starts in the device's own address space, as
        // only the caller's scripts run in it.
        context.security_state.ip_address_space =
            network::IPAddressSpace::kLoopback;
      } else {
        // A frame's first document, which has its parent's origin,
        // embedder policy, document isolation policy, cookie URL and
        // isolation.
        const Context& parent = contexts_.at(committed.parent);
        context.origin = parent.origin;
        context.coep = parent.coep;
        context.dip = parent.dip;
        context.cookie_url = CookieUrlOf(parent);
        context.cross_origin_isolated = parent.cross_origin_isolated;
        // And its parent's policy container, which RenderFrameHostImpl makes
        // credentialless for its element only once it hears of the attribute,
        // after the frame is made: the Page's window.credentialless may say so
        // from the attribute, while its requests and storage stay its
        // parent's, as Chrome's InitialEmptyDocumentInCredentiallessIframe
        // test has them.
        if (parent.credentialless && !committed.credentialless) {
          Refuse(
              "a document that is not credentialless under a credentialless "
              "one");
          return;
        }
        context.credentialless = parent.credentialless;
        // NavigationPolicyContainerBuilder: a frame's initial about:blank
        // takes a copy of its parent's policies.
        context.policy_container = base::MakeRefCounted<PolicyContainer>(
            parent.policy_container->data);
        context.security_state = parent.security_state;
        // The record of the frame's first document, which the about:blank
        // that the frame commits at once as it is inserted goes on as, which
        // Chrome's controller keeps a FrameNavigationEntry of: a traversal
        // to its entry (type 72 of kind 7) makes it again with what it took
        // of its parent. The library makes it, as the Page tells of none.
        record.emplace();
        record->parent = committed.parent;
        record->first_document = true;
        NavigationRecord::LocalDocument& local = record->local.emplace();
        local.kind = PageLocalNavigationKind::kAboutBlank;
        local.origin = context.origin;
        local.coep = context.coep;
        local.dip = context.dip;
        local.cookie_url = context.cookie_url;
        local.policies = parent.policy_container->data;
        local.security_state = parent.security_state;
      }
      context.url = GURL(url::kAboutBlankURL);
      break;
    case PageDocumentSource::kNavigationResponse:
      if (top_level) {
        const auto found = navigation_responses_.find(committed.navigation);
        if (found == navigation_responses_.end()) {
          Refuse(base::StrCat({"a document of navigation ",
                               base::NumberToString(committed.navigation),
                               ", which has no response"}));
          return;
        }
        record.emplace();
        record->fetch = std::move(found->second.fetch);
        record->url = found->second.url;
        record->referrer = std::move(found->second.referrer);
        record->post = std::move(found->second.post);
        context.window = found->second.window;
        context.url = std::move(found->second.url);
        context.coep = found->second.coep;
        context.coop = found->second.coop;
        context.dip = found->second.dip;
        context.cross_origin_isolated = found->second.cross_origin_isolated;
        context.policy_headers = std::move(found->second.policy_headers);
        navigated_status = found->second.status;
        navigated_no_store = found->second.no_store;
        context.response_sandboxed_origin = found->second.sandboxes_origin;
        context.policy_container = base::MakeRefCounted<PolicyContainer>(
            std::move(found->second.policies));
        context.security_state = found->second.security_state;
        coop_ignored = found->second.coop_ignored;
        dip_ignored = found->second.dip_ignored;
        navigation_responses_.erase(found);
      } else {
        const auto found =
            frame_navigation_responses_.find(committed.navigation);
        if (found == frame_navigation_responses_.end() ||
            !found->second.url.is_valid()) {
          Refuse(base::StrCat({"a frame's document of navigation ",
                               base::NumberToString(committed.navigation),
                               ", which has no response"}));
          return;
        }
        if (found->second.parent != committed.parent) {
          Refuse("a frame's document under another parent than its frame's");
          return;
        }
        // A traversal of the frame may repeat its navigation, as for a
        // top-level document.
        record.emplace();
        record->fetch = std::move(found->second.fetch);
        record->url = found->second.url;
        record->referrer = std::move(found->second.referrer);
        record->post = std::move(found->second.post);
        record->parent = committed.parent;
        record->kind = found->second.kind;
        context.url = std::move(found->second.url);
        context.coep = found->second.coep;
        context.dip = found->second.dip;
        dip_ignored = found->second.dip_ignored;
        context.cross_origin_isolated = found->second.cross_origin_isolated;
        context.credentialless = found->second.credentialless;
        context.policy_headers = std::move(found->second.policy_headers);
        context.response_sandboxed_origin = found->second.sandboxes_origin;
        context.policy_container = base::MakeRefCounted<PolicyContainer>(
            std::move(found->second.policies));
        context.security_state = found->second.security_state;
        context.required_csp = std::move(found->second.required_csp);
        deferred_console = std::move(found->second.console_errors);
        replaced = found->second.target;
        traversal_document = found->second.traversal;
        traversal_redirected = found->second.traversal_redirected;
        remade_bases = std::move(found->second.history_bases);
        frame_navigation_responses_.erase(found);
      }
      context.origin = url::Origin::Create(context.url);
      // Blink's Document::CookieURL() is the URL it was made at, which a
      // navigation within it leaves, as the Page keeps it too.
      context.cookie_url = context.url;
      break;
    case PageDocumentSource::kBlob: {
      // A blob: URL's document, which the Page answered from the Blob that its
      // URL named as its navigation started (type 72 of kind 3). It has the
      // URL's origin, its initiator's, and the policy container, with the
      // embedder policy and the document isolation policy, that the initiator
      // had then, as Chrome's browser gives a local URL's document. It takes
      // the place of its frame's document, the top-level one too.
      // The top-level one's, which the back/forward cache may have taken as
      // this one commits.
      const auto live = contexts_.find(committed.replaces);
      const Context* const replaces = live != contexts_.end() ? &live->second
                                      : top_level
                                          ? FindContext(committed.replaces)
                                          : nullptr;
      const auto started = about_blank_navigations_.find(committed.replaces);
      const GURL url(committed.url);
      if (!replaces || replaces->is_worker ||
          replaces->parent != committed.parent) {
        Refuse(
            "a document that does not take the place of its frame's document");
        return;
      }
      if (started == about_blank_navigations_.end() ||
          started->second.kind != PageLocalNavigationKind::kBlobUrl ||
          started->second.initiator != committed.initiator ||
          started->second.url != url) {
        Refuse("a blob: URL's document whose navigation did not start");
        return;
      }
      if (committed.credentialless != started->second.credentialless) {
        Refuse("a document that is not as credentialless as its navigation");
        return;
      }
      record = LocalRecordOf(started->second, committed.parent);
      context.window = replaces->window;
      context.url = url;
      context.origin = started->second.origin;
      context.coep = started->second.coep;
      context.dip = started->second.dip;
      if (top_level) {
        context.coop = started->second.coop;
      }
      context.response_sandboxed_origin =
          started->second.response_sandboxed_origin;
      context.policy_container = base::MakeRefCounted<PolicyContainer>(
          std::move(started->second.policies));
      context.security_state = started->second.security_state;
      context.required_csp = std::move(started->second.required_csp);
      // Blink's Document::CookieURL() is its blob: URL, which no cookie
      // matches, so it reads none and writes none, and neither do the
      // documents that take it, as its frames' initial about:blank does.
      context.cookie_url = url;
      about_blank_navigations_.erase(started);
      // NavigationRequest::CheckResponseAdherenceToCoep() blocks a frame's,
      // whose error page the Page commits in its place, as for a data: URL's.
      if (!top_level && !context.credentialless &&
          CompatibleWithCrossOriginIsolated(
              contexts_.at(committed.parent).coep.value) &&
          !CompatibleWithCrossOriginIsolated(context.coep.value)) {
        Refuse("a document that its parent's embedder policy blocks");
        return;
      }
      // A frame's is in its page's agent cluster, and the top-level one is
      // not isolated, a Known Gap.
      context.cross_origin_isolated =
          !top_level && AgentIsCrossOriginIsolated(committed.parent);
      replaced = committed.replaces;
      // As Chrome's BlobURLLoader answers it.
      if (top_level) {
        navigated_status = 200;
      }
      break;
    }
    case PageDocumentSource::kAboutBlank:
    case PageDocumentSource::kSrcdoc:
    case PageDocumentSource::kErrorPage:
    case PageDocumentSource::kDataUrl: {
      // A document that a frame commits without the network takes the place
      // of the frame's document, under the same parent, as Chrome's browser
      // commits it in that frame. srcdoc, an error page and a data: URL's
      // document are only a frame's: the top-level frame keeps its document
      // when its navigation fails, and Chrome shows it no data: URL that a
      // page navigates it to.
      const auto replaces = contexts_.find(committed.replaces);
      if (replaces == contexts_.end() || replaces->second.is_worker ||
          replaces->second.parent != committed.parent ||
          (top_level && committed.source != PageDocumentSource::kAboutBlank)) {
        Refuse(
            "a document that does not take the place of its frame's document");
        return;
      }
      context.window = replaces->second.window;
      if (committed.source == PageDocumentSource::kAboutBlank) {
        // RenderFrameHostImpl::SetOriginDependentStateOfNewFrame() and
        // NavigationRequest::GetOriginToCommit(): about:blank takes the origin
        // of the document that started its navigation, and its policy
        // container, with its embedder policy and its document isolation
        // policy, and its cookie URL, as they were when the navigation
        // started.
        const auto started = about_blank_navigations_.find(committed.replaces);
        if (started == about_blank_navigations_.end() ||
            started->second.kind != PageLocalNavigationKind::kAboutBlank ||
            started->second.initiator != committed.initiator) {
          Refuse("an about:blank whose navigation did not start");
          return;
        }
        if (committed.credentialless != started->second.credentialless) {
          Refuse("a document that is not as credentialless as its navigation");
          return;
        }
        record = LocalRecordOf(started->second, committed.parent);
        context.origin = started->second.origin;
        context.coep = started->second.coep;
        context.dip = started->second.dip;
        context.cookie_url = started->second.cookie_url;
        context.response_sandboxed_origin =
            started->second.response_sandboxed_origin;
        context.policy_container = base::MakeRefCounted<PolicyContainer>(
            std::move(started->second.policies));
        context.security_state = started->second.security_state;
        context.required_csp = std::move(started->second.required_csp);
        about_blank_navigations_.erase(started);
        context.url = GURL(url::kAboutBlankURL);
      } else if (committed.source == PageDocumentSource::kSrcdoc) {
        // A srcdoc's are its parent's, its policies as they were when its
        // navigation started.
        const auto started = about_blank_navigations_.find(committed.replaces);
        if (started == about_blank_navigations_.end() ||
            started->second.kind != PageLocalNavigationKind::kSrcdoc ||
            started->second.initiator != committed.parent) {
          Refuse("a srcdoc whose navigation did not start");
          return;
        }
        const Context& parent = contexts_.at(committed.parent);
        context.origin = parent.origin;
        context.coep = parent.coep;
        context.dip = parent.dip;
        context.cookie_url = CookieUrlOf(parent);
        context.response_sandboxed_origin =
            started->second.response_sandboxed_origin;
        context.policy_container = base::MakeRefCounted<PolicyContainer>(
            std::move(started->second.policies));
        context.security_state = started->second.security_state;
        context.required_csp = std::move(started->second.required_csp);
        about_blank_navigations_.erase(started);
        context.url = GURL(url::kAboutSrcdocURL);
      } else if (committed.source == PageDocumentSource::kErrorPage) {
        // NavigationRequest::GetOriginToCommit(): an error page's origin is
        // opaque.
        context.url = GURL(kErrorPageUrl);
        // The entry that the Page holds it for repeats the navigation that
        // failed, which the library ended so, and kept the request of.
        if (committed.holds_record) {
          if (!failed_navigation ||
              failed_navigation->parent != committed.parent) {
            Refuse(
                "an error page that holds the record of no navigation "
                "that failed");
            return;
          }
          record = std::move(failed_navigation);
        }
      } else {
        // So is a data: URL's, made for its initiator's, whose requests send no
        // Referer and no cookies. It takes the policy container, with the
        // embedder policy, of the document that started its navigation, as it
        // was when the navigation started, as a local URL's document does, and
        // keeps its URL, which a navigation to a fragment then changes. Its
        // document isolation policy is that document's too.
        const auto started = about_blank_navigations_.find(committed.replaces);
        const GURL url(committed.url);
        if (started == about_blank_navigations_.end() ||
            started->second.kind != PageLocalNavigationKind::kDataUrl ||
            started->second.initiator != committed.initiator ||
            !url.is_valid() || !url.SchemeIs(url::kDataScheme)) {
          Refuse("a data: URL's document whose navigation did not start");
          return;
        }
        if (committed.credentialless != started->second.credentialless) {
          Refuse("a document that is not as credentialless as its navigation");
          return;
        }
        record = LocalRecordOf(started->second, committed.parent);
        context.origin = url::Origin::Resolve(url, started->second.origin);
        context.coep = started->second.coep;
        context.dip = started->second.dip;
        context.response_sandboxed_origin =
            started->second.response_sandboxed_origin;
        context.policy_container = base::MakeRefCounted<PolicyContainer>(
            std::move(started->second.policies));
        context.security_state = started->second.security_state;
        context.required_csp = std::move(started->second.required_csp);
        about_blank_navigations_.erase(started);
        context.url = url;
      }
      // NavigationRequest::CheckResponseAdherenceToCoep(), which the Page has
      // made: an error page in place of one that its parent's embedder policy
      // blocks, which is an about:blank's or a data: URL's alone, and never a
      // credentialless one's (CoepBlockIframe()).
      if ((committed.source == PageDocumentSource::kAboutBlank ||
           committed.source == PageDocumentSource::kDataUrl) &&
          !top_level && !context.credentialless &&
          CompatibleWithCrossOriginIsolated(
              contexts_.at(committed.parent).coep.value) &&
          !CompatibleWithCrossOriginIsolated(context.coep.value)) {
        Refuse("a document that its parent's embedder policy blocks");
        return;
      }
      // Each document that a frame makes without the network is in its page's
      // agent cluster, as one that the network gives is.
      context.cross_origin_isolated =
          !top_level && AgentIsCrossOriginIsolated(committed.parent);
      replaced = committed.replaces;
      break;
    }
    case PageDocumentSource::kReplacement: {
      // A document that takes the place of its frame's current document at
      // the same URL, of the same origin, with no navigation: the result of
      // an xml-stylesheet transform, or the string of a javascript: URL's
      // script, which Blink commits from a static response with the
      // navigation's parameters of the document
      // that it replaces (CreateWebNavigationParamsToCloneDocument()), and
      // that document's origin, policy container and permissions policy, and
      // which Chrome's browser hears of as no navigation
      // (DidCommitDocumentReplacementNavigation()). So it has all of that
      // document's state here, and the requests that it makes are new.
      const auto replaces = contexts_.find(committed.replaces);
      if (replaces == contexts_.end() || replaces->second.is_worker ||
          replaces->second.parent != committed.parent) {
        Refuse(
            "a document that does not take the place of its frame's document");
        return;
      }
      const Context& old = replaces->second;
      if (GURL(committed.url) != old.url) {
        Refuse("a replacement at another URL than its frame's document's");
        return;
      }
      if (committed.sandboxed_origin != old.sandboxed_origin ||
          committed.credentialless != old.credentialless ||
          committed.downloads_sandboxed != old.downloads_sandboxed) {
        Refuse("a replacement whose flags are not its frame's document's");
        return;
      }
      // The URL that the browser last committed stays, which a document.open()
      // before may have left behind the document's.
      context = old;
      context.response_urls.clear();
      if (!context.replaced_first) {
        context.replaced_first = committed.replaces;
      }
      // Its cookie URL is its own URL, which a navigation within the old
      // document may have changed, as Blink's DocumentInit has it for the
      // cloned navigation, so an about:blank's or a srcdoc's result, and the
      // about:blank documents of its frames, have no cookies.
      context.cookie_url = GURL(committed.url);
      replaced = committed.replaces;
      break;
    }
  }
  // NavigationRequest::GetOriginToCommit(): an opaque origin, made for the one
  // that the document would have, without allow-same-origin, which no document
  // under one that lacks it has.
  // A replacement keeps the opaque origin of the document that it replaces,
  // as Blink takes the previous one for it.
  // A top-level document is in the sandbox of its window, which only a
  // window that a page opened may have, of its opener's.
  const WindowScope* const window =
      top_level ? &windows_.at(context.window) : nullptr;
  if (window && window->closed) {
    Refuse("a document of a window that has closed");
    return;
  }
  if (committed.source == PageDocumentSource::kReplacement) {
  } else if (committed.sandboxed_origin) {
    if (window && !window->sandboxed_origin) {
      Refuse("a top-level document in a sandbox");
      return;
    }
    context.sandboxed_origin = true;
    context.origin = context.origin.DeriveNewOpaqueOrigin();
  } else if (window ? window->sandboxed_origin
                    : ContextSandboxesOrigin(contexts_.at(committed.parent))) {
    // A frame's sandbox takes its parent's active sandbox flags, those of
    // its policies too.
    Refuse("a document outside the sandbox of its parent");
    return;
  }
  // So do the policies that sandbox the origin of a document, its response's
  // or the one that its parent required of it, or an about:blank's
  // initiator's, as the policy container that it takes has them, and as the
  // Page gives it: it asks as that origin, a top-level document too.
  if (committed.source != PageDocumentSource::kReplacement &&
      context.response_sandboxed_origin && !context.origin.opaque()) {
    context.origin = context.origin.DeriveNewOpaqueOrigin();
  }
  // So does a sandbox that withholds downloads.
  if (committed.downloads_sandboxed && window && !window->downloads_sandboxed) {
    Refuse("a top-level document in a sandbox");
    return;
  }
  if (!committed.downloads_sandboxed &&
      (window ? window->downloads_sandboxed
              : ContextWithholdsDownloads(contexts_.at(committed.parent)))) {
    Refuse("a document outside the sandbox of its parent");
    return;
  }
  // A top-level document is never credentialless, and each document under a
  // credentialless one is, as RenderFrameHostImpl has them.
  if (context.credentialless && top_level) {
    Refuse("a top-level document that is credentialless");
    return;
  }
  if (!context.credentialless && !top_level &&
      committed.source != PageDocumentSource::kErrorPage &&
      contexts_.at(committed.parent).credentialless) {
    Refuse("a document that is not credentialless under a credentialless one");
    return;
  }
  // A frame's document goes on with the document sequence of the record that
  // its traversal named, or of the document that it replaces, as the Page
  // says, which it cannot of none, nor of a record that a redirect left. The
  // record and the document are its frame's, as each traversal's and each
  // commit's checks have it. The library takes nothing of it for a top-level
  // document, a replacement, which keeps all of its document's state, or an
  // error page, which has no history bases.
  const bool continues_document_sequence =
      !top_level && committed.continues_document_sequence &&
      committed.source != PageDocumentSource::kReplacement &&
      committed.source != PageDocumentSource::kErrorPage;
  if (continues_document_sequence && traversal_redirected) {
    Refuse(
        "a document that goes on with the document sequence of a record that "
        "a redirect left");
    return;
  }
  if (continues_document_sequence && !traversal_document &&
      !contexts_.contains(replaced)) {
    Refuse("a frame's first document that goes on with a document sequence");
    return;
  }
  last_context_id_ = committed.document;
  if (!top_level) {
    // It takes the place of its frame's document, and of everything under
    // that, whose messages all came before this, and keeps what its frame's
    // element last said.
    scoped_refptr<HistoryBases> replaced_bases;
    if (const auto old = contexts_.find(replaced); old != contexts_.end()) {
      context.frame_credentialless = old->second.frame_credentialless;
      context.frame_downloads_sandboxed = old->second.frame_downloads_sandboxed;
      context.frame_csp_attribute = old->second.frame_csp_attribute;
      context.frame = old->second.frame;
      replaced_bases = old->second.history_bases;
      if (committed.source == PageDocumentSource::kReplacement) {
        RetargetFrameNavigations(replaced, committed.document);
      }
      ForgetContexts(ContextsUnder(replaced));
    } else {
      // A new frame's first document.
      context.frame = ++last_frame_;
    }
    // Its history bases, which it shares with each document of its document
    // sequence: those of the record whose traversal made it again, or of the
    // document that it replaces, where it goes on with that sequence, and
    // else the URL that it committed at alone. A replacement shares those of
    // the document that it replaces, as it keeps all its state, and an error
    // page has none, as the record that it holds is of the navigation that
    // failed.
    if (committed.source != PageDocumentSource::kReplacement &&
        committed.source != PageDocumentSource::kErrorPage) {
      scoped_refptr<HistoryBases>& shared =
          traversal_document ? remade_bases : replaced_bases;
      if (continues_document_sequence && shared) {
        context.history_bases = std::move(shared);
      } else {
        context.history_bases =
            base::MakeRefCounted<HistoryBases>(context.url, context.origin);
      }
      context.committed_url = context.url;
    }
    AddContext(committed.document, std::move(context));
    PushDeferredConsole(std::move(deferred_console));
    KeepRecord(committed.document, std::move(record));
    // A replacement takes a copy of the record of the document that it
    // replaces, as the top-level one's below.
    if (committed.source == PageDocumentSource::kReplacement) {
      CopyRecord(replaced, committed.document);
    }
    return;
  }
  const GURL url = context.url;
  const uint64_t window_id = context.window;
  // A replacement goes where the document that it replaces went, with a copy
  // of that document's record, which a traversal to their entry repeats,
  // while the entries that the replaced document made before keep its own,
  // the status of that navigation, and its watch of the cookies of a no-store
  // response, and with no navigation that the caller hears of.
  if (committed.source == PageDocumentSource::kReplacement) {
    std::optional<bool> watched_cookie_changed;
    if (const auto found = no_store_watches_.find(replaced);
        found != no_store_watches_.end()) {
      watched_cookie_changed = found->second.cookie_changed;
    }
    // A restore that the Page has been asked for, and a navigation to
    // about:blank or to a blob: URL that waits, go on in its place, as a
    // frame's do.
    std::optional<PendingRestore> restore =
        std::move(windows_.at(window_id).pending_restore);
    auto started = about_blank_navigations_.extract(replaced);
    ReplaceTopLevelDocument(committed.document, std::move(context));
    windows_.at(window_id).pending_restore = std::move(restore);
    if (started) {
      started.key() = committed.document;
      about_blank_navigations_.insert(std::move(started));
    }
    CopyRecord(replaced, committed.document);
    if (watched_cookie_changed) {
      WatchNoStoreCookies(committed.document, url);
      no_store_watches_.at(committed.document).cookie_changed =
          *watched_cookie_changed;
    }
    return;
  }
  context.entry_has_user_activation =
      record && record->fetch.has_user_activation;
  ReplaceTopLevelDocument(committed.document, std::move(context));
  KeepRecord(committed.document, std::move(record));
  windows_.at(window_id).top_level_status = navigated_status.value_or(0);
  // A document of a no-store response is watched for changes to its URL's
  // cookies, which keep the back/forward cache from restoring it, from now:
  // its response's own have come by then, which Chrome's listener ignores.
  if (navigated_no_store && url.SchemeIsHTTPOrHTTPS()) {
    WatchNoStoreCookies(committed.document, url);
  }
  // The navigation's document has taken the place of the Page's, after every
  // message of the old one, its load among them.
  if (navigated_status) {
    PushNavigated(window_id, url.spec(), *navigated_status, net::OK);
  }
  // NavigationRequest's deferred console messages, which go to the console of
  // the document that it commits.
  for (int i = 0; i < coop_ignored; ++i) {
    PageEvent event;
    event.type = MITTO_PAGE_EVENT_CONSOLE;
    event.level = static_cast<int32_t>(ConsoleLevel::kError);
    event.message = std::string(kCoopIgnoredOnUntrustworthyOrigin);
    PushReport(std::move(event));
  }
  if (dip_ignored) {
    PageEvent event;
    event.type = MITTO_PAGE_EVENT_CONSOLE;
    event.level = static_cast<int32_t>(ConsoleLevel::kError);
    event.message = std::string(kDipIgnoredOnUntrustworthyOrigin);
    PushReport(std::move(event));
  }
  PushDeferredConsole(std::move(deferred_console));
}

void PageHost::WatchNoStoreCookies(uint64_t document, const GURL& url) {
  NoStoreWatch& watch = no_store_watches_[document];
  watch.subscription =
      network_->cookie_store().GetChangeDispatcher().AddCallbackForUrl(
          url, std::nullopt,
          base::BindRepeating(
              [](PageHost* host, uint64_t document,
                 const net::CookieChangeInfo& change) {
                if (const auto found = host->no_store_watches_.find(document);
                    found != host->no_store_watches_.end()) {
                  found->second.cookie_changed = true;
                }
              },
              base::Unretained(this), document));
}

void PageHost::ReplaceTopLevelDocument(uint64_t id, Context context) {
  // A restore that the Page has not made by now never comes.
  WindowScope& window = windows_.at(context.window);
  window.pending_restore.reset();
  // The window's contexts go, with what waits for them, and their keepalive
  // requests go on without them, which the Page, which let them go, hears
  // ended. A stored document's stay its own, as its storage does.
  const std::set<uint64_t> going = ContextsOfWindow(context.window);
  ForgetContexts(going);
  AddContext(id, std::move(context));
  // Only the top-level documents and the stored ones stay watched.
  std::erase_if(no_store_watches_, [&going](const auto& entry) {
    return going.contains(entry.first);
  });
}

std::set<uint64_t> PageHost::ContextsOfWindow(uint64_t window) const {
  std::set<uint64_t> of_window;
  for (const auto& [id, context] : contexts_) {
    if (context.window == window) {
      of_window.insert(id);
    }
  }
  return of_window;
}

void PageHost::OnDocumentStored(uint64_t document) {
  const auto found = contexts_.find(document);
  if (found == contexts_.end() || found->second.is_worker ||
      found->second.parent != kNoDocument) {
    Refuse("a stored document that is not the top-level one");
    return;
  }
  // The Page's cache keeps a document with no frames or workers under it,
  // and no more than six of a window besides one that a traversal may
  // restore, as each tab's cache in Chrome.
  const uint64_t window = found->second.window;
  if (ContextsUnder(document).size() != 1 ||
      static_cast<size_t>(
          std::ranges::count_if(stored_documents_, [window](const auto& entry) {
            return entry.second.context.window == window;
          })) > kBackForwardCacheSize) {
    Refuse("a stored document that the back/forward cache cannot keep");
    return;
  }
  StoredDocument& stored = stored_documents_[document];
  stored.context = std::move(found->second);
  stored.status = windows_.at(window).top_level_status;
  contexts_.erase(found);
  if (indexed_db_) {
    indexed_db_->DidBecomeInactive(document);
  }
}

bool PageHost::DisallowInactiveContext(uint64_t id) {
  const auto found = stored_documents_.find(id);
  if (found == stored_documents_.end()) {
    return true;
  }
  if (const std::optional<PendingRestore>& restore =
          windows_.at(found->second.context.window).pending_restore;
      restore && restore->document == id) {
    return true;
  }
  if (!found->second.evicting) {
    found->second.evicting = true;
    if (channel_) {
      channel_->Send(EncodeEvictDocument(id));
    }
    // Who waits for its storage does not wait for the Page. From a task of its
    // own, as what asks may be of what goes.
    base::SequencedTaskRunner::GetCurrentDefault()->PostTask(
        FROM_HERE,
        base::BindOnce(&PageHost::ForgetStorageOf, weak_factory_.GetWeakPtr(),
                       std::set<uint64_t>{id}));
  }
  return false;
}

void PageHost::OnDocumentRestored(uint64_t document) {
  const auto found = stored_documents_.find(document);
  const std::optional<PendingRestore>* const restore =
      found != stored_documents_.end()
          ? &windows_.at(found->second.context.window).pending_restore
          : nullptr;
  if (!restore || !*restore || (*restore)->document != document) {
    Refuse("a restored document that the library did not ask to restore");
    return;
  }
  StoredDocument stored = std::move(found->second);
  stored_documents_.erase(found);
  const std::string url = stored.context.url.spec();
  const uint64_t window = stored.context.window;
  ReplaceTopLevelDocument(document, std::move(stored.context));
  windows_.at(window).top_level_status = stored.status;
  // Blink's PermissionStatus listens again with the state that it knew, and
  // the browser tells it if that changed meanwhile.
  if (contexts_.at(document).asked_local_network_permissions) {
    SendLocalNetworkPermissions(document, /*question=*/0);
  }
  PushNavigated(window, url, stored.status, net::OK, /*restored=*/true);
}

void PageHost::OnDocumentEvicted(uint64_t document) {
  const auto found = stored_documents_.find(document);
  if (found == stored_documents_.end()) {
    Refuse("an evicted document that the back/forward cache does not keep");
    return;
  }
  std::optional<PendingRestore>& restore =
      windows_.at(found->second.context.window).pending_restore;
  stored_documents_.erase(found);
  no_store_watches_.erase(document);
  // Its keepalive requests outlive it, and the Page, which let them go,
  // hears that they ended.
  const std::set<uint64_t> gone = {document};
  LetKeepaliveRequestsGo(&gone);
  ForgetStorageOf(gone);
  if (restore && restore->document == document) {
    restore.reset();
  }
}

void PageHost::OnAboutBlankNavigation(uint64_t document,
                                      uint64_t initiator_id,
                                      PageLocalNavigationKind kind,
                                      uint32_t policy_count,
                                      const std::string& url_spec) {
  // The browser's NavigationRequest takes the initiator's origin and policy
  // container as the navigation begins, so the about:blank, data: or blob:
  // URL's document has them though the initiator goes first. The newest
  // navigation of the frame takes the place of one that waits, and one that
  // ended with no document leaves nothing to commit. The caller hears of the
  // top-level frame's blob: navigations, as of those through the Session.
  const bool top_level = contexts_.at(document).parent == kNoDocument;
  const uint64_t window = contexts_.at(document).window;
  if (LocalNavigationEnded(kind)) {
    const auto ended = about_blank_navigations_.find(document);
    if (ended == about_blank_navigations_.end()) {
      return;
    }
    if (top_level && ended->second.kind == PageLocalNavigationKind::kBlobUrl) {
      // A download, as a response that is no document is, or with no
      // response, as a newer navigation took its place.
      if (kind == PageLocalNavigationKind::kDownloaded) {
        PushNavigated(window, ended->second.url.spec(), 200, net::ERR_ABORTED);
      } else {
        PushNavigated(window, ended->second.url.spec(), 0, net::ERR_ABORTED);
      }
    }
    // A blob: URL's download that a sandbox withholds warns as a response's
    // does (WarnIfDownloadWithheld()). A data: URL's ends with no word of
    // whether it was a download (Known Gap).
    if (kind == PageLocalNavigationKind::kDownloaded &&
        ended->second.downloads_withheld) {
      WarnOfDownloadInSandbox(window);
    }
    about_blank_navigations_.erase(ended);
    return;
  }
  const auto initiator = contexts_.find(initiator_id);
  if (contexts_.at(document).is_worker || initiator == contexts_.end() ||
      initiator->second.is_worker) {
    Refuse("an about:blank whose initiator is not one of the Page's documents");
    return;
  }
  // A srcdoc takes its parent's policies, whichever document started it.
  if (kind == PageLocalNavigationKind::kSrcdoc &&
      contexts_.at(document).parent != initiator_id) {
    Refuse("a srcdoc whose policies are not its frame's parent's");
    return;
  }
  const GURL url(url_spec);
  if (LocalNavigationNamesUrl(kind) &&
      (!url.is_valid() || !url.SchemeIsBlob())) {
    Refuse("a blob: navigation to a URL that is not a blob: one");
    return;
  }
  if (kind == PageLocalNavigationKind::kBlobUrlNotFound) {
    // Chrome's browser fails a blob: URL that names no Blob of the
    // initiator's with ERR_FILE_NOT_FOUND, and the top-level frame keeps its
    // document, as for any navigation that fails without a response, while a
    // frame commits an error page of its own, without what was deferred to
    // the console of an error page that waited, nor the record of its
    // request.
    error_page_console_.erase(document);
    failed_frame_navigations_.erase(document);
    if (top_level) {
      PageEvent started;
      started.type = MITTO_PAGE_EVENT_NAVIGATION_STARTED;
      started.url = url.spec();
      PushOfWindow(window, std::move(started));
      PushNavigated(window, url.spec(), 0, net::ERR_FILE_NOT_FOUND);
    }
    return;
  }
  // A blob: URL's document has the URL's origin, which only its initiator's
  // origin may have made, as the Page's registry holds Blobs for, as for a
  // worker of a blob: URL; a blob:null one's is a Known Gap.
  if (kind == PageLocalNavigationKind::kBlobUrl) {
    const url::Origin url_origin = url::Origin::Create(url);
    if (url_origin.opaque() ||
        !initiator->second.origin.IsSameOriginWith(url_origin)) {
      Refuse(
          "a blob: navigation to a URL of another origin than its "
          "initiator's");
      return;
    }
    if (top_level) {
      PageEvent started;
      started.type = MITTO_PAGE_EVENT_NAVIGATION_STARTED;
      started.url = url.spec();
      PushOfWindow(window, std::move(started));
    }
  }
  // It takes the place of an error page that waits to commit, with what was
  // deferred to its console.
  error_page_console_.erase(document);
  failed_frame_navigations_.erase(document);
  AboutBlankNavigation& started = about_blank_navigations_[document];
  started.kind = kind;
  started.initiator = initiator_id;
  started.url = url;
  started.origin = initiator->second.origin;
  started.response_sandboxed_origin = InheritsResponseSandbox(initiator_id);
  // What withholds a blob: URL's download, as OnRequest() works it out: the
  // initiator's sandbox, and a frame's element's and its parent's, or the
  // sandbox that a window took from its opener.
  const Context& current = contexts_.at(document);
  started.downloads_withheld =
      ContextWithholdsDownloads(initiator->second) ||
      (top_level ? windows_.at(current.window).downloads_sandboxed
                 : (current.frame_downloads_sandboxed ||
                    ContextWithholdsDownloads(contexts_.at(current.parent))));
  started.coep = initiator->second.coep;
  started.dip = initiator->second.dip;
  started.coop = OpenerCoopOf(initiator_id);
  started.cookie_url = CookieUrlOf(initiator->second);
  started.security_state = initiator->second.security_state;
  // The policies that the Page took of the initiator as the navigation
  // started, before its navigate event and beforeunload, whose listeners may
  // have added a meta element's since: the first that the Session holds, of
  // a list that only grows, all of them at most, as one past what a message
  // carries never got here (322).
  const std::vector<network::ContentSecurityPolicy>& policies =
      initiator->second.policy_container->data;
  started.policies.assign(
      policies.begin(),
      policies.begin() + std::min<size_t>(policy_count, policies.size()));
  // NavigationRequest::SetupCSPEmbeddedEnforcement() of a frame's navigation,
  // as the Page makes it and tells the parent's console of, and
  // CheckCSPEmbeddedEnforcement(), which a local URL's document passes: it
  // enforces the required policy, with its parent's origin for 'self', after
  // those that it inherits (IncorporateDeliveredPoliciesForLocalURL()). A
  // data: URL's scheme is all of it that the setup reads.
  if (const uint64_t parent = contexts_.at(document).parent;
      parent != kNoDocument) {
    const GURL local_url =
        kind == PageLocalNavigationKind::kAboutBlank ? GURL(url::kAboutBlankURL)
        : kind == PageLocalNavigationKind::kSrcdoc  ? GURL(url::kAboutSrcdocURL)
        : kind == PageLocalNavigationKind::kDataUrl ? GURL("data:,")
                                                    : url;
    started.required_csp = SetUpRequiredCsp(document, parent, local_url,
                                            /*tells_parent=*/false);
    if (started.required_csp) {
      network::AllowsBlanketEnforcementOfRequiredCSP(
          LastCommittedOriginOf(parent), local_url,
          /*allow_csp_from=*/nullptr, *started.required_csp);
      started.policies.push_back(*started.required_csp);
      // Its sandbox withholds the document's origin as a response's does.
      started.response_sandboxed_origin =
          started.response_sandboxed_origin ||
          PolicySandboxesOrigin(started.required_csp->header.header_value);
    }
  }
  // IsDocumentToCommitAnonymous(), as the navigation starts.
  const Context& frame = contexts_.at(document);
  started.credentialless =
      frame.frame_credentialless || (frame.parent != kNoDocument &&
                                     contexts_.at(frame.parent).credentialless);
}

void PageHost::OnLocalTraversal(uint64_t document,
                                uint64_t record_id,
                                const std::string& url_spec,
                                uint64_t number) {
  // NavigationRequest of a traversal to a FrameNavigationEntry of a local
  // URL: it takes the entry's initiator origin and the policy container that
  // the entry kept (NavigationPolicyContainerBuilder::ComputeFinalPolicies()),
  // its CSP Embedded Enforcement's too, whatever the frame's element says
  // now, and only what the library kept, never what the Page names. Its
  // sandbox is the frame's now, as the Page commits it, and whether it is
  // credentialless, as Chrome 157 does. The library answers its number with
  // the end of a request alone, as one that goes nowhere through the
  // Session ends, and the Page commits only once it hears net::OK.
  // Only a document sends type 72, which the dispatch holds it to.
  if (number <= last_request_number_) {
    Refuse(base::StrCat({"a local traversal numbered ",
                         base::NumberToString(number),
                         ", after a request numbered ",
                         base::NumberToString(last_request_number_)}));
    return;
  }
  last_request_number_ = number;
  const auto answer = [this, number](int net_error) {
    PageResponseEnded ended;
    ended.number = number;
    ended.net_error = net_error;
    channel_->Send(EncodeResponseEnded(ended));
  };
  const Context& context = contexts_.at(document);
  const auto found = records_.find(record_id);
  if (found == records_.end()) {
    // One that the bound let go of, though the Page holds it, goes nowhere,
    // as a traversal through the Session to such a record does.
    if (evicted_records_.contains(record_id)) {
      answer(net::ERR_ABORTED);
      return;
    }
    Refuse("a local traversal to a document that the library has no record of");
    return;
  }
  const NavigationRecord& record = found->second;
  if (!record.local) {
    Refuse("a local traversal to a document that the network gave");
    return;
  }
  // Only of the same frame's, as the record of each document that its frame
  // showed is, its first document's too, under the parent that the frame has
  // always had.
  if (record.frame != context.frame || record.parent != context.parent) {
    Refuse("a local traversal to a document of another frame");
    return;
  }
  // To the document's URL, or one that a navigation within it gave it, an
  // about:blank's at any fragment, as the library keeps about:blank alone.
  // One that the library may have let go of since goes nowhere, as a
  // traversal through the Session to it does.
  const GURL url(url_spec);
  const bool at_url =
      record.local->kind == PageLocalNavigationKind::kAboutBlank
          ? url.IsAboutBlank()
          : url == record.url ||
                std::ranges::find(record.same_document_urls, url) !=
                    record.same_document_urls.end();
  if (!at_url) {
    if (record.same_document_urls_dropped) {
      answer(net::ERR_ABORTED);
      return;
    }
    Refuse("a local traversal to another URL than its document's");
    return;
  }
  const NavigationRecord::LocalDocument& local = *record.local;
  error_page_console_.erase(document);
  failed_frame_navigations_.erase(document);
  AboutBlankNavigation& started = about_blank_navigations_[document];
  started = AboutBlankNavigation();
  started.kind = local.kind;
  started.initiator = record_id;
  started.url = local.kind == PageLocalNavigationKind::kBlobUrl ? url : GURL();
  started.origin = local.origin;
  started.coep = local.coep;
  started.dip = local.dip;
  started.cookie_url = local.cookie_url;
  started.response_sandboxed_origin = local.response_sandboxed_origin;
  started.policies = local.policies;
  started.security_state = local.security_state;
  started.required_csp = local.required_csp;
  started.traversal = true;
  started.history_bases = record.history_bases;
  // What withholds a blob: URL's download now: the frame's element's sandbox
  // and its parent's.
  started.downloads_withheld =
      context.frame_downloads_sandboxed ||
      ContextWithholdsDownloads(contexts_.at(context.parent));
  // IsDocumentToCommitAnonymous(), as the traversal starts.
  started.credentialless = context.frame_credentialless ||
                           contexts_.at(context.parent).credentialless;
  answer(net::OK);
}

// static
std::optional<PageHost::NavigationRecord> PageHost::LocalRecordOf(
    const AboutBlankNavigation& started,
    uint64_t parent) {
  if (parent == kNoDocument) {
    return std::nullopt;
  }
  NavigationRecord record;
  record.parent = parent;
  NavigationRecord::LocalDocument& local = record.local.emplace();
  local.kind = started.kind;
  local.origin = started.origin;
  local.coep = started.coep;
  local.dip = started.dip;
  local.cookie_url = started.cookie_url;
  local.response_sandboxed_origin = started.response_sandboxed_origin;
  local.policies = started.policies;
  local.security_state = started.security_state;
  local.required_csp = started.required_csp;
  return record;
}

void PageHost::OnDocumentOpened(uint64_t document, uint64_t opener_id) {
  // DidOpenDocumentInputStream(): a document that one of another window and
  // of its origin opened takes the opener's URL, without its fragment, as the
  // browser takes it, and Blink's Document::open() its cookie URL, from the
  // library's own record of the opener, never from what the Page says.
  Context& context = contexts_.at(document);
  const auto opener = contexts_.find(opener_id);
  if (context.is_worker || opener == contexts_.end() ||
      opener->second.is_worker || opener_id == document ||
      opener->second.origin != context.origin) {
    Refuse("a document that no document of its origin opened");
    return;
  }
  // The window's initial about:blank is no longer its initial empty document,
  // so the next response's Cross-Origin-Opener-Policy has no exception for it.
  // Upstream: content/browser/renderer_host/frame_tree_node.cc
  context.initial_empty_document = false;
  const GURL url = opener->second.url.GetWithoutRef();
  // Document::open() sets no URL for an about:srcdoc opener.
  const bool changed = url != context.url && !url.IsAboutSrcdoc();
  // A frame's document may then take the URLs of the opener's class within
  // itself, and so may each that a traversal to one of its entries makes
  // again.
  if (changed && context.history_bases) {
    switch (AddHistoryBase(*context.history_bases, context.origin, url)) {
      case HistoryBaseAdded::kKept:
        break;
      case HistoryBaseAdded::kTooManyClasses:
        Refuse(base::StrCat({"a document that document.open() gave more than ",
                             base::NumberToString(kMaxHistoryBases),
                             " classes of URL"}));
        return;
      case HistoryBaseAdded::kTooManyBytes:
        Refuse(base::StrCat(
            {"a document that document.open() gave more than ",
             base::NumberToString(kMaxHistoryBaseBytes / (1024 * 1024)),
             " MiB of URLs"}));
        return;
    }
  }
  context.cookie_url = CookieUrlOf(opener->second);
  if (changed) {
    if (!context.url_before_open) {
      context.url_before_open = context.url;
    }
    context.url = url;
  }
  // The Page's URL is its top-level document's.
  if (!changed || context.parent != kNoDocument) {
    return;
  }
  if (const auto found = records_.find(document);
      found != records_.end() && url.IsAboutBlank()) {
    found->second.had_about_blank = true;
  }
  PageEvent event;
  event.type = MITTO_PAGE_EVENT_URL_CHANGED;
  event.url = url.spec();
  PushOfWindow(context.window, std::move(event));
}

void PageHost::OnWindowOpened(const PageWindowOpened& opened) {
  // Chrome's pop-up blocker lets a page open a window only with the user's
  // activation, which the window uses up, or where its content setting allows
  // pop-ups, as a Session that allows them does. How long an activation holds,
  // and what else has used it up, the Page alone knows, so a window that comes
  // late is no reason to refuse it.
  if (!options_.start.allow_popups) {
    if (!windows_allowed_) {
      Refuse("a window opened without an input that allows it");
      return;
    }
    --windows_allowed_;
  }
  if (opening_window_) {
    Refuse("a window opened before the initial about:blank of the one before");
    return;
  }
  if (opened.window <= last_context_id_) {
    Refuse(
        base::StrCat({"a window numbered ", base::NumberToString(opened.window),
                      ", after a context numbered ",
                      base::NumberToString(last_context_id_)}));
    return;
  }
  const auto opener = contexts_.find(opened.opener);
  if (opener == contexts_.end() || opener->second.is_worker) {
    Refuse("a window opened by no current document of the Page's");
    return;
  }
  const Context& opener_context = opener->second;
  OpeningWindow& opening = opening_window_.emplace();
  opening.opened = opened;
  // Blink's CreateNewWindow() gives the window the sandbox flags of the
  // opener's document, those of its policies too, unless they let it escape.
  opening.opener_sandboxes_origin = ContextSandboxesOrigin(opener_context);
  opening.opener_withholds_downloads =
      ContextWithholdsDownloads(opener_context);
  Context& initial = opening.initial;
  initial.window = opened.window;
  initial.url = GURL(url::kAboutBlankURL);
  initial.initial_empty_document = true;
  // Blink's CreateNewWindow() has the opener's window's sessionStorage copied
  // for a window that noopener does not ask to have no opener, which the two
  // change apart from then on.
  if (!(opened.flags & kWindowNoOpener)) {
    if (const std::unique_ptr<SessionStorageNamespace>& session_storage =
            windows_.at(opener_context.window).session_storage) {
      opening.session_storage = session_storage->Clone();
    }
  }
  // RenderFrameHostImpl::CreateNewWindow() opens a window that a
  // credentialless document opens with no opener, as one that noopener asks
  // for, and so one that CoopSuppressOpener() suppresses the opener of, with
  // the copy of the sessionStorage all the same. One with no opener, which
  // Chrome's browser opens, has an opaque origin and nothing else of the
  // opener's. The library tells both for itself.
  if ((opened.flags & kWindowNoOpener) || opener_context.frame_tree.nonce ||
      CoopSuppressOpener(contexts_.at(TopDocumentOf(opened.opener)).coop,
                         IsSameOriginWithTop(opened.opener))) {
    opening.no_opener = true;
    return;
  }
  // RenderFrameHostImpl::CreateNewWindow(): the initial about:blank of a
  // window with an opener has the opener's origin, its policy container,
  // with its embedder policy and its document isolation policy, and its
  // cookie URL, as a frame's has its parent's.
  initial.origin = opener_context.origin;
  initial.coep = opener_context.coep;
  initial.dip = opener_context.dip;
  initial.cookie_url = CookieUrlOf(opener_context);
  initial.policy_container = base::MakeRefCounted<PolicyContainer>(
      opener_context.policy_container->data);
  initial.security_state = opener_context.security_state;
  initial.coop = OpenerCoopOf(opened.opener);
}

bool PageHost::OpenWindow(const PageDocumentCommitted& committed,
                          Context& context) {
  OpeningWindow opening = *std::move(opening_window_);
  opening_window_.reset();
  // Its sandbox is its opener's, or none, where the opener's lets it escape.
  if ((committed.sandboxed_origin && !opening.opener_sandboxes_origin) ||
      (committed.downloads_sandboxed && !opening.opener_withholds_downloads)) {
    Refuse("a window in a sandbox that its opener is not in");
    return false;
  }
  const bool sandboxed = (opening.opened.flags & kWindowSandboxed) != 0;
  if ((committed.sandboxed_origin || committed.downloads_sandboxed) &&
      !sandboxed) {
    Refuse("a window in a sandbox that message 340 did not tell of");
    return false;
  }
  const bool credentialless = context.credentialless;
  const bool downloads_sandboxed = context.downloads_sandboxed;
  context = std::move(opening.initial);
  context.credentialless = credentialless;
  context.downloads_sandboxed = downloads_sandboxed;
  WindowScope& window = windows_[committed.document];
  window.number = ++last_window_number_;
  window.sandboxed_origin = committed.sandboxed_origin;
  window.downloads_sandboxed = committed.downloads_sandboxed;
  window.sandboxed = sandboxed;
  window.no_opener = opening.no_opener;
  window.session_storage = std::move(opening.session_storage);
  PageEvent event;
  event.type = MITTO_PAGE_EVENT_WINDOW_OPENED;
  event.window = window.number;
  event.url = url::kAboutBlankURL;
  Push(std::move(event));
  return true;
}

void PageHost::OnWindowClosed(uint64_t window_id) {
  WindowScope* const window = OpenWindowScope(window_id);
  if (!window || window_id == kOwnWindow) {
    Refuse("the close of a window that is not open");
    return;
  }
  // The Page lets each document of the window that its back/forward cache
  // kept go first.
  if (std::ranges::any_of(stored_documents_, [window_id](const auto& entry) {
        return entry.second.context.window == window_id;
      })) {
    Refuse("the close of a window whose stored document has not gone");
    return;
  }
  // Its contexts go, with what waits for them, and their keepalive requests
  // go on without them, as a tab's that closes in Chrome; its records with
  // its session history; and the navigations whose responses came for it,
  // which no document of it takes now. Its sessionStorage goes once the
  // Page binds no area of it.
  const std::set<uint64_t> going = ContextsOfWindow(window_id);
  ForgetContexts(going);
  std::erase_if(no_store_watches_, [&going](const auto& entry) {
    return going.contains(entry.first);
  });
  std::erase_if(records_, [window_id](const auto& entry) {
    return entry.second.window == window_id;
  });
  std::erase_if(navigation_responses_, [window_id](const auto& entry) {
    return entry.second.window == window_id;
  });
  window->pending_restore.reset();
  window->closed = true;
  ReleaseSessionStorageOfClosedWindow(window_id);
  PageEvent event;
  event.type = MITTO_PAGE_EVENT_WINDOW_CLOSED;
  event.window = window->number;
  Push(std::move(event));
}

bool PageHost::MayHaveAboutBlankEntry(const Context& context) const {
  return context.parent == kNoDocument && !context.is_worker &&
         std::ranges::any_of(records_, [&context](const auto& entry) {
           return entry.second.had_about_blank &&
                  entry.second.window == context.window &&
                  context.origin.IsSameOriginWith(entry.second.url);
         });
}

void PageHost::OnSameDocumentNavigation(uint64_t document,
                                        const std::string& url) {
  // RenderFrameHostImpl::ValidateURLAndOrigin() for a same-document URL: one
  // that the history API gives the document, as MayTakeWithinDocument() lets
  // it, which keeps its origin. A URL that document.open() gives a document,
  // the library hears of with type 73. A traversal takes a frame's document
  // to the URL of any of its entries, which lies in the class of one of its
  // history bases, and the top-level document to the about:blank that
  // document.open() gave it or one before it of its origin, and from there to
  // any URL of its origin.
  Context& context = contexts_.find(document)->second;
  GURL& document_url = context.url;
  const GURL new_url(url);
  const bool is_entry_url =
      (new_url.IsAboutBlank() ||
       (document_url.IsAboutBlank() &&
        url::Origin::Create(new_url).IsSameOriginWith(context.origin))) &&
      MayHaveAboutBlankEntry(context);
  const bool in_history_bases =
      context.history_bases &&
      (HistoryBasesAdmit(*context.history_bases, context.origin, new_url) ||
       MayTakeWithinDocument(new_url, context.origin, context.committed_url));
  if (!new_url.is_valid() ||
      (!MayTakeWithinDocument(new_url, context.origin, document_url) &&
       !is_entry_url && !in_history_bases)) {
    Refuse("a same-document navigation to another origin");
    return;
  }
  document_url = new_url;
  context.url_before_open.reset();
  // A traversal may go back to an entry of this URL.
  if (const auto found = records_.find(document); found != records_.end()) {
    NavigationRecord& record = found->second;
    record.had_about_blank |= new_url.IsAboutBlank();
    const auto same = std::ranges::find(record.same_document_urls, new_url);
    if (same != record.same_document_urls.end()) {
      record.same_document_url_bytes -= same->spec().size();
      record.same_document_urls.erase(same);
    }
    record.same_document_urls.push_back(new_url);
    record.same_document_url_bytes += new_url.spec().size();
    while (record.same_document_urls.size() > kMaxSameDocumentUrls ||
           record.same_document_url_bytes > kMaxSameDocumentUrlBytes) {
      record.same_document_url_bytes -=
          record.same_document_urls.front().spec().size();
      record.same_document_urls.erase(record.same_document_urls.begin());
      record.same_document_urls_dropped = true;
    }
  }
  // The Page's URL is its top-level document's.
  if (context.parent != kNoDocument) {
    return;
  }
  PageEvent changed;
  changed.type = MITTO_PAGE_EVENT_URL_CHANGED;
  changed.url = new_url.spec();
  PushOfWindow(context.window, std::move(changed));
}

void PageHost::OnTraversalRequest(const PageTraversalRequest& traversal,
                                  uint64_t document) {
  if (traversal.number <= last_request_number_) {
    Refuse(base::StrCat({"a traversal numbered ",
                         base::NumberToString(traversal.number),
                         ", after a request numbered ",
                         base::NumberToString(last_request_number_)}));
    return;
  }
  last_request_number_ = traversal.number;
  if (RequestsInFlight() >= kMaxPageRequests) {
    Refuse(base::StrCat({"more than ", base::NumberToString(kMaxPageRequests),
                         " requests at once"}));
    return;
  }
  // The document that the traversal leaves: the top-level one, or a frame's,
  // whose frame a traversal of the joint session history navigates.
  const Context& context = contexts_.at(document);
  const bool top_level = context.parent == kNoDocument;
  const auto found = records_.find(traversal.record);
  if (found == records_.end()) {
    // One that the bound let go of, though the Page holds it, goes nowhere,
    // with no request.
    if (evicted_records_.contains(traversal.record)) {
      PageResponseEnded ended;
      ended.number = traversal.number;
      ended.net_error = net::ERR_ABORTED;
      channel_->Send(EncodeResponseEnded(ended));
      if (top_level) {
        PushNavigated(context.window, traversal.url, 0, net::ERR_ABORTED);
      }
      return;
    }
    Refuse("a traversal to a document that the library has no record of");
    return;
  }
  // Only a navigation of the same frame's, as the record of each document
  // that its frame showed is.
  if (found->second.frame != context.frame ||
      found->second.parent != context.parent ||
      found->second.window != context.window) {
    Refuse("a traversal to a document of another frame");
    return;
  }
  if (!top_level && traversal.stored_document != kNoDocument) {
    Refuse("a frame's traversal to a stored document");
    return;
  }
  // A document that the Page made has no request to repeat, and the Page
  // asks for none: it traverses to its entry with type 72 of kind 7 where the
  // document may take each of its entries' URLs within itself, and not at all
  // where document.open() and a navigation within the document gave one
  // another URL.
  if (found->second.local) {
    Refuse("a traversal through the Session to a document that the Page made");
    return;
  }
  // An entry of the navigation goes with the policy of its own request, which
  // the record keeps, whatever document asks.
  if (!traversal.same_document_entry &&
      traversal.referrer_policy != PageReferrerPolicy::kDocument) {
    Refuse("a referrer policy for a traversal to a navigation's entry");
    return;
  }
  const auto stored = stored_documents_.find(traversal.stored_document);
  if (traversal.stored_document != kNoDocument &&
      (stored == stored_documents_.end() ||
       stored->second.context.window != context.window)) {
    Refuse("a traversal to the entry of a document that is not stored");
    return;
  }
  const NavigationRecord& record = found->second;
  GURL url(traversal.url);
  // The caller hears of the top-level frame's navigations, not a frame's.
  if (top_level) {
    PageEvent started;
    started.type = MITTO_PAGE_EVENT_NAVIGATION_STARTED;
    started.url = traversal.url;
    PushOfWindow(context.window, std::move(started));
  }
  // Only to a URL that the library saw the document take: its navigation's,
  // or one that a navigation within it gave it, which the library may have
  // let go of since, and then the traversal goes nowhere, with no request.
  if (traversal.same_document_entry
          ? !url.SchemeIsHTTPOrHTTPS() ||
                std::ranges::find(record.same_document_urls, url) ==
                    record.same_document_urls.end()
          : url != record.url) {
    PageResponseEnded ended;
    ended.number = traversal.number;
    ended.net_error = net::ERR_ABORTED;
    channel_->Send(EncodeResponseEnded(ended));
    if (top_level) {
      PushNavigated(context.window, traversal.url, 0, net::ERR_ABORTED);
    }
    return;
  }
  // BackForwardCacheImpl::GetOrEvictEntry(): the entry that a stored
  // document was stored at restores it, with no request, unless its response
  // said no-store and a cookie of its URL has changed since, as
  // UpdateCanStoreToIncludeCacheControlNoStore() decides at the default
  // level, restore-unless-cookie-change. Then the traversal makes its
  // request, and the Page lets the document go.
  // The document was at the entry's URL as it was stored, so one of another
  // URL is another entry's.
  if (stored != stored_documents_.end() && !stored->second.evicting &&
      stored->second.context.url == url) {
    const auto watch = no_store_watches_.find(traversal.stored_document);
    if (watch == no_store_watches_.end() || !watch->second.cookie_changed) {
      windows_.at(context.window).pending_restore = PendingRestore{
          .number = traversal.number, .document = traversal.stored_document};
      channel_->Send(EncodeRestore(traversal.number));
      return;
    }
  }
  // GetOrEvictEntry() evicts it as the traversal starts, rather than once its
  // response comes.
  if (stored != stored_documents_.end() && !stored->second.evicting) {
    DisallowInactiveContext(traversal.stored_document);
  }
  // NavigationControllerImpl::CreateNavigationRequestFromEntry(): the
  // entry's own Initiator, referrer and user activation, whichever document
  // asks. An entry that a navigation within the document made has the
  // document's origin as its Initiator, and the document's Referer.
  //
  // UpdateLoadFlagsWithCacheFlags(): one to the entry of a form's POST
  // repeats it, with its body and its identifier, from the cache alone, and
  // fails with ERR_CACHE_MISS where the cache has no response of it, as for
  // one whose response said no-store. One to an entry that a navigation
  // within the document made goes as a GET, a Known Gap for a fragment's,
  // which keeps the POST in Chrome.
  const PageRequestKind kind =
      top_level ? PageRequestKind::kNavigation : record.kind;
  const bool repeats_post = record.post && !traversal.same_document_entry;
  const auto with_body = options_.requests_with_body.find(kind);
  const auto without_body = options_.requests.find(kind);
  const PageRequestTemplate* const navigation =
      repeats_post && with_body != options_.requests_with_body.end()
          ? &with_body->second
      : without_body != options_.requests.end() ? &without_body->second
                                                : nullptr;
  // A frame's POST leaves a record of its Kind where the options give only
  // its template with a body, and one to its entry that goes as a GET, after
  // a 303, has none: it fails as OnRequest() fails such a request.
  if (!navigation) {
    PageResponseEnded ended;
    ended.number = traversal.number;
    ended.net_error = net::ERR_NOT_IMPLEMENTED;
    channel_->Send(EncodeResponseEnded(ended));
    if (top_level) {
      PushNavigated(context.window, traversal.url, 0, net::ERR_NOT_IMPLEMENTED);
    }
    return;
  }
  RequestOptions options = navigation->options;
  *options.fetch = record.fetch;
  // NavigationEntryImpl::ConstructCommonNavigationParams() gives a frame's the
  // transition and the user's gesture of the page's entry, from which
  // NavigationURLLoaderImpl takes the user's activation, whatever started the
  // frame's own navigation.
  if (!top_level) {
    options.fetch->has_user_activation =
        contexts_.at(TopDocumentOf(document)).entry_has_user_activation;
  }
  // Its own upgrade, if any, comes below, from its parent's policies now.
  options.fetch->url_before_upgrade.reset();
  net::HttpRequestHeaders headers = navigation->headers;
  std::optional<std::vector<char>> body;
  if (repeats_post) {
    options.method = "POST";
    options.upload_identifier = record.post->upload_identifier;
    options.cache_load_flags |= net::LOAD_ONLY_FROM_CACHE;
    if (record.post->content_type.empty()) {
      headers.RemoveHeader(net::HttpRequestHeaders::kContentType);
    } else {
      headers.SetHeader(net::HttpRequestHeaders::kContentType,
                        record.post->content_type);
    }
    body = record.post->body->bytes();
  }
  if (traversal.same_document_entry && record.origin.opaque()) {
    options.fetch->initiator.reset();
    options.fetch->opaque_initiator = record.origin;
  } else if (traversal.same_document_entry) {
    options.fetch->initiator = record.url;
    options.fetch->opaque_initiator.reset();
  }
  if (traversal.referrer_policy != PageReferrerPolicy::kDocument) {
    options.fetch->referrer_policy =
        ToNetReferrerPolicy(traversal.referrer_policy);
  }
  // The Referer that the navigation sent last, to which the policy of its
  // first request applies again, as Chrome's FrameNavigationEntry keeps the
  // committed referrer with the request's policy.
  if (record.referrer.empty()) {
    options.fetch->referrer_policy = net::ReferrerPolicy::NO_REFERRER;
    options.fetch->referrer_source.reset();
  } else {
    options.fetch->referrer_source = GURL(record.referrer);
  }
  options.skip_cache_validation = true;
  if (top_level) {
    // The sandbox that the window took from its opener withholds its
    // downloads, as for any of its navigations.
    StartRequest(
        traversal.number, document, context.window, context.origin, url,
        std::move(headers), std::move(options), std::move(body), nullptr,
        FetchChecks{.is_navigation = true,
                    .top_level = true,
                    .downloads_withheld =
                        windows_.at(context.window).downloads_sandboxed});
    return;
  }
  // A frame's is held to what the frame and its parent are now, as Chrome's
  // browser makes a history navigation of a frame with the frame's current
  // policy: its credentialless, its sandbox's downloads, its ancestors and
  // its parent's embedder policy, as OnRequest() holds the frame's
  // navigations, and its response commits in the frame's place.
  const uint64_t parent = context.parent;
  const bool credentialless =
      context.frame_credentialless || contexts_.at(parent).credentialless;
  if (credentialless) {
    options.fetch->nonce = CredentiallessNonce(TopDocumentOf(parent));
  } else {
    options.fetch->nonce.reset();
  }
  std::vector<GURL> frame_ancestor_urls;
  for (uint64_t ancestor = parent; ancestor != kNoDocument;
       ancestor = contexts_.at(ancestor).parent) {
    frame_ancestor_urls.push_back(contexts_.at(ancestor).LastCommittedUrl());
  }
  std::optional<CrossOriginEmbedderPolicy> parent_embedder_policy;
  url::Origin parent_origin;
  if (!credentialless) {
    parent_embedder_policy = contexts_.at(parent).coep;
    parent_origin = contexts_.at(parent).origin;
  }
  // CheckContentSecurityPolicy() holds a history navigation of a frame to its
  // parent's frame-src as it starts, and at each redirect and its response,
  // with no place that it began, and the parent's upgrade-insecure-requests
  // upgrades it as it does any navigation of the frame.
  NavigationCsp navigation_csp;
  navigation_csp.parent = NavigationCspDocumentOf(parent);
  NavigationCspCheck start = CheckNavigationCsp(
      navigation_csp, url, url, /*has_followed_redirect=*/false,
      /*url_upgraded_after_redirect=*/false, /*is_response_check=*/false);
  SendViolations(std::move(start.violations));
  error_page_console_.erase(document);
  failed_frame_navigations_.erase(document);
  if (start.result != NavigationCspResult::kAllowed) {
    PageResponseEnded ended;
    ended.number = traversal.number;
    ended.net_error = NetErrorOf(start.result);
    channel_->Send(EncodeResponseEnded(ended));
    return;
  }
  if (start.upgraded_url) {
    options.fetch->url_before_upgrade =
        std::exchange(url, *std::move(start.upgraded_url));
    options.upgrade_if_insecure = true;
  }
  // SetupCSPEmbeddedEnforcement(), with the frame's csp attribute as it is
  // now, as for any navigation of the frame.
  std::optional<network::ContentSecurityPolicy> required_csp =
      SetUpRequiredCsp(document, parent, url, /*tells_parent=*/true);
  // And mixed content, with no place that it began.
  std::optional<PageMixedContent> frame_mixed_content =
      FrameMixedContentOf(document, parent, traversal.number,
                          /*source_url=*/std::string(), 0, 0);
  if (BlocksMixedContentNavigation(frame_mixed_content, url)) {
    PageResponseEnded ended;
    ended.number = traversal.number;
    ended.net_error = net::ERR_ABORTED;
    channel_->Send(EncodeResponseEnded(ended));
    return;
  }
  if (required_csp) {
    SetHeaderAfterUserAgent(headers, kSecRequiredCspHeader,
                            required_csp->header.header_value);
  }
  options.client_security_state = TraversalSecurityStateOf(context.window);
  frame_navigation_responses_[traversal.number] = {
      .parent = parent,
      .target = document,
      .credentialless = credentialless,
      .kind = record.kind,
      .required_csp = std::move(required_csp),
      .traversal = true,
      .history_bases = record.history_bases};
  StartRequest(
      traversal.number, document, context.window, context.origin, url,
      std::move(headers), std::move(options), std::move(body), nullptr,
      FetchChecks{
          .is_navigation = true,
          .downloads_withheld = context.frame_downloads_sandboxed ||
                                ContextWithholdsDownloads(contexts_.at(parent)),
          .embedder_policy = contexts_.at(parent).coep,
          .document_isolation_policy = contexts_.at(parent).dip,
          .frame_ancestor_urls = std::move(frame_ancestor_urls),
          .parent_embedder_policy = std::move(parent_embedder_policy),
          .parent_origin = std::move(parent_origin),
          .parent_committed_url = contexts_.at(parent).LastCommittedUrl(),
          .navigation_csp = std::move(navigation_csp),
          .frame_mixed_content = std::move(frame_mixed_content)});
}

void PageHost::KeepRecord(uint64_t document,
                          std::optional<NavigationRecord> record) {
  if (!record) {
    return;
  }
  const Context& context = contexts_.at(document);
  record->frame = context.frame;
  record->window = context.window;
  record->origin = context.origin;
  record->history_bases = context.history_bases;
  // A local document's is at the URL that it committed at.
  if (record->local) {
    record->url = context.url;
  }
  const bool first_document = record->first_document;
  const uint64_t window = record->window;
  records_.insert_or_assign(document, *std::move(record));
  EvictRecordsPast(window, first_document, kMaxNavigationRecords);
}

void PageHost::EvictRecordsPast(uint64_t window,
                                bool first_document,
                                size_t bound) {
  const auto counted = [window, first_document](const NavigationRecord& kept) {
    return kept.window == window && kept.first_document == first_document;
  };
  size_t count = static_cast<size_t>(std::ranges::count_if(
      records_, [&](const auto& entry) { return counted(entry.second); }));
  for (auto it = records_.begin(); count > bound && it != records_.end();) {
    if (!counted(it->second)) {
      ++it;
      continue;
    }
    evicted_records_.insert(it->first);
    it = records_.erase(it);
    --count;
  }
}

void PageHost::DeferToErrorPage(FrameNavigationResponse& frame) {
  // NavigationRequest::CommitErrorPage() sends what the navigation deferred
  // to the console, such as CheckCSPEmbeddedEnforcement()'s errors, to its
  // error page's, which an object, showing its fallback content, has none of.
  if (frame.kind == PageRequestKind::kObject || frame.console_errors.empty()) {
    return;
  }
  error_page_console_[frame.target] = std::move(frame.console_errors);
}

void PageHost::KeepFailedFrameNavigation(const Request& request,
                                         const FrameNavigationResponse& frame) {
  // An object's navigation that fails shows its fallback content, never an
  // error page that would hold the record.
  if (frame.kind == PageRequestKind::kObject) {
    return;
  }
  // The Referer starts from the same URL again, as FetchRules does, which the
  // request's policy applies to for the same URL. The record is of the first
  // hop, with its POST, as the error page's entry is at its URL (Known Gap).
  const FetchParams& fetch = request.navigation_fetch();
  NavigationRecord record;
  record.fetch = fetch;
  record.url = request.first_url();
  record.post = request.first_navigation_post();
  if (!fetch.no_referrer_source) {
    if (fetch.referrer_source) {
      record.referrer =
          ReferrerSourceOfUpgraded(fetch, *fetch.referrer_source).spec();
    } else if (fetch.initiator) {
      record.referrer =
          ReferrerSourceOfUpgraded(fetch, *fetch.initiator).spec();
    }
  }
  record.parent = frame.parent;
  record.kind = frame.kind;
  failed_frame_navigations_.insert_or_assign(frame.target, std::move(record));
}

void PageHost::CopyRecord(uint64_t from, uint64_t to) {
  // The copy may go one past the bound, which the Page's release of `from`,
  // at once where no entry holds it any more, brings back, so that a
  // replacement that only moves the record costs no other entry its record,
  // while the copies of records that entries still hold stay bounded.
  if (const auto found = records_.find(from); found != records_.end()) {
    NavigationRecord copy = found->second;
    const Context& context = contexts_.at(to);
    copy.frame = context.frame;
    copy.window = context.window;
    copy.origin = context.origin;
    const bool first_document = copy.first_document;
    const uint64_t window = copy.window;
    records_.insert_or_assign(to, std::move(copy));
    EvictRecordsPast(window, first_document, kMaxNavigationRecords + 1);
  } else if (evicted_records_.contains(from)) {
    evicted_records_.insert(to);
  }
}

void PageHost::OnRecordsReleased(const std::vector<uint64_t>& records) {
  for (const uint64_t record : records) {
    records_.erase(record);
    evicted_records_.erase(record);
  }
}

void PageHost::PushNavigated(uint64_t window,
                             std::string url,
                             int32_t status,
                             int32_t net_error,
                             bool restored) {
  PageEvent navigated;
  navigated.type = MITTO_PAGE_EVENT_NAVIGATED;
  navigated.status = status;
  navigated.net_error = net_error;
  navigated.url = std::move(url);
  navigated.restored = restored;
  PushOfWindow(window, std::move(navigated));
}

void PageHost::PushOfWindow(uint64_t window, PageEvent event) {
  // A window that has closed tells the caller of nothing more, as its
  // requests end with it.
  const WindowScope* const scope = OpenWindowScope(window);
  if (!scope) {
    return;
  }
  event.window = scope->number;
  Push(std::move(event));
}

PageHost::WindowScope* PageHost::OpenWindowScope(uint64_t id) {
  const auto found = windows_.find(id);
  return found != windows_.end() && !found->second.closed ? &found->second
                                                          : nullptr;
}

// static
GURL PageHost::ContextUrl(const Context& context) {
  // A frame's initial about:blank and a worker of a blob: URL speak for their
  // origin, which is HTTP or HTTPS where they have one to speak for.
  if (context.url.SchemeIsHTTPOrHTTPS() || context.origin.opaque()) {
    return context.url;
  }
  return context.origin.GetURL();
}

// static
GURL PageHost::CookieUrlOf(const Context& context) {
  return context.cookie_url.is_valid() ? context.cookie_url
                                       : ContextUrl(context);
}

PageHost::Context* PageHost::FindContext(uint64_t id) {
  if (const auto found = contexts_.find(id); found != contexts_.end()) {
    return &found->second;
  }
  const auto stored = stored_documents_.find(id);
  return stored != stored_documents_.end() ? &stored->second.context : nullptr;
}

const PageHost::Context* PageHost::ContextOf(uint64_t id, uint32_t type) {
  const auto found = contexts_.find(id);
  // What a document that the back/forward cache keeps sends while it is
  // stored goes unheard, as Chrome's frozen page could send nothing, but for
  // what it asks of the Session's storage and about its permissions, which
  // Chrome's browser hears.
  if (const auto stored = stored_documents_.find(id);
      found == contexts_.end() && stored != stored_documents_.end()) {
    const bool heard =
        type == static_cast<uint32_t>(PageMessage::kCacheStorage) ||
        type == static_cast<uint32_t>(PageMessage::kIndexedDb) ||
        type == static_cast<uint32_t>(PageMessage::kStorageBuckets) ||
        type == static_cast<uint32_t>(PageMessage::kGetLocalNetworkPermissions);
    return heard && !stored->second.evicting ? &stored->second.context
                                             : nullptr;
  }
  if (found == contexts_.end()) {
    Refuse(base::StrCat({"message type ", base::NumberToString(type),
                         " of context ", base::NumberToString(id),
                         ", which is not one of the Page's"}));
    return nullptr;
  }
  return &found->second;
}

std::set<uint64_t> PageHost::ContextsUnder(uint64_t id) const {
  std::set<uint64_t> under = {id};
  // Each context comes after its parent, as the Page numbers them.
  for (const auto& [context_id, context] : contexts_) {
    if (under.contains(context.parent)) {
      under.insert(context_id);
    }
  }
  return under;
}

void PageHost::RetargetFrameNavigations(uint64_t from, uint64_t to) {
  for (auto& [number, response] : frame_navigation_responses_) {
    if (response.target == from) {
      response.target = to;
    }
  }
  if (auto started = about_blank_navigations_.extract(from)) {
    started.key() = to;
    about_blank_navigations_.insert(std::move(started));
  }
  if (auto console = error_page_console_.extract(from)) {
    console.key() = to;
    error_page_console_.insert(std::move(console));
  }
  if (auto failed = failed_frame_navigations_.extract(from)) {
    failed.key() = to;
    failed_frame_navigations_.insert(std::move(failed));
  }
}

void PageHost::ForgetContexts(const std::set<uint64_t>& ids) {
  LetKeepaliveRequestsGo(&ids);
  for (const uint64_t id : ids) {
    contexts_.erase(id);
    // Its frame's about:blank that waits commits in the place of no document,
    // and so does an error page.
    about_blank_navigations_.erase(id);
    error_page_console_.erase(id);
  }
  ForgetStorageOf(ids);
  std::erase_if(frame_navigation_responses_, [&ids](const auto& entry) {
    return ids.contains(entry.second.parent) ||
           ids.contains(entry.second.target);
  });
  std::erase_if(failed_frame_navigations_, [&ids](const auto& entry) {
    return ids.contains(entry.first) || ids.contains(entry.second.parent);
  });
  std::erase_if(worker_scripts_, [&ids](const auto& entry) {
    return ids.contains(entry.second.creator);
  });
}

void PageHost::ForgetStorageOf(const std::set<uint64_t>& ids) {
  for (const uint64_t id : ids) {
    // Its CookieStore listened over a pipe that went with it.
    cookie_store_listeners_.erase(id);
  }
  // Its Cache API's puts that wait for a body fail, and its caches and stored
  // bodies are let go, as its pipes go with it in Chrome, so that none holds
  // its cache.
  if (cache_storage_) {
    cache_storage_->ForgetContexts(ids);
  }
  // Its IndexedDB connections close, as a renderer closes a context's when
  // it goes.
  if (indexed_db_) {
    indexed_db_->ForgetContexts(ids);
  }
  // Its StorageBuckets' remotes go with it.
  if (storage_buckets_) {
    storage_buckets_->ForgetContexts(ids);
  }
}

bool PageHost::IsOfWorker(const Request& request) const {
  const auto context = contexts_.find(request.context());
  return context != contexts_.end() && context->second.is_worker;
}

void PageHost::LetKeepaliveRequestsGo(const std::set<uint64_t>* ids) {
  // A context's deferred requests go as it goes, as Blink's FetchLaterManager
  // processes them when its context is destroyed.
  SendDeferredRequests(ids);
  for (auto it = requests_.begin(); it != requests_.end();) {
    Request& request = *it->second;
    const bool of_worker = IsOfWorker(request);
    if ((!request.checks().keepalive && !of_worker) ||
        (ids && !ids->contains(request.context()))) {
      ++it;
      continue;
    }
    if (of_worker) {
      if (base::WeakPtr<RunningRequest> job = request.AbandonJobOnceSent()) {
        sending_jobs_.push_back(std::move(job));
      }
    } else {
      request.DetachJob();
    }
    PageResponseEnded ended;
    ended.number = it->first;
    ended.net_error = net::ERR_ABORTED;
    channel_->Send(EncodeResponseEnded(ended));
    it = requests_.erase(it);
  }
}

CrossOriginEmbedderPolicy PageHost::FrameEmbedderPolicyOf(
    uint64_t parent,
    const RequestEvent& event) const {
  // NavigationRequest::ComputeCrossOriginEmbedderPolicy(): the response's,
  // where the top-level document's URL, the "top-level creation URL", is
  // potentially trustworthy, and none elsewhere.
  uint64_t top = parent;
  for (auto found = contexts_.find(top);
       found != contexts_.end() && found->second.parent != kNoDocument;
       found = contexts_.find(top)) {
    top = found->second.parent;
  }
  const auto top_context = contexts_.find(top);
  if (top_context == contexts_.end() ||
      !net::IsUrlPotentiallyTrustworthy(ContextUrl(top_context->second))) {
    return CrossOriginEmbedderPolicy();
  }
  return EmbedderPolicyOf(PolicyHeadersOf(event.headers));
}

bool PageHost::AgentIsCrossOriginIsolated(uint64_t parent) const {
  // The browsing context group's WebExposedIsolationInfo, which isolates each
  // agent cluster of an isolated top-level document's page, its frames' of
  // another origin, of an opaque one and in a sandbox too; the Page ANDs each
  // document's cross-origin-isolated feature (CrossOriginIsolatedCapability()).
  // A parent that went while its frame's navigation went on leaves the
  // navigation nothing to commit in, and isolates nothing.
  const auto parent_context = contexts_.find(parent);
  return parent_context != contexts_.end() &&
         parent_context->second.cross_origin_isolated;
}

void PageHost::FillContextFetch(uint64_t id,
                                uint64_t parent,
                                FetchParams& fetch) const {
  const Context& context = contexts_.at(id);
  // The Initiator is the context's URL, or the origin of a frame's initial
  // about:blank, which has its parent's, or the opaque origin of a worker of
  // a data: URL, whose requests send "null" as their Origin, as Chrome's do.
  if (context.origin.opaque()) {
    fetch.opaque_initiator = context.origin;
  } else {
    fetch.initiator = context.origin.IsSameOriginWith(context.url)
                          ? context.url
                          : context.origin.GetURL();
  }
  // Blink's OutgoingReferrer(): a srcdoc document's is its parent's, and a
  // worker's is its script's URL, of which a blob: or data: one gives none,
  // as about:blank gives none.
  const Context* source = &context;
  while (!source->is_worker && source->parent != kNoDocument &&
         source->url.IsAboutSrcdoc()) {
    source = &contexts_.at(source->parent);
  }
  // Nor does a document of an opaque origin, such as a sandboxed one's.
  if (!source->url.SchemeIsHTTPOrHTTPS() ||
      (!context.is_worker && context.origin.opaque())) {
    fetch.no_referrer_source = true;
  } else if (fetch.initiator && source->url != *fetch.initiator) {
    fetch.referrer_source = source->url;
  }
  // The frame tree, from the context's frame, or from a frame's parent for
  // its navigation, up to the top-level document, as Chrome's browser works
  // it out. A frame's navigation always names the top-level frame, since its
  // Initiator need not be it.
  const FrameTree& tree =
      contexts_.at(parent != kNoDocument ? parent : id).frame_tree;
  if (!tree.is_top_level || parent != kNoDocument ||
      fetch.opaque_initiator.has_value()) {
    fetch.top_frame_origin = tree.top_frame_origin;
  }
  // An opaque origin is of no site, so its requests have no site for
  // cookies, as the storage key of a worker of a data: URL gives them.
  fetch.cross_site_ancestor =
      tree.cross_site || fetch.opaque_initiator.has_value();
  fetch.cross_origin_ancestor = tree.cross_origin;
  // A credentialless document's requests are partitioned by its nonce, and so
  // are its frames' navigations. A nonce's partition is its frame site's, which
  // a worker of a data: URL takes from its creator's frame, as Chrome's
  // DedicatedWorkerHost keys its subresources by its creator's frame, though
  // it asks as its opaque origin.
  fetch.nonce = tree.nonce;
  if (fetch.nonce && context.is_worker && context.origin.opaque()) {
    const Context* frame = &context;
    while (frame->is_worker) {
      frame = &contexts_.at(frame->parent);
    }
    fetch.isolation_frame_origin = frame->origin;
  }
  fetch.from_worker = context.is_worker;
  fetch.credentialless_client =
      context.coep.value == CrossOriginEmbedderPolicyValue::kCredentialless ||
      context.dip.value ==
          DocumentIsolationPolicyValue::kIsolateAndCredentialless;
}

PageHost::WindowScope::WindowScope() = default;
PageHost::WindowScope::WindowScope(WindowScope&&) = default;
PageHost::WindowScope& PageHost::WindowScope::operator=(WindowScope&&) =
    default;
PageHost::WindowScope::~WindowScope() = default;

PageHost::OpeningWindow::OpeningWindow() = default;
PageHost::OpeningWindow::OpeningWindow(OpeningWindow&&) = default;
PageHost::OpeningWindow& PageHost::OpeningWindow::operator=(OpeningWindow&&) =
    default;
PageHost::OpeningWindow::~OpeningWindow() = default;

PageHost::NoStoreWatch::NoStoreWatch() = default;
PageHost::NoStoreWatch::NoStoreWatch(NoStoreWatch&&) = default;
PageHost::NoStoreWatch& PageHost::NoStoreWatch::operator=(NoStoreWatch&&) =
    default;
PageHost::NoStoreWatch::~NoStoreWatch() = default;

PageHost::CookieStoreListener::CookieStoreListener() = default;
PageHost::CookieStoreListener::CookieStoreListener(CookieStoreListener&&) =
    default;
PageHost::CookieStoreListener& PageHost::CookieStoreListener::operator=(
    CookieStoreListener&&) = default;
PageHost::CookieStoreListener::~CookieStoreListener() = default;

PageHost::CookieContext::CookieContext() = default;
PageHost::CookieContext::CookieContext(const CookieContext&) = default;
PageHost::CookieContext& PageHost::CookieContext::operator=(
    const CookieContext&) = default;
PageHost::CookieContext::~CookieContext() = default;

PageHost::CookieContext PageHost::CookieContextOf(uint64_t id) const {
  const Context& context = contexts_.at(id);
  const FrameTree& tree = contexts_.at(id).frame_tree;
  CookieContext cookies;
  // A document of an opaque origin reads and writes none.
  cookies.url = context.origin.opaque() ? GURL() : CookieUrlOf(context);
  cookies.site_for_cookies =
      tree.cross_site ? net::SiteForCookies()
                      : net::SiteForCookies::FromOrigin(tree.top_frame_origin);
  cookies.partition_key =
      FramePartitionKey(tree.top_frame_origin, context.origin,
                        cookies.site_for_cookies, tree.nonce);
  return cookies;
}

void PageHost::OnWorkerStarted(const PageWorkerStarted& started) {
  if (started.worker <= last_context_id_) {
    Refuse(base::StrCat({"a worker numbered ",
                         base::NumberToString(started.worker),
                         ", after a context numbered ",
                         base::NumberToString(last_context_id_)}));
    return;
  }
  const Context* const creator = ContextOf(
      started.creator, static_cast<uint32_t>(PageMessage::kWorkerStarted));
  if (!creator) {
    return;
  }
  Context worker;
  worker.parent = started.creator;
  worker.is_worker = true;
  // It is in its creator's frame, with its partition, and has its creator's
  // document isolation policy, whatever its script's response says, as
  // DedicatedWorkerHost takes it.
  worker.credentialless = creator->credentialless;
  worker.dip = creator->dip;
  switch (started.source) {
    case PageWorkerSource::kScriptResponse: {
      // The script that its creator asked for, in mode same-origin, at the
      // URL that it ended at.
      const auto found = worker_scripts_.find(started.request);
      if (found == worker_scripts_.end() || !found->second.url.is_valid() ||
          found->second.creator != started.creator) {
        Refuse("a worker whose script is not a response to its creator");
        return;
      }
      worker.url = std::move(found->second.url);
      // The renderer loads a module worker's script as a module's request,
      // whose URL has no user nor password, until a redirect gives another.
      if (started.module && !found->second.redirected) {
        worker.url = WithoutUserInfo(worker.url);
      }
      worker.origin = creator->origin;
      worker.coep = std::move(found->second.coep);
      worker.security_state = found->second.security_state;
      worker_scripts_.erase(found);
      break;
    }
    case PageWorkerSource::kBlob: {
      // A blob: URL of its creator's origin, or, of a creator of an opaque
      // origin, a blob:null URL, which a context of an opaque origin makes.
      // Either way the worker has its creator's origin, never one of its URL.
      const GURL url(started.url);
      const bool of_its_origin = [&] {
        if (!url.is_valid() || !url.SchemeIsBlob()) {
          return false;
        }
        const url::Origin url_origin = url::Origin::Create(url);
        if (url_origin.opaque()) {
          return creator->origin.opaque() &&
                 base::StartsWith(url.spec(), "blob:null/");
        }
        return creator->origin.IsSameOriginWith(url_origin);
      }();
      if (!of_its_origin) {
        Refuse("a worker of a blob: URL of another origin than its creator's");
        return;
      }
      worker.url = url;
      worker.origin = creator->origin;
      // A worker of a local scheme takes its creator's policies.
      worker.coep = creator->coep;
      worker.security_state = creator->security_state;
      break;
    }
    case PageWorkerSource::kData:
      // A data: URL's worker has an opaque origin, and no URL that a request
      // of its could start from. It takes its creator's policies.
      worker.coep = creator->coep;
      worker.security_state = creator->security_state;
      break;
  }
  last_context_id_ = started.worker;
  AddContext(started.worker, std::move(worker));
}

void PageHost::AddContext(uint64_t id, Context context) {
  // Neither its origin nor its place in the frame tree changes while it lasts,
  // nor its window, its parent's.
  FrameTree& tree = context.frame_tree;
  if (context.parent == kNoDocument) {
    tree.top_frame_origin = context.origin;
  } else {
    tree = contexts_.at(context.parent).frame_tree;
    context.window = contexts_.at(context.parent).window;
  }
  if (context.parent != kNoDocument && !context.is_worker) {
    tree.is_top_level = false;
    tree.cross_site =
        tree.cross_site || net::SchemefulSite(context.origin) !=
                               net::SchemefulSite(tree.top_frame_origin);
    tree.cross_origin = tree.cross_origin ||
                        !context.origin.IsSameOriginWith(tree.top_frame_origin);
  }
  if (context.credentialless && !tree.nonce) {
    tree.nonce = CredentiallessNonce(TopDocumentOf(context.parent));
  }
  context.storage_key = CalculateStorageKey(context);
  contexts_.emplace(id, std::move(context));
}

network::ClientSecurityState PageHost::TraversalSecurityStateOf(
    uint64_t window) const {
  network::ClientSecurityState state = {.ip_address_space =
                                            network::IPAddressSpace::kLoopback};
  for (const auto& [id, context] : contexts_) {
    if (context.window == window && !context.is_worker &&
        context.url != kErrorPageUrl &&
        network::IsLessPublicAddressSpace(
            state.ip_address_space, context.security_state.ip_address_space)) {
      state = context.security_state;
    }
  }
  return state;
}

uint64_t PageHost::TopDocumentOf(uint64_t id) const {
  while (contexts_.at(id).parent != kNoDocument) {
    id = contexts_.at(id).parent;
  }
  return id;
}

bool PageHost::IsSameOriginWithTop(uint64_t id) const {
  const uint64_t top = TopDocumentOf(id);
  if (top == id) {
    return true;
  }
  // RenderFrameHostImpl::IsOpenerSameOriginFrame(). An origin that a sandbox
  // makes opaque is its document's own here, as a data: URL's is, which
  // url::Origin compares by its nonce.
  // Upstream: content/browser/renderer_host/render_frame_host_impl.cc
  const Context& context = contexts_.at(id);
  const Context& top_context = contexts_.at(top);
  return !ContextSandboxesOrigin(context) &&
         !ContextSandboxesOrigin(top_context) &&
         context.origin == top_context.origin;
}

CrossOriginOpenerPolicyValue PageHost::OpenerCoopOf(uint64_t id) const {
  return IsSameOriginWithTop(id) ? contexts_.at(TopDocumentOf(id)).coop
                                 : CrossOriginOpenerPolicyValue::kUnsafeNone;
}

PageHost::CoopStatus PageHost::CoopStatusOf(uint64_t window) const {
  // CrossOriginOpenerPolicyStatus's constructor: the frame host's COOP and
  // last committed origin as the navigation starts.
  // Upstream: content/browser/security/coop/cross_origin_opener_policy_status.cc
  CoopStatus status;
  for (const auto& [id, context] : contexts_) {
    if (context.window == window && context.parent == kNoDocument &&
        !context.is_worker) {
      status.coop = context.coop;
      if (!ContextSandboxesOrigin(context)) {
        status.origin = context.origin;
      }
      status.from_initial_empty_document = context.initial_empty_document;
      break;
    }
  }
  return status;
}

int PageHost::EnforceCoop(CoopStatus& status,
                          uint64_t window,
                          const RequestEvent& event) const {
  // SanitizeCoopHeaders(): the response's COOP, of a redirect at the URL that
  // redirects, which a URL that is not potentially trustworthy drops, as
  // TopLevelDocumentPoliciesOf() works it out.
  // Upstream: content/browser/security/coop/cross_origin_opener_policy_status.cc
  const GURL url(event.url);
  const CrossOriginOpenerPolicyValue coop =
      TopLevelDocumentPoliciesOf(url, PolicyHeadersOf(event.headers))
          .coop.value;
  const auto scope = windows_.find(window);
  const bool sandboxed = scope != windows_.end() && scope->second.sandboxed;
  // SanitizeResponse(): kCoopSandboxedIFrameCannotNavigateToCoopPage, whose
  // error page Chrome commits in a browsing context group of its own.
  if (coop != CrossOriginOpenerPolicyValue::kUnsafeNone && sandboxed) {
    status.swap = true;
    return net::ERR_BLOCKED_BY_RESPONSE;
  }
  // EnforceCOOP(), with the origin of the URL loader factory: an opaque one
  // where the window's sandbox makes it so, or the last response's
  // Content-Security-Policy sandbox.
  url::Origin origin;
  if (!(scope != windows_.end() && scope->second.sandboxed_origin) &&
      !(event.type == MITTO_EVENT_RESPONSE_STARTED &&
        SandboxesOrigin(event.headers))) {
    origin = url::Origin::Create(url);
  }
  status.swap |= ShouldSwapBrowsingInstanceForCrossOriginOpenerPolicy(
      status.coop, status.origin, status.from_initial_empty_document, coop,
      origin);
  status.coop = coop;
  status.origin = std::move(origin);
  return net::OK;
}

const base::UnguessableToken& PageHost::CredentiallessNonce(uint64_t top) {
  const auto [nonce, added] = credentialless_nonces_.try_emplace(top);
  if (added) {
    nonce->second = base::UnguessableToken::Create();
  }
  return nonce->second;
}

void PageHost::OnFrameAttributes(uint64_t document,
                                 bool credentialless,
                                 bool downloads_sandboxed,
                                 std::string csp_attribute) {
  // Only a frame has an element, as RenderFrameHostImpl's
  // DidChangeIframeAttributes() takes a main frame's for a bad message.
  Context& context = contexts_.at(document);
  if (context.parent == kNoDocument) {
    Refuse("a frame's attributes of the top-level document");
    return;
  }
  context.frame_credentialless = credentialless;
  context.frame_downloads_sandboxed = downloads_sandboxed;
  context.frame_csp_attribute = std::move(csp_attribute);
}

void PageHost::OnContextGone(uint64_t context_id) {
  const Context* const context =
      ContextOf(context_id, static_cast<uint32_t>(PageMessage::kContextGone));
  if (!context) {
    return;
  }
  // The top-level document goes only when another takes its place.
  if (context->parent == kNoDocument && !context->is_worker) {
    Refuse("the top-level document going while the Page stays");
    return;
  }
  ForgetContexts(ContextsUnder(context_id));
}

void PageHost::OnFrame(uint32_t type, std::string payload) {
  base::expected<FrameFromPage, std::string> frame =
      ReadFrameFromPage(type, std::move(payload));
  if (!frame.has_value()) {
    Refuse(std::move(frame).error());
    return;
  }
  if (!hello_received_ && frame->type != PageMessage::kHello &&
      frame->type != PageMessage::kRefused) {
    Refuse(base::StrCat({"message type ", base::NumberToString(type),
                         " came before the hello"}));
    return;
  }
  // What a message of a context asks for is the context's, as the library
  // loaded it. A worker has no cookies of its own to read or write, no load
  // and no URL that changes.
  GURL document_url;
  const Context* context = nullptr;
  if (NamesDocument(frame->type)) {
    context = ContextOf(frame->document, type);
    if (!context) {
      return;
    }
    if (context->is_worker && frame->type != PageMessage::kRequest &&
        frame->type != PageMessage::kBroadcast &&
        frame->type != PageMessage::kCacheStorage &&
        frame->type != PageMessage::kIndexedDb &&
        frame->type != PageMessage::kStorageBuckets &&
        frame->type != PageMessage::kGetLocalNetworkPermissions) {
      Refuse(base::StrCat({"message type ", base::NumberToString(type),
                           " of a worker, which only a document sends"}));
      return;
    }
    document_url = ContextUrl(*context);
  }
  switch (frame->type) {
    case PageMessage::kHello:
      if (hello_received_) {
        Refuse("a second hello");
        return;
      }
      if (std::optional<std::string> refusal =
              HelloRefusal(frame->version, "the Page", "the library")) {
        Refuse(*std::move(refusal));
        return;
      }
      hello_received_ = true;
      return;
    case PageMessage::kRefused:
      // The Page ends after this.
      refused_by_page_ = std::move(frame->reason);
      WaitForExit();
      return;
    case PageMessage::kEvaluated: {
      PageEvaluated& evaluated = frame->evaluated;
      const auto call = calls_.find(evaluated.call);
      if (call == calls_.end() ||
          call->second.event != MITTO_PAGE_EVENT_EVALUATED) {
        Refuse(base::StrCat({"a result of call ",
                             base::NumberToString(evaluated.call),
                             ", which is not in progress"}));
        return;
      }
      PageEvent event;
      event.type = MITTO_PAGE_EVENT_EVALUATED;
      event.call = evaluated.call;
      event.window = call->second.window;
      calls_.erase(call);
      if (evaluated.failed) {
        event.error = MITTO_PAGE_ERROR_SCRIPT;
        event.message = std::move(evaluated.text);
      } else {
        event.json = std::move(evaluated.text);
      }
      Push(std::move(event));
      return;
    }
    case PageMessage::kInputPlayed: {
      PageInputPlayed& played = frame->input_played;
      const auto call = calls_.find(played.call);
      if (call == calls_.end() ||
          call->second.event != MITTO_PAGE_EVENT_INPUT_PLAYED) {
        Refuse(base::StrCat({"the end of input ",
                             base::NumberToString(played.call),
                             ", which is not playing"}));
        return;
      }
      PageEvent event;
      event.type = MITTO_PAGE_EVENT_INPUT_PLAYED;
      event.call = played.call;
      event.window = call->second.window;
      calls_.erase(call);
      event.outcome = static_cast<int32_t>(played.outcome);
      event.message = std::move(played.message);
      Push(std::move(event));
      return;
    }
    case PageMessage::kLocated: {
      PageLocated& located = frame->located;
      const auto call = calls_.find(located.call);
      if (call == calls_.end() ||
          call->second.event != MITTO_PAGE_EVENT_LOCATED) {
        Refuse(base::StrCat({"the place of an element for call ",
                             base::NumberToString(located.call),
                             ", which did not ask for one"}));
        return;
      }
      PageEvent event;
      event.type = MITTO_PAGE_EVENT_LOCATED;
      event.call = located.call;
      event.window = call->second.window;
      calls_.erase(call);
      event.outcome = static_cast<int32_t>(located.outcome);
      event.places = located.places;
      event.message = std::move(located.message);
      Push(std::move(event));
      return;
    }
    case PageMessage::kConsole: {
      PageEvent event;
      event.type = MITTO_PAGE_EVENT_CONSOLE;
      event.level = static_cast<int32_t>(frame->console.level);
      event.message = std::move(frame->console.text);
      PushReport(std::move(event));
      return;
    }
    case PageMessage::kUncaughtError: {
      PageEvent event;
      event.type = MITTO_PAGE_EVENT_UNCAUGHT_ERROR;
      event.error = MITTO_PAGE_ERROR_SCRIPT;
      event.message = std::move(frame->uncaught_error);
      PushReport(std::move(event));
      return;
    }
    case PageMessage::kRequest:
      OnRequest(std::move(frame->request), frame->document);
      return;
    case PageMessage::kCredit:
      OnCredit(frame->credit);
      return;
    case PageMessage::kGetCookies:
      OnGetCookies(frame->cookies_question, CookieContextOf(frame->document));
      return;
    case PageMessage::kSetCookie:
      OnSetCookie(frame->cookie_line, CookieContextOf(frame->document));
      return;
    case PageMessage::kGetLocalNetworkPermissions:
      OnGetLocalNetworkPermissions(frame->local_network_question,
                                   frame->document);
      return;
    case PageMessage::kLoaded: {
      // A window has loaded once its top-level document has, whatever its
      // frames do.
      if (context->parent != kNoDocument) {
        return;
      }
      PageEvent event;
      event.type = MITTO_PAGE_EVENT_LOADED;
      PushOfWindow(context->window, std::move(event));
      return;
    }
    case PageMessage::kUploadProgressTaken:
      OnUploadProgressTaken(frame->upload_progress_taken);
      return;
    case PageMessage::kCancel:
      OnCancel(frame->cancelled);
      return;
    case PageMessage::kSendDeferredRequest:
      OnSendDeferredRequest(frame->deferred_to_send);
      return;
    case PageMessage::kRequestPriority:
      OnRequestPriority(frame->request_priority);
      return;
    case PageMessage::kFollowRedirect:
      OnFollowRedirect(frame->redirect_followed);
      return;
    case PageMessage::kRequestBodyPart:
      OnRequestBodyPart(frame->request_body_part);
      return;
    case PageMessage::kRequestBodyEnded:
      OnRequestBodyEnded(frame->request_body_ended);
      return;
    case PageMessage::kKnownGap: {
      PageEvent event;
      event.type = MITTO_PAGE_EVENT_KNOWN_GAP;
      event.message = std::move(frame->known_gap);
      PushReport(std::move(event));
      return;
    }
    case PageMessage::kCookieStoreGet:
      OnCookieStoreGet(std::move(frame->cookie_store_get),
                       CookieContextOf(frame->document));
      return;
    case PageMessage::kCookieStoreSet:
      OnCookieStoreSet(std::move(frame->cookie_store_set),
                       CookieContextOf(frame->document));
      return;
    case PageMessage::kCookieStoreListen:
      OnCookieStoreListen(frame->cookie_store_subscription, frame->document,
                          CookieContextOf(frame->document));
      return;
    case PageMessage::kBroadcast:
      OnBroadcast(frame->broadcast, frame->document);
      return;
    case PageMessage::kDocumentCommitted:
      OnDocumentCommitted(frame->committed);
      return;
    case PageMessage::kFrameAttributes:
      OnFrameAttributes(frame->document, frame->frame_credentialless,
                        frame->frame_downloads_sandboxed,
                        std::move(frame->frame_csp_attribute));
      return;
    case PageMessage::kPolicyAdded:
      OnPolicyAdded(frame->document, frame->policy_added);
      return;
    case PageMessage::kCacheStorage:
      OnCacheStorage(std::move(frame->cache_storage_call), frame->document,
                     document_url);
      return;
    case PageMessage::kSameDocumentNavigation:
      OnSameDocumentNavigation(frame->document, frame->same_document_url);
      return;
    case PageMessage::kAboutBlankNavigation:
      if (frame->local_navigation_kind == PageLocalNavigationKind::kTraversal) {
        OnLocalTraversal(frame->document, frame->about_blank_initiator,
                         frame->local_navigation_url,
                         frame->local_traversal_number);
        return;
      }
      OnAboutBlankNavigation(frame->document, frame->about_blank_initiator,
                             frame->local_navigation_kind,
                             frame->local_navigation_policy_count,
                             frame->local_navigation_url);
      return;
    case PageMessage::kDocumentOpened:
      OnDocumentOpened(frame->document, frame->opener);
      return;
    case PageMessage::kTraversalRequest:
      OnTraversalRequest(frame->traversal, frame->document);
      return;
    case PageMessage::kRecordsReleased:
      OnRecordsReleased(frame->released_records);
      return;
    case PageMessage::kDocumentStored:
      OnDocumentStored(frame->cached_document);
      return;
    case PageMessage::kDocumentRestored:
      OnDocumentRestored(frame->cached_document);
      return;
    case PageMessage::kDocumentEvicted:
      OnDocumentEvicted(frame->cached_document);
      return;
    case PageMessage::kIndexedDb:
      OnIndexedDb(std::move(frame->indexed_db_call), frame->document,
                  document_url);
      return;
    case PageMessage::kStorageBuckets:
      OnStorageBuckets(std::move(frame->storage_bucket_call), frame->document,
                       document_url);
      return;
    case PageMessage::kWorkerStarted:
      OnWorkerStarted(frame->worker_started);
      return;
    case PageMessage::kContextGone:
      OnContextGone(frame->gone_context);
      return;
    case PageMessage::kStorageBind:
      OnStorageBind(frame->storage_bind, frame->document);
      return;
    case PageMessage::kStorageGetAll:
      OnStorageGetAll(frame->storage_get_all);
      return;
    case PageMessage::kGetFontTables:
      OnGetFontTables(frame->font_face);
      return;
    case PageMessage::kStoragePut:
    case PageMessage::kStorageDelete:
    case PageMessage::kStorageDeleteAll:
      OnStorageMutation(frame->type, std::move(frame->storage_mutation));
      return;
    case PageMessage::kStorageUnbind:
      OnStorageUnbind(frame->storage_unbind);
      return;
    case PageMessage::kNetworkHint:
      OnNetworkHint(frame->network_hint, frame->document);
      return;
    case PageMessage::kWindowOpened:
      OnWindowOpened(frame->window_opened);
      return;
    case PageMessage::kWindowClosed:
      OnWindowClosed(frame->closed_window);
      return;
    case PageMessage::kStart:
    case PageMessage::kEvaluate:
    case PageMessage::kInput:
    case PageMessage::kLocate:
    case PageMessage::kResponseStarted:
    case PageMessage::kResponseBody:
    case PageMessage::kResponseEnded:
    case PageMessage::kCookies:
    case PageMessage::kCookieStoreCookies:
    case PageMessage::kCookieStoreStored:
    case PageMessage::kCookieStoreChange:
    case PageMessage::kBroadcastReceived:
    case PageMessage::kStorageEntries:
    case PageMessage::kStorageKeyChanged:
    case PageMessage::kStorageKeyChangeFailed:
    case PageMessage::kStorageKeyDeleted:
    case PageMessage::kStorageAllDeleted:
    case PageMessage::kStoragePart:
    case PageMessage::kCacheStorageAnswer:
    case PageMessage::kIndexedDbCallback:
    case PageMessage::kStorageBucketsAnswer:
    case PageMessage::kRequestBodyCredit:
    case PageMessage::kUploadProgress:
    case PageMessage::kLocalNetworkPermissions:
    case PageMessage::kCorsError:
    case PageMessage::kPermissionsPolicy:
    case PageMessage::kIsolation:
    case PageMessage::kAgentClusterRequest:
    case PageMessage::kRestore:
    case PageMessage::kEvictDocument:
    case PageMessage::kRedirect:
    case PageMessage::kViolation:
    case PageMessage::kMixedContentFound:
    case PageMessage::kFontTables:
      // ReadFrameFromPage() refuses these.
      NOTREACHED();
  }
}

void PageHost::OnChannelClosed(PageChannel::Closed closed, std::string why) {
  if (closed == PageChannel::Closed::kFrameTooLarge) {
    Refuse(std::move(why));
    return;
  }
  WaitForExit();
}

void PageHost::Refuse(std::string why) {
  if (channel_) {
    channel_->Send(EncodeFrame(PageMessage::kRefused, why));
  }
  refused_by_library_ = std::move(why);
  process_->Kill();
  WaitForExit();
}

void PageHost::WaitForExit() {
  // A Page that has gone needs nothing more from the network or its storage:
  // a put that waits for the rest of its body from it fails, and its
  // databases' connections close, as a renderer's that goes. Not at once for
  // the Cache API and IndexedDB: what refuses the Page may be their own call.
  AbandonRequests();
  ReleaseStorage();
  if (indexed_db_) {
    base::SequencedTaskRunner::GetCurrentDefault()->DeleteSoon(
        FROM_HERE, std::move(indexed_db_));
  }
  if (cache_storage_) {
    base::SequencedTaskRunner::GetCurrentDefault()->DeleteSoon(
        FROM_HERE, std::move(cache_storage_));
  }
  // What was sent already still reaches the Page, if it reads it.
  channel_.reset();
  if (waiting_for_exit_ || ended_) {
    return;
  }
  waiting_for_exit_ = true;
  base::ThreadPool::PostTaskAndReplyWithResult(
      FROM_HERE, {base::MayBlock(), base::WithBaseSyncPrimitives()},
      base::BindOnce(&PageProcess::WaitForExit, process_, kPageExitGrace),
      base::BindOnce(&PageHost::OnExited, weak_factory_.GetWeakPtr()));
}

void PageHost::OnExited(std::string how) {
  if (ended_) {
    return;
  }
  if (refused_by_library_) {
    End(MITTO_PAGE_ERROR_REFUSED,
        base::StrCat({"the library refused a message from the Page: ",
                      *refused_by_library_}));
  } else if (refused_by_page_) {
    End(MITTO_PAGE_ERROR_REFUSED,
        base::StrCat({"the Page refused a message from the library: ",
                      *refused_by_page_}));
  } else {
    End(MITTO_PAGE_ERROR_PROCESS_ENDED,
        base::StrCat({"the Page process ", how}));
  }
}

void PageHost::End(int32_t error, std::string message) {
  ended_ = true;
  for (const auto& [number, call] : calls_) {
    PageEvent event;
    event.type = call.event;
    event.error = error;
    event.call = number;
    event.window = call.window;
    event.message = message;
    Push(std::move(event));
  }
  calls_.clear();
  events_->PushEnded(error, std::move(message));
  ready_->Add(handle_, MITTO_READY_PAGE);
}

void PageHost::Push(PageEvent event) {
  events_->Push(std::move(event));
  ready_->Add(handle_, MITTO_READY_PAGE);
}

void PageHost::WarnOfCredentialedSubresource() {
  PageEvent event;
  event.type = MITTO_PAGE_EVENT_CONSOLE;
  event.level = static_cast<int32_t>(ConsoleLevel::kWarning);
  event.message = std::string(kCredentialedSubresourceBlocked);
  PushReport(std::move(event));
}

void PageHost::PushReport(PageEvent event) {
  // The list names a Page once for each of its events.
  for (int pushed = events_->PushReport(std::move(event)); pushed > 0;
       --pushed) {
    ready_->Add(handle_, MITTO_READY_PAGE);
  }
}

}  // namespace mitto
