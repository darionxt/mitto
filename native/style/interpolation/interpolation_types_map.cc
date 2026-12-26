// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/style/interpolation/interpolation_types_map.h"

#include "mitto/style/interpolation/css_color_interpolation_type.h"
#include "mitto/style/interpolation/css_default_interpolation_type.h"
#include "mitto/style/interpolation/css_length_interpolation_type.h"
#include "mitto/style/interpolation/css_number_interpolation_type.h"

namespace mitto {

namespace {

constexpr CssColorInterpolationType kColor;
constexpr CssDefaultInterpolationType kDefault;
constexpr CssLengthInterpolationType kLength;
constexpr CssNumberInterpolationType kNumber;

constexpr const InterpolationType* kColorTypes[] = {&kColor, &kDefault};
constexpr const InterpolationType* kDefaultTypes[] = {&kDefault};
constexpr const InterpolationType* kLengthTypes[] = {&kLength, &kDefault};
constexpr const InterpolationType* kLengthOrNumberTypes[] = {&kLength, &kNumber,
                                                             &kDefault};
constexpr const InterpolationType* kNumberTypes[] = {&kNumber, &kDefault};

}  // namespace

base::span<const InterpolationType* const> InterpolationTypesOf(
    CssPropertyId property_id) {
  switch (property_id) {
    case CssPropertyId::kAccentColor:
    case CssPropertyId::kBackgroundColor:
    case CssPropertyId::kBorderBottomColor:
    case CssPropertyId::kBorderLeftColor:
    case CssPropertyId::kBorderRightColor:
    case CssPropertyId::kBorderTopColor:
    case CssPropertyId::kCaretColor:
    case CssPropertyId::kColor:
    case CssPropertyId::kFloodColor:
    case CssPropertyId::kLightingColor:
    case CssPropertyId::kOutlineColor:
    case CssPropertyId::kStopColor:
    case CssPropertyId::kTextDecorationColor:
    case CssPropertyId::kTextEmphasisColor:
    case CssPropertyId::kWebkitTextFillColor:
    case CssPropertyId::kWebkitTextStrokeColor:
      return kColorTypes;
    case CssPropertyId::kBaselineShift:
    case CssPropertyId::kBorderBottomWidth:
    case CssPropertyId::kBorderLeftWidth:
    case CssPropertyId::kBorderRightWidth:
    case CssPropertyId::kBorderTopWidth:
    case CssPropertyId::kBottom:
    case CssPropertyId::kColumnGap:
    case CssPropertyId::kColumnHeight:
    case CssPropertyId::kColumnRuleInsetCapEnd:
    case CssPropertyId::kColumnRuleInsetCapStart:
    case CssPropertyId::kColumnRuleInsetJunctionEnd:
    case CssPropertyId::kColumnRuleInsetJunctionStart:
    case CssPropertyId::kColumnWidth:
    case CssPropertyId::kCx:
    case CssPropertyId::kCy:
    case CssPropertyId::kFlexBasis:
    case CssPropertyId::kHeight:
    case CssPropertyId::kLeft:
    case CssPropertyId::kLetterSpacing:
    case CssPropertyId::kMarginBottom:
    case CssPropertyId::kMarginLeft:
    case CssPropertyId::kMarginRight:
    case CssPropertyId::kMarginTop:
    case CssPropertyId::kMaxHeight:
    case CssPropertyId::kMaxWidth:
    case CssPropertyId::kMinHeight:
    case CssPropertyId::kMinWidth:
    case CssPropertyId::kOffsetDistance:
    case CssPropertyId::kOutlineOffset:
    case CssPropertyId::kOutlineWidth:
    case CssPropertyId::kPaddingBottom:
    case CssPropertyId::kPaddingLeft:
    case CssPropertyId::kPaddingRight:
    case CssPropertyId::kPaddingTop:
    case CssPropertyId::kPathLength:
    case CssPropertyId::kPerspective:
    case CssPropertyId::kR:
    case CssPropertyId::kRight:
    case CssPropertyId::kRowGap:
    case CssPropertyId::kRowRuleInsetCapEnd:
    case CssPropertyId::kRowRuleInsetCapStart:
    case CssPropertyId::kRowRuleInsetJunctionEnd:
    case CssPropertyId::kRowRuleInsetJunctionStart:
    case CssPropertyId::kRx:
    case CssPropertyId::kRy:
    case CssPropertyId::kShapeMargin:
    case CssPropertyId::kStrokeDashoffset:
    case CssPropertyId::kStrokeWidth:
    case CssPropertyId::kTextDecorationThickness:
    case CssPropertyId::kTextUnderlineOffset:
    case CssPropertyId::kTop:
    case CssPropertyId::kVerticalAlign:
    case CssPropertyId::kWebkitBorderHorizontalSpacing:
    case CssPropertyId::kWebkitBorderVerticalSpacing:
    case CssPropertyId::kWebkitPerspectiveOriginX:
    case CssPropertyId::kWebkitPerspectiveOriginY:
    case CssPropertyId::kWebkitTransformOriginX:
    case CssPropertyId::kWebkitTransformOriginY:
    case CssPropertyId::kWebkitTransformOriginZ:
    case CssPropertyId::kWidth:
    case CssPropertyId::kWordSpacing:
    case CssPropertyId::kX:
    case CssPropertyId::kY:
      return kLengthTypes;
    case CssPropertyId::kLineHeight:
    case CssPropertyId::kTabSize:
      return kLengthOrNumberTypes;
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
