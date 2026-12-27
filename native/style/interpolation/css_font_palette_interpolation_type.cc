// Copyright 2023 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/animation/css_font_palette_interpolation_type.cc

#include "mitto/style/interpolation/css_font_palette_interpolation_type.h"

#include <memory>
#include <utility>

#include "mitto/css/css_value.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/font_builder.h"
#include "mitto/style/interpolation/interpolable_font_palette.h"
#include "mitto/style/interpolation/interpolable_value.h"
#include "mitto/style/interpolation/interpolation_environment.h"
#include "mitto/style/interpolation/interpolation_value.h"
#include "mitto/style/style_builder_converter.h"
#include "mitto/style/style_font.h"
#include "mitto/style/style_resolver_state.h"

namespace mitto {

namespace {

using Palette = StyleFontDescription::ComputedValue;

InterpolationValue ValueOf(Palette palette) {
  return InterpolationValue(
      std::make_unique<InterpolableFontPalette>(std::move(palette)));
}

}  // namespace

InterpolationValue CssFontPaletteInterpolationType::MaybeConvertNeutral(
    const InterpolationValue& underlying) const {
  return ValueOf(Palette());
}

InterpolationValue CssFontPaletteInterpolationType::MaybeConvertStyle(
    const ComputedStyle& style,
    const InterpolationEnvironment& environment) const {
  return ValueOf(style.GetFontDescription().palette);
}

InterpolationValue CssFontPaletteInterpolationType::MaybeConvertValue(
    const CssValue& value,
    const InterpolationEnvironment& environment) const {
  return ValueOf(
      style_builder_converter::ConvertFontPalette(environment.state(), value));
}

void CssFontPaletteInterpolationType::Apply(
    const InterpolationValue& value,
    InterpolationEnvironment& environment) const {
  environment.state().font_builder().Description().palette =
      static_cast<const InterpolableFontPalette&>(*value.interpolable_value)
          .palette();
}

}  // namespace mitto
