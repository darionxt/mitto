// Copyright (C) 2007, 2008, 2012 Apple Inc. All rights reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions
// are met:
// 1. Redistributions of source code must retain the above copyright
//    notice, this list of conditions and the following disclaimer.
// 2. Redistributions in binary form must reproduce the above copyright
//    notice, this list of conditions and the following disclaimer in the
//    documentation and/or other materials provided with the distribution.
//
// THIS SOFTWARE IS PROVIDED BY APPLE COMPUTER, INC. ``AS IS'' AND ANY
// EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
// IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
// PURPOSE ARE DISCLAIMED.  IN NO EVENT SHALL APPLE COMPUTER, INC. OR
// CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL,
// EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO,
// PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR
// PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY
// OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
//
// Copyright 2022 The Chromium Authors
// Copyright 2025 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The values of animations and transitions that are functions, and an item of
// `animation-trigger`:
// https://drafts.csswg.org/css-easing-2/ and
// https://drafts.csswg.org/scroll-animations-1/
//
// Upstream: third_party/blink/renderer/core/css/css_timing_function_value.h
// Upstream: third_party/blink/renderer/core/css/css_scroll_value.h
// Upstream: third_party/blink/renderer/core/css/css_view_value.h
// Upstream: third_party/blink/renderer/core/css/css_trigger_attachment_value.h

#ifndef MITTO_CSS_CSS_ANIMATION_VALUES_H_
#define MITTO_CSS_CSS_ANIMATION_VALUES_H_

#include <string>
#include <vector>

#include "base/memory/scoped_refptr.h"
#include "mitto/css/css_custom_ident_value.h"
#include "mitto/css/css_identifier_value.h"
#include "mitto/css/css_primitive_value.h"
#include "mitto/css/css_value.h"

namespace mitto {

// linear() with every point's place worked out.
class CssLinearTimingFunctionValue final : public CssValue {
 public:
  struct Point {
    // A percentage.
    double input;
    double output;

    bool operator==(const Point&) const = default;
  };

  static bool Is(const CssValue& value) {
    return value.type() == Type::kLinearTimingFunction;
  }

  explicit CssLinearTimingFunctionValue(std::vector<Point> points);

  const std::vector<Point>& Points() const { return points_; }

  std::u16string CssText() const override;

 private:
  ~CssLinearTimingFunctionValue() override;

  bool EqualsSameType(const CssValue& other) const override;

  const std::vector<Point> points_;
};

class CssCubicBezierTimingFunctionValue final : public CssValue {
 public:
  static bool Is(const CssValue& value) {
    return value.type() == Type::kCubicBezierTimingFunction;
  }

  CssCubicBezierTimingFunctionValue(double x1, double y1, double x2, double y2);

  double X1() const { return x1_; }
  double Y1() const { return y1_; }
  double X2() const { return x2_; }
  double Y2() const { return y2_; }

  std::u16string CssText() const override;

 private:
  ~CssCubicBezierTimingFunctionValue() override;

  bool EqualsSameType(const CssValue& other) const override;

  const double x1_;
  const double y1_;
  const double x2_;
  const double y2_;
};

class CssStepsTimingFunctionValue final : public CssValue {
 public:
  enum class StepPosition {
    kStart,
    kEnd,
    kJumpBoth,
    kJumpEnd,
    kJumpNone,
    kJumpStart,
  };

  static bool Is(const CssValue& value) {
    return value.type() == Type::kStepsTimingFunction;
  }

  CssStepsTimingFunctionValue(scoped_refptr<const CssPrimitiveValue> steps,
                              StepPosition step_position);

  const CssPrimitiveValue& NumberOfSteps() const { return *steps_; }
  StepPosition GetStepPosition() const { return step_position_; }

  std::u16string CssText() const override;

 private:
  ~CssStepsTimingFunctionValue() override;

  bool EqualsSameType(const CssValue& other) const override;

  const scoped_refptr<const CssPrimitiveValue> steps_;
  const StepPosition step_position_;
};

// scroll(). What says no more than the default does is null.
class CssScrollValue final : public CssValue {
 public:
  static bool Is(const CssValue& value) {
    return value.type() == Type::kScroll;
  }

  CssScrollValue(scoped_refptr<const CssValue> scroller,
                 scoped_refptr<const CssValue> axis);

  const CssValue* Scroller() const { return scroller_.get(); }
  const CssValue* Axis() const { return axis_.get(); }

  std::u16string CssText() const override;

 private:
  ~CssScrollValue() override;

  bool EqualsSameType(const CssValue& other) const override;

  const scoped_refptr<const CssValue> scroller_;
  const scoped_refptr<const CssValue> axis_;
};

// view(), in the same way.
class CssViewValue final : public CssValue {
 public:
  static bool Is(const CssValue& value) { return value.type() == Type::kView; }

  CssViewValue(scoped_refptr<const CssValue> axis,
               scoped_refptr<const CssValue> inset);

  const CssValue* Axis() const { return axis_.get(); }
  const CssValue* Inset() const { return inset_.get(); }

  std::u16string CssText() const override;

 private:
  ~CssViewValue() override;

  bool EqualsSameType(const CssValue& other) const override;

  const scoped_refptr<const CssValue> axis_;
  const scoped_refptr<const CssValue> inset_;
};

// A trigger's name, with what an animation does when the trigger starts and
// when it ends, such as `--trigger play reset`.
class CssTriggerAttachmentValue final : public CssValue {
 public:
  static bool Is(const CssValue& value) {
    return value.type() == Type::kTriggerAttachment;
  }

  // `exit_behavior` may be null.
  CssTriggerAttachmentValue(
      scoped_refptr<const CssCustomIdentValue> trigger_name,
      scoped_refptr<const CssIdentifierValue> enter_behavior,
      scoped_refptr<const CssIdentifierValue> exit_behavior);

  const CssCustomIdentValue& TriggerName() const { return *trigger_name_; }
  const CssIdentifierValue& EnterBehavior() const { return *enter_behavior_; }
  const CssIdentifierValue* ExitBehavior() const {
    return exit_behavior_.get();
  }

  std::u16string CssText() const override;

 private:
  ~CssTriggerAttachmentValue() override;

  bool EqualsSameType(const CssValue& other) const override;

  const scoped_refptr<const CssCustomIdentValue> trigger_name_;
  const scoped_refptr<const CssIdentifierValue> enter_behavior_;
  const scoped_refptr<const CssIdentifierValue> exit_behavior_;
};

}  // namespace mitto

#endif  // MITTO_CSS_CSS_ANIMATION_VALUES_H_
