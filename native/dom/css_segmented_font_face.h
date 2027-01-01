// Copyright (C) 2008 Apple Inc. All rights reserved.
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
// The faces of a family that have the same weights, widths and slopes, each of
// them for some characters.
//
// Upstream: third_party/blink/renderer/core/css/css_segmented_font_face.h

#ifndef MITTO_DOM_CSS_SEGMENTED_FONT_FACE_H_
#define MITTO_DOM_CSS_SEGMENTED_FONT_FACE_H_

#include <stddef.h>
#include <stdint.h>

#include <string_view>

#include "base/containers/lru_cache.h"
#include "base/memory/scoped_refptr.h"
#include "mitto/dom/heap_value_vector.h"
#include "mitto/dom/heap_vector.h"
#include "mitto/fonts/font_description.h"
#include "mitto/fonts/font_selection_types.h"
#include "mitto/fonts/segmented_font_data.h"
#include "v8/include/cppgc/garbage-collected.h"
#include "v8/include/cppgc/macros.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

class FontFace;

// The faces of rules, by their cascade layers and then their order, and after
// them those that scripts made. The last one that is for a character counts.
class FontFaceList {
  CPPGC_DISALLOW_NEW();

 public:
  FontFaceList();
  FontFaceList(const FontFaceList&) = delete;
  FontFaceList& operator=(const FontFaceList&) = delete;
  ~FontFaceList();

  void Trace(cppgc::Visitor* visitor) const;

  bool IsEmpty() const { return size() == 0; }
  void Insert(FontFace& font_face, bool css_connected);
  // Whether the face was in the list.
  bool Erase(FontFace& font_face);

  size_t size() const {
    return css_connected_faces_.size() + other_faces_.size();
  }
  FontFace& operator[](size_t index) const;

 private:
  HeapVector<FontFace> css_connected_faces_;
  HeapVector<FontFace> other_faces_;
};

class CssSegmentedFontFace final
    : public cppgc::GarbageCollected<CssSegmentedFontFace> {
 public:
  explicit CssSegmentedFontFace(
      const fonts::FontSelectionCapabilities& capabilities);
  CssSegmentedFontFace(const CssSegmentedFontFace&) = delete;
  CssSegmentedFontFace& operator=(const CssSegmentedFontFace&) = delete;
  ~CssSegmentedFontFace();

  void Trace(cppgc::Visitor* visitor) const;

  const fonts::FontSelectionCapabilities& GetFontSelectionCapabilities() const {
    return capabilities_;
  }

  // One of the faces gives another font than before.
  void FontFaceInvalidated() { font_data_table_.Clear(); }

  void AddFontFace(FontFace& font_face, bool css_connected);
  // Whether the face was one of them.
  bool RemoveFontFace(FontFace& font_face);
  bool IsEmpty() const { return font_faces_.IsEmpty(); }

  // The fonts for a style, or null if no face has one. They are the same for
  // the same style until a face changes, unless many others came between.
  scoped_refptr<const fonts::SegmentedFontData> GetFontData(
      const fonts::FontDescription& description);

  // Begins the load of the face that the first character of `text` needs.
  void WillUseFontData(std::u16string_view text);
  // Whether each face that has `character` in its ranges has loaded.
  bool CheckFont(uint32_t character) const;
  // Adds the faces that have a character of `text` in their ranges.
  void Match(std::u16string_view text,
             HeapValueVector<cppgc::Member<FontFace>>& font_faces) const;

  // CssFontFace::MayLoad() of any of its faces, and DidPaint() of each.
  bool MayLoadFonts() const;
  void DidPaint();

 private:
  bool IsValid() const;

  const fonts::FontSelectionCapabilities capabilities_;
  FontFaceList font_faces_;
  // Those that styles last asked for.
  base::LRUCache<fonts::FontCacheKey,
                 scoped_refptr<const fonts::SegmentedFontData>>
      font_data_table_;
};

}  // namespace mitto

#endif  // MITTO_DOM_CSS_SEGMENTED_FONT_FACE_H_
