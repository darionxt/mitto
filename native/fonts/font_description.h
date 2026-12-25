// Copyright (C) 2000 Lars Knoll (knoll@kde.org)
//           (C) 2000 Antti Koivisto (koivisto@kde.org)
//           (C) 2000 Dirk Mueller (mueller@kde.org)
// Copyright (C) 2003, 2004, 2005, 2006, 2007, 2008 Apple Inc. All rights
// reserved.
// Copyright (C) 2007 Nicholas Shanks <webkit@nickshanks.com>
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
// Copyright (C) 2003, 2006, 2008 Apple Inc. All rights reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions
// are met:
// 1. Redistributions of source code must retain the above copyright
//    notice, this list of conditions and the following disclaimer.
// 2. Redistributions in binary form must reproduce the above copyright
//    notice, this list of conditions and the following disclaimer in the
//    documentation and/or other materials provided with the distribution.
//
// THIS SOFTWARE IS PROVIDED BY APPLE COMPUTER, INC. ``AS IS'' AND ANY
// EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
// IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
// PURPOSE ARE DISCLAIMED.  IN NO EVENT SHALL APPLE COMPUTER, INC. OR
// CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL,
// EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO,
// PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR
// PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY
// OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
//
// Copyright 2017 The Chromium Authors
// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Copyright (C) 2013 Google Inc. All rights reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions
// are met:
//
// 1. Redistributions of source code must retain the above copyright
//    notice, this list of conditions and the following disclaimer.
// 2. Redistributions in binary form must reproduce the above copyright
//    notice, this list of conditions and the following disclaimer
//    in the documentation and/or other materials provided with the
//    distribution.
// 3. Neither the name of Google Inc. nor the names of its contributors
//    may be used to endorse or promote products derived from this
//    software without specific prior written permission.
//
// THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS
// "AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT
// LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR
// A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT
// OWNER OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL,
// SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT
// LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE,
// DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
// THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
//
// What an element's style asks of its font, as Blink's FontDescription holds
// it: the parts that choose a face and its size.
//
// Upstream: third_party/blink/renderer/platform/fonts/font_cache_key.h
// Upstream: third_party/blink/renderer/platform/fonts/font_description.h
// Upstream: third_party/blink/renderer/platform/fonts/font_family.h
// Upstream: third_party/blink/renderer/platform/fonts/font_variant_east_asian.h
// Upstream: third_party/blink/renderer/platform/fonts/font_variant_numeric.h

#ifndef MITTO_FONTS_FONT_DESCRIPTION_H_
#define MITTO_FONTS_FONT_DESCRIPTION_H_

#include <stdint.h>

#include <compare>
#include <optional>
#include <string>
#include <vector>

#include "base/containers/span.h"
#include "mitto/fonts/font_orientation.h"
#include "mitto/fonts/font_selection_types.h"
#include "mitto/fonts/font_size_adjust.h"
#include "mitto/fonts/font_width_variant.h"
#include "mitto/fonts/layout_locale.h"
#include "mitto/fonts/text_spacing_trim.h"

namespace mitto::fonts {

// A family of `font-family`: a name, or one of CSS's generic families if
// `is_generic`, whose name is then its keyword.
struct FontFamily {
  bool operator==(const FontFamily&) const = default;

  std::u16string name;
  bool is_generic = false;
};

// A weight, a stretch and a style as DirectWrite counts them: from 1 to 999,
// as DWRITE_FONT_STRETCH, from 1 to 9 with 5 for normal, and as
// DWRITE_FONT_STYLE, 0 for upright, 1 for oblique and 2 for italic.
struct FontStyle {
  bool operator==(const FontStyle&) const = default;

  int weight = 400;
  int stretch = 5;
  int style = 0;
};

// A feature or an axis of a font, by its tag of four characters, with a value.
template <typename T>
struct FontSetting {
  auto operator<=>(const FontSetting& other) const = default;

  std::string tag;
  T value;
};

// What makes the font of one of a page's faces another for one description
// than for the next, which is Blink's FontCacheKey for them.
struct FontCacheKey {
  auto operator<=>(const FontCacheKey& other) const = default;

  // In hundredths of a pixel, cut to a whole number. As the size is a float,
  // that is one less than its own hundredths for some sizes.
  uint32_t size = 0;
  FontSelectionRequest request;
  std::optional<FontSizeAdjust> size_adjust;
  std::vector<FontSetting<float>> variation_settings;
  FontOrientation orientation = FontOrientation::kHorizontal;
  bool optimizes_speed = false;
  bool optical_sizing = true;
  bool is_synthetic_bold = false;
  bool is_synthetic_italic = false;
  bool synthetic_bold_allowed = true;
  bool synthetic_italic_allowed = true;
};

struct FontDescription {
  // The generic family that the style names, which some of the fallback and the
  // last resort go by.
  enum class GenericFamily : uint8_t {
    kNone,
    kStandard,
    kSerif,
    kSansSerif,
    kMonospace,
    kCursive,
    kFantasy,
  };

  // `font-kerning`.
  enum class Kerning : uint8_t { kAuto, kNormal, kNone };

  // `font-variant-numeric`, `-east-asian` and `-position`.
  struct VariantNumeric {
    enum class Figure : uint8_t { kNormal, kLining, kOldstyle };
    enum class Spacing : uint8_t { kNormal, kProportional, kTabular };
    enum class Fraction : uint8_t { kNormal, kDiagonal, kStacked };

    bool operator==(const VariantNumeric& other) const = default;

