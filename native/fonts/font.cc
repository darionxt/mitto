// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
//           (C) 2000 Dirk Mueller (mueller@kde.org)
// Copyright (C) 2003, 2006, 2010, 2011 Apple Inc. All rights reserved.
// Copyright (c) 2007, 2008, 2010 Google Inc. All rights reserved.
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
// Upstream: third_party/blink/renderer/platform/fonts/font.cc

#include "mitto/fonts/font.h"

#include <math.h>

#include <utility>

#include "base/numerics/safe_conversions.h"
#include "mitto/fonts/harfbuzz_shaper.h"

namespace mitto::fonts {

Font::Font(FontCache& cache,
           FontDescription description,
           FontSelector* selector)
    : cache_(cache),
      description_(std::move(description)),
      selector_(selector) {}

Font::~Font() = default;

FontFallbackList& Font::EnsureFontFallbackList() const {
  if (!fallback_list_ || !fallback_list_->IsValid()) {
    fallback_list_ =
        std::make_unique<FontFallbackList>(*cache_, description_, selector_);
  }
  return *fallback_list_;
}

bool Font::HasValidFallbackList() const {
  return fallback_list_ && fallback_list_->IsValid();
}

bool Font::ShouldSkipDrawing() const {
  return fallback_list_ && fallback_list_->ShouldSkipDrawing();
}

uint32_t Font::FrameWithoutWait(uint32_t frame) const {
  return fallback_list_ ? fallback_list_->FrameWithoutWait(frame) : frame;
}

const SimpleFontData& Font::PrimaryFont() const {
  return EnsureFontFallbackList().PrimaryFontWithSpace();
}

const SimpleFontData& Font::PrimaryFontWithDigitZero() const {
  return EnsureFontFallbackList().PrimaryFontWithDigitZero();
}

const SimpleFontData& Font::PrimaryFontWithCjkWater() const {
  return EnsureFontFallbackList().PrimaryFontWithCjkWater();
}

const SimpleFontData& Font::PrimaryFontForTabSize() const {
  return EnsureFontFallbackList().PrimaryFontForTabSize();
}

void Font::WillUseFontData(std::u16string_view text) const {
  if (selector_ && selector_->HasFaces()) {
    EnsureFontFallbackList().WillUseFontData(text);
  }
}

float Font::TabWidth(const text::TabSize& tab_size) const {
  const float width = tab_size.GetPixelSize(
      PrimaryFontForTabSize().space_width(), description_.letter_spacing,
      description_.word_spacing);
  return width ? width : description_.letter_spacing;
}

float Font::TabWidth(const text::TabSize& tab_size, float position) const {
  const float base_tab_width = TabWidth(tab_size);
  if (!base_tab_width) {
    return description_.letter_spacing;
  }

  float modulized_position = fmodf(position, base_tab_width);
  if (modulized_position < 0) [[unlikely]] {
    modulized_position += base_tab_width;
  }
  float distance_to_tab_stop = base_tab_width - modulized_position;

  // Let the minimum width be the half of the space width so that it's always
  // recognizable.  if the distance to the next tab stop is less than that,
  // advance an additional tab stop.
  if (distance_to_tab_stop < PrimaryFontForTabSize().space_width() / 2) {
    distance_to_tab_stop += base_tab_width;
  }
  return distance_to_tab_stop;
}

float Font::ZeroWidth() const {
  return PrimaryFontWithDigitZero().ZeroInlineSize();
}

float Font::IdeographicWidth() const {
  const SimpleFontData& font = PrimaryFontWithCjkWater();
  return font.IdeographicInlineSize().value_or(font.platform_data().size());
}

ShapeResult Font::Shape(std::u16string_view text,
                        TextDirection direction) const {
  return HarfBuzzShaper(*cache_, text)
      .Shape(*this, direction, 0, base::checked_cast<uint32_t>(text.size()));
}

}  // namespace mitto::fonts
