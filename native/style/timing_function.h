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
//
// Copyright 2014 The Chromium Authors
// Copyright 2012 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// CSS's easing functions, which give an animation's progress its pace:
// https://drafts.csswg.org/css-easing-2/
//
// Blink's classes hold those of gfx, which its compositor shares. Here each is
// one class.
//
// Upstream: third_party/blink/renderer/platform/animation/timing_function.h
// Upstream: third_party/blink/renderer/platform/animation/timing_function.cc
// Upstream: third_party/blink/renderer/core/css/resolver/css_to_style_map.cc
// Upstream: ui/gfx/animation/keyframe/timing_function.h
// Upstream: ui/gfx/animation/keyframe/timing_function.cc

#ifndef MITTO_STYLE_TIMING_FUNCTION_H_
#define MITTO_STYLE_TIMING_FUNCTION_H_

#include <stdint.h>

#include <string>
#include <vector>

#include "base/memory/ref_counted.h"
#include "base/memory/scoped_refptr.h"
#include "mitto/css/css_animation_values.h"
#include "ui/gfx/geometry/cubic_bezier.h"

namespace mitto {

class CssLengthResolver;
class CssValue;

class TimingFunction : public base::RefCounted<TimingFunction> {
 public:
  enum class Type : uint8_t { kLinear, kCubicBezier, kSteps };

  // Which limit a function takes where it jumps.
  // https://drafts.csswg.org/css-easing/#step-easing-algo
  enum class LimitDirection : uint8_t { kLeft, kRight };

  // The function that `value` is, one item of transition-timing-function or of
  // animation-timing-function, as Blink's
  // CSSToStyleMap::MapAnimationTimingFunction() makes it. Calculations in it
  // go by `length_resolver`.
  static scoped_refptr<const TimingFunction> FromCssValue(
      const CssLengthResolver& length_resolver,
      const CssValue& value);

  TimingFunction(const TimingFunction&) = delete;
  TimingFunction& operator=(const TimingFunction&) = delete;

  Type type() const { return type_; }

  // The function as getTiming() and getKeyframes() give it.
  virtual std::u16string ToString() const = 0;

  // The progress that the function makes of `fraction`, where 1 is all of it.
  virtual double Evaluate(double fraction,
                          LimitDirection limit_direction) const = 0;

  // Whether both are the same function. A keyword and a cubic-bezier() with
  // its numbers are not, as in Blink.
  bool operator==(const TimingFunction& other) const;

 protected:
  explicit TimingFunction(Type type) : type_(type) {}
  virtual ~TimingFunction();

  // Whether `other`, a function of the same type, is the same.
  virtual bool EqualsSameType(const TimingFunction& other) const = 0;

 private:
  friend class base::RefCounted<TimingFunction>;

  const Type type_;
};

class LinearTimingFunction final : public TimingFunction {
 public:
  using Point = CssLinearTimingFunctionValue::Point;

  // `linear`, which changes nothing.
  static scoped_refptr<const LinearTimingFunction> Shared();
  // linear(), with at least two points.
  static scoped_refptr<const LinearTimingFunction> Create(
      std::vector<Point> points);

  const std::vector<Point>& points() const { return points_; }
  bool IsTrivial() const { return points_.empty(); }

  std::u16string ToString() const override;
  double Evaluate(double fraction,
                  LimitDirection limit_direction) const override;

 private:
  explicit LinearTimingFunction(std::vector<Point> points);
  ~LinearTimingFunction() override;

  bool EqualsSameType(const TimingFunction& other) const override;

  const std::vector<Point> points_;
};

class CubicBezierTimingFunction final : public TimingFunction {
 public:
  enum class EaseType : uint8_t {
    kEase,
    kEaseIn,
    kEaseOut,
    kEaseInOut,
    kCustom,
  };

  static scoped_refptr<const CubicBezierTimingFunction> Create(double x1,
                                                               double y1,
                                                               double x2,
                                                               double y2);
  // Of any type but kCustom.
  static scoped_refptr<const CubicBezierTimingFunction> Preset(
      EaseType ease_type);

  EaseType ease_type() const { return ease_type_; }

  std::u16string ToString() const override;
  double Evaluate(double fraction,
                  LimitDirection limit_direction) const override;

 private:
  CubicBezierTimingFunction(EaseType ease_type,
                            double x1,
                            double y1,
                            double x2,
                            double y2);
  ~CubicBezierTimingFunction() override;

  bool EqualsSameType(const TimingFunction& other) const override;

  const EaseType ease_type_;
  const double x1_;
  const double y1_;
  const double x2_;
  const double y2_;
  const gfx::CubicBezier bezier_;
};

class StepsTimingFunction final : public TimingFunction {
 public:
  using StepPosition = CssStepsTimingFunctionValue::StepPosition;

  // Of at least one step, and of at least two for kJumpNone.
  static scoped_refptr<const StepsTimingFunction> Create(
      int steps,
      StepPosition step_position);

  int steps() const { return steps_; }
  StepPosition step_position() const { return step_position_; }

  std::u16string ToString() const override;
  double Evaluate(double fraction,
                  LimitDirection limit_direction) const override;

 private:
  StepsTimingFunction(int steps, StepPosition step_position);
  ~StepsTimingFunction() override;

  bool EqualsSameType(const TimingFunction& other) const override;

  // The number of times that the function jumps, which is one more or less than
  // that of its steps where it jumps at both of its ends or at neither:
  // https://drafts.csswg.org/css-easing-1/#step-easing-functions
  int NumberOfJumps() const;

  const int steps_;
  const StepPosition step_position_;
};

}  // namespace mitto

#endif  // MITTO_STYLE_TIMING_FUNCTION_H_
