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

#include <stdint.h>

#include <map>
#include <string>
#include <string_view>
#include <vector>

#include "mitto/dom/heap_vector.h"
#include "mitto/fonts/font_selection_types.h"
#include "v8/include/cppgc/garbage-collected.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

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

  // Those of the rules, in the order they were added.
  const HeapVector<FontFace>& CssConnectedFontFaces() const {
    return css_connected_font_faces_;
  }

 private:
  // The faces of a family, each group with other weights, widths or slopes.
  using CapabilitiesSet = std::vector<cppgc::Member<CssSegmentedFontFace>>;
  // The group for each request that styles have made.
  using QueryResults = std::map<fonts::FontSelectionRequest,
                                cppgc::Member<CssSegmentedFontFace>>;

  // Removes the face from the family of the name.
  bool RemoveFromFamily(std::map<std::string, CapabilitiesSet>::iterator family,
                        FontFace& font_face);

  // By the names as fonts::FoldName() gives them.
  std::map<std::string, CapabilitiesSet> families_;
  std::map<std::string, QueryResults> query_results_;
  // The rules live as long as their faces, which hold them.
  std::map<const StyleRuleFontFace*, cppgc::Member<FontFace>> faces_of_rules_;
  HeapVector<FontFace> css_connected_font_faces_;
};

}  // namespace mitto

#endif  // MITTO_DOM_FONT_FACE_CACHE_H_
