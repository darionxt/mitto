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

#include <algorithm>
#include <cmath>
#include <utility>

#include "base/notreached.h"
#include "mitto/fonts/harfbuzz_face.h"
#include "mitto/fonts/layout_locale.h"
#include "mitto/fonts/loaded_face.h"
#include "mitto/fonts/open_type_vertical_data.h"

namespace mitto::fonts {
namespace {

// U+6C34, which `ic` measures.
constexpr uint32_t kCjkWater = 0x6C34;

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

SimpleFontData::SimpleFontData(
    scoped_refptr<const FontFace> face,
    const FontKey& key,
    bool subpixel_ascent_descent,
    scoped_refptr<const CustomFontData> custom_font_data,
    const FontMetricsOverride& metrics_override)
    : platform_data_(std::move(face), key),
      custom_font_data_(std::move(custom_font_data)) {
  if (platform_data_.size() == 0) {
    return;
  }

  PlatformMetrics metrics = platform_data_.GetMetrics();
  if (metrics_override.ascent_override) {
    metrics.ascent = platform_data_.size() * *metrics_override.ascent_override;
  }
  if (metrics_override.descent_override) {
    metrics.descent =
        platform_data_.size() * *metrics_override.descent_override;
  }
  if (metrics_override.line_gap_override) {
    metrics.leading =
        platform_data_.size() * *metrics_override.line_gap_override;
  }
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
  metrics_.underline_thickness = metrics.underline_thickness;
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
  avg_char_width_ = metrics.avg_char_width != 0
                        ? metrics.avg_char_width
                        : WidthForCharacter('x').value_or(metrics_.x_height);
  space_width_ = WidthForCharacter(' ').value_or(0);
}

SimpleFontData::~SimpleFontData() = default;

scoped_refptr<const SimpleFontData> SimpleFontData::MetricsOverriddenFontData(
    const FontMetricsOverride& metrics_override) const {
  return base::MakeRefCounted<SimpleFontData>(
      base::WrapRefCounted(&platform_data_.face()), platform_data_.key(),
      /*subpixel_ascent_descent=*/false, custom_font_data_, metrics_override);
}

const SimpleFontData& SimpleFontData::FontDataForCharacter(uint32_t) const {
  return *this;
}

bool SimpleFontData::IsCustomFont() const {
  return custom_font_data_ != nullptr;
}

bool SimpleFontData::IsLoading() const {
  return custom_font_data_ && custom_font_data_->IsLoading();
}

bool SimpleFontData::IsLoadingFallback() const {
  return custom_font_data_ && custom_font_data_->IsLoadingFallback();
}

bool SimpleFontData::ShouldSkipDrawing() const {
  return custom_font_data_ && custom_font_data_->ShouldSkipDrawing();
}

uint32_t SimpleFontData::FrameWithoutWait(uint32_t frame) const {
  const FramesOfWait wait = GetFramesOfWait();
  return wait.begin && frame >= wait.begin ? std::max(frame, wait.end) : frame;
}

FramesOfWait SimpleFontData::GetFramesOfWait() const {
  return custom_font_data_ ? custom_font_data_->GetFramesOfWait()
                           : FramesOfWait();
}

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

std::optional<gfx::RectF> SimpleFontData::BoundsForGlyph(Glyph glyph) const {
  if (!platform_data_.size()) {
    return gfx::RectF();
  }
  const LoadedFace* const face = platform_data_.face().AsLoadedFace();
  if (!face) {
    return std::nullopt;
  }
  const std::optional<GlyphBounds> bounds = face->MeasureBounds(
      glyph, platform_data_.size(), platform_data_.synthetic_style());
  if (!bounds) {
    return std::nullopt;
  }
  return gfx::RectF(bounds->left, bounds->top, bounds->right - bounds->left,
                    bounds->bottom - bounds->top);
}

FontHeight SimpleFontData::NormalizedTypoAscentAndDescent(
    FontBaseline baseline) const {
  const float em_height = platform_data_.size();
  if (baseline != kAlphabeticBaseline) {
    const LayoutUnit normalized_height = LayoutUnit::FromFloatRound(em_height);
    return {normalized_height - normalized_height / 2, normalized_height / 2};
  }
  // While the OpenType specification recommends the sum of sTypoAscender and
  // sTypoDescender to equal 1em, most fonts do not follow. To ensure the sum of
  // ascent and descent is the "em height", normalize by keeping the ratio of
  // sTypoAscender:sTypoDescender. This matches to how Gecko computes "em
  // height": https://github.com/whatwg/html/issues/2470#issuecomment-291425136
  const auto normalize = [&](float ascent,
                             float descent) -> std::optional<FontHeight> {
    const float height = ascent + descent;
    if (height <= 0 || ascent < 0 || ascent > height) {
      return std::nullopt;
    }
    const LayoutUnit normalized_ascent =
        LayoutUnit::FromFloatRound(ascent * em_height / height);
    return FontHeight(normalized_ascent, LayoutUnit::FromFloatRound(em_height) -
                                             normalized_ascent);
  };
  const TypoHeights typo = platform_data_.face().GetTypoHeights();
  if (typo.ascent > 0) {
    if (const auto height = normalize(static_cast<float>(typo.ascent),
                                      static_cast<float>(-typo.descent))) {
      return *height;
    }
  }
  // As the last resort, compute em height metrics from our ascent/descent.
  return normalize(metrics_.FloatAscent(), metrics_.FloatDescent())
      .value_or(FontHeight());
}

std::optional<float> SimpleFontData::IdeographicAdvanceWidth() const {
  // Use the advance of the CJK water character U+6C34 as the approximated
  // advance of fullwidth ideographic characters, as specified at
  // https://drafts.csswg.org/css-values-4/#ic.
  return WidthForCharacter(kCjkWater);
}

std::optional<float> SimpleFontData::IdeographicAdvanceHeight() const {
  const std::optional<Glyph> cjk_water_glyph =
      platform_data_.face().GlyphForCharacter(kCjkWater);
  if (!cjk_water_glyph) {
    return std::nullopt;
  }
  const OpenTypeVerticalData& vertical_data =
      platform_data_.GetHarfBuzzFace().VerticalData();
  return vertical_data.AdvanceHeight(*cjk_water_glyph);
}

std::optional<float> SimpleFontData::IdeographicInlineSize() const {
  // It should be computed without shaping; i.e., it doesn't include font
  // features, ligatures/kerning, nor `letter-spacing`.
  // https://github.com/w3c/csswg-drafts/issues/5498#issuecomment-686902802
  if (platform_data_.Orientation() != FontOrientation::kVerticalUpright) {
    return IdeographicAdvanceWidth();
  }

  // Compute vertical advance if the orientation is `kVerticalUpright`.
  return IdeographicAdvanceHeight();
}

float SimpleFontData::ZeroInlineSize() const {
  // The advance measure of a glyph depends on writing-mode and text-orientation
  // as well as font settings, text-transform, and any other properties that
  // affect glyph selection or orientation.
  // ref: https://drafts.csswg.org/css-values-4/#ch
  if (const std::optional<Glyph> zero_glyph =
          platform_data_.face().GlyphForCharacter('0')) {
    if (platform_data_.Orientation() != FontOrientation::kVerticalUpright) {
      // Use the advance of the "0" (ZERO, U+0030) as the approximated
      // advance of European alphanumeric characters as specified at
      // https://drafts.csswg.org/css-values-4/#ch.
      return platform_data_.GetAdvance(*zero_glyph) / 65536.0f;
    }
    const OpenTypeVerticalData& vertical_data =
        platform_data_.GetHarfBuzzFace().VerticalData();
    return vertical_data.AdvanceHeight(*zero_glyph);
  }

  // In the cases where it is impossible or impractical to determine the
  // measure of the "0" glyph, it must be assumed to be 0.5em wide by 1em
  // tall. Thus, the ch unit falls back to 0.5em in the general case, and to
  // 1em when it would be typeset upright (i.e. writing-mode is vertical-rl or
  // vertical-lr and text-orientation is upright). Chrome's
  // CSSChUnitSpecCompliantFallback, which this follows, is on.
  const float size = platform_data_.size();
  if (!platform_data_.IsVerticalNonCJKUpright()) {
    return size * 0.5f;
  }
  return size;
}

float SimpleFontData::TextAutoSpaceInlineSize() const {
  return IdeographicInlineSize().value_or(platform_data_.size()) / 8;
}

const HanKerning::FontData& SimpleFontData::HanKerningData(
    const LayoutLocale& locale,
    bool is_horizontal) const {
  for (const std::optional<HanKerningCacheEntry>& entry : han_kerning_cache_) {
    if (entry && entry->is_horizontal == is_horizontal &&
        entry->locale == locale.LocaleString()) {
      return entry->data;
    }
  }

  // The cache didn't hit. Shift the list and create a new entry at `[0]`.
  std::shift_right(han_kerning_cache_.begin(), han_kerning_cache_.end(), 1);
  return han_kerning_cache_.front()
      .emplace(HanKerningCacheEntry{
          .locale = locale.LocaleString(),
          .is_horizontal = is_horizontal,
          .data = HanKerning::FontData(*this, locale, is_horizontal)})
      .data;
}

}  // namespace mitto::fonts
