// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
//           (C) 2001 Dirk Mueller (mueller@kde.org)
//           (C) 2006 Alexey Proskuryakov (ap@webkit.org)
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009, 2011, 2012 Apple Inc. All
// rights reserved.
// Copyright (C) 2008, 2009 Torch Mobile Inc. All rights reserved.
// (http://www.torchmobile.com/)
// Copyright (C) 2008, 2009, 2011, 2012 Google Inc. All rights reserved.
// Copyright (C) 2010 Nokia Corporation and/or its subsidiary(-ies)
// Copyright (C) Research In Motion Limited 2010-2011. All rights reserved.
// Copyright (C) 1998, 1999 Torben Weis <weis@kde.org>
//                     1999 Lars Knoll <knoll@kde.org>
//                     1999 Antti Koivisto <koivisto@kde.org>
//                     2000 Simon Hausmann <hausmann@kde.org>
//                     2000 Stefan Schimanski <1Stein@gmx.de>
//                     2001 George Staikos <staikos@kde.org>
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009, 2010, 2011 Apple Inc. All
// rights reserved.
// Copyright (C) 2005 Alexey Proskuryakov <ap@nypop.com>
// Copyright (C) 2008 Nokia Corporation and/or its subsidiary(-ies)
// Copyright (C) 2008 Eric Seidel <eric@webkit.org>
// Copyright (C) 2008 Google Inc.
//
// This library is free software; you can redistribute it and/or
// modify it under the terms of the GNU Library General Public
// License as published by the Free Software Foundation; either
// version 2 of the License, or (at your option) any later version.
//
// This library is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
// Library General Public License for more details.
//
// You should have received a copy of the GNU Library General Public License
// along with this library; see the file COPYING.LIB.  If not, write to
// the Free Software Foundation, Inc., 51 Franklin Street, Fifth Floor,
// Boston, MA 02110-1301, USA.
//
// Copyright (C) 2011 Google Inc. All rights reserved.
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
// Copyright 2012 The Chromium Authors
// Copyright 2015 The Chromium Authors
// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/page/favicon_loader.h"

#include <stddef.h>
#include <stdint.h>

#include <algorithm>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "base/functional/bind.h"
#include "base/memory/raw_ptr.h"
#include "base/no_destructor.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/string_util.h"
#include "mitto/bindings/runtime_feature_set.h"
#include "mitto/dom/content_security_policy.h"
#include "mitto/dom/document.h"
#include "mitto/dom/event_loop.h"
#include "mitto/dom/fetcher.h"
#include "mitto/dom/frame_navigation.h"
#include "mitto/dom/html_head_element.h"
#include "mitto/dom/html_link_element.h"
#include "mitto/dom/html_parser_idioms.h"
#include "mitto/dom/image_header.h"
#include "mitto/dom/media_query_list.h"
#include "mitto/dom/mixed_content_checker.h"
#include "mitto/dom/navigation.h"
#include "mitto/dom/window.h"
#include "mitto/dom/window_tasks.h"
#include "mitto/encoding/content_type.h"
#include "mitto/header_rules.h"
#include "url/url_constants.h"
#include "v8/include/cppgc/persistent.h"

namespace mitto {
namespace {

// Of a body that is no image, as much as says so.
constexpr size_t kMaxIconBytes = 1 << 20;

// ImageDownloader's loader, whose WebAssociatedURLLoader names it "internal",
// which the window's Performance Timeline gives as "other".
constexpr char16_t kInitiatorType[] = u"other";

// The status of a response of no image that FaviconHandler counts as no icon
// at its URL.
constexpr int32_t kNotFound = 404;

// Blink's FaviconIconType of an icon link, which the last icon type that its
// rel names gives.
enum class IconType {
  kFavicon,
  kTouchIcon,
  kTouchPrecomposedIcon,
};

// Blink's IconURL, as the browser's FaviconURLEquals() compares two: its URL,
// empty for an href that is no valid URL, its type, and the sizes that its
// link's sizes attribute gives.
struct IconURL {
  GURL url;
  IconType type = IconType::kFavicon;
  std::vector<std::pair<int, int>> sizes;

