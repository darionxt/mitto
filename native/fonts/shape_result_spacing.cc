// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/platform/fonts/shaping/shape_result_spacing.cc

#include "mitto/fonts/shape_result_spacing.h"

#include "base/numerics/clamped_math.h"
#include "base/numerics/safe_conversions.h"
#include "mitto/fonts/character.h"

namespace mitto::fonts {

ShapeResultSpacing::ShapeResultSpacing(std::u16string_view text,
                                       const FontDescription& description,
                                       bool allow_word_spacing_anywhere)
    : text_(text),
      letter_spacing_(
          base::saturated_cast<int32_t>(description.letter_spacing * 65536)),
      word_spacing_(
          base::saturated_cast<int32_t>(description.word_spacing * 65536)),
      allow_word_spacing_anywhere_(allow_word_spacing_anywhere) {}

int32_t ShapeResultSpacing::ComputeSpacing(uint32_t index,
                                           bool is_cursive_script) const {
  const UChar32 character = text_[index];
  const bool treat_as_space = TreatAsSpace(character) && character != '\t';

  int32_t spacing = 0;
  // CSS Text 4 §8.2.1: letter-spacing is suppressed between cursive script
  // characters, but still applies to word separators (spaces) within cursive
  // script runs.
  if (treat_as_space ||
      (!TreatAsZeroWidthSpace(character) && !is_cursive_script)) {
    spacing += letter_spacing_;
  }
  constexpr UChar32 kNoBreakSpace = 0x00A0;
  if (treat_as_space && (allow_word_spacing_anywhere_ || index != 0 ||
                         character == kNoBreakSpace)) {
    spacing = base::ClampAdd(spacing, word_spacing_);
  }
  return spacing;
}

}  // namespace mitto::fonts
