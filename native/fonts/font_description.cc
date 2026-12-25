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
// Upstream: third_party/blink/renderer/platform/fonts/font_cache_key.h
// Upstream: third_party/blink/renderer/platform/fonts/font_description.cc

#include "mitto/fonts/font_description.h"

#include <algorithm>
#include <cmath>

#include "base/check.h"
#include "base/numerics/safe_conversions.h"

namespace mitto::fonts {

namespace {

// Two decimal places.
constexpr float kFontSizePrecisionMultiplier = 100;

// Appends those of `descriptor` to `settings` whose tags `existing` lacks.
template <typename T>
void AppendMissing(base::span<const FontSetting<T>> descriptor,
                   const std::vector<FontSetting<T>>& existing,
                   std::vector<FontSetting<T>>& settings) {
  for (const FontSetting<T>& setting : descriptor) {
    if (!std::ranges::contains(existing, setting.tag, &FontSetting<T>::tag)) {
      settings.push_back(setting);
    }
  }
}

}  // namespace

FontStyle FontDescription::GetFontStyle() const {
  FontStyle font_style;
  if (weight >= 1 && weight <= 1000) {
    font_style.weight = static_cast<int>(weight);
  }

  // Blink asks for the condensed widths one after the other, from the narrowest
  // on, and the last that holds wins, so each of them ends here.
  if (stretch <= 87.5) {
    font_style.stretch = 4;
  }
  if (stretch >= 112.5) {
    font_style.stretch = 6;
  }
  if (stretch >= 125) {
    font_style.stretch = 7;
  }
  if (stretch >= 150) {
    font_style.stretch = 8;
  }
  if (stretch >= 200) {
    font_style.stretch = 9;
  }

  if (style > kNormalSlopeValue) {
    font_style.style = style <= kItalicSlopeValue ? 2 : 1;
  }
  return font_style;
}

bool FontDescription::IsSyntheticOblique() const {
  // Doing synthetic oblique for vertical writing mode with upright text
  // orientation when negative angle parameter of "oblique" keyword, e.g.
  // "font-style: oblique -15deg" for simulating "tts:fontShear"[1][2], we
  // need to have normal font style instead of italic/oblique.
  // [1]
  // https://www.w3.org/TR/2018/REC-ttml2-20181108/#style-attribute-fontShear
  // [2] See http://crbug.com/1112923
  return IsVerticalAnyUpright() && style < kNormalSlopeValue;
}

float FontDescription::EffectiveFontSize() const {
  // Ensure that the effective precision matches the font-cache precision. This
  // guarantees that the same precision is used regardless of cache status.
  const float size =
      size_adjust || has_size_adjust_descriptor ? adjusted_size : computed_size;
  return floorf(size * kFontSizePrecisionMultiplier) /
         kFontSizePrecisionMultiplier;
}

float FontDescription::AdjustedSpecifiedSize() const {
  return size_adjust || has_size_adjust_descriptor
             ? specified_size * (adjusted_size / computed_size)
             : specified_size;
}

FontSelectionRequest FontDescription::GetFontSelectionRequest() const {
  return {.weight = FontSelectionValue(weight),
          .width = FontSelectionValue(stretch),
          .slope = FontSelectionValue(style)};
}

FontDescription FontDescription::SizeAdjustedFontDescription(
    float descriptor) const {
  // See note in: https://www.w3.org/TR/css-fonts-5/#font-size-adjust-prop
  // When the font-size-adjust property is applied while a size-adjust
  // descriptor is set, the latter must not have an effect
  if (size_adjust) {
    return *this;
  }

  // size-adjust should be applied at most once.
  DCHECK(!has_size_adjust_descriptor);
  FontDescription result(*this);
  result.adjusted_size = computed_size * descriptor;
  result.has_size_adjust_descriptor = true;
  return result;
}

void FontDescription::MergeFontFeatureSettingsWithDescriptor(
    base::span<const FontSetting<int>> descriptor) {
  descriptor_feature_settings.clear();
  AppendMissing(descriptor, feature_settings, descriptor_feature_settings);
}

void FontDescription::MergeFontVariationSettingsWithDescriptor(
    base::span<const FontSetting<float>> descriptor) {
  const std::vector<FontSetting<float>> own = variation_settings;
  AppendMissing(descriptor, own, variation_settings);
  std::ranges::stable_sort(variation_settings, {}, &FontSetting<float>::tag);
}

FontCacheKey FontDescription::CacheKey() const {
  return {.size = base::saturated_cast<uint32_t>(EffectiveFontSize() *
                                                 kFontSizePrecisionMultiplier),
          .request = GetFontSelectionRequest(),
          .size_adjust = size_adjust,
          .variation_settings = variation_settings,
          .orientation = orientation,
          .optimizes_speed = optimizes_speed,
          .optical_sizing = optical_sizing,
          .is_synthetic_bold = is_synthetic_bold,
          .is_synthetic_italic = is_synthetic_italic,
          .synthetic_bold_allowed = synthetic_bold_allowed,
          .synthetic_italic_allowed = synthetic_italic_allowed};
}

const LayoutLocale& FontDescription::LocaleOrDefault() const {
  return locale ? *locale : LayoutLocale::GetDefault();
}

UScriptCode FontDescription::GetScriptForFont() const {
  return locale ? locale->GetScriptForFont() : USCRIPT_COMMON;
}

}  // namespace mitto::fonts