  friend bool operator==(const IconURL&, const IconURL&) = default;
};

// What the favicon service holds of the icon URLs that the Page fetched:
// those that gave an image, and those that gave none with a 404, which it
// skips, as UnableToDownloadFavicon() has it. A Page has a process of its own.
struct FetchedIcons {
  std::set<std::string> images;
  std::set<std::string> failures;
};

FetchedIcons& Fetched() {
  static base::NoDestructor<FetchedIcons> fetched;
  return *fetched;
}

// The browser's FaviconHandler of the top-level frame: the document whose
// icons it heard of last, with its URL then, the list it heard last, and the
// number of its search, which a new list or another URL ends, so that what a
// download still in flight brings counts for nothing, as FaviconHandler
// cancels the callback of a download whose request goes on in the renderer.
struct FaviconHandler {
  cppgc::WeakPersistent<Document> document;
  GURL page_url;
  bool candidates_received = false;
  std::vector<IconURL> candidates;
  uint64_t search = 0;
};

FaviconHandler& Handler() {
  static base::NoDestructor<FaviconHandler> handler;
  return *handler;
}

// FaviconHandler::FetchFavicon(): the handler starts over for `document`.
void StartOver(Document& document) {
  FaviconHandler& handler = Handler();
  handler.document = &document;
  handler.page_url = GURL(document.UrlForBinding());
  handler.candidates_received = false;
  handler.candidates.clear();
  ++handler.search;
}

// Whether `search` is still that of the handler, for `document`, which is
// still its frame's, as the commit of another document starts the handler
// over in Chrome's browser.
bool IsCurrentSearch(const Document* document, uint64_t search) {
  const FaviconHandler& handler = Handler();
  if (!document || handler.document.Get() != document ||
      handler.search != search) {
    return false;
  }
  const Window* const window = document->DefaultView();
  return window && window->GetFrame() && &window->GetDocument() == document;
}

bool IsSizesSpace(char16_t c) {
  return c == ' ' || c == '\t' || c == '\n' || c == '\f' || c == '\r';
}

// WebIconSizesParser::ParseIconSizes(): each width and height of a sizes
// attribute, and 0 by 0 for "any".
std::vector<std::pair<int, int>> ParseIconSizes(std::u16string_view sizes) {
  std::vector<std::pair<int, int>> icon_sizes;
  const size_t length = sizes.size();
  const auto find_space = [&](size_t start, bool space) {
    while (start < length && IsSizesSpace(sizes[start]) != space) {
      ++start;
    }
    return start;
  };
  const auto find_non_digit = [&](size_t start) {
    while (start < length && base::IsAsciiDigit(sizes[start])) {
      ++start;
    }
    return start;
  };
  const auto is_integer_start = [&](size_t index) {
    return index < length && sizes[index] > '0' && sizes[index] <= '9';
  };
  const auto to_int = [&](size_t start, size_t end) {
    int value = 0;
    return base::StringToInt(sizes.substr(start, end - start), &value) ? value
                                                                       : 0;
  };
  for (size_t i = 0; i < length; ++i) {
    i = find_space(i, /*space=*/false);
    if (i >= length) {
      break;
    }
    if (length - i >= 3 &&
        base::EqualsCaseInsensitiveASCII(sizes.substr(i, 3), u"any") &&
        (i + 3 == length || IsSizesSpace(sizes[i + 3]))) {
      icon_sizes.emplace_back(0, 0);
      i += 3;
      continue;
    }
    if (!is_integer_start(i)) {
      i = find_space(i, /*space=*/true);
      continue;
    }
    const size_t width_start = i;
    i = find_non_digit(i);
    if (i >= length || (sizes[i] != 'x' && sizes[i] != 'X')) {
      i = find_space(i, /*space=*/true);
      continue;
    }
    const size_t width_end = i++;
    if (!is_integer_start(i)) {
      i = find_space(i, /*space=*/true);
      continue;
    }
    const size_t height_start = i;
    i = find_non_digit(i);
    if (i < length && !IsSizesSpace(sizes[i])) {
      i = find_space(i, /*space=*/true);
      continue;
    }
    icon_sizes.emplace_back(to_int(width_start, width_end),
                            to_int(height_start, i));
  }
  return icon_sizes;
}

// Document::IconURLs() for the favicon and the touch icons: the last link of
// each type among the head's children, with an href and media that matches,
// the favicon's first, then the others from the last; or, for a document of
// HTTP or HTTPS with no favicon link, its origin's /favicon.ico, unless the
// window's img-src refuses it, which Blink's DefaultFaviconAllowedByCSP()
// asks saying nothing.
std::vector<IconURL> IconURLs(const Document& document) {
  std::optional<IconURL> first_favicon;
  std::optional<IconURL> first_touch_icon;
  std::optional<IconURL> first_touch_precomposed_icon;
  std::vector<IconURL> secondary_icons;
  if (const HTMLHeadElement* head = document.Head()) {
    for (Node* child = head->FirstChild(); child;
         child = child->NextSibling()) {
      if (!child->IsElementNode() ||
          !static_cast<Element*>(child)->HasHTMLTagName(u"link")) {
        continue;
      }
      const auto* const link = static_cast<const HTMLLinkElement*>(child);
      const std::u16string* rel = link->FindAttribute(u"rel");
      if (!rel) {
        continue;
      }
      const LinkRelAttribute rel_attribute(*rel);
      std::optional<IconURL>* first = nullptr;
      IconURL icon;
      if (rel_attribute.is_icon) {
        icon.type = IconType::kFavicon;
        first = &first_favicon;
      } else if (rel_attribute.is_touch_precomposed_icon) {
        icon.type = IconType::kTouchPrecomposedIcon;
        first = &first_touch_precomposed_icon;
      } else if (rel_attribute.is_touch_icon) {
        icon.type = IconType::kTouchIcon;
        first = &first_touch_icon;
      } else {
        continue;
      }
      const std::u16string* href = link->FindAttribute(u"href");
      const std::u16string_view stripped =
          href ? StripHTMLSpaces(*href) : std::u16string_view();
      if (stripped.empty()) {
        continue;
      }
      const std::u16string* media = link->FindAttribute(u"media");
      if (media && !media->empty() &&
          !MediaAttributeMatches(document, *media)) {
        continue;
      }
      // Blink's KURL keeps the text that resolving gave, so one that gave
      // none, as a relative URL against an opaque base does, counts as no
      // href, and other text that is no valid URL holds its place, which the
      // browser asks nothing of.
      GURL url = document.CompleteUrl(stripped);
      if (url.is_valid()) {
        icon.url = std::move(url);
      } else if (document.UnresolvedUrlSpec(stripped).empty()) {
        continue;
      }
      if (const std::u16string* sizes = link->FindAttribute(u"sizes")) {
        icon.sizes = ParseIconSizes(*sizes);
      }
      if (*first) {
        secondary_icons.push_back(std::move(**first));
      }
      *first = std::move(icon);
    }
  }
  std::vector<IconURL> icons;
  if (first_favicon) {
    icons.push_back(std::move(*first_favicon));
  } else if (const GURL document_url(document.UrlForBinding());
             document_url.SchemeIsHTTPOrHTTPS()) {
    // IconURL::DefaultFavicon(): the document's scheme, host and port, and
    // /favicon.ico.
    GURL::Replacements replacements;
    replacements.SetPathStr("/favicon.ico");
    replacements.ClearQuery();
    replacements.ClearRef();
    replacements.ClearUsername();
    replacements.ClearPassword();
    IconURL icon;
    icon.url = document_url.ReplaceComponents(replacements);
    Window* const window = document.DefaultView();
    ContentSecurityPolicy* const csp =
        window ? window->GetContentSecurityPolicy() : nullptr;
    if (!csp ||
        csp->AllowImageFromSource(
            icon.url, icon.url,
            ContentSecurityPolicy::RedirectStatus::kNoRedirect,
            ContentSecurityPolicy::ReportingDisposition::kSuppressReporting)) {
      icons.push_back(std::move(icon));
    }
  }
  if (first_touch_icon) {
    icons.push_back(std::move(*first_touch_icon));
  }
  if (first_touch_precomposed_icon) {
    icons.push_back(std::move(*first_touch_precomposed_icon));
  }
  // Icons seen later take precedence.
  icons.insert(icons.end(), std::make_move_iterator(secondary_icons.rbegin()),
               std::make_move_iterator(secondary_icons.rend()));
  return icons;
}

void FetchFrom(const cppgc::WeakPersistent<Window>& window,
               const cppgc::WeakPersistent<Document>& document,
               uint64_t search,
               std::vector<GURL> candidates,
               size_t index);

// One download of an icon, which tries the next candidate if no image comes
// of it, as FaviconHandler::OnDidDownloadFavicon() does, unless a new search
// has begun since.
class FaviconClient final : public FetchClient {
 public:
  FaviconClient(cppgc::WeakPersistent<Window> window,
                cppgc::WeakPersistent<Document> document,
                uint64_t search,
                std::vector<GURL> candidates,
                size_t index)
      : window_(std::move(window)),
        document_(std::move(document)),
        search_(search),
        candidates_(std::move(candidates)),
        index_(index) {}
  FaviconClient(const FaviconClient&) = delete;
  FaviconClient& operator=(const FaviconClient&) = delete;
  ~FaviconClient() override = default;

