// Copyright 2015 The Chromium Authors
// Copyright 2016 The Chromium Authors
// Copyright 2024 The Chromium Authors
// Copyright 2026 The Chromium Authors
// Copyright 2022 The Chromium Authors
// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The values that a CSS color parses to: a color that the parser resolves, and
// the functions that wait for a style, as their parts need an element's fonts,
// its color or its color scheme. A color's keyword is a CssIdentifierValue.
//
// Upstream: third_party/blink/renderer/core/css/css_color.h
// Upstream: third_party/blink/renderer/core/css/css_color.cc
// Upstream: third_party/blink/renderer/core/css/css_unresolved_color_value.h
// Upstream: third_party/blink/renderer/core/css/css_unresolved_color_value.cc
// Upstream: third_party/blink/renderer/core/css/css_relative_color_value.h
// Upstream: third_party/blink/renderer/core/css/css_relative_color_value.cc
// Upstream: third_party/blink/renderer/core/css/css_alpha_color_value.h
// Upstream: third_party/blink/renderer/core/css/css_alpha_color_value.cc
// Upstream: third_party/blink/renderer/core/css/css_color_mix_value.h
// Upstream: third_party/blink/renderer/core/css/css_color_mix_value.cc
// Upstream: third_party/blink/renderer/core/css/css_contrast_color_value.h
// Upstream: third_party/blink/renderer/core/css/css_contrast_color_value.cc
// Upstream: third_party/blink/renderer/core/css/css_light_dark_value_pair.h
// Upstream: third_party/blink/renderer/core/css/css_light_dark_value_pair.cc

#ifndef MITTO_CSS_CSS_COLOR_VALUES_H_
#define MITTO_CSS_CSS_COLOR_VALUES_H_

#include <array>
#include <string>

#include "base/memory/scoped_refptr.h"
#include "mitto/css/color.h"
#include "mitto/css/css_primitive_value.h"
#include "mitto/css/css_value.h"

namespace mitto {

class CssColor final : public CssValue {
 public:
  static bool Is(const CssValue& value) { return value.type() == Type::kColor; }

  explicit CssColor(const Color& value);

  const Color& Value() const { return value_; }

  std::u16string CssText() const override;

 private:
  ~CssColor() override;

  bool EqualsSameType(const CssValue& other) const override;

  const Color value_;
};

// A color function with a channel that is not known yet, such as
// rgb(calc(1em / 1px) 0 0).
class CssUnresolvedColorValue final : public CssValue {
 public:
  // Null for none.
  using Channel = scoped_refptr<const CssPrimitiveValue>;

  static bool Is(const CssValue& value) {
    return value.type() == Type::kUnresolvedColor;
  }

  CssUnresolvedColorValue(Color::ColorSpace color_space,
                          std::array<Channel, 3> channels,
                          Channel alpha);

  Color::ColorSpace ColorSpace() const { return color_space_; }
  const std::array<Channel, 3>& Channels() const { return channels_; }
  const CssPrimitiveValue* Alpha() const { return alpha_.get(); }

  std::u16string CssText() const override;
  bool IsComputationallyIndependent() const override;

 private:
  ~CssUnresolvedColorValue() override;

  bool EqualsSameType(const CssValue& other) const override;

  const Color::ColorSpace color_space_;
  const std::array<Channel, 3> channels_;
  const Channel alpha_;
};

// https://drafts.csswg.org/css-color-5/#relative-colors
class CssRelativeColorValue final : public CssValue {
 public:
  // A primitive value, none or the name of one of the origin color's channels.
  using Channel = scoped_refptr<const CssValue>;

  static bool Is(const CssValue& value) {
    return value.type() == Type::kRelativeColor;
  }

  // `alpha` is null if the function has none.
  CssRelativeColorValue(scoped_refptr<const CssValue> origin_color,
                        Color::ColorSpace color_interpolation_space,
                        std::array<Channel, 3> channels,
                        Channel alpha);

