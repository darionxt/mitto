// Copyright (C) 2006 Apple Computer, Inc.  All rights reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions
// are met:
//
// 1.  Redistributions of source code must retain the above copyright
//     notice, this list of conditions and the following disclaimer.
// 2.  Redistributions in binary form must reproduce the above copyright
//     notice, this list of conditions and the following disclaimer in the
//     documentation and/or other materials provided with the distribution.
// 3.  Neither the name of Apple Computer, Inc. ("Apple") nor the names of
//     its contributors may be used to endorse or promote products derived
//     from this software without specific prior written permission.
//
// THIS SOFTWARE IS PROVIDED BY APPLE AND ITS CONTRIBUTORS "AS IS" AND ANY
// EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED
// WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE
// DISCLAIMED. IN NO EVENT SHALL APPLE OR ITS CONTRIBUTORS BE LIABLE FOR ANY
// DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES
// (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES;
// LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND
// ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF
// THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
//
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
// Upstream: third_party/blink/renderer/platform/fonts/font_fallback_list.cc

#include "mitto/fonts/font.h"

#include <math.h>

#include <utility>

#include "base/numerics/safe_conversions.h"
#include "mitto/fonts/harfbuzz_shaper.h"

namespace mitto::fonts {

Font::Font(FontCache& cache, FontDescription description)
    : cache_(cache), description_(std::move(description)) {
  for (const FontFamily& family : description_.families) {
    if (auto font = cache.GetFontData(description_, family)) {
      fonts_.push_back(std::move(font));
    }
  }
  // Try the user's preferred standard font, or hand back the last resort.
  auto standard = cache.GetFontData(
      description_, FontFamily{u"-webkit-standard", /*is_generic=*/true});
  fonts_.push_back(standard ? std::move(standard)
                            : cache.GetLastResortFallbackFont(description_));
}

Font::~Font() = default;

const SimpleFontData& Font::PrimaryFontForTabSize() const {
  for (const auto& font : fonts_) {
    if (font->HasCharacter(' ')) {
      return *font;
    }
  }
  return *fonts_.back();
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
  return PrimaryFont().WidthForCharacter('0').value_or(
      PrimaryFont().platform_data().size() * 0.5f);
}

float Font::IdeographicWidth() const {
  return PrimaryFont().WidthForCharacter(0x6C34).value_or(
      PrimaryFont().platform_data().size());
}

ShapeResult Font::Shape(std::u16string_view text,
                        TextDirection direction) const {
  return HarfBuzzShaper(*cache_, text)
      .Shape(*this, direction, 0, base::checked_cast<uint32_t>(text.size()));
}

}  // namespace mitto::fonts