  // FetchClient:
  void OnStarted(FetchController& controller) override {
    controller_ = &controller;
  }
  void OnResponseStarted(const FetchResponseHead& head) override {
    status_ = head.status;
    mime_type_ =
        GetMimeTypeAndCharset(HeaderField(head.headers, "content-type"))
            .mime_type;
  }
  void OnResponseBody(std::string bytes) override {
    controller_->TookBody(bytes.size());
    if (body_.size() < kMaxIconBytes) {
      body_.append(bytes, 0, kMaxIconBytes - body_.size());
    }
  }
  void OnResponseEnded(int net_error) override {
    if (!IsCurrentSearch(document_.Get(), search_)) {
      return;
    }
    // ImageDownloader decodes what came, whatever its status.
    const std::string& url = candidates_[index_].spec();
    // Nothing reads an icon's size here, so the features do not matter.
    if (!net_error && ReadImageHeader(body_, mime_type_,
                                      bindings::RuntimeFeatureSet::Stable())) {
      Fetched().images.insert(url);
      return;
    }
    // A 404 the favicon service is unable to download from then on, and it
    // tries any other failure again, a redirect that this document refused
    // too.
    if (status_ == kNotFound) {
      Fetched().failures.insert(url);
    }
    FetchFrom(window_, document_, search_, std::move(candidates_), index_ + 1);
  }