  const CssValue& OriginColor() const { return *origin_color_; }
  Color::ColorSpace ColorInterpolationSpace() const {
    return color_interpolation_space_;
  }
  const std::array<Channel, 3>& Channels() const { return channels_; }
  const CssValue* Alpha() const { return alpha_.get(); }

  std::u16string CssText() const override;
  bool IsComputationallyIndependent() const override;

 private:
  ~CssRelativeColorValue() override;

  bool EqualsSameType(const CssValue& other) const override;

  const scoped_refptr<const CssValue> origin_color_;
  const Color::ColorSpace color_interpolation_space_;
  const std::array<Channel, 3> channels_;
  const Channel alpha_;
};

// https://drafts.csswg.org/css-color-5/#relative-alpha
class CssAlphaColorValue final : public CssValue {
 public:
  static bool Is(const CssValue& value) {
    return value.type() == Type::kAlphaColor;
  }

  CssAlphaColorValue(scoped_refptr<const CssValue> origin_color,
                     scoped_refptr<const CssValue> alpha);

  const CssValue& OriginColor() const { return *origin_color_; }
  // Null where none is written.
  const CssValue* Alpha() const { return alpha_.get(); }

  std::u16string CssText() const override;
  bool IsComputationallyIndependent() const override;

 private:
  ~CssAlphaColorValue() override;

  bool EqualsSameType(const CssValue& other) const override;

  const scoped_refptr<const CssValue> origin_color_;
  const scoped_refptr<const CssValue> alpha_;
};

// https://drafts.csswg.org/css-color-5/#color-mix
class CssColorMixValue final : public CssValue {
 public:
  // A color and how much of it, or null.
  struct Part {
    scoped_refptr<const CssValue> color;
    scoped_refptr<const CssPrimitiveValue> percentage;
  };

  // Both percentages, or null for one that is left out.
  using Percentages = std::array<scoped_refptr<const CssPrimitiveValue>, 2>;

  static bool Is(const CssValue& value) {
    return value.type() == Type::kColorMix;
  }

  // The ones that are written: both of 50% are left out, and a literal one
  // without the other gets what is missing to 100%.
  static Percentages PercentagesForSerialization(
      const scoped_refptr<const CssPrimitiveValue>& first,
      const scoped_refptr<const CssPrimitiveValue>& second);

  CssColorMixValue(Part first,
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
  bool IsComputationallyIndependent() const override;

 private:
  ~CssColorMixValue() override;

  bool EqualsSameType(const CssValue& other) const override;

  const Part first_;
  const Part second_;
  const Color::ColorSpace color_interpolation_space_;
  const Color::HueInterpolationMethod hue_interpolation_method_;
};

// https://drafts.csswg.org/css-color-5/#contrast-color
class CssContrastColorValue final : public CssValue {
 public:
  static bool Is(const CssValue& value) {
    return value.type() == Type::kContrastColor;
  }

  explicit CssContrastColorValue(scoped_refptr<const CssValue> color);

  const CssValue& InnerColor() const { return *color_; }

  std::u16string CssText() const override;

 private:
  ~CssContrastColorValue() override;

  bool EqualsSameType(const CssValue& other) const override;

  const scoped_refptr<const CssValue> color_;
};

// light-dark(), of two colors or of two images.
// https://drafts.csswg.org/css-color-5/#light-dark
class CssLightDarkValuePair final : public CssValue {
 public:
  static bool Is(const CssValue& value) {
    return value.type() == Type::kLightDarkPair;
  }

  CssLightDarkValuePair(scoped_refptr<const CssValue> light,
                        scoped_refptr<const CssValue> dark);

  const CssValue& Light() const { return *light_; }
  const CssValue& Dark() const { return *dark_; }

  std::u16string CssText() const override;

 private:
  ~CssLightDarkValuePair() override;

  bool EqualsSameType(const CssValue& other) const override;

  const scoped_refptr<const CssValue> light_;
  const scoped_refptr<const CssValue> dark_;
};

}  // namespace mitto

#endif  // MITTO_CSS_CSS_COLOR_VALUES_H_
