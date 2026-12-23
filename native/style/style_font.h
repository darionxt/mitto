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
// Copyright (C) 2007 Nicholas Shanks <contact@nickshanks.com>
// Copyright (C) 2008 Apple Inc. All rights reserved.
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
// Copyright 2019 The Chromium Authors
// Copyright 2023 The Chromium Authors
// Copyright 2017 The Chromium Authors
// Copyright 2024 The Chromium Authors
// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Copyright (C) 2009 Apple Inc. All rights reserved.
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
// THIS SOFTWARE IS PROVIDED BY APPLE INC. ``AS IS'' AND ANY
// EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
// IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
// PURPOSE ARE DISCLAIMED.  IN NO EVENT SHALL APPLE INC. OR
// CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL,
// EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO,
// PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR
// PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY
// OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
//
// Copyright (C) 2017 Apple Inc. All rights reserved.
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
// THIS SOFTWARE IS PROVIDED BY APPLE INC. AND ITS CONTRIBUTORS ``AS IS''
// AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO,
// THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
// PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL APPLE INC. OR ITS CONTRIBUTORS
// BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR
// CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF
// SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS
// INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN
// CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE)
// ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF
// THE POSSIBILITY OF SUCH DAMAGE.
//
// The font of a style: what the font properties compute to, of which
// fonts::FontDescription has the part that text is shaped by, and the fonts
// that it names.
//
// Upstream: third_party/blink/renderer/platform/fonts/font_description.h
// Upstream: third_party/blink/renderer/platform/fonts/font_description.cc
// Upstream: third_party/blink/renderer/platform/fonts/font_optical_sizing.h
// Upstream: third_party/blink/renderer/platform/fonts/font_selection_types.h
// Upstream: third_party/blink/renderer/platform/fonts/font_size_adjust.h
// Upstream: third_party/blink/renderer/platform/fonts/font_smoothing_mode.h
// Upstream: third_party/blink/renderer/platform/fonts/font_variant_east_asian.h
// Upstream: third_party/blink/renderer/platform/fonts/font_variant_emoji.h
// Upstream: third_party/blink/renderer/platform/fonts/font_variant_numeric.h
// Upstream: third_party/blink/renderer/platform/fonts/opentype/font_settings.h
// Upstream: third_party/blink/renderer/platform/fonts/text_rendering_mode.h
// Upstream: third_party/blink/renderer/platform/fonts/shaping/text_spacing_trim.h

#ifndef MITTO_STYLE_STYLE_FONT_H_
#define MITTO_STYLE_STYLE_FONT_H_

#include <stdint.h>

#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "base/memory/raw_ptr.h"
#include "base/memory/ref_counted.h"
#include "base/memory/scoped_refptr.h"
#include "base/numerics/safe_conversions.h"
#include "mitto/fonts/font_description.h"
#include "mitto/fonts/font_orientation.h"
#include "mitto/fonts/font_width_variant.h"
#include "mitto/fonts/text_spacing_trim.h"
#include "mitto/style/length.h"

namespace mitto::fonts {
class Font;
class FontCache;
}  // namespace mitto::fonts

namespace mitto {

class CssValue;

// A weight, a stretch in percent or a slope in degrees, which counts in
// quarters. Any rest is cut off.
class FontSelectionValue {
 public:
  explicit constexpr FontSelectionValue(double value)
      : quarters_(base::saturated_cast<int16_t>(value * 4)) {}

  constexpr bool operator==(const FontSelectionValue&) const = default;
  constexpr float value() const { return quarters_ / 4.0f; }

 private:
  int16_t quarters_;
};

struct StyleFontDescription {
  using GenericFamily = fonts::FontDescription::GenericFamily;
  using Kerning = fonts::FontDescription::Kerning;
  using LigaturesState = fonts::FontDescription::LigaturesState;

  // How font-style says its slope, which its computed value shows.
  enum class StyleSyntax : uint8_t {
    kItalicKeyword,
    kImplicitAngle,
    kExplicitAngle,
  };

  enum class VariantCaps : uint8_t {
    kNormal,
    kSmallCaps,
    kAllSmallCaps,
    kPetiteCaps,
    kAllPetiteCaps,
    kUnicase,
    kTitlingCaps,
  };

  enum class VariantPosition : uint8_t { kNormal, kSub, kSuper };
  enum class VariantEmoji : uint8_t { kNormal, kText, kEmoji, kUnicode };
  enum class Smoothing : uint8_t {
    kAuto,
    kNone,
    kAntialiased,
    kSubpixelAntialiased,
  };
  enum class TextRendering : uint8_t {
    kAuto,
    kOptimizeSpeed,
    kOptimizeLegibility,
    kGeometricPrecision,
  };
  using TextSpacingTrim = fonts::TextSpacingTrim;

  struct VariantLigatures {
    bool operator==(const VariantLigatures& other) const = default;

    LigaturesState common = LigaturesState::kNormal;
    LigaturesState discretionary = LigaturesState::kNormal;
    LigaturesState historical = LigaturesState::kNormal;
    LigaturesState contextual = LigaturesState::kNormal;
  };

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

  // font-size-adjust, where no number is from-font.
  struct SizeAdjust {
    enum class Metric : uint8_t {
      kExHeight,
      kCapHeight,
      kChWidth,
      kIcWidth,
      kIcHeight,
    };

    bool operator==(const SizeAdjust& other) const = default;