 private:
  const cppgc::WeakPersistent<Window> window_;
  const cppgc::WeakPersistent<Document> document_;
  const uint64_t search_;
  std::vector<GURL> candidates_;
  const size_t index_;
  raw_ptr<FetchController> controller_ = nullptr;
  int32_t status_ = 0;
  std::string mime_type_;
  std::string body_;
};

void FetchFrom(const cppgc::WeakPersistent<Window>& window,
               const cppgc::WeakPersistent<Document>& document,
               uint64_t search,
               std::vector<GURL> candidates,
               size_t index) {
  if (!IsCurrentSearch(document.Get(), search)) {
    return;
  }
  Window* const active = window.Get();
  Fetcher* const fetcher = active ? active->GetFetcher() : nullptr;
  if (!fetcher) {
    return;
  }
  // DownloadCurrentCandidateOrAskFaviconService(): an icon that the service
  // has ends the search, and one that it is unable to download is skipped.
  GURL request_url;
  bool upgrade_if_insecure = false;
  for (; index < candidates.size(); ++index) {
    const std::string& url = candidates[index].spec();
    if (Fetched().images.contains(url)) {
      return;
    }
    if (Fetched().failures.contains(url)) {
      continue;
    }
    // Its download, MultiResolutionImageResourceFetcher's request of context
    // FAVICON, goes through the window's ResourceFetcher, which holds it to
    // the report-only policies, upgrades it under upgrade-insecure-requests,
    // and then CanRequest() to the enforced ones, which refuse an icon link's
    // that they refuse, with an entry of its own, as the next is tried.
    // ImageDownloader reads a data: URL with no request, and a blob: URL's
    // goes as any other.
    request_url = candidates[index];
    upgrade_if_insecure = false;
    if (!request_url.SchemeIs(url::kDataScheme)) {
      active->CheckCSPForRequest(
          ContentSecurityPolicy::RequestContext::kFavicon, request_url);
      upgrade_if_insecure = MixedContentChecker::UpgradeInsecureRequest(
          *active, ContentSecurityPolicy::RequestContext::kFavicon,
          request_url);
      // CanRequest() refuses one that the window may not show before it asks
      // the enforced policies, which then report nothing of it.
      if (CanDisplaySubresource(active->GetSecurityOrigin(), request_url) &&
          !active->AllowedByEnforcedCSP(
              ContentSecurityPolicy::RequestContext::kFavicon, request_url)) {
        active->AddBlockedResourceTiming(request_url, kInitiatorType,
                                         /*render_blocking=*/false);
        continue;
      }
    }
    // Then a URL with a user or a password, mixed content, and last a URL
    // that may be dangling markup.
    if (!active->BlocksCredentialedSubresource(request_url) &&
        !MixedContentChecker::ShouldBlockFetch(
            *active, ContentSecurityPolicy::RequestContext::kFavicon,
            request_url, request_url,
            ContentSecurityPolicy::ReportingDisposition::kReport) &&
        !ExecutionContext::BlocksDanglingMarkup(request_url)) {
      break;
    }
    // Another document may take it, which the favicon service has heard
    // nothing of.
    active->AddBlockedResourceTiming(request_url, kInitiatorType,
                                     /*render_blocking=*/false);
  }
  if (index >= candidates.size()) {
    return;
  }
  // ImageDownloader reads a data: URL in the renderer, with no request.
  if (!request_url.SchemeIsHTTPOrHTTPS()) {
    Fetched().images.insert(request_url.spec());
    return;
  }
  FetchRequestData request;
  request.method = "GET";
  request.url = request_url.spec();
  request.upgrade_if_insecure = upgrade_if_insecure;
  request.destination = FetchDestination::kFavicon;
  request.initiator_type = kInitiatorType;
  fetcher->Fetch(std::move(request),
                 std::make_unique<FaviconClient>(window, document, search,
                                                 std::move(candidates), index));
}

}  // namespace

void UpdateFaviconURL(Document& document) {
  Window* const window = document.DefaultView();
  if (!window || !window->GetFrame() || &window->GetDocument() != &document) {
    return;
  }
  std::vector<IconURL> icons = IconURLs(document);
  // LocalFrame::UpdateFaviconURL() sends no empty list.
  if (icons.empty()) {
    return;
  }
  // ContentFaviconDriver::DidFinishNavigation() started the handler over for
  // a document that it has not heard of.
  FaviconHandler& handler = Handler();
  if (handler.document.Get() != &document) {
    StartOver(document);
  }
  // FaviconHandler::OnUpdateCandidates(): a list like the last one asks
  // nothing.
  if (handler.candidates_received && icons == handler.candidates) {
    return;
  }
  handler.candidates_received = true;
  handler.candidates = std::move(icons);
  const uint64_t search = ++handler.search;
  // OnGotFinalIconURLCandidates(): the favicons of a URL, best first, as the
  // list has them when no size is given.
  std::vector<GURL> favicons;
  for (const IconURL& icon : handler.candidates) {
    if (icon.type == IconType::kFavicon && !icon.url.is_empty()) {
      favicons.push_back(icon.url);
    }
  }
  WindowTasks* const tasks = window->GetTasks();
  if (favicons.empty() || !tasks) {
    return;
  }
  // The favicon service answers each search from another thread, so a list
  // that changes again in the same task starts only the last search.
  tasks->PostTask(
      TaskType::kInternalDefault,
      base::BindOnce(&FetchFrom, cppgc::WeakPersistent<Window>(window),
                     cppgc::WeakPersistent<Document>(&document), search,
                     std::move(favicons), size_t{0}));
}

void DidFinishLoad(Document& document) {
  Window* const window = document.DefaultView();
  if (window && !window->Navigation()->DidFinishLoad()) {
    return;
  }
  UpdateFaviconURL(document);
}

void DidCommitNavigation(Document& document) {
  StartOver(document);
}

void DidNavigateWithinDocument(Document& document) {
  // FetchFavicon() leaves alone a navigation within the document that keeps
  // its URL.
  const FaviconHandler& handler = Handler();
  if (handler.document.Get() == &document &&
      GURL(document.UrlForBinding()) == handler.page_url) {
    return;
  }
  StartOver(document);
}

}  // namespace mitto
