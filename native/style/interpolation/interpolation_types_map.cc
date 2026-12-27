// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/style/interpolation/interpolation_types_map.h"

#include "mitto/style/interpolation/css_border_shape_interpolation_type.h"
#include "mitto/style/interpolation/css_color_interpolation_type.h"
#include "mitto/style/interpolation/css_default_interpolation_type.h"
#include "mitto/style/interpolation/css_filter_list_interpolation_type.h"
#include "mitto/style/interpolation/css_gap_color_list_interpolation_type.h"
#include "mitto/style/interpolation/css_gap_length_list_interpolation_type.h"
#include "mitto/style/interpolation/css_grid_template_property_interpolation_type.h"
#include "mitto/style/interpolation/css_keyword_interpolation_type.h"
#include "mitto/style/interpolation/css_length_interpolation_type.h"
#include "mitto/style/interpolation/css_length_list_interpolation_type.h"
#include "mitto/style/interpolation/css_length_or_keyword_list_interpolation_type.h"
#include "mitto/style/interpolation/css_number_interpolation_type.h"
#include "mitto/style/interpolation/css_offset_rotate_interpolation_type.h"
#include "mitto/style/interpolation/css_path_interpolation_type.h"
#include "mitto/style/interpolation/css_ray_interpolation_type.h"
#include "mitto/style/interpolation/css_rotate_interpolation_type.h"
#include "mitto/style/interpolation/css_scale_interpolation_type.h"
#include "mitto/style/interpolation/css_shadow_list_interpolation_type.h"
#include "mitto/style/interpolation/css_shape_interpolation_type.h"
#include "mitto/style/interpolation/css_superellipse_interpolation_type.h"
#include "mitto/style/interpolation/css_transform_interpolation_type.h"
#include "mitto/style/interpolation/css_translate_interpolation_type.h"

