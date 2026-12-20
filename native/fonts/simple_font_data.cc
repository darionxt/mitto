// Copyright (C) 2005, 2008, 2010 Apple Inc. All rights reserved.
// Copyright (C) 2006 Alexey Proskuryakov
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
// Upstream: third_party/blink/renderer/platform/fonts/simple_font_data.cc
// Upstream: third_party/blink/renderer/platform/fonts/font_metrics.cc

#include "mitto/fonts/simple_font_data.h"

#include <cmath>
#include <utility>

#include "base/notreached.h"

namespace mitto::fonts {
namespace {

// SkScalarRoundToScalar().
float RoundToScalar(float value) {
  return std::floor(value + 0.5f);
}

// FontMetrics::IntAscentInternal(), with no baselines from the font's tables.
int AscentFrom(FontBaseline baseline, int ascent, int height, float x_height) {
  switch (baseline) {
    case kAlphabeticBaseline:
      return ascent;
    case kCentralBaseline:
      return height - height / 2;
    case kTextUnderBaseline:
    case kIdeographicUnderBaseline:
      return height;
    case kXMiddleBaseline:
      return ascent - static_cast<int>(x_height / 2);
    case kMathBaseline:
      return ascent / 2;
    case kHangingBaseline:
      return ascent * 2 / 10;
    case kTextOverBaseline:
      return 0;
  }
  NOTREACHED();
}

}  // namespace

FontHeight FontMetrics::GetFontHeight(FontBaseline baseline) const {
  const int int_ascent = static_cast<int>(lroundf(ascent));
  const int height = int_ascent + static_cast<int>(lroundf(descent));
  const int from_baseline = AscentFrom(baseline, int_ascent, height, x_height);
  return FontHeight(LayoutUnit(from_baseline),
                    LayoutUnit(height - from_baseline));
}

FontHeight FontMetrics::GetFloatFontHeight(FontBaseline baseline) const {
  return FontHeight(FixedAscent(baseline), FixedDescent(baseline));
}

float FontMetrics::FloatAscent(FontBaseline baseline) const {
  switch (baseline) {
    case kAlphabeticBaseline:
      return ascent;
    case kCentralBaseline:
      return (ascent + descent) / 2;
    case kTextUnderBaseline:
    case kIdeographicUnderBaseline:
      return ascent + descent;
    case kXMiddleBaseline:
      return ascent - x_height / 2;
    case kMathBaseline:
      return ascent * 0.5f;
    case kHangingBaseline:
      return ascent * 0.2f;
    case kTextOverBaseline:
      return 0;
  }
  NOTREACHED();
}

float FontMetrics::FloatDescent(FontBaseline baseline) const {
  if (baseline == kAlphabeticBaseline) {
    return descent;
  }
  return ascent + descent - FloatAscent(baseline);
}

LayoutUnit FontMetrics::FixedAscent(FontBaseline baseline) const {
  return LayoutUnit::FromFloatRound(FloatAscent(baseline));
}

LayoutUnit FontMetrics::FixedDescent(FontBaseline baseline) const {
  return LayoutUnit::FromFloatRound(FloatDescent(baseline));
}

LayoutUnit FontMetrics::FixedAlphabetic(FontBaseline baseline) const {
  return LayoutUnit::FromFloatRound(FloatAscent(baseline) -
                                    FloatAscent(kAlphabeticBaseline));
}

LayoutUnit FontMetrics::FixedCapHeight(FontBaseline baseline) const {
  return LayoutUnit::FromFloatRound(
      FloatAscent(baseline) - FloatAscent(kAlphabeticBaseline) + cap_height);
}

LayoutUnit FontMetrics::FixedXHeight(FontBaseline baseline) const {
  return LayoutUnit::FromFloatRound(
      FloatAscent(baseline) - FloatAscent(kAlphabeticBaseline) + x_height);
}

LayoutUnit FontMetrics::FixedLineSpacing() const {
  return LayoutUnit::FromFloatRound(line_spacing);
}

SimpleFontData::SimpleFontData(scoped_refptr<const FontFace> face,
                               const FontKey& key,
                               bool subpixel_ascent_descent)
    : platform_data_(std::move(face), key),
      han_kerning_data_(platform_data_.face()) {
  if (platform_data_.size() == 0) {
    return;
  }

  const PlatformMetrics metrics = platform_data_.GetMetrics();
  if (subpixel_ascent_descent &&
      (metrics.ascent < 3 || metrics.ascent + metrics.descent < 2)) {
    // For tiny fonts, the rounding of fAscent and fDescent results in equal
    // baseline for different types of text baselines (crbug.com/338908).
    metrics_.ascent = metrics.ascent;
    metrics_.descent = metrics.descent;
  } else {
    metrics_.ascent = RoundToScalar(metrics.ascent);
    metrics_.descent = RoundToScalar(metrics.descent);
  }
  metrics_.cap_height = metrics.cap_height;
  metrics_.has_x_height = metrics.x_height != 0;
  metrics_.x_height = metrics_.has_x_height
                          ? metrics.x_height
                          // Best guess from Windows font metrics.
                          : static_cast<float>(metrics_.ascent * 0.56);
  metrics_.line_gap = metrics.leading;
  metrics_.line_spacing =
      static_cast<float>(lroundf(metrics_.ascent) + lroundf(metrics_.descent) +
                         lroundf(metrics_.line_gap));

  max_char_width_ = RoundToScalar(metrics.max_char_width);
  if (max_char_width_ < 1) {
    max_char_width_ = metrics_.ascent * 2;
  }
  avg_char_width_ = WidthForCharacter('x').value_or(metrics_.x_height);
  space_width_ = WidthForCharacter(' ').value_or(0);
}

SimpleFontData::~SimpleFontData() = default;

bool SimpleFontData::HasCharacter(uint32_t character) const {
  return platform_data_.face().GlyphForCharacter(character).has_value();
}

std::optional<float> SimpleFontData::WidthForCharacter(
    uint32_t character) const {
  const std::optional<Glyph> glyph =
      platform_data_.face().GlyphForCharacter(character);
  if (!glyph) {
    return std::nullopt;
  }
  return platform_data_.GetAdvance(*glyph) / 65536.0f;
}

float SimpleFontData::TextAutoSpaceInlineSize() const {
  // Use the advance of the CJK water character U+6C34 as the approximated
  // advance of fullwidth ideographic characters, as specified at
  // https://drafts.csswg.org/css-values-4/#ic.
  constexpr uint32_t kCjkWater = 0x6C34;
  return WidthForCharacter(kCjkWater).value_or(platform_data_.size()) / 8;
}

}  // namespace mitto::fonts