    Metric metric = Metric::kExHeight;
    std::optional<float> value;
  };

  // A tag of four characters with its value.
  template <typename T>
  struct Setting {
    bool operator==(const Setting& other) const = default;

    std::string tag;
    T value;
  };

  // What only shaping would take apart, held as its computed value and
  // compared by it. Null for `normal`.
  class ComputedValue {
   public:
    ComputedValue();
    explicit ComputedValue(scoped_refptr<const CssValue> value);
    ComputedValue(const ComputedValue& other);
    ComputedValue(ComputedValue&& other);
    ComputedValue& operator=(const ComputedValue& other);
    ComputedValue& operator=(ComputedValue&& other);
    ~ComputedValue();

    bool operator==(const ComputedValue& other) const;

    const CssValue* get() const { return value_.get(); }

   private:
    scoped_refptr<const CssValue> value_;
  };

  StyleFontDescription();
  StyleFontDescription(const StyleFontDescription& other);
  StyleFontDescription(StyleFontDescription&& other);
  StyleFontDescription& operator=(const StyleFontDescription& other);
  StyleFontDescription& operator=(StyleFontDescription&& other);
  ~StyleFontDescription();

  bool operator==(const StyleFontDescription& other) const;

  // The part that text is shaped by.
  fonts::FontDescription ToFontDescription() const;

  // Whether the family is the keyword monospace alone, whose default size is
  // another.
  bool IsMonospace() const;
  // The spacing in pixels, of whose percentages the computed size is the base.
  float LetterSpacing() const;
  float WordSpacing() const;

  std::vector<fonts::FontFamily> families;
  GenericFamily generic_family = GenericFamily::kNone;

  // In CSS pixels, before the zoom and the settings' least size.
  float specified_size = 0;
  // The size that the fonts have, in the pixels of a style's other lengths.
  float computed_size = 0;
  // That size after font-size-adjust, which is nullopt for none.
  float adjusted_size = 0;
  std::optional<SizeAdjust> size_adjust;
  // Which keyword, from 1 for xx-small to 8, the size comes from, or 0.
  uint8_t keyword_size = 0;
  // Whether the size is no multiple of the parent's.
  bool is_absolute_size = false;

  FontSelectionValue weight{fonts::kNormalWeightValue};
  FontSelectionValue stretch{fonts::kNormalWidthValue};
  FontSelectionValue style{fonts::kNormalSlopeValue};
  StyleSyntax style_syntax = StyleSyntax::kImplicitAngle;

  Length letter_spacing = Length::Fixed(0);
  Length word_spacing = Length::Fixed(0);

  Kerning kerning = Kerning::kAuto;
  VariantLigatures variant_ligatures;
  VariantCaps variant_caps = VariantCaps::kNormal;
  VariantNumeric variant_numeric;
  VariantEastAsian variant_east_asian;
  VariantPosition variant_position = VariantPosition::kNormal;
  VariantEmoji variant_emoji = VariantEmoji::kNormal;
  ComputedValue variant_alternates;
  ComputedValue palette;
  // By tag; empty for normal.
  std::vector<Setting<int>> feature_settings;
  std::vector<Setting<float>> variation_settings;
  // Empty for normal.
  std::u16string language_override;

  Smoothing smoothing = Smoothing::kAuto;
  TextRendering text_rendering = TextRendering::kAuto;
  TextSpacingTrim text_spacing_trim = TextSpacingTrim::kNormal;
  // Of `writing-mode` and `text-orientation`, which FontBuilder sets.
  fonts::FontOrientation orientation = fonts::FontOrientation::kHorizontal;
  // The narrower glyphs that `text-combine-upright` asks for.
  fonts::FontWidthVariant width_variant = fonts::kRegularWidth;
  bool optical_sizing = true;
  // font-synthesis-weight, -style and -small-caps.
  bool synthesis_weight = true;
  bool synthesis_style = true;
  bool synthesis_small_caps = true;

  // The element's language, if it has one.
  std::optional<std::u16string> locale;
  // Whether a tiny font keeps the fractions of its ascent and its descent.
  bool subpixel_ascent_descent = false;
};

class StyleFont : public base::RefCounted<StyleFont> {
 public:
  // The font of the initial style, which no text is measured with.
  static scoped_refptr<const StyleFont> Initial();

  // `cache`, which outlives the font, has the Machine's fonts.
  StyleFont(StyleFontDescription description, fonts::FontCache& cache);
  StyleFont(const StyleFont&) = delete;
  StyleFont& operator=(const StyleFont&) = delete;

  bool operator==(const StyleFont& other) const;

  const StyleFontDescription& GetFontDescription() const {
    return description_;
  }

  // A font of the same cache with another description, as Blink makes one
  // with the font selector of the font before.
  scoped_refptr<const StyleFont> WithDescription(
      StyleFontDescription description) const;

  // The fonts themselves, which the first call looks for.
  const fonts::Font& GetFont() const;

 private:
  friend class base::RefCounted<StyleFont>;

  StyleFont();
  StyleFont(StyleFontDescription description, fonts::FontCache* cache);
  ~StyleFont();

  const StyleFontDescription description_;
  // Null for the initial style's font.
  const raw_ptr<fonts::FontCache> cache_;
  mutable std::unique_ptr<const fonts::Font> font_;
};

}  // namespace mitto

#endif  // MITTO_STYLE_STYLE_FONT_H_
