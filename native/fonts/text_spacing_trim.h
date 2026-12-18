// Copyright 2023 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/platform/fonts/shaping/text_spacing_trim.h

#ifndef MITTO_FONTS_TEXT_SPACING_TRIM_H_
#define MITTO_FONTS_TEXT_SPACING_TRIM_H_

#include <stdint.h>

namespace mitto::fonts {

// Values for the `text-spacing-trim` property.
// https://drafts.csswg.org/css-text-4/#text-spacing-trim-property
enum class TextSpacingTrim : uint8_t {
  kNormal,
  kSpaceAll,
  kSpaceFirst,
  kTrimStart,
};

inline constexpr bool ShouldTrimAdjacent(TextSpacingTrim value) {
  return value != TextSpacingTrim::kSpaceAll;
}

inline constexpr bool ShouldTrimStartOfParagraph(TextSpacingTrim value) {
  return value == TextSpacingTrim::kTrimStart;
}

inline constexpr bool ShouldTrimStartOfWrappedLine(TextSpacingTrim value) {
  return value == TextSpacingTrim::kSpaceFirst ||
         value == TextSpacingTrim::kTrimStart;
}

inline constexpr bool ShouldTrimEnd(TextSpacingTrim value) {
  return value != TextSpacingTrim::kSpaceAll;
}

}  // namespace mitto::fonts

#endif  // MITTO_FONTS_TEXT_SPACING_TRIM_H_
