// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/style/interpolation/interpolation_types_map.h"

#include "mitto/style/interpolation/css_default_interpolation_type.h"
#include "mitto/style/interpolation/css_number_interpolation_type.h"

namespace mitto {

namespace {

constexpr CssDefaultInterpolationType kDefault;
constexpr CssNumberInterpolationType kNumber;

constexpr const InterpolationType* kDefaultTypes[] = {&kDefault};
constexpr const InterpolationType* kNumberTypes[] = {&kNumber, &kDefault};

}  // namespace

base::span<const InterpolationType* const> InterpolationTypesOf(
    CssPropertyId property_id) {
  switch (property_id) {
    case CssPropertyId::kColumnCount:
    case CssPropertyId::kFillOpacity:
    case CssPropertyId::kFlexGrow:
    case CssPropertyId::kFlexShrink:
    case CssPropertyId::kFloodOpacity:
    case CssPropertyId::kMathDepth:
    case CssPropertyId::kOpacity:
    case CssPropertyId::kOrder:
    case CssPropertyId::kOrphans:
    case CssPropertyId::kReadingOrder:
    case CssPropertyId::kShapeImageThreshold:
    case CssPropertyId::kStopOpacity:
    case CssPropertyId::kStrokeMiterlimit:
    case CssPropertyId::kStrokeOpacity:
    case CssPropertyId::kWidows:
    case CssPropertyId::kZIndex:
      return kNumberTypes;
    default:
      return kDefaultTypes;
  }
}

}  // namespace mitto
