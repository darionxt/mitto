// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/css/properties/longhands/longhands_custom.cc

#include "mitto/css/css_initial_value.h"

#include <utility>

#include "mitto/css/css_border_image_slice_value.h"
#include "mitto/css/css_identifier_value.h"
#include "mitto/css/css_primitive_value.h"
#include "mitto/css/css_quad_value.h"
#include "mitto/css/css_repeat_style_value.h"
#include "mitto/css/css_token.h"
#include "mitto/css/css_value_id.h"
#include "mitto/css/css_value_list.h"
#include "mitto/css/css_value_pair.h"
#include "mitto/css/css_wide_keyword_value.h"

namespace mitto {

namespace {

scoped_refptr<const CssValue> Keyword(CssValueId id) {
  return base::MakeRefCounted<CssIdentifierValue>(id);
}

scoped_refptr<const CssValue> CommaList(scoped_refptr<const CssValue> value) {
  return base::MakeRefCounted<CssValueList>(
      CssValueList::Separator::kComma, CssValueList::Values{std::move(value)});
}

scoped_refptr<const CssQuadValue> AllSides(double value, CssUnit unit) {
  return base::MakeRefCounted<CssQuadValue>(
      CssNumericLiteralValue::Create(value, unit),
      CssQuadValue::TypeForSerialization::kSerializeAsQuad);
}

}  // namespace

scoped_refptr<const CssValue> InitialCssValue(CssPropertyId longhand) {
  switch (longhand) {
    case CssPropertyId::kAnimationComposition:
      return CommaList(Keyword(CssValueId::kReplace));
    case CssPropertyId::kAnimationDelay:
    case CssPropertyId::kTransitionDelay:
    case CssPropertyId::kTransitionDuration:
      return CssNumericLiteralValue::Create(0, CssUnit::kSeconds);
    case CssPropertyId::kAnimationDirection:
    case CssPropertyId::kAnimationRangeEnd:
    case CssPropertyId::kAnimationRangeStart:
    case CssPropertyId::kPositionTryOrder:
    case CssPropertyId::kTimelineTriggerActivationRangeEnd:
    case CssPropertyId::kTimelineTriggerActivationRangeStart:
    case CssPropertyId::kTransitionBehavior:
      return Keyword(CssValueId::kNormal);
    case CssPropertyId::kAnimationDuration:
    case CssPropertyId::kAnimationTimeline:
    case CssPropertyId::kGridAutoColumns:
    case CssPropertyId::kGridAutoRows:
    case CssPropertyId::kTimelineTriggerActiveRangeEnd:
    case CssPropertyId::kTimelineTriggerActiveRangeStart:
    case CssPropertyId::kTimelineTriggerSource:
      return Keyword(CssValueId::kAuto);
    case CssPropertyId::kAnimationFillMode:
    case CssPropertyId::kAnimationName:
    case CssPropertyId::kAnimationTrigger:
    case CssPropertyId::kGridTemplateAreas:
    case CssPropertyId::kTimelineTriggerName:
      return Keyword(CssValueId::kNone);
    case CssPropertyId::kAnimationIterationCount:
      return CssNumericLiteralValue::Create(1, CssUnit::kNumber);
    case CssPropertyId::kAnimationPlayState:
      return Keyword(CssValueId::kRunning);
    case CssPropertyId::kAnimationTimingFunction:
    case CssPropertyId::kTransitionTimingFunction:
      return Keyword(CssValueId::kEase);
    case CssPropertyId::kFlexDirection:
    case CssPropertyId::kGridAutoFlow:
      return Keyword(CssValueId::kRow);
    case CssPropertyId::kFlexWrap:
      return Keyword(CssValueId::kNowrap);
    case CssPropertyId::kScrollTimelineAxis:
    case CssPropertyId::kViewTimelineAxis:
      return CommaList(Keyword(CssValueId::kBlock));
    case CssPropertyId::kScrollTimelineName:
    case CssPropertyId::kViewTimelineName:
      return CommaList(Keyword(CssValueId::kNone));
    case CssPropertyId::kTransitionProperty:
      return Keyword(CssValueId::kAll);
    case CssPropertyId::kViewTimelineInset:
      return CommaList(base::MakeRefCounted<CssValuePair>(
          Keyword(CssValueId::kAuto), Keyword(CssValueId::kAuto),
          CssValuePair::IdenticalValuesPolicy::kDropIdenticalValues));

    case CssPropertyId::kBorderBottomColor:
    case CssPropertyId::kBorderLeftColor:
    case CssPropertyId::kBorderRightColor:
    case CssPropertyId::kBorderTopColor:
      return Keyword(CssValueId::kCurrentcolor);
    case CssPropertyId::kBorderBottomStyle:
    case CssPropertyId::kBorderLeftStyle:
    case CssPropertyId::kBorderRightStyle:
    case CssPropertyId::kBorderTopStyle:
      return Keyword(CssValueId::kNone);
    case CssPropertyId::kBorderBottomWidth:
    case CssPropertyId::kBorderLeftWidth:
    case CssPropertyId::kBorderRightWidth:
    case CssPropertyId::kBorderTopWidth:
      return Keyword(CssValueId::kMedium);
    case CssPropertyId::kBorderImageOutset:
      return AllSides(0, CssUnit::kInteger);
    case CssPropertyId::kBorderImageRepeat:
      return base::MakeRefCounted<CssValuePair>(
          Keyword(CssValueId::kStretch), Keyword(CssValueId::kStretch),
          CssValuePair::IdenticalValuesPolicy::kDropIdenticalValues);
    case CssPropertyId::kBorderImageSlice:
      return base::MakeRefCounted<CssBorderImageSliceValue>(
          AllSides(100, CssUnit::kPercentage), /*fill=*/false);
    case CssPropertyId::kBorderImageSource:
      return Keyword(CssValueId::kNone);
    case CssPropertyId::kBorderImageWidth:
      return AllSides(1, CssUnit::kInteger);
    case CssPropertyId::kMaskClip:
    case CssPropertyId::kMaskOrigin:
      return Keyword(CssValueId::kBorderBox);
    case CssPropertyId::kMaskComposite:
      return Keyword(CssValueId::kAdd);
    case CssPropertyId::kMaskMode:
      return Keyword(CssValueId::kMatchSource);
    case CssPropertyId::kMaskRepeat:
      return base::MakeRefCounted<CssRepeatStyleValue>(CssValueId::kRepeat);
    case CssPropertyId::kMaskSize:
      return Keyword(CssValueId::kAuto);
    case CssPropertyId::kWebkitMaskPositionX:
    case CssPropertyId::kWebkitMaskPositionY:
      return CssNumericLiteralValue::Create(0, CssUnit::kPercentage);
    default:
      return base::MakeRefCounted<CssWideKeywordValue>(CssValueId::kInitial);
  }
}

}  // namespace mitto
