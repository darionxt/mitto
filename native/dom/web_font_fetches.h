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
// The fetches of the fonts that @font-face rules name with url(). Chrome keeps
// each with its value, so that a rule's face that is made anew, as other sheets
// come, loads nothing again, also after a failure.
//
// Upstream: third_party/blink/renderer/core/css/css_font_face_src_value.cc

#ifndef MITTO_DOM_WEB_FONT_FETCHES_H_
#define MITTO_DOM_WEB_FONT_FETCHES_H_

#include <stddef.h>

#include <map>

#include "base/memory/scoped_refptr.h"
#include "mitto/css/css_font_face_src_value.h"
#include "mitto/dom/heap_vector.h"
#include "v8/include/cppgc/garbage-collected.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

class Document;
class FontFace;
class Resource;

// CSSFontFaceSrcValue::Fetch() without what it keeps: the resource of the font
// at the url() of `source`, which has not started to load unless something else
// needed it, or null for a document without a window.
Resource* FetchWebFont(Document& document, const CssFontFaceSrcValue& source);

class WebFontFetches final : public cppgc::GarbageCollected<WebFontFetches> {
 public:
  WebFontFetches();
  WebFontFetches(const WebFontFetches&) = delete;
  WebFontFetches& operator=(const WebFontFetches&) = delete;
  ~WebFontFetches();

  void Trace(cppgc::Visitor* visitor) const;

  // FetchWebFont(), once for each value.
  Resource* Fetch(Document& document, const CssFontFaceSrcValue& source);
  // Lets go of those whose values are gone.
  void ForgetUnused();

  // FontFace::HasPendingActivity(): a face stays while it loads, as a page may
  // hold no more of it than its promise.
  void KeepWhileLoading(FontFace& font_face);
  void DidEndLoad(FontFace& font_face);

 private:
  // The resource of a value.
  class Fetched final : public cppgc::GarbageCollected<Fetched> {
   public:
    Fetched(const CssFontFaceSrcValue& source, Resource* resource);
    Fetched(const Fetched&) = delete;
    Fetched& operator=(const Fetched&) = delete;
    ~Fetched();

    void Trace(cppgc::Visitor* visitor) const;

    const scoped_refptr<const CssFontFaceSrcValue> source;
    const cppgc::Member<Resource> resource;
  };

  HeapVector<Fetched> fetched_;
  // Where that of each value is.
  std::map<const CssFontFaceSrcValue*, size_t> index_;
  HeapVector<FontFace> loading_faces_;
};

}  // namespace mitto

#endif  // MITTO_DOM_WEB_FONT_FETCHES_H_
