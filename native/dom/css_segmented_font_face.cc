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
// Upstream: third_party/blink/renderer/core/css/css_segmented_font_face.cc

#include "mitto/dom/css_segmented_font_face.h"

#include <stddef.h>

#include <utility>

#include "mitto/dom/css_font_face.h"
#include "mitto/dom/font_face.h"
#include "mitto/fonts/simple_font_data.h"

namespace mitto {

namespace {

// Blink keeps each font as long as something uses it.
constexpr size_t kMaxFonts = 64;

// Whether it was in the list.
bool EraseFrom(HeapVector<FontFace>& faces, const FontFace& font_face) {
  const size_t size = faces.size();
  faces.EraseIf(
      [&font_face](const FontFace* other) { return other == &font_face; });
  return faces.size() != size;
}

}  // namespace

FontFaceList::FontFaceList() = default;

FontFaceList::~FontFaceList() = default;

void FontFaceList::Trace(cppgc::Visitor* visitor) const {
  css_connected_faces_.Trace(visitor);
  other_faces_.Trace(visitor);
}

void FontFaceList::Insert(FontFace& font_face, bool css_connected) {
  if (!css_connected) {
    other_faces_.push_back(&font_face);
    return;
  }
  size_t index = css_connected_faces_.size();
  while (index > 0 && css_connected_faces_[index - 1]->LayerOrder() >
                          font_face.LayerOrder()) {
    --index;
  }
  css_connected_faces_.insert(index, &font_face);
}

bool FontFaceList::Erase(FontFace& font_face) {
  return EraseFrom(css_connected_faces_, font_face) ||
         EraseFrom(other_faces_, font_face);
}

FontFace& FontFaceList::operator[](size_t index) const {
  const size_t css_connected = css_connected_faces_.size();
  return index < css_connected ? *css_connected_faces_[index]
                               : *other_faces_[index - css_connected];
}

CssSegmentedFontFace::CssSegmentedFontFace(
    const fonts::FontSelectionCapabilities& capabilities)
    : capabilities_(capabilities), font_data_table_(kMaxFonts) {}

CssSegmentedFontFace::~CssSegmentedFontFace() = default;

void CssSegmentedFontFace::Trace(cppgc::Visitor* visitor) const {
  font_faces_.Trace(visitor);
}

void CssSegmentedFontFace::AddFontFace(FontFace& font_face,
                                       bool css_connected) {
  FontFaceInvalidated();
  font_face.GetCssFontFace().AddSegmentedFontFace(*this);
  font_faces_.Insert(font_face, css_connected);
}

bool CssSegmentedFontFace::RemoveFontFace(FontFace& font_face) {
  if (!font_faces_.Erase(font_face)) {
    return false;
  }
  FontFaceInvalidated();
  font_face.GetCssFontFace().RemoveSegmentedFontFace(*this);
  return true;
}

scoped_refptr<const fonts::SegmentedFontData> CssSegmentedFontFace::GetFontData(
    const fonts::FontDescription& description) {
  if (!IsValid()) {
    return nullptr;
  }
  fonts::FontCacheKey key = description.CacheKey();
  if (const auto found = font_data_table_.Get(key);
      found != font_data_table_.end()) {
    return found->second;
  }

  const fonts::FontSelectionRequest request =
      description.GetFontSelectionRequest();
  fonts::FontDescription requested_description = description;
  requested_description.is_synthetic_bold =
      capabilities_.weight.maximum <
          fonts::FontSelectionValue(fonts::kBoldThreshold) &&
      request.weight >= fonts::FontSelectionValue(fonts::kBoldThreshold) &&
      description.synthetic_bold_allowed;
  requested_description.is_synthetic_italic =
      capabilities_.slope.maximum <
          fonts::FontSelectionValue(fonts::kItalicSlopeValue) &&
      request.slope >= fonts::FontSelectionValue(fonts::kItalicSlopeValue) &&
      description.synthetic_italic_allowed;

  auto segmented_font_data = base::MakeRefCounted<fonts::SegmentedFontData>();
  for (size_t i = font_faces_.size(); i-- > 0;) {
    CssFontFace& css_font_face = font_faces_[i].GetCssFontFace();
    if (scoped_refptr<const fonts::SimpleFontData> font_data =
            css_font_face.GetFontData(requested_description)) {
      segmented_font_data->AppendFace(std::move(font_data),
                                      css_font_face.Ranges());
    }
  }
  if (segmented_font_data->NumFaces() == 0) {
    return nullptr;
  }
  font_data_table_.Put(std::move(key), segmented_font_data);
  return segmented_font_data;
}

void CssSegmentedFontFace::WillUseFontData(std::u16string_view text) {
  for (size_t i = font_faces_.size(); i-- > 0;) {
    const FontFace& font_face = font_faces_[i];
    if (font_face.GetLoadStatus() != FontFace::LoadStatus::kUnloaded ||
        font_face.GetCssFontFace().MaybeLoadFont(text)) {
      return;
    }
  }
}

bool CssSegmentedFontFace::CheckFont(uint32_t character) const {
  for (size_t i = 0; i < font_faces_.size(); ++i) {
    const FontFace& font_face = font_faces_[i];
    if (font_face.GetLoadStatus() != FontFace::LoadStatus::kLoaded &&
        font_face.GetCssFontFace().Ranges()->Contains(character)) {
      return false;
    }
  }
  return true;
}

void CssSegmentedFontFace::Match(std::u16string_view text,
                                 std::vector<FontFace*>& font_faces) const {
  for (size_t i = 0; i < font_faces_.size(); ++i) {
    FontFace& font_face = font_faces_[i];
    if (font_face.GetCssFontFace().Ranges()->IntersectsWith(text)) {
      font_faces.push_back(&font_face);
    }
  }
}

bool CssSegmentedFontFace::MayLoadFonts() const {
  for (size_t i = 0; i < font_faces_.size(); ++i) {
    if (font_faces_[i].GetCssFontFace().MayLoad()) {
      return true;
    }
  }
  return false;
}

void CssSegmentedFontFace::DidPaint() {
  for (size_t i = 0; i < font_faces_.size(); ++i) {
    font_faces_[i].GetCssFontFace().DidPaint();
  }
}

bool CssSegmentedFontFace::IsValid() const {
  for (size_t i = 0; i < font_faces_.size(); ++i) {
    if (font_faces_[i].GetCssFontFace().IsValid()) {
      return true;
    }
  }
  return false;
}

}  // namespace mitto
