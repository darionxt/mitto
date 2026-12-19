// Copyright 2017 The Chromium Authors
// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/css/properties/computed_style_utils.cc
// Upstream: third_party/blink/renderer/core/css/properties/shorthands/shorthands_custom.cc

#include "mitto/style/computed_value_layout.h"

#include <utility>

#include "base/memory/ref_counted.h"
#include "mitto/css/computed_style_keywords.h"
#include "mitto/css/css_identifier_value.h"
#include "mitto/css/css_property_id.h"
#include "mitto/css/css_value_id.h"
#include "mitto/css/css_value_list.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/computed_value_conversion.h"

namespace mitto {

namespace {

using computed_value_conversion::AutoValue;
using computed_value_conversion::KeywordValue;
using computed_value_conversion::SpaceSeparated;

using Values = CssValueList::Values;

bool IsKeyword(const CssValue& value, CssValueId keyword) {
  const auto* const identifier = DynamicTo<CssIdentifierValue>(&value);
  return identifier && identifier->value_id() == keyword;
}

scoped_refptr<const CssValue> SlashSeparated(Values values) {
  return base::MakeRefCounted<CssValueList>(CssValueList::Separator::kSlash,
                                            std::move(values));
}

}  // namespace

namespace computed_value_functions {

scoped_refptr<const CssValue> ValueOfColumnsShorthand(
    const ComputedStyle& style,
    CssValuePhase phase) {
  Values values;
  for (const CssPropertyId longhand :
       {CssPropertyId::kColumnWidth, CssPropertyId::kColumnCount}) {
    scoped_refptr<const CssValue> value = ComputedValue(longhand, style, phase);
    if (!IsKeyword(*value, CssValueId::kAuto)) {
      values.push_back(std::move(value));
    }
  }
  scoped_refptr<const CssValue> columns =
      values.empty()       ? AutoValue()
      : values.size() == 1 ? std::move(values[0])
                           : SpaceSeparated(std::move(values));
  scoped_refptr<const CssValue> height =
      ComputedValue(CssPropertyId::kColumnHeight, style, phase);
  if (IsKeyword(*height, CssValueId::kAuto)) {
    return columns;
  }
  return SlashSeparated({std::move(columns), std::move(height)});
}

scoped_refptr<const CssValue> ValueOfPageBreak(EBreakBetween value) {
  switch (value) {
    case EBreakBetween::kAvoidColumn:
    case EBreakBetween::kAvoidPage:
    case EBreakBetween::kColumn:
    case EBreakBetween::kRecto:
    case EBreakBetween::kVerso:
      return nullptr;
    case EBreakBetween::kPage:
      return KeywordValue(CssValueId::kAlways);
    default:
      return KeywordValue(ToKeyword(value));
  }
}

scoped_refptr<const CssValue> ValueOfPageBreak(EBreakInside value) {
  switch (value) {
    case EBreakInside::kAvoidColumn:
      return nullptr;
    case EBreakInside::kAvoidPage:
      return KeywordValue(CssValueId::kAvoid);
    default:
      return KeywordValue(ToKeyword(value));
  }
}

scoped_refptr<const CssValue> ValueOfWebkitColumnBreak(EBreakBetween value) {
  switch (value) {
    case EBreakBetween::kAvoidPage:
    case EBreakBetween::kLeft:
    case EBreakBetween::kPage:
    case EBreakBetween::kRecto:
    case EBreakBetween::kRight:
    case EBreakBetween::kVerso:
      return nullptr;
    case EBreakBetween::kColumn:
      return KeywordValue(CssValueId::kAlways);
    case EBreakBetween::kAvoidColumn:
      return KeywordValue(CssValueId::kAvoid);
    default:
      return KeywordValue(ToKeyword(value));
  }
}

scoped_refptr<const CssValue> ValueOfWebkitColumnBreak(EBreakInside value) {
  switch (value) {
    case EBreakInside::kAvoidPage:
      return nullptr;
    case EBreakInside::kAvoidColumn:
      return KeywordValue(CssValueId::kAvoid);
    default:
      return KeywordValue(ToKeyword(value));
  }
}

}  // namespace computed_value_functions

}  // namespace mitto
