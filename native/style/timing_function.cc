// Copyright 2014 The Chromium Authors
// Copyright 2012 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Copyright (C) 2000 Lars Knoll (knoll@kde.org)
//           (C) 2000 Antti Koivisto (koivisto@kde.org)
//           (C) 2000 Dirk Mueller (mueller@kde.org)
// Copyright (C) 2003, 2005, 2006, 2007, 2008 Apple Inc. All rights reserved.
// Copyright (C) 2006 Graham Dennis (graham.dennis@gmail.com)
// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 2004-2005 Allan Sandfeld Jensen (kde@carewolf.com)
// Copyright (C) 2006, 2007 Nicholas Shanks (webkit@nickshanks.com)
// Copyright (C) 2005, 2006, 2007, 2008, 2009, 2010, 2011, 2012 Apple Inc. All
// rights reserved.
// Copyright (C) 2007 Alexey Proskuryakov <ap@webkit.org>
// Copyright (C) 2007, 2008 Eric Seidel <eric@webkit.org>
// Copyright (C) 2008, 2009 Torch Mobile Inc. All rights reserved.
// (http://www.torchmobile.com/)
// Copyright (c) 2011, Code Aurora Forum. All rights reserved.
// Copyright (C) Research In Motion Limited 2011. All rights reserved.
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

#include "mitto/style/timing_function.h"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <limits>
#include <string_view>
#include <utility>

#include "base/check_op.h"
#include "base/notreached.h"
#include "base/strings/strcat.h"
#include "mitto/css/css_identifier_value.h"
#include "mitto/css/css_serialization.h"
#include "mitto/css/css_value.h"
#include "mitto/css/css_value_id.h"
#include "mitto/style/css_length_conversion.h"

