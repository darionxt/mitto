// Copyright (C) 2007, 2008, 2011 Apple Inc. All rights reserved.
// Copyright (C) 2013 Google Inc. All rights reserved.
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
// The font faces that a document has of its own, those of its style sheets and
// those that scripts add, by their families, and which of them fit a style.
//
// Upstream: third_party/blink/renderer/core/css/font_face_cache.h

#ifndef MITTO_DOM_FONT_FACE_CACHE_H_
#define MITTO_DOM_FONT_FACE_CACHE_H_

#include <stddef.h>
#include <stdint.h>

#include <map>
#include <string>
#include <string_view>

#include "mitto/dom/heap_vector.h"
#include "mitto/fonts/font_selection_types.h"
#include "mitto/hash_map.h"
#include "v8/include/cppgc/garbage-collected.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

namespace fonts {
struct FontDescription;
}  // namespace fonts

class CssSegmentedFontFace;
class FontFace;
class StyleRuleFontFace;

class FontFaceCache final : public cppgc::GarbageCollected<FontFaceCache> {
 public:
  FontFaceCache();
  FontFaceCache(const FontFaceCache&) = delete;
  FontFaceCache& operator=(const FontFaceCache&) = delete;
  ~FontFaceCache();

  void Trace(cppgc::Visitor* visitor) const;

  // The face of a rule of the style sheets, or null for none yet.
  FontFace* FaceOf(const StyleRuleFontFace& rule) const;
  // Adds the face, which keeps its rule, unless the rule has one.
  void Add(const StyleRuleFontFace& rule, FontFace& font_face);
  // Whether there was any face of a rule.
  bool ClearCssConnected();

  void AddFontFace(FontFace& font_face, bool css_connected);
  // Whether the face was there. Its family or its capabilities may have
  // changed since.
  bool RemoveFontFace(FontFace& font_face, bool css_connected);

  bool IsEmpty() const { return families_.empty(); }
  // The faces that fit best what a style asks of the family, or null without
  // any of that name, in any case.
  CssSegmentedFontFace* Get(const fonts::FontSelectionRequest& request,
                            std::u16string_view family);

  // CssFontFace::MayLoad() of any of the faces, or of those that fit best what
  // `description` asks of its families.
  bool MayLoadFonts() const;
  bool MayLoadFontsOf(const fonts::FontDescription& description);
  // CssFontFace::DidPaint() of each.
  void DidPaint();

  // Those of the rules, in the order they were added.
  const HeapVector<FontFace>& CssConnectedFontFaces() const {
    return css_connected_font_faces_;
  }

 private:
  // The faces of a family.
  class Family final : public cppgc::GarbageCollected<Family> {
   public:
    explicit Family(std::string name);
    Family(const Family&) = delete;
    Family& operator=(const Family&) = delete;
    ~Family();

    void Trace(cppgc::Visitor* visitor) const;

    const std::string& name() const { return name_; }
    bool IsEmpty() const { return groups_.empty(); }

    void AddFontFace(FontFace& font_face, bool css_connected);
    bool RemoveFontFace(FontFace& font_face);
    // Of a family that is not empty.
    CssSegmentedFontFace* Get(const fonts::FontSelectionRequest& request);
    // Forgets what styles have asked for.
    void ClearResults();
    bool MayLoadFonts() const;
    void DidPaint();

   private:
    struct CapabilitiesHashTraits {
      using KeyView = const fonts::FontSelectionCapabilities&;
      static uint32_t Hash(KeyView capabilities);
    };

    const std::string name_;
    // Each group has other weights, widths or slopes. The table has where each
    // is, in the order in which Blink goes through them: of two that fit a
    // style alike, it takes the first.
    HeapVector<CssSegmentedFontFace> groups_;
    HashMap<fonts::FontSelectionCapabilities, size_t, CapabilitiesHashTraits>
        index_;
    // The group for each request that styles have made. It may have left the
    // family since, with the last of its faces.
    HeapVector<CssSegmentedFontFace> results_;
    std::map<fonts::FontSelectionRequest, size_t> result_index_;
  };

  // The family of the name, or null.
  Family* Find(const std::string& name) const;
  void Remove(const Family& family);

  // The names are as fonts::FoldName() gives them. The indexes say where each
  // family is, and the face of each rule. The rules live as long as their
  // faces, which hold them.
  HeapVector<Family> families_;
  std::map<std::string, size_t> family_index_;
  HeapVector<FontFace> faces_of_rules_;
  std::map<const StyleRuleFontFace*, size_t> rule_index_;
  HeapVector<FontFace> css_connected_font_faces_;
};

}  // namespace mitto

#endif  // MITTO_DOM_FONT_FACE_CACHE_H_
