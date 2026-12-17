// Copyright 2013 The Chromium Authors
// Copyright 2022 The Chromium Authors
// Copyright 2016 The Chromium Authors
// Copyright 2023 The Chromium Authors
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
// The values that only the properties of fonts have.
//
// Upstream: third_party/blink/renderer/core/css/css_alternate_value.h
// Upstream: third_party/blink/renderer/core/css/css_font_feature_value.h
// Upstream: third_party/blink/renderer/core/css/css_font_style_range_value.h
// Upstream: third_party/blink/renderer/core/css/css_font_variation_value.h
// Upstream: third_party/blink/renderer/core/css/css_palette_mix_value.h
// Upstream: third_party/blink/renderer/core/css/css_pending_system_font_value.h

#ifndef MITTO_CSS_CSS_FONT_VALUES_H_
#define MITTO_CSS_CSS_FONT_VALUES_H_

#include <string>

#include "base/memory/scoped_refptr.h"
#include "mitto/css/color.h"
#include "mitto/css/css_identifier_value.h"
#include "mitto/css/css_primitive_value.h"
#include "mitto/css/css_value.h"
#include "mitto/css/css_value_id.h"
#include "mitto/css/css_value_list.h"

namespace mitto {

// https://drafts.csswg.org/css-fonts/#feature-tag-value
class CssFontFeatureValue final : public CssValue {
 public:
  static bool Is(const CssValue& value) {
    return value.type() == Type::kFontFeature;
  }

  // `tag` has four characters of printable ASCII.
  CssFontFeatureValue(std::u16string tag,
                      scoped_refptr<const CssPrimitiveValue> value);

  const std::u16string& Tag() const { return tag_; }
  const CssPrimitiveValue& Value() const { return *value_; }

  std::u16string CssText() const override;

 private:
  ~CssFontFeatureValue() override;

  bool EqualsSameType(const CssValue& other) const override;

  const std::u16string tag_;
  const scoped_refptr<const CssPrimitiveValue> value_;
};

// A setting of an axis:
// https://drafts.csswg.org/css-fonts/#font-variation-settings-def
class CssFontVariationValue final : public CssValue {
 public:
  static bool Is(const CssValue& value) {
    return value.type() == Type::kFontVariation;
  }

  // `tag` has four characters of printable ASCII.
  CssFontVariationValue(std::u16string tag,
                        scoped_refptr<const CssPrimitiveValue> value);

  const std::u16string& Tag() const { return tag_; }
  const CssPrimitiveValue& Value() const { return *value_; }

  std::u16string CssText() const override;

 private:
  ~CssFontVariationValue() override;

  bool EqualsSameType(const CssValue& other) const override;

  const std::u16string tag_;
  const scoped_refptr<const CssPrimitiveValue> value_;
};

// `oblique` with its angle, or in @font-face with the two of a range.
class CssFontStyleRangeValue final : public CssValue {
 public:
  static bool Is(const CssValue& value) {
    return value.type() == Type::kFontStyleRange;
  }

  CssFontStyleRangeValue(scoped_refptr<const CssIdentifierValue> font_style,
                         scoped_refptr<const CssValueList> oblique_values);

  const CssIdentifierValue& FontStyleValue() const { return *font_style_; }
  const CssValueList& ObliqueValues() const { return *oblique_values_; }

  std::u16string CssText() const override;

 private:
  ~CssFontStyleRangeValue() override;

  bool EqualsSameType(const CssValue& other) const override;

  const scoped_refptr<const CssIdentifierValue> font_style_;
  const scoped_refptr<const CssValueList> oblique_values_;
};

// A function of font-variant-alternates, such as styleset(), with the names
// that @font-feature-values gives its features.
class CssAlternateValue final : public CssValue {
 public:
  static bool Is(const CssValue& value) {
    return value.type() == Type::kAlternate;
  }

  CssAlternateValue(CssValueId function,
                    scoped_refptr<const CssValueList> aliases);

  CssValueId Function() const { return function_; }
  const CssValueList& Aliases() const { return *aliases_; }

  std::u16string CssText() const override;

 private:
  ~CssAlternateValue() override;

  bool EqualsSameType(const CssValue& other) const override;

  const CssValueId function_;
  const scoped_refptr<const CssValueList> aliases_;
};

// https://drafts.csswg.org/css-fonts/#typedef-font-palette-palette-mix
class CssPaletteMixValue final : public CssValue {
 public:
  // A palette and how much of it, or null.
  struct Part {
    scoped_refptr<const CssValue> palette;
    scoped_refptr<const CssPrimitiveValue> percentage;
  };

  static bool Is(const CssValue& value) {
    return value.type() == Type::kPaletteMix;
  }

  CssPaletteMixValue(Part first,
                     Part second,
                     Color::ColorSpace color_interpolation_space,
                     Color::HueInterpolationMethod hue_interpolation_method);

  const Part& First() const { return first_; }
  const Part& Second() const { return second_; }
  Color::ColorSpace ColorInterpolationSpace() const {
    return color_interpolation_space_;
  }
  Color::HueInterpolationMethod HueInterpolationMethod() const {
    return hue_interpolation_method_;
  }

  std::u16string CssText() const override;

 private:
  ~CssPaletteMixValue() override;

  bool EqualsSameType(const CssValue& other) const override;

  const Part first_;
  const Part second_;
  const Color::ColorSpace color_interpolation_space_;
  const Color::HueInterpolationMethod hue_interpolation_method_;
};

// What each longhand of `font` has where the shorthand names a font of the
// system, such as `caption`, which is looked up once style is computed.
class CssPendingSystemFontValue final : public CssValue {
 public:
  static bool Is(const CssValue& value) {
    return value.type() == Type::kPendingSystemFont;
  }

  explicit CssPendingSystemFontValue(CssValueId system_font_id);

  CssValueId SystemFontId() const { return system_font_id_; }

  // Empty, as only the shorthand can be written.
  std::u16string CssText() const override;

 private:
  ~CssPendingSystemFontValue() override;

  bool EqualsSameType(const CssValue& other) const override;

  const CssValueId system_font_id_;
};

}  // namespace mitto

#endif  // MITTO_CSS_CSS_FONT_VALUES_H_
