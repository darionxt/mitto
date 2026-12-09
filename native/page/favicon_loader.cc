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
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/page/favicon_loader.h"

#include <algorithm>
#include <memory>
#include <set>
#include <string>
#include <utility>

#include "base/memory/raw_ptr.h"
#include "base/no_destructor.h"
#include "mitto/dom/document.h"
#include "mitto/dom/fetcher.h"
#include "mitto/dom/frame_navigation.h"
#include "mitto/dom/html_head_element.h"
#include "mitto/dom/html_link_element.h"
#include "mitto/dom/html_parser_idioms.h"
#include "mitto/dom/image_header.h"
#include "mitto/dom/media_query_list.h"
#include "mitto/dom/mixed_content_checker.h"
#include "mitto/dom/resource.h"
#include "mitto/dom/window.h"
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

// What the favicon service holds of the icon URLs that the Page fetched:
// those that gave an image, and those that did not, which it skips, as
// UnableToDownloadFavicon() has it. A Page has a process of its own.
struct FetchedIcons {
  std::set<std::string> images;
  std::set<std::string> failures;
};

FetchedIcons& Fetched() {
  static base::NoDestructor<FetchedIcons> fetched;
  return *fetched;
}

void FetchFrom(const cppgc::WeakPersistent<Window>& window,
               std::vector<GURL> candidates,
               size_t index,
               bool default_icon);

// One download of an icon, which tries the next candidate if no image comes
// of it, as FaviconHandler::OnDidDownloadFavicon() does.
class FaviconClient final : public FetchClient {
 public:
  FaviconClient(cppgc::WeakPersistent<Window> window,
                std::vector<GURL> candidates,
                size_t index,
                bool default_icon)
      : window_(std::move(window)),
        candidates_(std::move(candidates)),
        index_(index),
        default_icon_(default_icon) {}
  FaviconClient(const FaviconClient&) = delete;
  FaviconClient& operator=(const FaviconClient&) = delete;
  ~FaviconClient() override = default;

  // FetchClient:
  void OnStarted(FetchController& controller) override {
    controller_ = &controller;
  }
  void OnResponseStarted(const FetchResponseHead& head) override {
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
    // ImageDownloader decodes what came, whatever its status.
    const std::string& url = candidates_[index_].spec();
    if (!net_error && ReadImageHeader(body_, mime_type_)) {
      Fetched().images.insert(url);
      return;
    }
    // A redirect that this document refuses, another may take.
    if (net_error != kBlockedByClient) {
      Fetched().failures.insert(url);
    }
    FetchFrom(window_, std::move(candidates_), index_ + 1, default_icon_);
  }

 private:
  const cppgc::WeakPersistent<Window> window_;
  std::vector<GURL> candidates_;
  const size_t index_;
  const bool default_icon_;
  raw_ptr<FetchController> controller_ = nullptr;
  std::string mime_type_;
  std::string body_;
};

void FetchFrom(const cppgc::WeakPersistent<Window>& window,
               std::vector<GURL> candidates,
               size_t index,
               bool default_icon) {
  Window* const active = window.Get();
  Fetcher* const fetcher = active ? active->GetFetcher() : nullptr;
  if (!fetcher) {
    return;
  }
  // DownloadCurrentCandidateOrAskFaviconService(): an icon that the service
  // has ends the search, and one that failed is skipped.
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
    // A default one that the window's img-src refuses is not asked for, as
    // Blink's DefaultFaviconAllowedByCSP() leaves it out, saying nothing.
    if (ContentSecurityPolicy* const csp = active->GetContentSecurityPolicy();
        default_icon && csp &&
        !csp->AllowImageFromSource(
            candidates[index], candidates[index],
            ContentSecurityPolicy::RedirectStatus::kNoRedirect,
            ContentSecurityPolicy::ReportingDisposition::kSuppressReporting)) {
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
                 std::make_unique<FaviconClient>(window, std::move(candidates),
                                                 index, default_icon));
}

}  // namespace

std::vector<GURL> FaviconCandidates(const Document& document,
                                    bool* is_default) {
  if (is_default) {
    *is_default = false;
  }
  std::vector<GURL> favicons;
  if (const HTMLHeadElement* head = document.Head()) {
    for (Node* child = head->FirstChild(); child;
         child = child->NextSibling()) {
      if (!child->IsElementNode() ||
          !static_cast<Element*>(child)->HasHTMLTagName(u"link")) {
        continue;
      }
      const auto* const link = static_cast<const HTMLLinkElement*>(child);
      const std::u16string* rel = link->FindAttribute(u"rel");
      if (!rel || !LinkRelAttribute(*rel).is_icon) {
        continue;
      }
      const std::u16string* href = link->FindAttribute(u"href");
      const std::u16string_view stripped =
          href ? StripHTMLSpaces(*href) : std::u16string_view();
      if (stripped.empty()) {
        continue;
      }
      const GURL url = document.CompleteUrl(stripped);
      if (!url.is_valid()) {
        continue;
      }
      const std::u16string* media = link->FindAttribute(u"media");
      if (media && !media->empty() &&
          !MediaAttributeMatches(document, *media)) {
        continue;
      }
      favicons.push_back(url);
    }
  }
  // Icons seen later take precedence.
  std::reverse(favicons.begin(), favicons.end());
  if (favicons.empty()) {
    // IconURL::DefaultFavicon(): the document's scheme, host and port, and
    // /favicon.ico.
    const GURL document_url(document.UrlForBinding());
    if (document_url.SchemeIsHTTPOrHTTPS()) {
      GURL::Replacements replacements;
      replacements.SetPathStr("/favicon.ico");
      replacements.ClearQuery();
      replacements.ClearRef();
      replacements.ClearUsername();
      replacements.ClearPassword();
      favicons.push_back(document_url.ReplaceComponents(replacements));
      if (is_default) {
        *is_default = true;
      }
    }
  }
  return favicons;
}

void FetchFavicon(Document& document) {
  Window* const window = document.DefaultView();
  if (!window || &window->GetDocument() != &document) {
    return;
  }
  bool default_icon = false;
  std::vector<GURL> candidates = FaviconCandidates(document, &default_icon);
  FetchFrom(cppgc::WeakPersistent<Window>(window), std::move(candidates), 0,
            default_icon);
}

}  // namespace mitto
