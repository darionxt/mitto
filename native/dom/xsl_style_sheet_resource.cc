// Copyright (C) 1998 Lars Knoll (knoll@mpi-hd.mpg.de)
// Copyright (C) 2001 Dirk Mueller (mueller@kde.org)
// Copyright (C) 2002 Waldo Bastian (bastian@kde.org)
// Copyright (C) 2006 Samuel Weinig (sam.weinig@gmail.com)
// Copyright (C) 2004, 2005, 2006, 2007, 2008 Apple Inc. All rights reserved.
// Copyright (C) 2000 Peter Kelly (pmk@post.com)
// Copyright (C) 2005, 2006, 2008, 2014 Apple Inc. All rights reserved.
// Copyright (C) 2006 Alexey Proskuryakov (ap@webkit.org)
// Copyright (C) 2007 Samuel Weinig (sam@webkit.org)
// Copyright (C) 2008 Nokia Corporation and/or its subsidiary(-ies)
// Copyright (C) 2008 Holger Hans Peter Freyther
// Copyright (C) 2008 Torch Mobile Inc. All rights reserved.
// (http://www.torchmobile.com/)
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
// Copyright (C) 2011 Google Inc. All Rights Reserved.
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
// THIS SOFTWARE IS PROVIDED BY APPLE AND ITS CONTRIBUTORS ``AS IS'' AND ANY
// EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
// IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
// PURPOSE ARE DISCLAIMED.  IN NO EVENT SHALL APPLE INC. OR
// CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL,
// EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO,
// PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR
// PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY
// OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
//
// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/dom/xsl_style_sheet_resource.h"

#include <utility>

#include "base/containers/span.h"
#include "base/strings/strcat.h"
#include "base/strings/string_util.h"
#include "mitto/dom/blob_url_registry.h"
#include "mitto/dom/document.h"
#include "mitto/dom/fetcher.h"
#include "mitto/dom/mixed_content_checker.h"
#include "mitto/dom/pending_script.h"
#include "mitto/dom/window.h"
#include "mitto/encoding/content_type.h"
#include "mitto/encoding/text_encoding_registry.h"
#include "mitto/encoding/text_resource_decoder.h"
#include "mitto/header_rules.h"
#include "url/origin.h"
#include "url/url_constants.h"

namespace mitto {

namespace {

// Keeps what a synchronous request gives.
class Collector final : public FetchClient {
 public:
  bool ok() const { return net_error_ == 0 && head_.has_value(); }
  const FetchResponseHead& head() const { return *head_; }
  const std::string& body() const { return body_; }

  // FetchClient:
  void OnStarted(FetchController&) override {}
  void OnResponseStarted(const FetchResponseHead& head) override {
    head_ = head;
  }
  void OnResponseBody(std::string bytes) override { body_ += bytes; }
  void OnResponseEnded(int net_error) override { net_error_ = net_error; }

