// Copyright 2015 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/style/interpolation/length_property_functions.h"

#include "mitto/style/computed_style.h"
#include "mitto/style/computed_style_constants.h"

namespace mitto {

bool IsZoomedLength(CssPropertyId property_id) {
  return property_id != CssPropertyId::kStrokeWidth;
}

Length::ValueRange LengthRangeOf(CssPropertyId property_id) {
  switch (property_id) {
    case CssPropertyId::kBorderBottomWidth:
    case CssPropertyId::kBorderLeftWidth:
    case CssPropertyId::kBorderRightWidth:
    case CssPropertyId::kBorderTopWidth:
    case CssPropertyId::kColumnGap:
    case CssPropertyId::kColumnHeight:
    case CssPropertyId::kColumnWidth:
    case CssPropertyId::kFlexBasis:
    case CssPropertyId::kHeight:
    case CssPropertyId::kLineHeight:
    case CssPropertyId::kMaxHeight:
    case CssPropertyId::kMaxWidth:
    case CssPropertyId::kMinHeight:
    case CssPropertyId::kMinWidth:
    case CssPropertyId::kOutlineWidth:
    case CssPropertyId::kPaddingBottom:
    case CssPropertyId::kPaddingLeft:
    case CssPropertyId::kPaddingRight:
    case CssPropertyId::kPaddingTop:
    case CssPropertyId::kPathLength:
    case CssPropertyId::kPerspective:
    case CssPropertyId::kR:
    case CssPropertyId::kRowGap:
    case CssPropertyId::kRx:
    case CssPropertyId::kRy:
    case CssPropertyId::kShapeMargin:
    case CssPropertyId::kStrokeWidth:
    case CssPropertyId::kTabSize:
    case CssPropertyId::kWebkitBorderHorizontalSpacing:
    case CssPropertyId::kWebkitBorderVerticalSpacing:
    case CssPropertyId::kWidth:
      return Length::ValueRange::kNonNegative;
    default:
      return Length::ValueRange::kAll;
  }
}

bool IsInterpolableSizeKeyword(CssPropertyId property_id, CssValueId keyword) {
  switch (property_id) {
    case CssPropertyId::kFlexBasis:
    case CssPropertyId::kHeight:
    case CssPropertyId::kMaxHeight:
    case CssPropertyId::kMaxWidth:
    case CssPropertyId::kMinHeight:
    case CssPropertyId::kMinWidth:
    case CssPropertyId::kWidth:
      break;
    default:
      return false;
  }
  switch (keyword) {
    case CssValueId::kContent:
      return property_id == CssPropertyId::kFlexBasis;
    case CssValueId::kAuto:
      return property_id != CssPropertyId::kMaxHeight &&
             property_id != CssPropertyId::kMaxWidth;
    case CssValueId::kFitContent:
    case CssValueId::kMaxContent:
    case CssValueId::kMinContent:
    case CssValueId::kStretch:
      return true;
    case CssValueId::kWebkitFillAvailable:
    case CssValueId::kWebkitFitContent:
    case CssValueId::kWebkitMaxContent:
    case CssValueId::kWebkitMinContent:
      return property_id != CssPropertyId::kFlexBasis;
    default:
      return false;
  }
}

std::optional<double> GetPixelsOfKeyword(CssPropertyId property_id,
                                         CssValueId keyword) {
  switch (property_id) {
    case CssPropertyId::kBaselineShift:
      return keyword == CssValueId::kBaseline ? std::optional<double>(0)
                                              : std::nullopt;
    case CssPropertyId::kLetterSpacing:
    case CssPropertyId::kWordSpacing:
      return keyword == CssValueId::kNormal ? std::optional<double>(0)
                                            : std::nullopt;
    case CssPropertyId::kBorderBottomWidth:
    case CssPropertyId::kBorderLeftWidth:
    case CssPropertyId::kBorderRightWidth:
    case CssPropertyId::kBorderTopWidth:
    case CssPropertyId::kColumnRuleWidth:
    case CssPropertyId::kOutlineWidth:
    case CssPropertyId::kRowRuleWidth:
      switch (keyword) {
        case CssValueId::kThin:
          return 1;
        case CssValueId::kMedium:
          return 3;
        case CssValueId::kThick:
          return 5;
        default:
          return std::nullopt;
      }
    default:
      return std::nullopt;
  }
}

std::optional<Length> GetLengthOf(CssPropertyId property_id,
                                  const ComputedStyle& style) {
  switch (property_id) {
    case CssPropertyId::kBaselineShift:
      return style.BaselineShiftType() == EBaselineShiftType::kLength
                 ? std::optional<Length>(style.BaselineShift())
                 : std::nullopt;
    case CssPropertyId::kBorderBottomWidth:
      return Length::Fixed(style.SpecifiedBorderBottomWidth());
    case CssPropertyId::kBorderLeftWidth:
      return Length::Fixed(style.SpecifiedBorderLeftWidth());
    case CssPropertyId::kBorderRightWidth:
      return Length::Fixed(style.SpecifiedBorderRightWidth());
    case CssPropertyId::kBorderTopWidth:
      return Length::Fixed(style.SpecifiedBorderTopWidth());
    case CssPropertyId::kBottom:
      return style.Bottom();
    case CssPropertyId::kColumnGap:
      return style.ColumnGap();
    case CssPropertyId::kColumnHeight:
      return !style.HasAutoColumnHeight()
                 ? std::optional<Length>(Length::Fixed(style.ColumnHeight()))
                 : std::nullopt;
    case CssPropertyId::kColumnRuleInsetCapEnd:
      return style.ColumnRuleInsetCapEnd();
    case CssPropertyId::kColumnRuleInsetCapStart:
      return style.ColumnRuleInsetCapStart();
    case CssPropertyId::kColumnRuleInsetJunctionEnd:
      return style.ColumnRuleInsetJunctionEnd();
    case CssPropertyId::kColumnRuleInsetJunctionStart:
      return style.ColumnRuleInsetJunctionStart();
    case CssPropertyId::kColumnWidth:
      return !style.HasAutoColumnWidth()
                 ? std::optional<Length>(Length::Fixed(style.ColumnWidth()))
                 : std::nullopt;
    case CssPropertyId::kCx:
      return style.Cx();
    case CssPropertyId::kCy:
      return style.Cy();
    case CssPropertyId::kFlexBasis:
      return style.FlexBasis();
    case CssPropertyId::kHeight:
      return style.Height();
    case CssPropertyId::kLeft:
      return style.Left();
    case CssPropertyId::kLetterSpacing:
      return style.GetFontDescription().letter_spacing;
    case CssPropertyId::kLineHeight:
      // A number is a percentage there.
      return !style.LineHeight().HasPercent()
                 ? std::optional<Length>(style.LineHeight())
                 : std::nullopt;
    case CssPropertyId::kMarginBottom:
      return style.MarginBottom();
    case CssPropertyId::kMarginLeft:
      return style.MarginLeft();
    case CssPropertyId::kMarginRight:
      return style.MarginRight();
    case CssPropertyId::kMarginTop:
      return style.MarginTop();
    case CssPropertyId::kMaxHeight:
      return style.MaxHeight();
    case CssPropertyId::kMaxWidth:
      return style.MaxWidth();
    case CssPropertyId::kMinHeight:
      return style.MinHeight();
    case CssPropertyId::kMinWidth:
      return style.MinWidth();
    case CssPropertyId::kOffsetDistance:
      return style.OffsetDistance();
    case CssPropertyId::kOutlineOffset:
      return Length::Fixed(style.OutlineOffset());
    case CssPropertyId::kOutlineWidth:
      return Length::Fixed(style.OutlineWidth());
    case CssPropertyId::kPaddingBottom:
      return style.PaddingBottom();
    case CssPropertyId::kPaddingLeft:
      return style.PaddingLeft();
    case CssPropertyId::kPaddingRight:
      return style.PaddingRight();
    case CssPropertyId::kPaddingTop:
      return style.PaddingTop();
    case CssPropertyId::kPathLength:
      return style.PathLength();
    case CssPropertyId::kPerspective:
      return style.HasPerspective()
                 ? std::optional<Length>(Length::Fixed(style.Perspective()))
                 : std::nullopt;
    case CssPropertyId::kR:
      return style.R();
    case CssPropertyId::kRight:
      return style.Right();
    case CssPropertyId::kRowGap:
      return style.RowGap();
    case CssPropertyId::kRowRuleInsetCapEnd:
      return style.RowRuleInsetCapEnd();
    case CssPropertyId::kRowRuleInsetCapStart:
      return style.RowRuleInsetCapStart();
    case CssPropertyId::kRowRuleInsetJunctionEnd:
      return style.RowRuleInsetJunctionEnd();
    case CssPropertyId::kRowRuleInsetJunctionStart:
      return style.RowRuleInsetJunctionStart();
    case CssPropertyId::kRx:
      return style.Rx();
    case CssPropertyId::kRy:
      return style.Ry();
    case CssPropertyId::kShapeMargin:
      return style.ShapeMargin();
    case CssPropertyId::kStrokeDashoffset:
      return style.StrokeDashOffset();
    case CssPropertyId::kStrokeWidth:
      return style.StrokeWidth();
    case CssPropertyId::kTabSize:
      return !style.GetTabSize().IsSpaces()
                 ? std::optional<Length>(
                       Length::Fixed(style.GetTabSize().value))
                 : std::nullopt;
    case CssPropertyId::kTextDecorationThickness:
      return !style.GetTextDecorationThickness().IsFromFont()
                 ? std::optional<Length>(
                       style.GetTextDecorationThickness().Thickness())
                 : std::nullopt;
    case CssPropertyId::kTextUnderlineOffset:
      return style.TextUnderlineOffset();
    case CssPropertyId::kTop:
      return style.Top();
    case CssPropertyId::kVerticalAlign:
      return style.VerticalAlign() == EVerticalAlign::kLength
                 ? std::optional<Length>(style.GetVerticalAlignLength())
                 : std::nullopt;
    case CssPropertyId::kWebkitBorderHorizontalSpacing:
      return Length::Fixed(style.HorizontalBorderSpacing());
    case CssPropertyId::kWebkitBorderVerticalSpacing:
      return Length::Fixed(style.VerticalBorderSpacing());
    case CssPropertyId::kWebkitPerspectiveOriginX:
      return style.PerspectiveOrigin().X();
    case CssPropertyId::kWebkitPerspectiveOriginY:
      return style.PerspectiveOrigin().Y();
    case CssPropertyId::kWebkitTransformOriginX:
      return style.GetTransformOrigin().x;
    case CssPropertyId::kWebkitTransformOriginY:
      return style.GetTransformOrigin().y;
    case CssPropertyId::kWebkitTransformOriginZ:
      return Length::Fixed(style.GetTransformOrigin().z);
    case CssPropertyId::kWidth:
      return style.Width();
    case CssPropertyId::kWordSpacing:
      return style.GetFontDescription().word_spacing;
    case CssPropertyId::kX:
      return style.X();
    case CssPropertyId::kY:
      return style.Y();
    default:
      return std::nullopt;
  }
}

}  // namespace mitto