namespace mitto {

// static
scoped_refptr<const TimingFunction> TimingFunction::FromCssValue(
    const CssLengthResolver& length_resolver,
    const CssValue& value) {
  if (const auto* identifier = DynamicTo<CssIdentifierValue>(&value)) {
    using EaseType = CubicBezierTimingFunction::EaseType;
    using StepPosition = StepsTimingFunction::StepPosition;
    switch (identifier->value_id()) {
      case CssValueId::kLinear:
        return LinearTimingFunction::Shared();
      case CssValueId::kEase:
        return CubicBezierTimingFunction::Preset(EaseType::kEase);
      case CssValueId::kEaseIn:
        return CubicBezierTimingFunction::Preset(EaseType::kEaseIn);
      case CssValueId::kEaseOut:
        return CubicBezierTimingFunction::Preset(EaseType::kEaseOut);
      case CssValueId::kEaseInOut:
        return CubicBezierTimingFunction::Preset(EaseType::kEaseInOut);
      case CssValueId::kStepStart:
        return StepsTimingFunction::Create(1, StepPosition::kStart);
      case CssValueId::kStepEnd:
        return StepsTimingFunction::Create(1, StepPosition::kEnd);
      default:
        NOTREACHED();
    }
  }

  if (const auto* linear = DynamicTo<CssLinearTimingFunctionValue>(&value)) {
    return LinearTimingFunction::Create(linear->Points());
  }

  if (const auto* cubic =
          DynamicTo<CssCubicBezierTimingFunctionValue>(&value)) {
    return CubicBezierTimingFunction::Create(cubic->X1(), cubic->Y1(),
                                             cubic->X2(), cubic->Y2());
  }

  const auto& steps_value = To<CssStepsTimingFunctionValue>(value);
  int steps = ComputeInteger(steps_value.NumberOfSteps(), length_resolver);
  if (steps_value.GetStepPosition() ==
          StepsTimingFunction::StepPosition::kJumpNone &&
      steps < 2) {
    steps = 2;
  }
  return StepsTimingFunction::Create(steps, steps_value.GetStepPosition());
}

TimingFunction::TimingFunction(Type type) : type_(type) {}

TimingFunction::~TimingFunction() = default;

bool TimingFunction::operator==(const TimingFunction& other) const {
  return type_ == other.type_ && EqualsSameType(other);
}

// static
scoped_refptr<const LinearTimingFunction> LinearTimingFunction::Shared() {
  return base::WrapRefCounted(new LinearTimingFunction({}));
}

// static
scoped_refptr<const LinearTimingFunction> LinearTimingFunction::Create(
    std::vector<Point> points) {
  CHECK_GE(points.size(), 2u);
  return base::WrapRefCounted(new LinearTimingFunction(std::move(points)));
}

LinearTimingFunction::LinearTimingFunction(std::vector<Point> points)
    : TimingFunction(Type::kLinear), points_(std::move(points)) {}

LinearTimingFunction::~LinearTimingFunction() = default;

std::u16string LinearTimingFunction::ToString() const {
  if (IsTrivial()) {
    return u"linear";
  }
  std::u16string result = u"linear(";
  for (const Point& point : points_) {
    if (&point != &points_.front()) {
      result += u", ";
    }
    result += ShortestNumberText(point.output) + u' ' +
              ShortestNumberText(point.input) + u'%';
  }
  return result + u')';
}

// https://drafts.csswg.org/css-easing/#linear-easing-function-output
double LinearTimingFunction::Evaluate(double fraction,
                                      LimitDirection limit_direction) const {
  if (IsTrivial()) {
    return fraction;
  }
  // 1-3. The last point with an input less than or equal to the progress, or
  // the first one, but never the last of all, since another has to follow it.
  auto it = std::upper_bound(points_.cbegin(), points_.cend(), fraction,
                             [](double progress, const Point& point) {
                               return 100 * progress < point.input;
                             });
  it = it == points_.cend() ? std::prev(it) : it;
  auto point_a = it == points_.cbegin() ? it : std::prev(it);
  // 4-5. That point and the one after it.
  point_a = std::next(point_a) == points_.cend() ? std::prev(point_a) : point_a;
  const auto point_b = std::next(point_a);
  // 6. Two points with the same input are a jump.
  if (point_a->input == point_b->input) {
    return point_b->output;
  }
  // 7-12. How far the progress is from one to the other.
  const double progress_from_point_a = fraction - point_a->input / 100;
  const double point_input_range = (point_b->input - point_a->input) / 100;
  const double progress_between_points =
      progress_from_point_a / point_input_range;
  const double point_output_range = point_b->output - point_a->output;
  const double output_from_last_point =
      progress_between_points * point_output_range;
  return point_a->output + output_from_last_point;
}

bool LinearTimingFunction::EqualsSameType(const TimingFunction& other) const {
  return points_ == static_cast<const LinearTimingFunction&>(other).points_;
}

// static
scoped_refptr<const CubicBezierTimingFunction>
CubicBezierTimingFunction::Create(double x1, double y1, double x2, double y2) {
  return base::WrapRefCounted(
      new CubicBezierTimingFunction(EaseType::kCustom, x1, y1, x2, y2));
}

// static
scoped_refptr<const CubicBezierTimingFunction>
CubicBezierTimingFunction::Preset(EaseType ease_type) {
  // https://drafts.csswg.org/css-easing/#cubic-bezier-easing-functions
  switch (ease_type) {
    case EaseType::kEase:
      return base::WrapRefCounted(
          new CubicBezierTimingFunction(ease_type, 0.25, 0.1, 0.25, 1.0));
    case EaseType::kEaseIn:
      return base::WrapRefCounted(
          new CubicBezierTimingFunction(ease_type, 0.42, 0.0, 1.0, 1.0));
    case EaseType::kEaseOut:
      return base::WrapRefCounted(
          new CubicBezierTimingFunction(ease_type, 0.0, 0.0, 0.58, 1.0));
    case EaseType::kEaseInOut:
      return base::WrapRefCounted(
          new CubicBezierTimingFunction(ease_type, 0.42, 0.0, 0.58, 1));
    case EaseType::kCustom:
      break;
  }
  NOTREACHED();
}

CubicBezierTimingFunction::CubicBezierTimingFunction(EaseType ease_type,
                                                     double x1,
                                                     double y1,
                                                     double x2,
                                                     double y2)
    : TimingFunction(Type::kCubicBezier),
      ease_type_(ease_type),
      x1_(x1),
      y1_(y1),
      x2_(x2),
      y2_(y2),
      bezier_(x1, y1, x2, y2) {}

CubicBezierTimingFunction::~CubicBezierTimingFunction() = default;

std::u16string CubicBezierTimingFunction::ToString() const {
  switch (ease_type_) {
    case EaseType::kEase:
      return u"ease";
    case EaseType::kEaseIn:
      return u"ease-in";
    case EaseType::kEaseOut:
      return u"ease-out";
    case EaseType::kEaseInOut:
      return u"ease-in-out";
    case EaseType::kCustom:
      return base::StrCat({u"cubic-bezier(", ShortestNumberText(x1_), u", ",
                           ShortestNumberText(y1_), u", ",
                           ShortestNumberText(x2_), u", ",
                           ShortestNumberText(y2_), u")"});
  }
  NOTREACHED();
}

double CubicBezierTimingFunction::Evaluate(
    double fraction,
    LimitDirection limit_direction) const {
  return bezier_.Solve(fraction);
}

bool CubicBezierTimingFunction::EqualsSameType(
    const TimingFunction& other) const {
  const auto& function = static_cast<const CubicBezierTimingFunction&>(other);
  // Those of a preset are always the same.
  return ease_type_ == function.ease_type_ && x1_ == function.x1_ &&
         y1_ == function.y1_ && x2_ == function.x2_ && y2_ == function.y2_;
}

// static
scoped_refptr<const StepsTimingFunction> StepsTimingFunction::Create(
    int steps,
    StepPosition step_position) {
  return base::WrapRefCounted(new StepsTimingFunction(steps, step_position));
}

StepsTimingFunction::StepsTimingFunction(int steps, StepPosition step_position)
    : TimingFunction(Type::kSteps),
      steps_(steps),
      step_position_(step_position) {}

StepsTimingFunction::~StepsTimingFunction() = default;

std::u16string StepsTimingFunction::ToString() const {
  std::u16string_view position;
  switch (step_position_) {
    case StepPosition::kStart:
      position = u", start";
      break;
    case StepPosition::kJumpBoth:
      position = u", jump-both";
      break;
    case StepPosition::kJumpNone:
      position = u", jump-none";
      break;
    case StepPosition::kJumpStart:
      position = u", jump-start";
      break;
    case StepPosition::kEnd:
    case StepPosition::kJumpEnd:
      // The position that steps() has without one.
      break;
  }
  return base::StrCat({u"steps(", ShortestNumberText(steps_), position, u")"});
}

double StepsTimingFunction::Evaluate(double fraction,
                                     LimitDirection limit_direction) const {
  const bool jumps_at_start = step_position_ == StepPosition::kJumpBoth ||
                              step_position_ == StepPosition::kJumpStart ||
                              step_position_ == StepPosition::kStart;
  const double steps = steps_;
  double current_step =
      std::floor(steps * fraction + (jumps_at_start ? 1.0 : 0.0));
  // At a jump, the left limit is the step before it.
  if (limit_direction == LimitDirection::kLeft &&
      steps * fraction - std::floor(steps * fraction) == 0) {
    current_step -= 1;
  }
  const int jumps = NumberOfJumps();
  if (fraction >= 0 && current_step < 0) {
    current_step = 0;
  }
  if (fraction <= 1 && current_step > jumps) {
    current_step = jumps;
  }
  return current_step / jumps;
}

bool StepsTimingFunction::EqualsSameType(const TimingFunction& other) const {
  const auto& function = static_cast<const StepsTimingFunction&>(other);
  return steps_ == function.steps_ && step_position_ == function.step_position_;
}

int StepsTimingFunction::NumberOfJumps() const {
  switch (step_position_) {
    case StepPosition::kStart:
    case StepPosition::kEnd:
    case StepPosition::kJumpStart:
    case StepPosition::kJumpEnd:
      return steps_;
    case StepPosition::kJumpBoth:
      return steps_ < std::numeric_limits<int>::max() ? steps_ + 1 : steps_;
    case StepPosition::kJumpNone:
      DCHECK_GT(steps_, 1);
      return steps_ - 1;
  }
  NOTREACHED();
}

}  // namespace mitto
