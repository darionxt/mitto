// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/dom/animation/css_transition_data.h"

#include "base/memory/scoped_refptr.h"
#include "mitto/css/css_custom_ident_value.h"
#include "mitto/css/css_identifier_value.h"
#include "mitto/css/css_value.h"
#include "mitto/css/css_value_id.h"
#include "mitto/css/css_variable_parser.h"
#include "mitto/dom/animation/animation_time_delta.h"

namespace mitto {

CssTransitionData::CssTransitionData(const StyleAnimationData* data)
    : CssTimingData(data) {}

CssTransitionData::CssTransitionData(const CssTransitionData&) = default;

CssTransitionData& CssTransitionData::operator=(const CssTransitionData&) =
    default;

CssTransitionData::~CssTransitionData() = default;

size_t CssTransitionData::Count() const {
  return CountOf(Part::kProperty);
}

std::optional<CssPropertyName> CssTransitionData::Property(size_t index) const {
  const scoped_refptr<const CssValue> value = Item(Part::kProperty, index);
  const auto* const ident = DynamicTo<CssCustomIdentValue>(value.get());
  if (!ident) {
    return std::nullopt;
  }
  if (ident->IsKnownPropertyId()) {
    return CssPropertyName(ResolveCssPropertyId(ident->ValueAsPropertyId()));
  }
  return CssVariableParser::IsValidVariableName(ident->Value())
             ? std::optional(CssPropertyName(ident->Value()))
             : std::nullopt;
}

bool CssTransitionData::AllowsDiscrete(size_t index) const {
  const scoped_refptr<const CssValue> value = Item(Part::kBehavior, index);
  const auto* const keyword = DynamicTo<CssIdentifierValue>(value.get());
  return keyword && keyword->value_id() == CssValueId::kAllowDiscrete;
}

Timing CssTransitionData::ConvertToTiming(size_t index) const {
  Timing timing;
  timing.start_delay = TimeAt(Part::kDelayStart, index);
  timing.iteration_duration = TimeAt(Part::kTransitionDuration, index);
  timing.timing_function = Easing(index);
  // A delay needs that.
  timing.fill_mode = Timing::FillMode::kBackwards;
  timing.AssertValid();
  return timing;
}

bool CssTransitionData::CanStart() const {
  for (size_t i = 0; i < Count(); ++i) {
    if (Property(i) &&
        TimeAt(Part::kDelayStart, i) + TimeAt(Part::kTransitionDuration, i) >
            AnimationTimeDelta()) {
      return true;
    }
  }
  return false;
}

}  // namespace mitto
