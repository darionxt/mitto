// Copyright 2015 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/style/interpolation/color_property_functions.h"

#include "base/notreached.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/computed_style_getters.h"
#include "mitto/style/style_color_types.h"
#include "mitto/style/style_paint_types.h"

namespace mitto {

namespace {

std::optional<StyleColor> ColorUnlessAuto(const StyleAutoColor& color) {
  return color.IsAutoColor() ? std::nullopt
                             : std::optional<StyleColor>(color.ToStyleColor());
}

std::optional<StyleColor> ColorOfPaint(const SvgPaint& paint) {
  return paint.type == SvgPaint::Type::kColor
             ? std::optional<StyleColor>(paint.color)
             : std::nullopt;
}

}  // namespace

std::optional<StyleColor> GetColorOf(CssPropertyId property_id,
                                     const ComputedStyle& style) {
  switch (property_id) {
    case CssPropertyId::kAccentColor:
      return ColorUnlessAuto(style.AccentColor());
    case CssPropertyId::kBackgroundColor:
      return style.BackgroundColor();
    case CssPropertyId::kBorderBottomColor:
      return style.BorderBottomColor();
    case CssPropertyId::kBorderLeftColor:
      return style.BorderLeftColor();
    case CssPropertyId::kBorderRightColor:
      return style.BorderRightColor();
    case CssPropertyId::kBorderTopColor:
      return style.BorderTopColor();
    case CssPropertyId::kCaretColor:
      return ColorUnlessAuto(style.CaretColor().FillColor());
    case CssPropertyId::kColor:
      return style.Color();
    case CssPropertyId::kFill:
      return ColorOfPaint(style.FillPaint());
    case CssPropertyId::kFloodColor:
      return style.FloodColor();
    case CssPropertyId::kLightingColor:
      return style.LightingColor();
    case CssPropertyId::kOutlineColor:
      return style.OutlineColor();
    case CssPropertyId::kStopColor:
      return style.StopColor();
    case CssPropertyId::kStroke:
      return ColorOfPaint(style.StrokePaint());
    case CssPropertyId::kTextDecorationColor:
      return style.TextDecorationColor();
    case CssPropertyId::kTextEmphasisColor:
      return style.TextEmphasisColor();
    case CssPropertyId::kWebkitTextFillColor:
      return style.TextFillColor();
    case CssPropertyId::kWebkitTextStrokeColor:
      return style.TextStrokeColor();
    default:
      NOTREACHED();
  }
}

Color GetCurrentColorFor(CssPropertyId property_id,
                         const ComputedStyleGetters& style) {
  if (property_id == CssPropertyId::kTextDecorationColor &&
      !style.TextFillColor().IsCurrentColor()) {
    return style.TextFillColor().Resolve(Color());
  }
  return style.Color().Resolve(Color());
}

}  // namespace mitto
