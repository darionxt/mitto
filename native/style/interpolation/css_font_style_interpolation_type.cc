// Copyright 2022 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/animation/css_font_style_interpolation_type.cc

#include "mitto/style/interpolation/css_font_style_interpolation_type.h"

#include <algorithm>
#include <memory>
#include <utility>

#include "base/memory/ref_counted.h"
#include "base/memory/scoped_refptr.h"
#include "mitto/css/css_value.h"
#include "mitto/fonts/font_selection_types.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/font_builder.h"
#include "mitto/style/interpolation/interpolable_value.h"
#include "mitto/style/interpolation/interpolation_environment.h"
#include "mitto/style/interpolation/interpolation_value.h"
#include "mitto/style/style_builder_converter.h"
#include "mitto/style/style_font.h"
#include "mitto/style/style_resolver_state.h"

namespace mitto {

namespace {

using StyleSyntax = StyleFontDescription::StyleSyntax;

class SyntaxValue final : public NonInterpolableValue {
 public:
  explicit SyntaxValue(StyleSyntax syntax) : syntax_(syntax) {}

  StyleSyntax syntax() const { return syntax_; }

 private:
  ~SyntaxValue() override = default;

  const StyleSyntax syntax_;
};

StyleSyntax SyntaxOf(const InterpolationValue& value) {
  return static_cast<const SyntaxValue&>(*value.non_interpolable_value)
      .syntax();
}

bool IsItalic(const InterpolationValue& value) {
  return SyntaxOf(value) == StyleSyntax::kItalicKeyword;
}

double SlopeOf(const InterpolationValue& value) {
  return static_cast<const InterpolableNumber&>(*value.interpolable_value)
      .Value();
}

InterpolationValue ValueOf(double slope, StyleSyntax syntax) {
  return InterpolationValue(std::make_unique<InterpolableNumber>(slope),
                            base::MakeRefCounted<SyntaxValue>(syntax));
}

// Of two that are not italic.
scoped_refptr<const NonInterpolableValue> MergedSyntax(
    const InterpolationValue& a,
    const InterpolationValue& b) {
  return base::MakeRefCounted<SyntaxValue>(
      SyntaxOf(a) == StyleSyntax::kExplicitAngle ||
              SyntaxOf(b) == StyleSyntax::kExplicitAngle
          ? StyleSyntax::kExplicitAngle
          : StyleSyntax::kImplicitAngle);
}

}  // namespace

InterpolationValue CssFontStyleInterpolationType::MaybeConvertNeutral(
    const InterpolationValue& underlying) const {
  if (!underlying) {
    return {};
  }
  return IsItalic(underlying)
             ? ValueOf(fonts::kItalicSlopeValue, StyleSyntax::kItalicKeyword)
             : ValueOf(fonts::kNormalSlopeValue, StyleSyntax::kImplicitAngle);
}

InterpolationValue CssFontStyleInterpolationType::MaybeConvertStyle(
    const ComputedStyle& style,
    const InterpolationEnvironment& environment) const {
  const StyleFontDescription& description = style.GetFontDescription();
  return ValueOf(description.style.value(), description.style_syntax);
}

InterpolationValue CssFontStyleInterpolationType::MaybeConvertValue(
    const CssValue& value,
    const InterpolationEnvironment& environment) const {
  return ValueOf(
      style_builder_converter::ConvertFontStyle(environment.state(), value)
          .value(),
      style_builder_converter::ConvertFontStyleSyntax(value));
}

PairwiseInterpolationValue CssFontStyleInterpolationType::MaybeMergeSingles(
    InterpolationValue start,
    InterpolationValue end) const {
  if (IsItalic(start) != IsItalic(end)) {
    return {};
  }
  // `oblique` and `oblique 14deg` have the same slope, but not the same text.
  if (SyntaxOf(start) != SyntaxOf(end) && SlopeOf(start) == SlopeOf(end)) {
    return {};
  }
  scoped_refptr<const NonInterpolableValue> syntax =
      IsItalic(end) ? end.non_interpolable_value : MergedSyntax(start, end);
  return PairwiseInterpolationValue(std::move(start.interpolable_value),
                                    std::move(end.interpolable_value),
                                    std::move(syntax));
}

void CssFontStyleInterpolationType::Composite(
    InterpolationValue& underlying,
    double underlying_fraction,
    InterpolationValue value,
    double interpolation_fraction) const {
  if (IsItalic(underlying) || IsItalic(value)) {
    underlying = std::move(value);
    return;
  }
  underlying.interpolable_value->ScaleAndAdd(underlying_fraction,
                                             *value.interpolable_value);
  underlying.non_interpolable_value = MergedSyntax(underlying, value);
}

void CssFontStyleInterpolationType::Apply(
    const InterpolationValue& value,
    InterpolationEnvironment& environment) const {
  StyleFontDescription& description =
      environment.state().font_builder().Description();
  description.style = FontSelectionValue(
      IsItalic(value) ? fonts::kItalicSlopeValue
                      : std::clamp(SlopeOf(value), -90.0, 90.0));
  description.style_syntax = SyntaxOf(value);
}

}  // namespace mitto