namespace mitto {

namespace {

constexpr CssShapeInterpolationType kBasicShape(
    CssShapeInterpolationType::Shapes::kBasic);
constexpr CssBorderShapeInterpolationType kBorderShape;
constexpr CssColorInterpolationType kColor;
constexpr CssKeywordInterpolationType kContentVisibility(
    CssPropertyId::kContentVisibility);
constexpr CssLengthListInterpolationType kDashes(/*is_additive=*/false);
constexpr CssDefaultInterpolationType kDefault;
constexpr CssKeywordInterpolationType kDisplay(CssPropertyId::kDisplay);
constexpr CssFilterListInterpolationType kFilterList;
constexpr CssGapColorListInterpolationType kGapColorList;
constexpr CssGapLengthListInterpolationType kGapLengthList;
constexpr CssGridTemplatePropertyInterpolationType kGridTemplate;
constexpr CssLengthInterpolationType kLength;
constexpr CssLengthListInterpolationType kLengthList(/*is_additive=*/true);
constexpr CssLengthOrKeywordListInterpolationType kLengthOrKeywordList;
constexpr CssNumberInterpolationType kNumber;
constexpr CssOffsetRotateInterpolationType kOffsetRotate;
constexpr CssKeywordInterpolationType kOverlay(CssPropertyId::kOverlay);
constexpr CssPathInterpolationType kPath;
constexpr CssRayInterpolationType kRay;
constexpr CssRotateInterpolationType kRotate;
constexpr CssScaleInterpolationType kScale;
constexpr CssShadowListInterpolationType kShadowList;
constexpr CssShapeInterpolationType kShapeCommands(
    CssShapeInterpolationType::Shapes::kCommands);
constexpr CssSuperellipseInterpolationType kSuperellipse;
constexpr CssTransformInterpolationType kTransform;
constexpr CssTranslateInterpolationType kTranslate;
constexpr CssKeywordInterpolationType kVisibility(CssPropertyId::kVisibility);

constexpr const InterpolationType* kBasicShapeTypes[] = {&kBasicShape,
                                                         &kDefault};
constexpr const InterpolationType* kBorderShapeTypes[] = {&kBorderShape,
                                                          &kDefault};
constexpr const InterpolationType* kColorTypes[] = {&kColor, &kDefault};
constexpr const InterpolationType* kContentVisibilityTypes[] = {
    &kContentVisibility, &kDefault};
constexpr const InterpolationType* kDashesTypes[] = {&kDashes, &kDefault};
constexpr const InterpolationType* kDefaultTypes[] = {&kDefault};
constexpr const InterpolationType* kDisplayTypes[] = {&kDisplay, &kDefault};
constexpr const InterpolationType* kFilterListTypes[] = {&kFilterList,
                                                         &kDefault};
constexpr const InterpolationType* kGapColorListTypes[] = {&kGapColorList,
                                                           &kDefault};
constexpr const InterpolationType* kGapLengthListTypes[] = {&kGapLengthList,
                                                            &kDefault};
constexpr const InterpolationType* kGridTemplateTypes[] = {&kGridTemplate,
                                                           &kDefault};
constexpr const InterpolationType* kLengthListTypes[] = {&kLengthList,
                                                         &kDefault};
constexpr const InterpolationType* kLengthOrKeywordListTypes[] = {
    &kLengthOrKeywordList, &kDefault};
constexpr const InterpolationType* kLengthTypes[] = {&kLength, &kDefault};
constexpr const InterpolationType* kLengthOrNumberTypes[] = {&kLength, &kNumber,
                                                             &kDefault};
constexpr const InterpolationType* kNumberTypes[] = {&kNumber, &kDefault};
constexpr const InterpolationType* kOffsetPathTypes[] = {
    &kBasicShape, &kRay, &kPath, &kShapeCommands, &kDefault};
constexpr const InterpolationType* kOffsetRotateTypes[] = {&kOffsetRotate,
                                                           &kDefault};
constexpr const InterpolationType* kOverlayTypes[] = {&kOverlay, &kDefault};
constexpr const InterpolationType* kPathTypes[] = {&kPath, &kDefault};
constexpr const InterpolationType* kRotateTypes[] = {&kRotate, &kDefault};
constexpr const InterpolationType* kScaleTypes[] = {&kScale, &kDefault};
constexpr const InterpolationType* kShadowListTypes[] = {&kShadowList,
                                                         &kDefault};
constexpr const InterpolationType* kShapeTypes[] = {&kBasicShape, &kPath,
                                                    &kShapeCommands, &kDefault};
constexpr const InterpolationType* kSuperellipseTypes[] = {&kSuperellipse,
                                                           &kDefault};
constexpr const InterpolationType* kTransformTypes[] = {&kTransform, &kDefault};
constexpr const InterpolationType* kTranslateTypes[] = {&kTranslate, &kDefault};
constexpr const InterpolationType* kVisibilityTypes[] = {&kVisibility,
                                                         &kDefault};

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
    case CssPropertyId::kFill:
    case CssPropertyId::kFloodColor:
    case CssPropertyId::kLightingColor:
    case CssPropertyId::kOutlineColor:
    case CssPropertyId::kStopColor:
    case CssPropertyId::kStroke:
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
    case CssPropertyId::kZoom:
      return kNumberTypes;
    case CssPropertyId::kBackgroundPositionX:
    case CssPropertyId::kBackgroundPositionY:
    case CssPropertyId::kBorderBottomLeftRadius:
    case CssPropertyId::kBorderBottomRightRadius:
    case CssPropertyId::kBorderTopLeftRadius:
    case CssPropertyId::kBorderTopRightRadius:
    case CssPropertyId::kObjectPosition:
    case CssPropertyId::kOffsetAnchor:
    case CssPropertyId::kOffsetPosition:
    case CssPropertyId::kPerspectiveOrigin:
    case CssPropertyId::kTransformOrigin:
    case CssPropertyId::kWebkitMaskPositionX:
    case CssPropertyId::kWebkitMaskPositionY:
      return kLengthListTypes;
    case CssPropertyId::kObjectViewBox:
      return kBasicShapeTypes;
    case CssPropertyId::kBorderShape:
      return kBorderShapeTypes;
    case CssPropertyId::kStrokeDasharray:
      return kDashesTypes;
    case CssPropertyId::kBackdropFilter:
    case CssPropertyId::kFilter:
      return kFilterListTypes;
    case CssPropertyId::kColumnRuleColor:
    case CssPropertyId::kRowRuleColor:
      return kGapColorListTypes;
    case CssPropertyId::kColumnRuleWidth:
    case CssPropertyId::kRowRuleWidth:
      return kGapLengthListTypes;
    case CssPropertyId::kGridTemplateColumns:
    case CssPropertyId::kGridTemplateRows:
      return kGridTemplateTypes;
    case CssPropertyId::kBackgroundSize:
    case CssPropertyId::kClip:
    case CssPropertyId::kMaskSize:
      return kLengthOrKeywordListTypes;
    case CssPropertyId::kOffsetPath:
      return kOffsetPathTypes;
    case CssPropertyId::kOffsetRotate:
      return kOffsetRotateTypes;
    case CssPropertyId::kD:
      return kPathTypes;
    case CssPropertyId::kRotate:
      return kRotateTypes;
    case CssPropertyId::kScale:
      return kScaleTypes;
    case CssPropertyId::kBoxShadow:
    case CssPropertyId::kTextShadow:
      return kShadowListTypes;
    case CssPropertyId::kClipPath:
    case CssPropertyId::kShapeOutside:
      return kShapeTypes;
    case CssPropertyId::kCornerBottomLeftShape:
    case CssPropertyId::kCornerBottomRightShape:
    case CssPropertyId::kCornerTopLeftShape:
    case CssPropertyId::kCornerTopRightShape:
      return kSuperellipseTypes;
    case CssPropertyId::kTransform:
      return kTransformTypes;
    case CssPropertyId::kTranslate:
      return kTranslateTypes;
    case CssPropertyId::kContentVisibility:
      return kContentVisibilityTypes;
    case CssPropertyId::kDisplay:
      return kDisplayTypes;
    case CssPropertyId::kOverlay:
      return kOverlayTypes;
    case CssPropertyId::kVisibility:
      return kVisibilityTypes;
    default:
      return kDefaultTypes;
  }
}

}  // namespace mitto
