// Copyright (C) 2007 Apple Computer, Inc.  All rights reserved.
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
// Upstream: third_party/blink/renderer/core/css/css_timing_function_value.cc
// Upstream: third_party/blink/renderer/core/css/css_scroll_value.cc
// Upstream: third_party/blink/renderer/core/css/css_view_value.cc
// Upstream: third_party/blink/renderer/core/css/css_trigger_attachment_value.cc

#include "mitto/css/css_animation_values.h"

#include <string_view>
#include <utility>

#include "base/strings/strcat.h"
#include "mitto/css/css_serialization.h"

namespace mitto {

namespace {

// `name` and its arguments, of which either may be null.
std::u16string FunctionText(std::u16string_view name,
                            const CssValue* first,
                            const CssValue* second) {
  return base::StrCat({name, u"(", first ? first->CssText() : u"",
                       first && second ? u" " : u"",
                       second ? second->CssText() : u"", u")"});
}

}  // namespace

CssLinearTimingFunctionValue::CssLinearTimingFunctionValue(
    std::vector<Point> points)
    : CssValue(Type::kLinearTimingFunction), points_(std::move(points)) {}

CssLinearTimingFunctionValue::~CssLinearTimingFunctionValue() = default;

std::u16string CssLinearTimingFunctionValue::CssText() const {
  std::u16string result = u"linear(";
  for (const Point& point : points_) {
    if (&point != &points_.front()) {
      result += u", ";
    }
    result += SixDigitNumberText(point.output) + u' ' +
              SixDigitNumberText(point.input) + u'%';
  }
  return result + u')';
}

bool CssLinearTimingFunctionValue::EqualsSameType(const CssValue& other) const {
  return points_ == To<CssLinearTimingFunctionValue>(other).points_;
}

CssCubicBezierTimingFunctionValue::CssCubicBezierTimingFunctionValue(double x1,
                                                                     double y1,
                                                                     double x2,
                                                                     double y2)
    : CssValue(Type::kCubicBezierTimingFunction),
      x1_(x1),
      y1_(y1),
      x2_(x2),
      y2_(y2) {}

CssCubicBezierTimingFunctionValue::~CssCubicBezierTimingFunctionValue() =
    default;

std::u16string CssCubicBezierTimingFunctionValue::CssText() const {
  return base::StrCat({u"cubic-bezier(", SixDigitNumberText(x1_), u", ",
                       SixDigitNumberText(y1_), u", ", SixDigitNumberText(x2_),
                       u", ", SixDigitNumberText(y2_), u")"});
}

bool CssCubicBezierTimingFunctionValue::EqualsSameType(
    const CssValue& other) const {
  const auto& function = To<CssCubicBezierTimingFunctionValue>(other);
  return x1_ == function.x1_ && y1_ == function.y1_ && x2_ == function.x2_ &&
         y2_ == function.y2_;
}

CssStepsTimingFunctionValue::CssStepsTimingFunctionValue(
    scoped_refptr<const CssPrimitiveValue> steps,
    StepPosition step_position)
    : CssValue(Type::kStepsTimingFunction),
      steps_(std::move(steps)),
      step_position_(step_position) {}

CssStepsTimingFunctionValue::~CssStepsTimingFunctionValue() = default;

std::u16string CssStepsTimingFunctionValue::CssText() const {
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
      break;
  }
  return base::StrCat({u"steps(", steps_->CssText(), position, u")"});
}

bool CssStepsTimingFunctionValue::EqualsSameType(const CssValue& other) const {
  const auto& function = To<CssStepsTimingFunctionValue>(other);
  return AreOneCssValue(steps_.get(), function.steps_.get()) &&
         step_position_ == function.step_position_;
}

CssScrollValue::CssScrollValue(scoped_refptr<const CssValue> scroller,
                               scoped_refptr<const CssValue> axis)
    : CssValue(Type::kScroll),
      scroller_(std::move(scroller)),
      axis_(std::move(axis)) {}

CssScrollValue::~CssScrollValue() = default;

std::u16string CssScrollValue::CssText() const {
  return FunctionText(u"scroll", scroller_.get(), axis_.get());
}

bool CssScrollValue::EqualsSameType(const CssValue& other) const {
  const auto& scroll = To<CssScrollValue>(other);
  return CssValuesEquivalent(scroller_.get(), scroll.scroller_.get()) &&
         CssValuesEquivalent(axis_.get(), scroll.axis_.get());
}

CssViewValue::CssViewValue(scoped_refptr<const CssValue> axis,
                           scoped_refptr<const CssValue> inset)
    : CssValue(Type::kView), axis_(std::move(axis)), inset_(std::move(inset)) {}

CssViewValue::~CssViewValue() = default;

std::u16string CssViewValue::CssText() const {
  return FunctionText(u"view", axis_.get(), inset_.get());
}

bool CssViewValue::EqualsSameType(const CssValue& other) const {
  const auto& view = To<CssViewValue>(other);
  return CssValuesEquivalent(axis_.get(), view.axis_.get()) &&
         CssValuesEquivalent(inset_.get(), view.inset_.get());
}

CssTriggerAttachmentValue::CssTriggerAttachmentValue(
    scoped_refptr<const CssCustomIdentValue> trigger_name,
    scoped_refptr<const CssIdentifierValue> enter_behavior,
    scoped_refptr<const CssIdentifierValue> exit_behavior)
    : CssValue(Type::kTriggerAttachment),
      trigger_name_(std::move(trigger_name)),
      enter_behavior_(std::move(enter_behavior)),
      exit_behavior_(std::move(exit_behavior)) {}

CssTriggerAttachmentValue::~CssTriggerAttachmentValue() = default;

std::u16string CssTriggerAttachmentValue::CssText() const {
  std::u16string result =
      trigger_name_->CssText() + u' ' + enter_behavior_->CssText();
  if (exit_behavior_) {
    result += u' ' + exit_behavior_->CssText();
  }
  return result;
}

bool CssTriggerAttachmentValue::EqualsSameType(const CssValue& other) const {
  const auto& attachment = To<CssTriggerAttachmentValue>(other);
  return *trigger_name_ == *attachment.trigger_name_ &&
         *enter_behavior_ == *attachment.enter_behavior_ &&
         CssValuesEquivalent(exit_behavior_.get(),
                             attachment.exit_behavior_.get());
}

}  // namespace mitto