    Figure figure = Figure::kNormal;
    Spacing spacing = Spacing::kNormal;
    Fraction fraction = Fraction::kNormal;
    bool ordinal = false;
    bool slashed_zero = false;
  };

  struct VariantEastAsian {
    enum class Form : uint8_t {
      kNormal,
      kJis78,
      kJis83,
      kJis90,
      kJis04,
      kSimplified,
      kTraditional,
    };
    enum class Width : uint8_t { kNormal, kFull, kProportional };

    bool operator==(const VariantEastAsian& other) const = default;

    Form form = Form::kNormal;
    Width width = Width::kNormal;
    bool ruby = false;
  };

  enum class VariantPosition : uint8_t { kNormal, kSub, kSuper };

  // A kind of ligatures of `font-variant-ligatures`.
  enum class LigaturesState : uint8_t { kNormal, kDisabled, kEnabled };

  // FontDescription::SkiaFontStyle().
  FontStyle GetFontStyle() const;

  // The weight, the width and the slope that the style asks a face for.
  FontSelectionRequest GetFontSelectionRequest() const;

  // FontDescription::EffectiveFontSize(): the size that a font is made at.
  float EffectiveFontSize() const;

  // The size that the optical size of a variable font goes by, which the zoom
  // is not in.
  float AdjustedSpecifiedSize() const;

  // The style with a face's `size-adjust` descriptor, 1 for 100%, which
  // `font-size-adjust` overrules.
  FontDescription SizeAdjustedFontDescription(float descriptor) const;

  // Adds those of a face's `font-feature-settings` and
  // `font-variation-settings` descriptors that the style does not say itself.
  void MergeFontFeatureSettingsWithDescriptor(
      base::span<const FontSetting<int>> descriptor);
  void MergeFontVariationSettingsWithDescriptor(
      base::span<const FontSetting<float>> descriptor);

  FontCacheKey CacheKey() const;

  const LayoutLocale& LocaleOrDefault() const;

  // The script whose font settings the text takes.
  UScriptCode GetScriptForFont() const;

  bool IsVerticalAnyUpright() const {
    return ::mitto::fonts::IsVerticalAnyUpright(orientation);
  }
  bool IsVerticalNonCJKUpright() const {
    return ::mitto::fonts::IsVerticalNonCJKUpright(orientation);
  }
  bool IsVerticalBaseline() const {
    return ::mitto::fonts::IsVerticalBaseline(orientation);
  }

  // Blink's UpdateSyntheticOblique(): in upright vertical text, a slant of
  // `font-style: oblique` with a negative angle is drawn rather than matched.
  // A face is matched as for `normal` then, as GetFontStyle() does for any
  // negative angle.
  bool IsSyntheticOblique() const;

  // The style's, or none for the page's default font.
  std::vector<FontFamily> families;
  GenericFamily generic_family = GenericFamily::kNone;
  // In CSS pixels, before the zoom and the settings' least size.
  float specified_size = 0;
  // The font's size in device pixels, with the zoom and the Machine's scale.
  float computed_size = 0;
  // What `font-size-adjust`, or a face's `size-adjust`, makes of that size.
  float adjusted_size = 0;
  std::optional<FontSizeAdjust> size_adjust;
  bool has_size_adjust_descriptor = false;
  float weight = kNormalWeightValue;
  // In percent.
  float stretch = kNormalWidthValue;
  float style = kNormalSlopeValue;
  // Whether `font-style` is the keyword `italic`, and no angle.
  bool is_italic_keyword = false;
  // By tag, of `font-feature-settings` and `font-variation-settings`.
  std::vector<FontSetting<int>> feature_settings;
  std::vector<FontSetting<float>> variation_settings;
  // Of the face alone that the text is shaped with.
  std::vector<FontSetting<int>> descriptor_feature_settings;
  // Whether `font-optical-sizing` is `auto`.
  bool optical_sizing = true;
  // In the same pixels as the size.
  float letter_spacing = 0;
  float word_spacing = 0;
  Kerning kerning = Kerning::kAuto;
  LigaturesState common_ligatures = LigaturesState::kNormal;
  LigaturesState discretionary_ligatures = LigaturesState::kNormal;
  LigaturesState historical_ligatures = LigaturesState::kNormal;
  LigaturesState contextual_ligatures = LigaturesState::kNormal;
  VariantNumeric variant_numeric;
  VariantEastAsian variant_east_asian;
  VariantPosition variant_position = VariantPosition::kNormal;
  TextSpacingTrim text_spacing_trim = TextSpacingTrim::kNormal;
  // Of `writing-mode` and `text-orientation`.
  FontOrientation orientation = FontOrientation::kHorizontal;
  // The narrower glyphs that `text-combine-upright` asks for.
  FontWidthVariant width_variant = kRegularWidth;
  // Whether `text-rendering` is `optimizeSpeed`, which leaves ligatures out.
  bool optimizes_speed = false;
  // Of `lang`, if the element has a language.
  std::optional<LayoutLocale> locale;
  // `font-synthesis-weight` and `font-synthesis-style`.
  bool synthetic_bold_allowed = true;
  bool synthetic_italic_allowed = true;
  // Whether the page's faces of the family are to be drawn bolder or at a
  // slant, for none of them is as bold or as slanted as the style asks.
  bool is_synthetic_bold = false;
  bool is_synthetic_italic = false;
  // Whether a tiny font keeps the fractions of its ascent and its descent, as a
  // canvas has it.
  bool subpixel_ascent_descent = false;
};

}  // namespace mitto::fonts

#endif  // MITTO_FONTS_FONT_DESCRIPTION_H_