 private:
  std::optional<FetchResponseHead> head_;
  std::string body_;
  int net_error_ = -1;
};

// The window that asks for what XSLT loads for `document`: its window while
// it is its window's document, and none for a document of no window, as
// Blink's documents of no frame have a fetch context that fetches nothing.
Window* FetchingWindowOf(Document& document) {
  Window* const window = document.DefaultView();
  if (!window || !window->HasContext() || !window->HasDocument() ||
      &window->GetDocument() != &document || !window->GetFetcher()) {
    return nullptr;
  }
  return window;
}

// What CanRequestForXml() let go: the URL that the request goes to, which
// upgrade-insecure-requests may have upgraded, and whether the Session
// upgrades its redirects too, as MixedContentChecker::UpgradeInsecureRequest()
// marks it.
struct XmlRequest {
  GURL url;
  bool upgrade_if_insecure = false;
};

// RawResource::FetchSynchronously() of `xml` for `window`, in mode same-origin
// with credentials, of destination empty and request context SUBRESOURCE,
// with the initiator type "xml".
void FetchRaw(Window& window, const XmlRequest& xml, Collector& collector) {
  FetchRequestData request;
  request.method = "GET";
  request.url = xml.url.spec();
  request.destination = FetchDestination::kEmpty;
  request.mode = FetchMode::kSameOrigin;
  request.credentials = FetchCredentialsMode::kInclude;
  request.initiator_type = u"xml";
  request.upgrade_if_insecure = xml.upgrade_if_insecure;
  window.GetFetcher()->FetchSynchronously(std::move(request), base::TimeDelta(),
                                          collector);
}

// ShouldAllowExternalLoad() of Blink's XMLDocumentParser, before the console
// error of a URL of another origin: no DTD of XHTML or SVG, which the parser
// has no use for.
bool IsDtdNeverAsked(const GURL& url) {
  return base::StartsWith(url.possibly_invalid_spec(),
                          "http://www.w3.org/TR/xhtml",
                          base::CompareCase::INSENSITIVE_ASCII) ||
         base::StartsWith(url.possibly_invalid_spec(),
                          "http://www.w3.org/Graphics/SVG",
                          base::CompareCase::INSENSITIVE_ASCII);
}

// MIMETypeRegistry::IsXMLExternalEntityMIMEType().
bool IsXmlExternalEntityMimeType(std::string_view mime_type) {
  return base::EqualsCaseInsensitiveASCII(
             mime_type, "application/xml-external-parsed-entity") ||
         base::EqualsCaseInsensitiveASCII(mime_type,
                                          "text/xml-external-parsed-entity");
}

}  // namespace

url::Origin RequestUrlOrigin(const GURL& url) {
  return url.SchemeIsBlob() ? BlobUrlRegistry::Get().OriginOf(url)
                            : url::Origin::Create(url);
}

bool CanRequestInModeSameOrigin(ExecutionContext& context, const GURL& url) {
  // SecurityOrigin::CanRequest(): an opaque origin may request a blob:null
  // URL that it made.
  if (RequestUrlOrigin(url).IsSameOriginWith(context.GetSecurityOrigin())) {
    return true;
  }
  const GURL context_url(context.Url());
  context.AddConsoleMessage(
      ConsoleLevel::kError,
      base::StrCat({"Unsafe attempt to load URL ", ElidedUrl(url),
                    " from frame with URL ", ElidedUrl(context_url),
                    ". Domains, protocols and ports must match.\n"}));
  return false;
}

// What the ResourceFetcher of `window` asks before it fetches what XSLT and
// the XML parser load, as PrepareResourceRequestForCacheAccess() does: the
// window's report-only policies first, for an XSLT style sheet, then
// upgrade-insecure-requests upgrades its URL, and CanRequest() refuses the
// upgraded URL of another origin in mode same-origin and one that the
// enforced policies refuse, with an entry of its own.
std::optional<XmlRequest> CanRequestForXml(
    Window& window,
    const GURL& url,
    ContentSecurityPolicy::RequestContext request_context) {
  // A RawResource's request has no context yet, as FetchSynchronously()
  // names none, so no report-only policy holds it.
  if (request_context != ContentSecurityPolicy::RequestContext::kSubresource) {
    window.CheckCSPForRequest(request_context, url);
  }
  XmlRequest request{.url = url};
  request.upgrade_if_insecure = MixedContentChecker::UpgradeInsecureRequest(
      window, request_context, request.url);
  const GURL& upgraded = request.url;
  // A document that freezes refuses it first, with an entry of its own, as
  // the ResourceFetcher does.
  if (window.GetDocument().RefusesRequestWhileFreezing(upgraded)) {
    window.AddBlockedResourceTiming(upgraded, u"xml",
                                    /*render_blocking=*/false);
    return std::nullopt;
  }
  // CanRequest() asks no mode of a data: URL, so the enforced policies hold
  // one before the Page refuses it for its origin.
  const bool data_url = upgraded.SchemeIs(url::kDataScheme);
  if (!data_url && !CanRequestInModeSameOrigin(window, upgraded)) {
    return std::nullopt;
  }
  if (!window.AllowedByEnforcedCSP(request_context, upgraded)) {
    window.AddBlockedResourceTiming(upgraded, u"xml",
                                    /*render_blocking=*/false);
    return std::nullopt;
  }
  if (data_url && !CanRequestInModeSameOrigin(window, upgraded)) {
    return std::nullopt;
  }
  return request;
}

std::u16string DecodeXslStyleSheet(const FetchResponseHead& head,
                                   const std::string& body) {
  TextResourceDecoder decoder(TextResourceDecoderOptions(
      TextResourceDecoderOptions::ContentType::kXml, "UTF-8"));
  const std::string charset =
      GetMimeTypeAndCharset(HeaderField(head.headers, "content-type")).charset;
  if (!charset.empty()) {
    decoder.SetEncoding(
        CanonicalTextEncodingName(charset),
        TextResourceDecoder::EncodingSource::kEncodingFromHttpHeader);
  }
  std::u16string text = decoder.Decode(base::as_byte_span(body));
  text += decoder.Flush();
  return text;
}

Window* ExecutionContextWindowOf(const Document& document) {
  Window* const window = document.DefaultView();
  if (!window) {
    return document.ContextWindow();
  }
  return window->HasContext() && window->HasDocument() &&
                 &window->GetDocument() == &document
             ? window
             : nullptr;
}

GURL ResolveAgainst(const GURL& base, std::string_view relative) {
  return base.is_valid() ? base.Resolve(relative) : GURL(relative);
}

std::optional<LoadedXslStyleSheet> FetchXslStyleSheetSynchronously(
    Document& document,
    const GURL& url) {
  Window* const window = FetchingWindowOf(document);
  if (!window || !url.is_valid()) {
    return std::nullopt;
  }
  // A request of context XSLT, which script-src holds.
  const std::optional<XmlRequest> xml = CanRequestForXml(
      *window, url, ContentSecurityPolicy::RequestContext::kXslt);
  if (!xml) {
    return std::nullopt;
  }
  FetchRequestData request;
  request.method = "GET";
  request.url = xml->url.spec();
  request.destination = FetchDestination::kXslt;
  request.initiator_type = u"xml";
  request.upgrade_if_insecure = xml->upgrade_if_insecure;
  Collector collector;
  window->GetFetcher()->FetchSynchronously(std::move(request),
                                           base::TimeDelta(), collector);
  // A resource that is not raw fails on a status of 400 or more, and one with
  // no data has no sheet.
  if (!collector.ok() || collector.head().status >= 400 ||
      collector.body().empty()) {
    return std::nullopt;
  }
  LoadedXslStyleSheet sheet;
  sheet.text = DecodeXslStyleSheet(collector.head(), collector.body());
  sheet.url = GURL(collector.head().url);
  return sheet;
}

std::optional<std::string> FetchRawSynchronously(Document& document,
                                                 const GURL& url) {
  // A RawResource's request of context SUBRESOURCE, which connect-src holds.
  Window* const window = FetchingWindowOf(document);
  if (!window || !url.is_valid()) {
    return std::nullopt;
  }
  const std::optional<XmlRequest> xml = CanRequestForXml(
      *window, url, ContentSecurityPolicy::RequestContext::kSubresource);
  if (!xml) {
    return std::nullopt;
  }
  Collector collector;
  FetchRaw(*window, *xml, collector);
  if (!collector.ok() || collector.body().empty()) {
    return std::nullopt;
  }
  return collector.body();
}

std::optional<std::string> FetchXmlExternalResourceSynchronously(
    Document& document,
    const GURL& url) {
  // A document that has left its window has no execution context, which
  // fetches nothing. One of no frame, such as DOMParser's, has its window's,
  // which says that a URL of another origin is refused, but its fetcher fetches
  // nothing.
  Window* const context = ExecutionContextWindowOf(document);
  if (!context || !url.is_valid() || IsDtdNeverAsked(url)) {
    return std::nullopt;
  }
  // The fetcher of a document that fetches holds it to its window's
  // policies, as a RawResource's request of context SUBRESOURCE, which
  // connect-src holds, and one of no frame refuses what is of another origin
  // and fetches nothing.
  Window* const window = FetchingWindowOf(document);
  if (!window) {
    CanRequestInModeSameOrigin(*context, url);
    return std::nullopt;
  }
  // XMLDocumentParser's ShouldAllowExternalLoad() asks the origin first, of
  // the URL before any upgrade.
  if (!CanRequestInModeSameOrigin(*window, url)) {
    return std::nullopt;
  }
  const std::optional<XmlRequest> xml = CanRequestForXml(
      *window, url, ContentSecurityPolicy::RequestContext::kSubresource);
  if (!xml) {
    return std::nullopt;
  }
  Collector collector;
  FetchRaw(*window, *xml, collector);
  if (!collector.ok()) {
    return std::nullopt;
  }
  // AllowedByNosniff::MimeTypeAsXMLExternalEntity().
  const std::string& headers = collector.head().headers;
  const GURL final_url(collector.head().url);
  if (IsContentTypeOptionsNosniff(headers) &&
      !IsXmlExternalEntityMimeType(HttpContentType(headers))) {
    context->AddConsoleMessage(
        ConsoleLevel::kError,
        base::StrCat({"Refused to load XML external entity from '",
                      ElidedUrl(final_url), "' because its MIME type ('",
                      HttpContentType(headers),
                      "') is incorrect, and strict MIME type checking is "
                      "enabled."}));
    return std::nullopt;
  }
  // Again for where redirects took it.
  if (IsDtdNeverAsked(final_url) ||
      !CanRequestInModeSameOrigin(*context, final_url)) {
    return std::nullopt;
  }
  return collector.body();
}

}  // namespace mitto
