// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/css/properties/longhands/longhands_custom.cc

#include "mitto/css/css_initial_value.h"

#include "mitto/css/css_border_image_slice_value.h"
#include "mitto/css/css_identifier_value.h"
#include "mitto/css/css_primitive_value.h"
#include "mitto/css/css_quad_value.h"
#include "mitto/css/css_repeat_style_value.h"
#include "mitto/css/css_token.h"
#include "mitto/css/css_value_id.h"
#include "mitto/css/css_value_pair.h"
#include "mitto/css/css_wide_keyword_value.h"

namespace mitto {

namespace {

scoped_refptr<const CssValue> Keyword(CssValueId id) {
  return base::MakeRefCounted<CssIdentifierValue>(id);
}

scoped_refptr<const CssQuadValue> AllSides(double value, CssUnit unit) {
  return base::MakeRefCounted<CssQuadValue>(
      CssNumericLiteralValue::Create(value, unit),
      CssQuadValue::TypeForSerialization::kSerializeAsQuad);
}

}  // namespace

scoped_refptr<const CssValue> InitialCssValue(CssPropertyId longhand) {
  switch (longhand) {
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
