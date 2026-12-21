// Copyright (C) 2000 Lars Knoll (knoll@kde.org)
//           (C) 2000 Antti Koivisto (koivisto@kde.org)
//           (C) 2000 Dirk Mueller (mueller@kde.org)
// Copyright (C) 2003, 2006, 2007, 2010, 2011 Apple Inc. All rights reserved.
// Copyright (C) 2008 Holger Hans Peter Freyther
// Copyright (C) 2006, 2010 Apple Inc. All rights reserved.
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
// A style's font, which measures text: the families that the style names, and
// the fonts that Chrome falls back to for what those lack.
//
// Upstream: third_party/blink/renderer/platform/fonts/font.h
// Upstream: third_party/blink/renderer/platform/fonts/font_fallback_list.h

#ifndef MITTO_FONTS_FONT_H_
#define MITTO_FONTS_FONT_H_

#include <string_view>
#include <vector>

#include "base/memory/raw_ref.h"
#include "base/memory/scoped_refptr.h"
#include "mitto/fonts/font_cache.h"
#include "mitto/fonts/font_description.h"
#include "mitto/fonts/shape_result.h"
#include "mitto/fonts/simple_font_data.h"
#include "mitto/text/tab_size.h"

namespace mitto::fonts {

class Font {
 public:
  // `cache` outlives the font.
  Font(FontCache& cache, FontDescription description);
  ~Font();

  Font(const Font&) = delete;
  Font& operator=(const Font&) = delete;

  FontCache& cache() const { return *cache_; }
  const FontDescription& description() const { return description_; }

  // The fonts of the style's families that the Machine has, and Chrome's
  // standard font after them.
  const std::vector<scoped_refptr<const SimpleFontData>>& fonts() const {
    return fonts_;
  }

  // The first of them, whose metrics lines and the font's units go by.
  const SimpleFontData& PrimaryFont() const { return *fonts_.front(); }

  // The first that has a space, whose width the width of a tab goes by.
  const SimpleFontData& PrimaryFontForTabSize() const;

  // How far a tab goes, in pixels: from `position` to the next stop, or from
  // one stop to the other.
  float TabWidth(const text::TabSize& tab_size) const;
  float TabWidth(const text::TabSize& tab_size, float position) const;

  // What `ch` takes, in pixels, and what `ic` takes, along the line.
  float ZeroWidth() const;
  float IdeographicWidth() const;

  // Shapes a whole text that reads in one direction. A HarfBuzzShaper also
  // shapes a part of one.
  ShapeResult Shape(std::u16string_view text,
                    TextDirection direction = TextDirection::kLtr) const;

 private:
  const raw_ref<FontCache> cache_;
  const FontDescription description_;
  std::vector<scoped_refptr<const SimpleFontData>> fonts_;
};

}  // namespace mitto::fonts

#endif  // MITTO_FONTS_FONT_H_
