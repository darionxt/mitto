// Copyright (C) 2007, 2008, 2011 Apple Inc. All rights reserved.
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
// One of the places that a font face takes its font from: a file that the page
// gives, a font of the Machine's, or one from the network.
//
// Upstream: third_party/blink/renderer/core/css/css_font_face_source.h

#ifndef MITTO_DOM_CSS_FONT_FACE_SOURCE_H_
#define MITTO_DOM_CSS_FONT_FACE_SOURCE_H_

#include "base/containers/lru_cache.h"
#include "base/memory/scoped_refptr.h"
#include "mitto/css/font_display.h"
#include "mitto/fonts/font_description.h"
#include "mitto/fonts/font_selection_types.h"
#include "mitto/fonts/simple_font_data.h"
#include "v8/include/cppgc/garbage-collected.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

class CssFontFaceSource : public cppgc::GarbageCollected<CssFontFaceSource> {
 public:
  CssFontFaceSource(const CssFontFaceSource&) = delete;
  CssFontFaceSource& operator=(const CssFontFaceSource&) = delete;
  virtual ~CssFontFaceSource();

  virtual void Trace(cppgc::Visitor* visitor) const {}

  // Whether it is a font of the Machine's, which every style gets anew, as the
  // face's descriptors may have changed since the last.
  virtual bool IsLocalNonBlocking() const;
  virtual bool IsLoading() const;
  virtual bool IsLoaded() const;
  // Whether it gives a font, or may yet give one.
  virtual bool IsValid() const = 0;
  virtual void BeginLoadIfNeeded() {}
  // Whether the page is to go without the font, even if it comes later:
  // https://drafts.csswg.org/css-fonts-4/#font-display-timeline
  virtual bool IsInFailurePeriod() const;
  virtual void SetDisplay(FontDisplay display) {}
  // Whether it goes by what a frame shows before it has loaded, and no text has
  // a font that stands in for it yet.
  virtual bool AwaitsFallback() const;
  // A frame has shown the text that has a font of it.
  virtual void DidPaint() {}

  // The font for a style, or null if it has none.
  scoped_refptr<const fonts::SimpleFontData> GetFontData(
      const fonts::FontDescription& description,
      const fonts::FontSelectionCapabilities& capabilities);

 protected:
  CssFontFaceSource();

  virtual scoped_refptr<const fonts::SimpleFontData> CreateFontData(
      const fonts::FontDescription& description,
      const fonts::FontSelectionCapabilities& capabilities) = 0;

  void ClearTable() { font_data_table_.Clear(); }

 private:
  // Those that styles last asked for.
  base::LRUCache<fonts::FontCacheKey,
                 scoped_refptr<const fonts::SimpleFontData>>
      font_data_table_;
};

}  // namespace mitto

#endif  // MITTO_DOM_CSS_FONT_FACE_SOURCE_H_
