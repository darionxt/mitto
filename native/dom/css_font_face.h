// Copyright (C) 2007, 2008 Apple Inc. All rights reserved.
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
// What gives the font of a FontFace: its sources, of which the first that has
// a font counts, and the characters that it is for.
//
// Upstream: third_party/blink/renderer/core/css/css_font_face.h

#ifndef MITTO_DOM_CSS_FONT_FACE_H_
#define MITTO_DOM_CSS_FONT_FACE_H_

#include <string_view>
#include <vector>

#include "base/memory/scoped_refptr.h"
#include "mitto/css/font_display.h"
#include "mitto/dom/font_face.h"
#include "mitto/dom/heap_vector.h"
#include "mitto/fonts/simple_font_data.h"
#include "mitto/fonts/unicode_range_set.h"
#include "v8/include/cppgc/garbage-collected.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

namespace fonts {
struct FontDescription;
}  // namespace fonts

class CssFontFaceSource;
class CssSegmentedFontFace;

class CssFontFace final : public cppgc::GarbageCollected<CssFontFace> {
 public:
  // No range at all means every character.
  CssFontFace(FontFace& font_face, std::vector<fonts::UnicodeRange> ranges);
  CssFontFace(const CssFontFace&) = delete;
  CssFontFace& operator=(const CssFontFace&) = delete;
  ~CssFontFace();

  void Trace(cppgc::Visitor* visitor) const;

  const scoped_refptr<const fonts::UnicodeRangeSet>& Ranges() const {
    return ranges_;
  }
  void UpdateRanges(std::vector<fonts::UnicodeRange> ranges);

  // The groups of a family's faces that it is in, one for each document whose
  // text can have it.
  void AddSegmentedFontFace(CssSegmentedFontFace& segmented_font_face);
  void RemoveSegmentedFontFace(CssSegmentedFontFace& segmented_font_face);

  // The next to try after those before it.
  void AddSource(CssFontFaceSource& source);
  // Whether there is a source left.
  bool IsValid() const { return !sources_.empty(); }
  void SetDisplay(FontDisplay display);

  // Of its sources: the first one loads, or `source` has loaded or failed, and
  // whether it was the first one, whose font text takes or no longer waits for.
  void DidBeginLoad();
  bool FontLoaded(CssFontFaceSource& source);
  // The text that waits for `source` shows in a font that stands in from now
  // on, or no longer. Whether that is the first one.
  bool FallbackVisibilityChanged(CssFontFaceSource& source);

  // The font for a style, or null if no source has one.
  scoped_refptr<const fonts::SimpleFontData> GetFontData(
      const fonts::FontDescription& description);

  // Begins the load if the face is for the first character of `text`, and says
  // whether it is. Later characters ask for theirs when they are laid out.
  bool MaybeLoadFont(std::u16string_view text);
  // Of a face that did not begin yet.
  void Load();
  // Whether text that uses the face changes its status, if only as it takes a
  // font of the Machine, or what the face does once it has loaded.
  bool MayLoad() const;
  // CssFontFaceSource::DidPaint() of its sources.
  void DidPaint();

 private:
  // Of the face, and tells the document's set of one that begins to load.
  void SetLoadStatus(FontFace::LoadStatus status);

  const cppgc::Member<FontFace> font_face_;
  scoped_refptr<const fonts::UnicodeRangeSet> ranges_;
  HeapVector<CssSegmentedFontFace> segmented_font_faces_;
  HeapVector<CssFontFaceSource> sources_;
};

}  // namespace mitto

#endif  // MITTO_DOM_CSS_FONT_FACE_H_
