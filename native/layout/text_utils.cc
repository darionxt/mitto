// Copyright 2023 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/layout/text_utils.cc

#include "mitto/layout/text_utils.h"

#include <stdint.h>

#include <vector>

#include "base/numerics/safe_conversions.h"
#include "mitto/fonts/font.h"
#include "mitto/fonts/font_description.h"
#include "mitto/fonts/font_orientation.h"
#include "mitto/fonts/harfbuzz_shaper.h"
#include "mitto/fonts/run_segmenter.h"
#include "mitto/fonts/shape_result.h"
#include "mitto/fonts/shape_result_spacing.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/style_font.h"
#include "mitto/text/text_direction.h"

namespace mitto {

namespace {

fonts::ShapeResult Shape(std::u16string_view text, const fonts::Font& font) {
  if (font.description().orientation !=
      fonts::FontOrientation::kVerticalMixed) {
    return font.Shape(text);
  }
  // Blink cuts the text by the orientation of its characters, as it is in
  // 16-bit storage. The shaper here does not cut a text all of Latin-1.
  const std::vector<fonts::RunSegmenter::Range> segments =
      fonts::RunSegmenter::Segment(text,
                                   fonts::FontOrientation::kVerticalMixed);
  return fonts::HarfBuzzShaper(font.cache(), text, segments)
      .Shape(font, TextDirection::kLtr, 0,
             base::checked_cast<uint32_t>(text.size()));
}

}  // namespace

float ComputeTextWidth(std::u16string_view text, const ComputedStyle& style) {
  return ComputeTextWidth(text, style.GetFont()->GetFont());
}

float ComputeTextWidth(std::u16string_view text, const fonts::Font& font) {
  if (text.empty()) {
    return 0;
  }
  fonts::ShapeResult result = Shape(text, font);
  if (const fonts::ShapeResultSpacing spacing(text, font.description());
      spacing.HasSpacing()) {
    result.ApplySpacing(spacing);
  }
  return result.Width();
}

}  // namespace mitto
