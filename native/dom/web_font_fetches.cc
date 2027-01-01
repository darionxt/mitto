// Copyright (C) 2007, 2010 Apple Inc. All rights reserved.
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
// Upstream: third_party/blink/renderer/core/css/css_font_face_src_value.cc

#include "mitto/dom/web_font_fetches.h"

#include <stddef.h>

#include "base/check.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/css/css_uri_value.h"
#include "mitto/css/css_url_data.h"
#include "mitto/dom/document.h"
#include "mitto/dom/fetcher.h"
#include "mitto/dom/font_face.h"
#include "mitto/dom/resource.h"
#include "mitto/dom/resource_fetcher.h"
#include "mitto/dom/style_sheet_contents.h"

namespace mitto {

Resource* FetchWebFont(Document& document, const CssFontFaceSrcValue& source) {
  CHECK(!source.IsLocal());
  const CssUrlData& url = source.Url()->UrlData();
  FetchParameters params;
  params.type = ResourceType::kFont;
  params.initiator_name = u"css";
  params.from_origin_dirty_style_sheet = !url.IsFromOriginCleanStyleSheet();
  params.mode = FetchMode::kCors;
  params.credentials = FetchCredentialsMode::kSameOrigin;
  PrepareFetchOfCssUrl(document, url, params);
  return document.Fetcher().RequestResource(params);
}

WebFontFetches::WebFontFetches() = default;

WebFontFetches::~WebFontFetches() = default;

void WebFontFetches::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(fetched_);
  visitor->Trace(loading_faces_);
}

Resource* WebFontFetches::Fetch(Document& document,
                                const CssFontFaceSrcValue& source) {
  if (const auto found = index_.find(&source); found != index_.end()) {
    return fetched_[found->second]->resource;
  }
  Resource* const resource = FetchWebFont(document, source);
  index_[&source] = fetched_.size();
  fetched_.push_back(bindings::MakeGarbageCollected<Fetched>(source, resource));
  return resource;
}

void WebFontFetches::ForgetUnused() {
  fetched_.EraseIf(
      [](const Fetched* fetched) { return fetched->source->HasOneRef(); });
  index_.clear();
  for (size_t i = 0; i < fetched_.size(); ++i) {
    index_[fetched_[i]->source.get()] = i;
  }
}

void WebFontFetches::KeepWhileLoading(FontFace& font_face) {
  loading_faces_.push_back(&font_face);
}

void WebFontFetches::DidEndLoad(FontFace& font_face) {
  loading_faces_.EraseIf(
      [&font_face](const FontFace* other) { return other == &font_face; });
}

WebFontFetches::Fetched::Fetched(const CssFontFaceSrcValue& source,
                                 Resource* resource)
    : source(&source), resource(resource) {}

WebFontFetches::Fetched::~Fetched() = default;

void WebFontFetches::Fetched::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(resource);
}

}  // namespace mitto
