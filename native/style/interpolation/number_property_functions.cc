// Copyright 2015 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/style/interpolation/number_property_functions.h"

#include <stdint.h>

#include <algorithm>
#include <cmath>
#include <limits>

#include "base/check_op.h"
#include "base/notreached.h"
#include "base/numerics/safe_conversions.h"
#include "mitto/style/computed_style.h"

namespace mitto {

namespace {

// ClampTo<float>()
double ClampToFloat(double value,
                    double min,
                    double max = std::numeric_limits<float>::max()) {
  return static_cast<float>(std::clamp(value, min, max));
}

}  // namespace

std::optional<double> GetNumberOf(CssPropertyId property_id,
                                  const ComputedStyle& style) {
  switch (property_id) {
    case CssPropertyId::kFillOpacity:
      return style.FillOpacity();
    case CssPropertyId::kFlexGrow:
      return style.FlexGrow();
    case CssPropertyId::kFlexShrink:
      return style.FlexShrink();
    case CssPropertyId::kFloodOpacity:
      return style.FloodOpacity();
    case CssPropertyId::kOpacity:
      return style.Opacity();
    case CssPropertyId::kOrder:
      return style.Order();
    case CssPropertyId::kOrphans:
      return style.Orphans();
    case CssPropertyId::kReadingOrder:
      return style.ReadingOrder();
    case CssPropertyId::kShapeImageThreshold:
      return style.ShapeImageThreshold();
    case CssPropertyId::kStopOpacity:
      return style.StopOpacity();
    case CssPropertyId::kStrokeMiterlimit:
      return style.StrokeMiterLimit();
    case CssPropertyId::kStrokeOpacity:
      return style.StrokeOpacity();
    case CssPropertyId::kWidows:
      return style.Widows();
    case CssPropertyId::kZoom:
      return style.Zoom();
    case CssPropertyId::kColumnCount:
      return style.HasAutoColumnCount()
                 ? std::nullopt
                 : std::optional<double>(style.ColumnCount());
    case CssPropertyId::kLineHeight:
      // A number is a percentage there.
      return style.LineHeight().IsPercent()
                 ? std::optional<double>(style.LineHeight().Percent() / 100.0)
                 : std::nullopt;
    case CssPropertyId::kTabSize:
      return style.GetTabSize().IsSpaces()
                 ? std::optional<double>(style.GetTabSize().value)
                 : std::nullopt;
    case CssPropertyId::kZIndex:
      return style.HasAutoZIndex() ? std::nullopt
                                   : std::optional<double>(style.ZIndex());
    default:
      // Such as math-depth.
      return std::nullopt;
  }
}

double ClampNumberOf(CssPropertyId property_id, double value) {
  switch (property_id) {
    case CssPropertyId::kStrokeMiterlimit:
      return ClampToFloat(value, 1);
    case CssPropertyId::kFillOpacity:
    case CssPropertyId::kFloodOpacity:
    case CssPropertyId::kOpacity:
    case CssPropertyId::kShapeImageThreshold:
    case CssPropertyId::kStopOpacity:
    case CssPropertyId::kStrokeOpacity:
      return ClampToFloat(value, 0, 1);
    case CssPropertyId::kFlexGrow:
    case CssPropertyId::kFlexShrink:
    case CssPropertyId::kLineHeight:
    case CssPropertyId::kTabSize:
    case CssPropertyId::kZoom:
      return ClampToFloat(value, 0);
    case CssPropertyId::kOrphans:
    case CssPropertyId::kWidows:
      return base::saturated_cast<int16_t>(std::max(std::round(value), 1.0));
    case CssPropertyId::kColumnCount:
      return base::saturated_cast<uint16_t>(std::max(std::round(value), 1.0));
    case CssPropertyId::kMathDepth:
    case CssPropertyId::kOrder:
    case CssPropertyId::kReadingOrder:
    case CssPropertyId::kZIndex:
      // RoundHalfTowardsPositiveInfinity()
      return base::saturated_cast<int>(std::floor(value + 0.5));
    default:
      NOTREACHED();
  }
}

bool SetNumberOf(CssPropertyId property_id,
                 double value,
                 ComputedStyleBuilder& builder) {
  DCHECK_EQ(value, ClampNumberOf(property_id, value));
  switch (property_id) {
    case CssPropertyId::kFillOpacity:
      builder.SetFillOpacity(value);
      return true;
    case CssPropertyId::kFlexGrow:
      builder.SetFlexGrow(value);
      return true;
    case CssPropertyId::kFlexShrink:
      builder.SetFlexShrink(value);
      return true;
    case CssPropertyId::kFloodOpacity:
      builder.SetFloodOpacity(value);
      return true;
    case CssPropertyId::kOpacity:
      builder.SetOpacity(value);
      return true;
    case CssPropertyId::kOrder:
      builder.SetOrder(static_cast<int>(value));
      return true;
    case CssPropertyId::kOrphans:
      builder.SetOrphans(static_cast<int16_t>(value));
      return true;
    case CssPropertyId::kReadingOrder:
      builder.SetReadingOrder(static_cast<int>(value));
      return true;
    case CssPropertyId::kShapeImageThreshold:
      builder.SetShapeImageThreshold(value);
      return true;
    case CssPropertyId::kStopOpacity:
      builder.SetStopOpacity(value);
      return true;
    case CssPropertyId::kStrokeMiterlimit:
      builder.SetStrokeMiterLimit(value);
      return true;
    case CssPropertyId::kStrokeOpacity:
      builder.SetStrokeOpacity(value);
      return true;
    case CssPropertyId::kColumnCount:
      builder.SetColumnCount(static_cast<uint16_t>(value));
      return true;
    case CssPropertyId::kWidows:
      builder.SetWidows(static_cast<int16_t>(value));
      return true;
    case CssPropertyId::kZIndex:
      builder.SetZIndex(static_cast<int>(value));
      return true;
    default:
      return false;
  }
}

}  // namespace mitto
