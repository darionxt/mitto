/*
    Copyright (C) 1998 Lars Knoll (knoll@mpi-hd.mpg.de)
    Copyright (C) 2001 Dirk Mueller (mueller@kde.org)
    Copyright (C) 2002 Waldo Bastian (bastian@kde.org)
    Copyright (C) 2006 Samuel Weinig (sam.weinig@gmail.com)
    Copyright (C) 2004, 2005, 2006, 2007, 2008 Apple Inc. All rights reserved.

    This library is free software; you can redistribute it and/or
    modify it under the terms of the GNU Library General Public
    License as published by the Free Software Foundation; either
    version 2 of the License, or (at your option) any later version.

    This library is distributed in the hope that it will be useful,
    but WITHOUT ANY WARRANTY; without even the implied warranty of
    MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
    Library General Public License for more details.

    You should have received a copy of the GNU Library General Public License
    along with this library; see the file COPYING.LIB.  If not, write to
    the Free Software Foundation, Inc., 51 Franklin Street, Fifth Floor,
    Boston, MA 02110-1301, USA.
*/

// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/dom/xsl_style_sheet_resource.h"

#include <utility>

#include "base/containers/span.h"
#include "base/strings/strcat.h"
#include "mitto/dom/document.h"
#include "mitto/dom/fetcher.h"
#include "mitto/dom/pending_script.h"
#include "mitto/dom/window.h"
#include "mitto/encoding/content_type.h"
#include "mitto/encoding/text_encoding_registry.h"
#include "mitto/encoding/text_resource_decoder.h"
#include "mitto/header_rules.h"
#include "url/origin.h"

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

// BaseFetchContext::CanRequest() for mode same-origin: a URL of another
// origin than the document's is refused, with the console error of
// PrintAccessDeniedMessage(). A data: URL would be allowed, but the Session
// takes none.
bool CanRequestSameOrigin(Window& window, const GURL& url) {
  if (url::Origin::Create(url).IsSameOriginWith(window.GetSecurityOrigin())) {
    return true;
  }
  const GURL document_url(window.GetDocument().UrlForBinding());
  window.AddConsoleMessage(
      ConsoleLevel::kError,
      base::StrCat({"Unsafe attempt to load URL ", ElidedUrl(url),
                    " from frame with URL ", ElidedUrl(document_url),
                    ". Domains, protocols and ports must match.\n"}));
  return false;
}

}  // namespace

std::optional<LoadedXslStyleSheet> FetchXslStyleSheetSynchronously(
    Document& document,
    const GURL& url) {
  Window* const window = FetchingWindowOf(document);
  if (!window || !url.is_valid() || !CanRequestSameOrigin(*window, url)) {
    return std::nullopt;
  }
  FetchRequestData request;
  request.method = "GET";
  request.url = url.spec();
  request.destination = FetchDestination::kXslt;
  request.initiator_type = u"xml";
  Collector collector;
  window->GetFetcher()->FetchSynchronously(std::move(request),
                                           base::TimeDelta(), collector);
  // A resource that is not raw fails on a status of 400 or more, and one with
  // no data has no sheet.
  if (!collector.ok() || collector.head().status >= 400 ||
      collector.body().empty()) {
    return std::nullopt;
  }
  // XSLStyleSheetResource's decoder, of XML content, with the response's
  // charset over what the content declares.
  TextResourceDecoder decoder(TextResourceDecoderOptions(
      TextResourceDecoderOptions::ContentType::kXml, "UTF-8"));
  const std::string charset =
      GetMimeTypeAndCharset(
          HeaderField(collector.head().headers, "content-type"))
          .charset;
  if (!charset.empty()) {
    decoder.SetEncoding(
        CanonicalTextEncodingName(charset),
        TextResourceDecoder::EncodingSource::kEncodingFromHttpHeader);
  }
  LoadedXslStyleSheet sheet;
  sheet.text = decoder.Decode(base::as_byte_span(collector.body()));
  sheet.text += decoder.Flush();
  sheet.url = GURL(collector.head().url);
  return sheet;
}

}  // namespace mitto
