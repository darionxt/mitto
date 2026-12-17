// Copyright 2013 The Chromium Authors
// Copyright 2022 The Chromium Authors
// Copyright 2016 The Chromium Authors
// Copyright 2021 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Copyright (C) 2011 Google Inc. All rights reserved.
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
// Upstream: third_party/blink/renderer/core/css/css_alternate_value.cc
// Upstream: third_party/blink/renderer/core/css/css_font_feature_value.cc
// Upstream: third_party/blink/renderer/core/css/css_font_style_range_value.cc
// Upstream: third_party/blink/renderer/core/css/css_font_variation_value.cc
// Upstream: third_party/blink/renderer/core/css/css_palette_mix_value.cc
// Upstream: third_party/blink/renderer/core/css/css_pending_system_font_value.cc

#include "mitto/css/css_font_values.h"

#include <utility>

#include "base/check.h"
#include "base/strings/strcat.h"
#include "base/strings/utf_string_conversions.h"
#include "mitto/css/css_color_values.h"
#include "mitto/css/css_serialization.h"

namespace mitto {

CssFontFeatureValue::CssFontFeatureValue(
    std::u16string tag,
    scoped_refptr<const CssPrimitiveValue> value)
    : CssValue(Type::kFontFeature),
      tag_(std::move(tag)),
      value_(std::move(value)) {
  DCHECK(value_);
}

CssFontFeatureValue::~CssFontFeatureValue() = default;

std::u16string CssFontFeatureValue::CssText() const {
  std::u16string text;
  SerializeString(tag_, text);
  // 1 is what a tag alone stands for.
  const auto* literal = DynamicTo<CssNumericLiteralValue>(value_.get());
  if (!literal || literal->DoubleValue() != 1.0) {
    text += u" " + value_->CssText();
  }
  return text;
}

bool CssFontFeatureValue::EqualsSameType(const CssValue& other) const {
  const auto& feature = To<CssFontFeatureValue>(other);
  return tag_ == feature.tag_ && *value_ == *feature.value_;
}

CssFontVariationValue::CssFontVariationValue(
    std::u16string tag,
    scoped_refptr<const CssPrimitiveValue> value)
    : CssValue(Type::kFontVariation),
      tag_(std::move(tag)),
      value_(std::move(value)) {
  DCHECK(value_);
}

CssFontVariationValue::~CssFontVariationValue() = default;

std::u16string CssFontVariationValue::CssText() const {
  std::u16string text;
  SerializeString(tag_, text);
  return base::StrCat({text, u" ", value_->CssText()});
}

bool CssFontVariationValue::EqualsSameType(const CssValue& other) const {
  const auto& variation = To<CssFontVariationValue>(other);
  return tag_ == variation.tag_ && *value_ == *variation.value_;
}

CssFontStyleRangeValue::CssFontStyleRangeValue(
    scoped_refptr<const CssIdentifierValue> font_style,
    scoped_refptr<const CssValueList> oblique_values)
    : CssValue(Type::kFontStyleRange),
      font_style_(std::move(font_style)),
      oblique_values_(std::move(oblique_values)) {
  DCHECK(font_style_);
  DCHECK(oblique_values_);
}

CssFontStyleRangeValue::~CssFontStyleRangeValue() = default;

std::u16string CssFontStyleRangeValue::CssText() const {
  return base::StrCat(
      {font_style_->CssText(), u" ", oblique_values_->CssText()});
}

bool CssFontStyleRangeValue::EqualsSameType(const CssValue& other) const {
  const auto& range = To<CssFontStyleRangeValue>(other);
  return *font_style_ == *range.font_style_ &&
         *oblique_values_ == *range.oblique_values_;
}

CssAlternateValue::CssAlternateValue(CssValueId function,
                                     scoped_refptr<const CssValueList> aliases)
    : CssValue(Type::kAlternate),
      function_(function),
      aliases_(std::move(aliases)) {
  DCHECK(aliases_);
}

CssAlternateValue::~CssAlternateValue() = default;

std::u16string CssAlternateValue::CssText() const {
  return base::StrCat({base::ASCIIToUTF16(CssValueName(function_)), u"(",
                       aliases_->CssText(), u")"});
}

bool CssAlternateValue::EqualsSameType(const CssValue& other) const {
  const auto& alternate = To<CssAlternateValue>(other);
  return function_ == alternate.function_ && *aliases_ == *alternate.aliases_;
}

CssPaletteMixValue::CssPaletteMixValue(
    Part first,
    Part second,
    Color::ColorSpace color_interpolation_space,
    Color::HueInterpolationMethod hue_interpolation_method)
    : CssValue(Type::kPaletteMix),
      first_(std::move(first)),
      second_(std::move(second)),
      color_interpolation_space_(color_interpolation_space),
      hue_interpolation_method_(hue_interpolation_method) {
  DCHECK(first_.palette);
  DCHECK(second_.palette);
}

CssPaletteMixValue::~CssPaletteMixValue() = default;

std::u16string CssPaletteMixValue::CssText() const {
  const auto [percentage1, percentage2] =
      CssColorMixValue::PercentagesForSerialization(first_.percentage,
                                                    second_.percentage);
  std::u16string result =
      base::StrCat({u"palette-mix(in ",
                    base::ASCIIToUTF16(Color::SerializeInterpolationSpace(
                        color_interpolation_space_, hue_interpolation_method_)),
                    u", ", first_.palette->CssText()});
  if (percentage1) {
    result += u" " + percentage1->CssText();
  }
  result += u", " + second_.palette->CssText();
  if (percentage2) {
    result += u" " + percentage2->CssText();
  }
  return result + u")";
}

bool CssPaletteMixValue::EqualsSameType(const CssValue& other) const {
  const auto& mix = To<CssPaletteMixValue>(other);
  const auto equal = [](const Part& a, const Part& b) {
    return *a.palette == *b.palette &&
           CssValuesEquivalent(a.percentage.get(), b.percentage.get());
  };
  return equal(first_, mix.first_) && equal(second_, mix.second_) &&
         color_interpolation_space_ == mix.color_interpolation_space_ &&
         hue_interpolation_method_ == mix.hue_interpolation_method_;
}

CssPendingSystemFontValue::CssPendingSystemFontValue(CssValueId system_font_id)
    : CssValue(Type::kPendingSystemFont), system_font_id_(system_font_id) {}

CssPendingSystemFontValue::~CssPendingSystemFontValue() = default;

std::u16string CssPendingSystemFontValue::CssText() const {
  return {};
}

bool CssPendingSystemFontValue::EqualsSameType(const CssValue& other) const {
  return system_font_id_ ==
         To<CssPendingSystemFontValue>(other).system_font_id_;
}

}  // namespace mitto
