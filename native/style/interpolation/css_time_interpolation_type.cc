// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
//           (C) 2001 Peter Kelly (pmk@post.com)
//           (C) 2001 Dirk Mueller (mueller@kde.org)
// Copyright (C) 2003-2011, 2013, 2014 Apple Inc. All rights reserved.
//
// This library is free software; you can redistribute it and/or
// modify it under the terms of the GNU Library General Public
// License as published by the Free Software Foundation; either
// version 2 of the License, or (at your option) any later version.
//
// This library is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
// Library General Public License for more details.
//
// You should have received a copy of the GNU Library General Public License
// along with this library; see the file COPYING.LIB.  If not, write to
// the Free Software Foundation, Inc., 51 Franklin Street, Fifth Floor,
// Boston, MA 02110-1301, USA.
//
// Upstream: third_party/blink/renderer/core/animation/css_time_interpolation_type.cc
// Upstream: third_party/blink/renderer/core/dom/element.h

#include "mitto/style/interpolation/css_time_interpolation_type.h"

#include <algorithm>
#include <memory>
#include <optional>

#include "base/check_op.h"
#include "mitto/css/css_primitive_value.h"
#include "mitto/css/css_property_id.h"
#include "mitto/css/css_token.h"
#include "mitto/css/css_value.h"
#include "mitto/css/css_value_clamping.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/css_length_conversion.h"
#include "mitto/style/css_to_length_conversion_data.h"
#include "mitto/style/interpolation/interpolable_value.h"
#include "mitto/style/interpolation/interpolation_environment.h"
#include "mitto/style/interpolation/interpolation_value.h"
#include "mitto/style/style_resolver_state.h"

namespace mitto {

namespace {

InterpolationValue ValueOf(double number) {
  return InterpolationValue(std::make_unique<InterpolableNumber>(number));
}

}  // namespace

InterpolationValue CssTimeInterpolationType::MaybeConvertNeutral(
    const InterpolationValue& underlying) const {
  return ValueOf(0);
}

InterpolationValue CssTimeInterpolationType::MaybeConvertStyle(
    const ComputedStyle& style,
    const InterpolationEnvironment& environment) const {
  // What `normal` stands for, in seconds as in the style.
  constexpr double kDefaultInterestDelayStart = 0.25;
  constexpr double kDefaultInterestDelayEnd = 0.15;
  return environment.property().id() == CssPropertyId::kInterestDelayStart
             ? ValueOf(style.InterestDelayStart().value_or(
                   kDefaultInterestDelayStart))
             : ValueOf(
                   style.InterestDelayEnd().value_or(kDefaultInterestDelayEnd));
}

InterpolationValue CssTimeInterpolationType::MaybeConvertValue(
    const CssValue& value,
    const InterpolationEnvironment& environment) const {
  const auto* const primitive = DynamicTo<CssPrimitiveValue>(&value);
  return primitive && primitive->IsTime()
             ? ValueOf(ComputeSeconds(
                   *primitive, environment.state().LengthConversionData()))
             : InterpolationValue();
}

void CssTimeInterpolationType::Apply(
    const InterpolationValue& value,
    InterpolationEnvironment& environment) const {
  const double seconds = ClampToFloat(std::max(
      static_cast<const InterpolableNumber&>(*value.interpolable_value).Value(),
      0.0));
  ComputedStyleBuilder& builder = environment.state().builder();
  if (environment.property().id() == CssPropertyId::kInterestDelayStart) {
    builder.SetInterestDelayStart(seconds);
  } else {
    DCHECK_EQ(environment.property().id(), CssPropertyId::kInterestDelayEnd);
    builder.SetInterestDelayEnd(seconds);
  }
}

}  // namespace mitto
