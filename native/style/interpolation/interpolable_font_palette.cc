// Copyright 2023 The Chromium Authors
// Copyright 2022 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/animation/interpolable_font_palette.cc
// Upstream: third_party/blink/renderer/platform/fonts/font_palette.h

#include "mitto/style/interpolation/interpolable_font_palette.h"

#include <utility>

#include "base/memory/ref_counted.h"
#include "mitto/css/color.h"
#include "mitto/css/css_font_values.h"
#include "mitto/css/css_identifier_value.h"
#include "mitto/css/css_primitive_value.h"
#include "mitto/css/css_token.h"
#include "mitto/css/css_value.h"
#include "mitto/css/css_value_id.h"

namespace mitto {

namespace {

const InterpolableFontPalette& ToPalette(const InterpolableValue& value) {
  return static_cast<const InterpolableFontPalette&>(value);
}

CssPaletteMixValue::Part PartOf(const InterpolableFontPalette::Palette& palette,
                                double percentage) {
  CssPaletteMixValue::Part part{.percentage = CssNumericLiteralValue::Create(
                                    percentage, CssUnit::kPercentage)};
  if (palette.get()) {
    part.palette = base::WrapRefCounted(palette.get());
  } else {
    part.palette =
        base::MakeRefCounted<CssIdentifierValue>(CssValueId::kNormal);
  }
  return part;
}

}  // namespace

InterpolableFontPalette::InterpolableFontPalette(Palette palette)
    : palette_(std::move(palette)) {}

InterpolableFontPalette::~InterpolableFontPalette() = default;

std::unique_ptr<InterpolableValue> InterpolableFontPalette::Clone() const {
  return std::make_unique<InterpolableFontPalette>(palette_);
}

std::unique_ptr<InterpolableValue> InterpolableFontPalette::Interpolate(
    const InterpolableValue& to,
    double progress) const {
  const Palette& to_palette = ToPalette(to).palette_;
  // A palette-mix() has no more than all of a palette.
  if (progress <= 0 || palette_ == to_palette) {
    return Clone();
  }
  if (progress >= 1) {
    return to.Clone();
  }
  const double end_percentage = progress * 100.0;
  return std::make_unique<InterpolableFontPalette>(
      Palette(base::MakeRefCounted<CssPaletteMixValue>(
          PartOf(palette_, 100.0 - end_percentage),
          PartOf(to_palette, end_percentage), Color::ColorSpace::kOklab,
          Color::HueInterpolationMethod::kShorter)));
}

void InterpolableFontPalette::ScaleAndAdd(double scale,
                                          const InterpolableValue& other) {
  palette_ = ToPalette(other).palette_;
}

}  // namespace mitto
