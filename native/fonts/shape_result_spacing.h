// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/platform/fonts/shaping/shape_result_spacing.h

#ifndef MITTO_FONTS_SHAPE_RESULT_SPACING_H_
#define MITTO_FONTS_SHAPE_RESULT_SPACING_H_

#include <stdint.h>

#include <string_view>

#include "mitto/fonts/font_description.h"

namespace mitto::fonts {

// What `letter-spacing` and `word-spacing` add to a ShapeResult. Blink's class
// also justifies text, which ShapeResultExpansion does here.
class ShapeResultSpacing {
 public:
  // `text` is the whole one, and outlives this. Word spacing goes after a space
  // that the text starts with only if `allow_word_spacing_anywhere`.
  ShapeResultSpacing(std::u16string_view text,
                     const FontDescription& description,
                     bool allow_word_spacing_anywhere = false);

  ShapeResultSpacing(const ShapeResultSpacing&) = delete;
  ShapeResultSpacing& operator=(const ShapeResultSpacing&) = delete;

  bool HasSpacing() const { return letter_spacing_ != 0 || word_spacing_ != 0; }

  // What goes after the glyph of the character at `index`, in 1/65536 px. A
  // cursive script has no letter spacing, for its letters are joined.
  int32_t ComputeSpacing(uint32_t index, bool is_cursive_script) const;

 private:
  const std::u16string_view text_;
  const int32_t letter_spacing_;
  const int32_t word_spacing_;
  const bool allow_word_spacing_anywhere_;
};

}  // namespace mitto::fonts

#endif  // MITTO_FONTS_SHAPE_RESULT_SPACING_H_
