// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Which values the Typed OM takes for each property. The tables are from
// css_properties.json5, which the style generator reads.
//
// Upstream: third_party/blink/renderer/core/css/cssom/cssom_types.h
// Upstream: third_party/blink/renderer/core/css/cssom/cssom_keywords.h

#ifndef MITTO_CSS_CSS_TYPED_OM_H_
#define MITTO_CSS_CSS_TYPED_OM_H_

#include "base/containers/enum_set.h"
#include "base/containers/span.h"
#include "mitto/css/css_property_id.h"
#include "mitto/css/css_value_id.h"

namespace mitto {

// A type of values, by its name in css_properties.json5.
enum class CssTypedOmType {
  kAngle,
  kFlex,
  kImage,
  kKeyword,
  kLength,
  kNumber,
  kPercentage,
  kPosition,
  kTime,
  kTransform,
  kMinValue = kAngle,
  kMaxValue = kTransform,
};

using CssTypedOmTypes = base::EnumSet<CssTypedOmType,
                                      CssTypedOmType::kMinValue,
                                      CssTypedOmType::kMaxValue>;

// The types of a longhand, none for one whose values the Typed OM has only as
// a CSSStyleValue of their text.
CssTypedOmTypes TypedOmTypesOf(CssPropertyId property_id);

// The keywords of a longhand, none for one that takes an identifier of any
// name or no CSSKeywordValue.
base::span<const CssValueId> TypedOmKeywordsOf(CssPropertyId property_id);

// Whether the property takes an identifier of any name, which its parser then
// looks at.
bool TakesCustomIdentInTypedOm(CssPropertyId property_id);

}  // namespace mitto

#endif  // MITTO_CSS_CSS_TYPED_OM_H_
