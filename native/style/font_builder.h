// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
// Copyright (C) 2003, 2004, 2005, 2006, 2007, 2008, 2009, 2010, 2011 Apple Inc.
// All rights reserved.
// Copyright (C) 2013 Google Inc. All rights reserved.
// Copyright (C) 2015 Collabora Ltd. All rights reserved.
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
// Makes the font of a style out of what the font properties compute to.
//
// Upstream: third_party/blink/renderer/core/css/resolver/font_builder.h
// Upstream: third_party/blink/renderer/core/css/resolver/font_builder.cc

#ifndef MITTO_STYLE_FONT_BUILDER_H_
#define MITTO_STYLE_FONT_BUILDER_H_

#include <stdint.h>

#include <optional>
#include <vector>

#include "base/memory/raw_ref.h"
#include "base/memory/stack_allocated.h"
#include "mitto/fonts/font_cache.h"
#include "mitto/fonts/font_description.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/style_font.h"

namespace mitto {

class FontBuilder {
  STACK_ALLOCATED();

 public:
  // A computed font-size. A keyword, as FontSizeKeyword() numbers it, stands
  // for a size that depends on the family, so `value` is 0 beside one.
  struct Size {
    uint8_t keyword = 0;
    float value = 0;
    bool is_absolute = false;
  };
  struct Family {
    Family();
    Family(const Family&);
    Family& operator=(const Family&);
    ~Family();

    std::vector<fonts::FontFamily> families;
    StyleFontDescription::GenericFamily generic_family =
        StyleFontDescription::GenericFamily::kNone;
  };

  // `builder` gets the fonts, `cache` has the Machine's, and `selector` the
  // document's own faces, if it can have any. They outlive this.
  FontBuilder(ComputedStyleBuilder& builder,
              fonts::FontCache& cache,
              bool quirks_mode,
              fonts::FontSelector* selector = nullptr);
  FontBuilder(const FontBuilder&) = delete;
  FontBuilder& operator=(const FontBuilder&) = delete;
  ~FontBuilder();

  static Family InitialFamily();
  static Size InitialSize();

  // What the next font has that no setter below is for. It must not be kept
  // past CreateFont().
  StyleFontDescription& Description();
  void SetFamily(Family family);
  // Ignores a negative size.
  void SetSize(const Size& size);

  // The fonts of the style have its effective zoom, which changed.
  void DidChangeEffectiveZoom() { zoom_changed_ = true; }
  // And the orientation that its writing mode and `text-orientation` give
  // them, of which one changed.
  void DidChangeTextOrientation() { orientation_changed_ = true; }
  void DidChangeWritingMode() { orientation_changed_ = true; }

  // Gives the style its font, if any of the above changed it.
  void CreateFont(const ComputedStyle& parent_style);
  // Gives the style the font that a document has before any rule, which keeps
  // the language alone of what the style has.
  void CreateInitialFont();
  // Gives the style its font with another spacing between letters or words,
  // after CreateFont().
  void SetLetterSpacing(Length spacing);
  void SetWordSpacing(Length spacing);

 private:
  void Finish(StyleFontDescription description,
              const StyleFontDescription& parent_description);

  ComputedStyleBuilder& builder_;
  fonts::FontCache& cache_;
  fonts::FontSelector* const selector_;
  const bool quirks_mode_;
  // The style's description with the changes, once there is one.
  std::optional<StyleFontDescription> description_;
  bool zoom_changed_ = false;
  bool orientation_changed_ = false;
};

}  // namespace mitto

#endif  // MITTO_STYLE_FONT_BUILDER_H_
