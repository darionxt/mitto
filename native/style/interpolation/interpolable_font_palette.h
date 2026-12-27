// Copyright 2023 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// A font-palette on its way to another, of which a palette-mix() stands in
// between: https://drafts.csswg.org/css-fonts-4/#font-palette-prop
//
// Upstream: third_party/blink/renderer/core/animation/interpolable_font_palette.h

#ifndef MITTO_STYLE_INTERPOLATION_INTERPOLABLE_FONT_PALETTE_H_
#define MITTO_STYLE_INTERPOLATION_INTERPOLABLE_FONT_PALETTE_H_

#include <memory>

#include "mitto/style/interpolation/interpolable_value.h"
#include "mitto/style/style_font.h"

namespace mitto {

class InterpolableFontPalette final : public InterpolableValue {
 public:
  using Palette = StyleFontDescription::ComputedValue;

  explicit InterpolableFontPalette(Palette palette);
  ~InterpolableFontPalette() override;

  const Palette& palette() const { return palette_; }

  // InterpolableValue:
  std::unique_ptr<InterpolableValue> Clone() const override;
  std::unique_ptr<InterpolableValue> Interpolate(
      const InterpolableValue& to,
      double progress) const override;
  // Palettes do not add up, so `other` takes the place of this one.
  void ScaleAndAdd(double scale, const InterpolableValue& other) override;

 private:
  Palette palette_;
};

}  // namespace mitto

#endif  // MITTO_STYLE_INTERPOLATION_INTERPOLABLE_FONT_PALETTE_H_
