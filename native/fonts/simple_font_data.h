// This file is part of the internal font implementation.
//
// Copyright (C) 2006, 2008, 2010 Apple Inc. All rights reserved.
// Copyright (C) 2007-2008 Torch Mobile, Inc.
// Copyright (C) Research In Motion Limited 2010-2011. All rights reserved.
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
// A font as Blink's layout sees it: a face at a size, with its metrics rounded
// as Blink rounds them.
//
// Upstream: third_party/blink/renderer/platform/fonts/simple_font_data.h
// Upstream: third_party/blink/renderer/platform/fonts/font_metrics.h

#ifndef MITTO_FONTS_SIMPLE_FONT_DATA_H_
#define MITTO_FONTS_SIMPLE_FONT_DATA_H_

#include <stdint.h>

#include <array>
#include <optional>
#include <string>

#include "base/memory/scoped_refptr.h"
#include "mitto/fonts/custom_font_data.h"
#include "mitto/fonts/font_baseline.h"
#include "mitto/fonts/font_data.h"
#include "mitto/fonts/font_height.h"
#include "mitto/fonts/font_metrics_override.h"
#include "mitto/fonts/font_platform_data.h"
#include "mitto/fonts/han_kerning.h"
#include "ui/gfx/geometry/rect_f.h"

namespace mitto::fonts {
// In pixels, upwards from the baseline but for the descent.
struct FontMetrics {
  // How far the font reaches above and below `baseline`, in whole pixels, as
  // lines take it.
  FontHeight GetFontHeight(FontBaseline baseline = kAlphabeticBaseline) const;
  // The same in layout units, from the unrounded ascent and descent. Blink
  // reads a face's baseline tables only for a canvas.
  FontHeight GetFloatFontHeight(FontBaseline baseline) const;
  float FloatAscent(FontBaseline baseline = kAlphabeticBaseline) const;
  float FloatDescent(FontBaseline baseline = kAlphabeticBaseline) const;
  float FloatHeight() const { return ascent + descent; }
  LayoutUnit FixedAscent(FontBaseline baseline = kAlphabeticBaseline) const;
  LayoutUnit FixedDescent(FontBaseline baseline = kAlphabeticBaseline) const;
  // Where the alphabetic baseline, the cap height and the x-height lie, from
  // `baseline` up.
  LayoutUnit FixedAlphabetic(FontBaseline baseline) const;
  LayoutUnit FixedCapHeight(FontBaseline baseline) const;
  LayoutUnit FixedXHeight(FontBaseline baseline) const;
  LayoutUnit FixedLineSpacing() const;

  float ascent = 0;
  float descent = 0;
  float line_gap = 0;
  // What `line-height: normal` takes.
  float line_spacing = 0;
  // What `ex` takes, which is a guess if the face does not tell it.
  float x_height = 0;
  bool has_x_height = false;
  // What `cap` takes.
  float cap_height = 0;
  // What `text-decoration-thickness: from-font` takes.
  float underline_thickness = 0;
};

class LayoutLocale;

class SimpleFontData : public FontData {
 public:
  // `face` is the one that `key` names. `custom_font_data` is null for a font
  // that is not one of the page's.
  SimpleFontData(scoped_refptr<const FontFace> face,
                 const FontKey& key,
                 bool subpixel_ascent_descent,
                 scoped_refptr<const CustomFontData> custom_font_data = nullptr,
                 const FontMetricsOverride& metrics_override = {});

  // The same font with the heights that its face's descriptors say.
  scoped_refptr<const SimpleFontData> MetricsOverriddenFontData(
      const FontMetricsOverride& metrics_override) const;

  const FontPlatformData& platform_data() const { return platform_data_; }
  const FontMetrics& metrics() const { return metrics_; }
  // Null for a font that is not one of the page's, or whose load nobody asks
  // about.
  const CustomFontData* GetCustomFontData() const {
    return custom_font_data_.get();
  }
  bool IsPendingDataUrlCustomFont() const {
    return custom_font_data_ && custom_font_data_->IsPendingDataUrl();
  }

  // FontData:
  const SimpleFontData& FontDataForCharacter(uint32_t character) const override;
  bool IsCustomFont() const override;
  bool IsLoading() const override;
  bool IsLoadingFallback() const override;
  bool ShouldSkipDrawing() const override;
  uint32_t FrameWithoutWait(uint32_t frame) const override;
  // CustomFontData::GetFramesOfWait().
  FramesOfWait GetFramesOfWait() const;

  bool HasCharacter(uint32_t character) const;

  // The advance of a character's glyph, or nullopt if the face has none.
  std::optional<float> WidthForCharacter(uint32_t character) const;

  // The pixels that a glyph's ink reaches into, from its origin to the right
  // and downwards, or nullopt if the face does not tell it. Only those that a
  // page loads do, but for the drawings of `COLR` 1.
  std::optional<gfx::RectF> BoundsForGlyph(Glyph glyph) const;

  // The advances of U+6C34 from left to right and from top to bottom, as
  // `ic` takes them, or nullopt if the face has no glyph for it.
  std::optional<float> IdeographicAdvanceWidth() const;
  std::optional<float> IdeographicAdvanceHeight() const;
  // The first of them, and the second in `text-orientation: upright`.
  std::optional<float> IdeographicInlineSize() const;

  // What `ch` takes: the advance of "0" from left to right, or from top to
  // bottom in `text-orientation: upright`, and else half the font's size, or
  // all of it in upright text.
  float ZeroInlineSize() const;

  // The space that `text-autospace` puts between ideographs and other letters:
  // an eighth of IdeographicInlineSize(), or of the font's size if it has none.
  float TextAutoSpaceInlineSize() const;

  float space_width() const { return space_width_; }
  // What a text field's `size` counts.
  float avg_char_width() const { return avg_char_width_; }
  float max_char_width() const { return max_char_width_; }
  // The ascent and descent of the typographic metrics, or of the font if it
  // has none, brought to the em height, which ruby annotations are placed by.
  FontHeight NormalizedTypoAscentAndDescent(
      FontBaseline baseline = kAlphabeticBaseline) const;
  // What HanKerning asks of the font, for horizontal or upright vertical text
  // in a language. It lasts until the next call.
  const HanKerning::FontData& HanKerningData(const LayoutLocale& locale,
                                             bool is_horizontal) const;

 private:
  struct HanKerningCacheEntry {
    std::string locale;
    bool is_horizontal = false;
    HanKerning::FontData data;
  };

  ~SimpleFontData() override;

  const FontPlatformData platform_data_;
  const scoped_refptr<const CustomFontData> custom_font_data_;
  mutable std::array<std::optional<HanKerningCacheEntry>, 2> han_kerning_cache_;
  FontMetrics metrics_;
  float space_width_ = 0;
  float avg_char_width_ = 0;
  float max_char_width_ = 0;
};

}  // namespace mitto::fonts

#endif  // MITTO_FONTS_SIMPLE_FONT_DATA_H_
