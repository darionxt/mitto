// Copyright 2017 The Chromium Authors
// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// (C) 1999-2003 Lars Knoll (knoll@kde.org)
// Copyright (C) 2004, 2005, 2006, 2007, 2008 Apple Inc. All rights reserved.
// Copyright (C) 2013 Intel Corporation. All rights reserved.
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
// The parsers of animations, transitions, timelines and triggers:
// https://drafts.csswg.org/css-animations-2/,
// https://drafts.csswg.org/css-transitions-2/,
// https://drafts.csswg.org/css-easing-2/,
// https://drafts.csswg.org/scroll-animations-1/ and
// https://drafts.csswg.org/animation-triggers-1/
//
// Upstream: third_party/blink/renderer/core/css/properties/css_parsing_utils.cc
// Upstream: third_party/blink/renderer/core/css/properties/longhands/longhands_custom.cc
// Upstream: third_party/blink/renderer/core/css/properties/shorthands/shorthands_custom.cc
// Upstream: third_party/blink/renderer/core/css/style_property_shorthand_custom.cc

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "base/containers/span.h"
#include "base/notreached.h"
#include "mitto/css/css_animation_values.h"
#include "mitto/css/css_custom_ident_value.h"
#include "mitto/css/css_identifier_value.h"
#include "mitto/css/css_initial_value.h"
#include "mitto/css/css_parser_local_context.h"
#include "mitto/css/css_parsing_utils.h"
#include "mitto/css/css_property.h"
#include "mitto/css/css_property_parsers.h"
#include "mitto/css/css_string_value.h"
#include "mitto/css/css_value_list.h"
#include "mitto/css/css_value_pair.h"
#include "mitto/css/style_property_shorthand.h"

namespace mitto {

namespace {

using css_parsing_utils::AddProperty;
using css_parsing_utils::ConsumeCommaIncludingWhitespace;
using css_parsing_utils::ConsumeCommaSeparatedList;
using css_parsing_utils::ConsumeDashedIdent;
using css_parsing_utils::ConsumeIdent;
using css_parsing_utils::ConsumeSlashIncludingWhitespace;
using css_parsing_utils::ConsumeTime;
using css_parsing_utils::IsImplicitProperty;

using Values = CssValueList::Values;

// Whether a range of a timeline can be `auto`.
enum class AutoRange { kForbid, kAllow };

// What a range leaves out, as it goes without saying at its start or its end.
constexpr double kStartOffset = 0;
constexpr double kEndOffset = 100;

scoped_refptr<const CssIdentifierValue> Keyword(CssValueId id) {
  return base::MakeRefCounted<CssIdentifierValue>(id);
}

bool IsKeyword(const CssValue& value, CssValueId id) {
  const auto* keyword = DynamicTo<CssIdentifierValue>(&value);
  return keyword && keyword->value_id() == id;
}

scoped_refptr<const CssValue> CommaSeparated(Values values) {
  return base::MakeRefCounted<CssValueList>(CssValueList::Separator::kComma,
                                            std::move(values));
}

// <linear-stop> of linear(): an output, and the one or two percentages of the
// input that have it.
struct LinearStop {
  double output;
  std::optional<double> input;
  std::optional<double> second_input;
};

// Nullopt with the stream anywhere, also for a math function that depends on
// the element, as the stops are put in order before there is one.
std::optional<LinearStop> ConsumeLinearStop(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  std::optional<double> output;
  std::optional<double> input;
  std::optional<double> second_input;
  while (!stream.AtEnd() && stream.Peek().type != CssTokenType::kComma) {
    // As in Blink, which drops a second number that a percentage follows.
    const scoped_refptr<const CssPrimitiveValue> number =
        css_parsing_utils::ConsumeNumber(stream, context, local_context,
                                         CssValueRange::kAll);
    if (!output && number) {
      output = number->GetValueIfKnown();
      if (!output) {
        return std::nullopt;
      }
      continue;
    }
    const auto consume_percent = [&] {
      return css_parsing_utils::ConsumePercent(stream, context, local_context,
                                               CssValueRange::kAll);
    };
    const scoped_refptr<const CssPrimitiveValue> first = consume_percent();
    if (input || !first) {
      return std::nullopt;
    }
    input = first->GetValueIfKnown();
    if (!input) {
      return std::nullopt;
    }
    if (const scoped_refptr<const CssPrimitiveValue> second =
            consume_percent()) {
      second_input = second->GetValueIfKnown();
      if (!second_input) {
        return std::nullopt;
      }
    }
  }
  return output ? std::optional<LinearStop>({.output = *output,
                                             .input = input,
                                             .second_input = second_input})
                : std::nullopt;
}

// https://drafts.csswg.org/css-easing-2/#create-a-linear-easing-function
std::vector<CssLinearTimingFunctionValue::Point> PointsOfStops(
    base::span<const LinearStop> stops) {
  constexpr double kNoInput = std::numeric_limits<double>::quiet_NaN();
  std::vector<CssLinearTimingFunctionValue::Point> points;
  double largest_input = std::numeric_limits<double>::lowest();
  for (size_t i = 0; i < stops.size(); ++i) {
    const LinearStop& stop = stops[i];
    if (stop.input) {
      largest_input = std::max(largest_input, *stop.input);
      points.push_back({.input = largest_input, .output = stop.output});
      if (stop.second_input) {
        largest_input = std::max(largest_input, *stop.second_input);
        points.push_back({.input = largest_input, .output = stop.output});
      }
    } else if (i == 0) {
      largest_input = 0;
      points.push_back({.input = 0, .output = stop.output});
    } else if (i == stops.size() - 1) {
      points.push_back(
          {.input = std::max(100.0, largest_input), .output = stop.output});
    } else {
      points.push_back({.input = kNoInput, .output = stop.output});
    }
  }
  // The points without an input are evenly between those around them.
  size_t next = 0;
  for (size_t i = 1; i < points.size(); ++i) {
    if (!std::isnan(points[i].input)) {
      continue;
    }
    if (i > next) {
      next = i + 1;
      while (std::isnan(points[next].input)) {
        ++next;
      }
    }
    const double previous_input = points[i - 1].input;
    points[i].input = previous_input + (points[next].input - previous_input) /
                                           static_cast<double>(next - (i - 1));
  }
  return points;
}

scoped_refptr<const CssValue> ConsumeLinear(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  CssParserLocalContext::FunctionLocalContext function_context(
      CssValueId::kLinear, local_context);
  std::vector<LinearStop> stops;
  {
    CssTokenStream::RestoringBlockGuard guard(stream);
    stream.ConsumeWhitespace();
    do {
      const std::optional<LinearStop> stop =
          ConsumeLinearStop(stream, context, local_context);
      if (!stop) {
        return nullptr;
      }
      stops.push_back(*stop);
    } while (ConsumeCommaIncludingWhitespace(stream));
    if (stops.size() < 2 || !guard.Release()) {
      return nullptr;
    }
  }
  stream.ConsumeWhitespace();
  return base::MakeRefCounted<CssLinearTimingFunctionValue>(
      PointsOfStops(stops));
}

std::optional<CssStepsTimingFunctionValue::StepPosition> StepPositionOf(
    CssValueId id) {
  using enum CssStepsTimingFunctionValue::StepPosition;
  switch (id) {
    case CssValueId::kStart:
      return kStart;
    case CssValueId::kEnd:
      return kEnd;
    case CssValueId::kJumpBoth:
      return kJumpBoth;
    case CssValueId::kJumpEnd:
      return kJumpEnd;
    case CssValueId::kJumpNone:
      return kJumpNone;
    case CssValueId::kJumpStart:
      return kJumpStart;
    default:
      return std::nullopt;
  }
}

scoped_refptr<const CssValue> ConsumeSteps(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  using enum CssStepsTimingFunctionValue::StepPosition;
  scoped_refptr<const CssPrimitiveValue> steps;
  std::optional<CssStepsTimingFunctionValue::StepPosition> position = kEnd;
  {
    CssTokenStream::RestoringBlockGuard guard(stream);
    stream.ConsumeWhitespace();
    steps = css_parsing_utils::ConsumePositiveInteger(stream, context,
                                                      local_context);
    if (!steps) {
      return nullptr;
    }
    if (ConsumeCommaIncludingWhitespace(stream)) {
      position = StepPositionOf(stream.Peek().Id());
      if (!position) {
        return nullptr;
      }
      stream.ConsumeIncludingWhitespace();
    }
    if (!stream.AtEnd()) {
      return nullptr;
    }
    const std::optional<double> count = steps->GetValueIfKnown();
    if (position == kJumpNone && count && *count < 2) {
      return nullptr;
    }
    guard.Release();
  }
  stream.ConsumeWhitespace();
  return base::MakeRefCounted<CssStepsTimingFunctionValue>(std::move(steps),
                                                           *position);
}

scoped_refptr<const CssValue> ConsumeCubicBezier(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  std::array<double, 4> arguments;
  {
    CssTokenStream::RestoringBlockGuard guard(stream);
    stream.ConsumeWhitespace();
    for (size_t i = 0; i < arguments.size(); ++i) {
      const scoped_refptr<const CssPrimitiveValue> value =
          css_parsing_utils::ConsumeNumber(stream, context, local_context,
                                           CssValueRange::kAll);
      const std::optional<double> number =
          value ? value->GetValueIfKnown() : std::nullopt;
      if (!number || (i + 1 < arguments.size() &&
                      !ConsumeCommaIncludingWhitespace(stream))) {
        return nullptr;
      }
      arguments[i] = *number;
    }
    const auto is_input = [](double x) { return x >= 0 && x <= 1; };
    if (!is_input(arguments[0]) || !is_input(arguments[2]) ||
        !guard.Release()) {
      return nullptr;
    }
  }
  stream.ConsumeWhitespace();
  return base::MakeRefCounted<CssCubicBezierTimingFunctionValue>(
      arguments[0], arguments[1], arguments[2], arguments[3]);
}

// <easing-function>
scoped_refptr<const CssValue> ConsumeTimingFunction(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  switch (stream.Peek().FunctionId()) {
    case CssValueId::kLinear:
      return ConsumeLinear(stream, context, local_context);
    case CssValueId::kSteps:
      return ConsumeSteps(stream, context, local_context);
    case CssValueId::kCubicBezier:
      return ConsumeCubicBezier(stream, context, local_context);
    default:
      return ConsumeIdent<CssValueId::kEase, CssValueId::kLinear,
                          CssValueId::kEaseIn, CssValueId::kEaseOut,
                          CssValueId::kEaseInOut, CssValueId::kStepStart,
                          CssValueId::kStepEnd>(stream);
  }
}

scoped_refptr<const CssValue> ConsumeNoneOrDashedIdent(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  if (scoped_refptr<const CssValue> none =
          ConsumeIdent<CssValueId::kNone>(stream)) {
    return none;
  }
  return ConsumeDashedIdent(stream, context, local_context);
}

// One item of animation-name.
scoped_refptr<const CssValue> ConsumeAnimationName(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  if (scoped_refptr<const CssValue> none =
          ConsumeIdent<CssValueId::kNone>(stream)) {
    return none;
  }
  if (stream.Peek().type != CssTokenType::kString) {
    scoped_refptr<const CssValue> name =
        css_parsing_utils::ConsumeCustomIdent(stream, context, local_context);
    if (name) {
      context.DidUseAnimation();
    }
    return name;
  }
  std::u16string name(stream.ConsumeIncludingWhitespace().value);
  // https://github.com/w3c/csswg-drafts/issues/7762
  if (name.empty()) {
    return nullptr;
  }
  context.DidUseAnimation();
  if (css_parsing_utils::IsValidIdentAnimationName(name, context.features())) {
    return base::MakeRefCounted<CssCustomIdentValue>(std::move(name));
  }
  return base::MakeRefCounted<CssStringValue>(std::move(name));
}

// One item of animation-duration.
scoped_refptr<const CssValue> ConsumeAnimationDuration(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  if (scoped_refptr<const CssValue> keyword =
          ConsumeIdent<CssValueId::kAuto>(stream)) {
    return keyword;
  }
  return ConsumeTime(stream, context, local_context,
                     CssValueRange::kNonNegative);
}

// One item of animation-iteration-count.
scoped_refptr<const CssValue> ConsumeIterationCount(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  if (scoped_refptr<const CssValue> keyword =
          ConsumeIdent<CssValueId::kInfinite>(stream)) {
    return keyword;
  }
  return css_parsing_utils::ConsumeNumber(stream, context, local_context,
                                          CssValueRange::kNonNegative);
}

scoped_refptr<const CssValue> ConsumeAnimationDirection(
    CssTokenStream& stream) {
  return ConsumeIdent<CssValueId::kNormal, CssValueId::kAlternate,
                      CssValueId::kReverse, CssValueId::kAlternateReverse>(
      stream);
}

scoped_refptr<const CssValue> ConsumeAnimationFillMode(CssTokenStream& stream) {
  return ConsumeIdent<CssValueId::kNone, CssValueId::kForwards,
                      CssValueId::kBackwards, CssValueId::kBoth>(stream);
}

scoped_refptr<const CssValue> ConsumeAnimationPlayState(
    CssTokenStream& stream) {
  return ConsumeIdent<CssValueId::kRunning, CssValueId::kPaused>(stream);
}

// <axis>
scoped_refptr<const CssValue> ConsumeTimelineAxis(CssTokenStream& stream) {
  return ConsumeIdent<CssValueId::kBlock, CssValueId::kInline, CssValueId::kX,
                      CssValueId::kY>(stream);
}

// One item of view-timeline-inset.
scoped_refptr<const CssValue> ConsumeTimelineInset(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  const auto consume_side = [&]() -> scoped_refptr<const CssValue> {
    if (scoped_refptr<const CssValue> keyword =
            ConsumeIdent<CssValueId::kAuto>(stream)) {
      return keyword;
    }
    return css_parsing_utils::ConsumeLengthOrPercent(
        stream, context, local_context, CssValueRange::kAll);
  };
  scoped_refptr<const CssValue> start = consume_side();
  if (!start) {
    return nullptr;
  }
  scoped_refptr<const CssValue> end = consume_side();
  if (!end) {
    end = start;
  }
  return base::MakeRefCounted<CssValuePair>(
      std::move(start), std::move(end),
      CssValuePair::IdenticalValuesPolicy::kDropIdenticalValues);
}

// scroll(), or null with the stream anywhere.
scoped_refptr<const CssValue> ConsumeScrollFunction(CssTokenStream& stream) {
  scoped_refptr<const CssValue> scroller;
  scoped_refptr<const CssValue> axis;
  {
    CssTokenStream::BlockGuard guard(stream);
    stream.ConsumeWhitespace();
    while (!stream.AtEnd()) {
      if (!scroller &&
          (scroller = ConsumeIdent<CssValueId::kRoot, CssValueId::kNearest,
                                   CssValueId::kSelf>(stream))) {
        continue;
      }
      if (!axis && (axis = ConsumeTimelineAxis(stream))) {
        continue;
      }
      return nullptr;
    }
  }
  stream.ConsumeWhitespace();
  if (scroller && IsKeyword(*scroller, CssValueId::kNearest)) {
    scroller = nullptr;
  }
  if (axis && IsKeyword(*axis, CssValueId::kBlock)) {
    axis = nullptr;
  }
  return base::MakeRefCounted<CssScrollValue>(std::move(scroller),
                                              std::move(axis));
}

// view(), or null with the stream where it was.
scoped_refptr<const CssValue> ConsumeViewFunction(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  CssParserLocalContext::FunctionLocalContext function_context(
      CssValueId::kView, local_context);
  scoped_refptr<const CssValue> axis;
  scoped_refptr<const CssValue> inset;
  {
    CssTokenStream::RestoringBlockGuard guard(stream);
    stream.ConsumeWhitespace();
    while (!stream.AtEnd()) {
      if (!axis && (axis = ConsumeTimelineAxis(stream))) {
        continue;
      }
      if (!inset &&
          (inset = ConsumeTimelineInset(stream, context, local_context))) {
        continue;
      }
      return nullptr;
    }
    guard.Release();
  }
  stream.ConsumeWhitespace();
  if (axis && IsKeyword(*axis, CssValueId::kBlock)) {
    axis = nullptr;
  }
  if (inset) {
    const auto& pair = To<CssValuePair>(*inset);
    if (IsKeyword(pair.First(), CssValueId::kAuto) &&
        IsKeyword(pair.Second(), CssValueId::kAuto)) {
      inset = nullptr;
    }
  }
  return base::MakeRefCounted<CssViewValue>(std::move(axis), std::move(inset));
}

// <single-animation-timeline>
scoped_refptr<const CssValue> ConsumeAnimationTimeline(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  switch (stream.Peek().FunctionId()) {
    case CssValueId::kScroll:
      return ConsumeScrollFunction(stream);
    case CssValueId::kView:
      return ConsumeViewFunction(stream, context, local_context);
    default:
      break;
  }
  if (scoped_refptr<const CssValue> keyword =
          ConsumeIdent<CssValueId::kNone, CssValueId::kAuto>(stream)) {
    return keyword;
  }
  return ConsumeDashedIdent(stream, context, local_context);
}

// A start or an end of a range of a timeline, without the offset if it is
// `default_offset` percent after a name.
scoped_refptr<const CssValue> ConsumeTimelineRange(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context,
    double default_offset,
    AutoRange auto_range) {
  if (scoped_refptr<const CssValue> keyword =
          ConsumeIdent<CssValueId::kNormal>(stream)) {
    return keyword;
  }
  if (auto_range == AutoRange::kAllow) {
    if (scoped_refptr<const CssValue> keyword =
            ConsumeIdent<CssValueId::kAuto>(stream)) {
      return keyword;
    }
  }
  Values values;
  if (scoped_refptr<const CssValue> name =
          css_parsing_utils::ConsumeTimelineRangeName(stream,
                                                      context.features())) {
    values.push_back(std::move(name));
  }
  if (scoped_refptr<const CssPrimitiveValue> offset =
          css_parsing_utils::ConsumeLengthOrPercent(
              stream, context, local_context, CssValueRange::kAll);
      offset && (values.empty() || !offset->IsPercentage() ||
                 offset->GetValueIfKnown() != default_offset)) {
    values.push_back(std::move(offset));
  }
  return values.empty()
             ? nullptr
             : base::MakeRefCounted<CssValueList>(
                   CssValueList::Separator::kSpace, std::move(values));
}

// The end of a range that says only where it starts: that of the same name, or
// null if `start` has none.
// https://github.com/w3c/csswg-drafts/issues/8438
scoped_refptr<const CssValue> ImpliedRangeEnd(const CssValue* start) {
  const auto* list = DynamicTo<CssValueList>(start);
  if (!list || !IsA<CssIdentifierValue>(list->First())) {
    return nullptr;
  }
  return base::MakeRefCounted<CssValueList>(CssValueList::Separator::kSpace,
                                            Values{list->values().front()});
}

// One item of animation-trigger.
scoped_refptr<const CssValue> ConsumeAnimationTrigger(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  if (scoped_refptr<const CssValue> none =
          ConsumeIdent<CssValueId::kNone>(stream)) {
    return none;
  }
  scoped_refptr<const CssCustomIdentValue> name =
      ConsumeDashedIdent(stream, context, local_context);
  if (!name) {
    return nullptr;
  }
  const auto consume_behavior = [&stream] {
    return ConsumeIdent<CssValueId::kPlay, CssValueId::kPause,
                        CssValueId::kReset, CssValueId::kPlayOnce,
                        CssValueId::kPlayAlternate, CssValueId::kPlayForwards,
                        CssValueId::kPlayBackwards, CssValueId::kPlayPause,
                        CssValueId::kReplay, CssValueId::kNone>(stream);
  };
  scoped_refptr<const CssIdentifierValue> enter = consume_behavior();
  if (!enter) {
    return nullptr;
  }
  scoped_refptr<const CssIdentifierValue> exit = consume_behavior();
  // Chrome takes one trigger for each animation, though as a list. The name of
  // a second one without a behavior ends the list and is lost.
  if (ConsumeDashedIdent(stream, context, local_context) &&
      consume_behavior()) {
    return nullptr;
  }
  return base::MakeRefCounted<CssValueList>(
      CssValueList::Separator::kSpace,
      Values{base::MakeRefCounted<CssTriggerAttachmentValue>(
          std::move(name), std::move(enter), std::move(exit))});
}

scoped_refptr<const CssValue> ConsumeTransitionBehavior(
    CssTokenStream& stream) {
  return ConsumeIdent<CssValueId::kNormal, CssValueId::kAllowDiscrete>(stream);
}

// One item of transition-property.
scoped_refptr<const CssValue> ConsumeTransitionProperty(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  const CssToken& token = stream.Peek();
  if (token.type != CssTokenType::kIdent) {
    return nullptr;
  }
  if (token.Id() == CssValueId::kNone) {
    return ConsumeIdent(stream);
  }
  const CssPropertyId property =
      UnresolvedCssPropertyId(token.value, context.features());
  if (property != CssPropertyId::kInvalid &&
      property != CssPropertyId::kVariable &&
      CssProperty::Get(ResolveCssPropertyId(property)).IsProperty()) {
    stream.ConsumeIncludingWhitespace();
    return base::MakeRefCounted<CssCustomIdentValue>(property);
  }
  return css_parsing_utils::ConsumeCustomIdent(stream, context, local_context);
}

// Whether a transition-property has `none` only alone.
bool IsValidPropertyList(const Values& values) {
  return values.size() < 2 || std::ranges::none_of(
                                  values,
                                  [](const auto& value) {
                                    return IsKeyword(*value, CssValueId::kNone);
                                  });
}

// One item of a longhand of `animation` or `transition`, or null. Those that
// `animation` only resets have none.
// A transition-duration or transition-delay. Without one above 0 no transition
// starts, as in the `transition: none` of many a page.
scoped_refptr<const CssValue> ConsumeTransitionTime(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context,
    CssValueRange range) {
  scoped_refptr<const CssPrimitiveValue> time =
      ConsumeTime(stream, context, local_context, range);
  if (time && time->GetValueIfKnown().value_or(1) > 0) {
    context.DidUseAnimation();
  }
  return time;
}

scoped_refptr<const CssValue> ConsumeAnimationItem(
    CssPropertyId longhand,
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  switch (longhand) {
    case CssPropertyId::kAnimationDelay:
      return ConsumeTime(stream, context, local_context, CssValueRange::kAll);
    case CssPropertyId::kTransitionDelay:
      return ConsumeTransitionTime(stream, context, local_context,
                                   CssValueRange::kAll);
    case CssPropertyId::kAnimationDirection:
      return ConsumeAnimationDirection(stream);
    case CssPropertyId::kAnimationDuration:
      return ConsumeAnimationDuration(stream, context, local_context);
    case CssPropertyId::kAnimationFillMode:
      return ConsumeAnimationFillMode(stream);
    case CssPropertyId::kAnimationIterationCount:
      return ConsumeIterationCount(stream, context, local_context);
    case CssPropertyId::kAnimationName:
      return ConsumeAnimationName(stream, context, local_context);
    case CssPropertyId::kAnimationPlayState:
      return ConsumeAnimationPlayState(stream);
    case CssPropertyId::kAnimationTimingFunction:
    case CssPropertyId::kTransitionTimingFunction:
      return ConsumeTimingFunction(stream, context, local_context);
    case CssPropertyId::kAnimationTimeline:
    case CssPropertyId::kAnimationRangeStart:
    case CssPropertyId::kAnimationRangeEnd:
      return nullptr;
    case CssPropertyId::kTransitionDuration:
      return ConsumeTransitionTime(stream, context, local_context,
                                   CssValueRange::kNonNegative);
    case CssPropertyId::kTransitionProperty:
      return ConsumeTransitionProperty(stream, context, local_context);
    case CssPropertyId::kTransitionBehavior:
      return ConsumeTransitionBehavior(stream);
    default:
      NOTREACHED();
  }
}

// Whether `animation` sets the longhand to its initial value, whatever it says.
bool IsResetOnly(CssPropertyId longhand) {
  return longhand == CssPropertyId::kAnimationTimeline ||
         longhand == CssPropertyId::kAnimationRangeStart ||
         longhand == CssPropertyId::kAnimationRangeEnd;
}

// The lists of `longhands`, each with an item for every one of the shorthand,
// or nothing if it is not valid.
std::vector<Values> ConsumeAnimationItems(
    base::span<const CssPropertyId> longhands,
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  std::vector<Values> lists(longhands.size());
  do {
    Values item(longhands.size());
    bool found_any = false;
    do {
      bool found = false;
      for (size_t i = 0; i < longhands.size() && !found; ++i) {
        if (!item[i]) {
          item[i] = ConsumeAnimationItem(longhands[i], stream, context,
                                         local_context);
          found = item[i] != nullptr;
        }
      }
      if (!found) {
        break;
      }
      found_any = true;
    } while (!stream.AtEnd() && stream.Peek().type != CssTokenType::kComma);
    if (!found_any) {
      return {};
    }
    for (size_t i = 0; i < longhands.size(); ++i) {
      if (item[i]) {
        lists[i].push_back(std::move(item[i]));
      } else if (!IsResetOnly(longhands[i]) || lists[i].empty()) {
        lists[i].push_back(InitialCssValue(longhands[i]));
      }
    }
  } while (ConsumeCommaIncludingWhitespace(stream));
  return lists;
}

// Adds a list to each longhand of a shorthand.
void AddLists(CssPropertyId shorthand,
              base::span<const CssPropertyId> longhands,
              std::vector<Values> lists,
              bool important,
              std::vector<CssPropertyValue>& properties) {
  for (size_t i = 0; i < longhands.size(); ++i) {
    AddProperty(longhands[i], shorthand, CommaSeparated(std::move(lists[i])),
                important, IsImplicitProperty::kNotImplicit, properties);
  }
}

// animation-range and its kin, of which `longhands` are the start and the end.
bool ConsumeRangeShorthand(CssPropertyId shorthand,
                           base::span<const CssPropertyId, 2> longhands,
                           AutoRange auto_range,
                           bool important,
                           CssTokenStream& stream,
                           const CssParserContext& context,
                           CssParserLocalContext& local_context,
                           std::vector<CssPropertyValue>& properties) {
  std::vector<Values> lists(longhands.size());
  do {
    scoped_refptr<const CssValue> start = ConsumeTimelineRange(
        stream, context, local_context, kStartOffset, auto_range);
    if (!start) {
      return false;
    }
    scoped_refptr<const CssValue> end = ConsumeTimelineRange(
        stream, context, local_context, kEndOffset, auto_range);
    if (!end) {
      end = ImpliedRangeEnd(start.get());
    }
    if (!end) {
      end = Keyword(auto_range == AutoRange::kAllow ? CssValueId::kAuto
                                                    : CssValueId::kNormal);
    }
    lists[0].push_back(std::move(start));
    lists[1].push_back(std::move(end));
  } while (ConsumeCommaIncludingWhitespace(stream));
  AddLists(shorthand, longhands, std::move(lists), important, properties);
  return true;
}

// scroll-timeline or view-timeline, of which `longhands` are the name, the axis
// and, if it has one, the inset.
bool ConsumeTimelineShorthand(CssPropertyId shorthand,
                              base::span<const CssPropertyId> longhands,
                              bool important,
                              CssTokenStream& stream,
                              const CssParserContext& context,
                              CssParserLocalContext& local_context,
                              std::vector<CssPropertyValue>& properties) {
  const bool has_inset = longhands.size() == 3;
  std::vector<Values> lists(longhands.size());
  do {
    scoped_refptr<const CssValue> name =
        ConsumeNoneOrDashedIdent(stream, context, local_context);
    if (!name) {
      return false;
    }
    scoped_refptr<const CssValue> axis;
    scoped_refptr<const CssValue> inset;
    while ((!axis && (axis = ConsumeTimelineAxis(stream))) ||
           (has_inset && !inset &&
            (inset = ConsumeTimelineInset(stream, context, local_context)))) {
    }
    lists[0].push_back(std::move(name));
    lists[1].push_back(axis ? std::move(axis) : Keyword(CssValueId::kBlock));
    if (has_inset) {
      lists[2].push_back(
          inset
              ? std::move(inset)
              : base::MakeRefCounted<CssValuePair>(
                    Keyword(CssValueId::kAuto), Keyword(CssValueId::kAuto),
                    CssValuePair::IdenticalValuesPolicy::kDropIdenticalValues));
    }
  } while (ConsumeCommaIncludingWhitespace(stream));
  AddLists(shorthand, longhands, std::move(lists), important, properties);
  return true;
}

}  // namespace

namespace css_property_parsers {

bool ParseAnimation(bool important,
                    CssTokenStream& stream,
                    const CssParserContext& context,
                    CssParserLocalContext& local_context,
                    std::vector<CssPropertyValue>& properties) {
  const StylePropertyShorthand shorthand =
      ShorthandForProperty(CssPropertyId::kAnimation, context.features());
  std::vector<Values> lists = ConsumeAnimationItems(shorthand.longhands, stream,
                                                    context, local_context);
  if (lists.empty()) {
    return false;
  }
  AddLists(shorthand.id, shorthand.longhands, std::move(lists), important,
           properties);
  return true;
}

scoped_refptr<const CssValue> ParseAnimationComposition(
    CssTokenStream& stream,
    const CssParserContext&,
    CssParserLocalContext&) {
  return ConsumeCommaSeparatedList(stream, [&] {
    return ConsumeIdent<CssValueId::kReplace, CssValueId::kAdd,
                        CssValueId::kAccumulate>(stream);
  });
}

scoped_refptr<const CssValue> ParseAnimationDelay(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  return ConsumeCommaSeparatedList(stream, [&] {
    return ConsumeTime(stream, context, local_context, CssValueRange::kAll);
  });
}

scoped_refptr<const CssValue> ParseAnimationDirection(CssTokenStream& stream,
                                                      const CssParserContext&,
                                                      CssParserLocalContext&) {
  return ConsumeCommaSeparatedList(
      stream, [&] { return ConsumeAnimationDirection(stream); });
}

scoped_refptr<const CssValue> ParseAnimationDuration(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  return ConsumeCommaSeparatedList(stream, [&] {
    return ConsumeAnimationDuration(stream, context, local_context);
  });
}

scoped_refptr<const CssValue> ParseAnimationFillMode(CssTokenStream& stream,
                                                     const CssParserContext&,
                                                     CssParserLocalContext&) {
  return ConsumeCommaSeparatedList(
      stream, [&] { return ConsumeAnimationFillMode(stream); });
}

scoped_refptr<const CssValue> ParseAnimationIterationCount(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  return ConsumeCommaSeparatedList(stream, [&] {
    return ConsumeIterationCount(stream, context, local_context);
  });
}

scoped_refptr<const CssValue> ParseAnimationName(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  return ConsumeCommaSeparatedList(stream, [&] {
    return ConsumeAnimationName(stream, context, local_context);
  });
}

scoped_refptr<const CssValue> ParseAnimationPlayState(CssTokenStream& stream,
                                                      const CssParserContext&,
                                                      CssParserLocalContext&) {
  return ConsumeCommaSeparatedList(
      stream, [&] { return ConsumeAnimationPlayState(stream); });
}

bool ParseAnimationRange(bool important,
                         CssTokenStream& stream,
                         const CssParserContext& context,
                         CssParserLocalContext& local_context,
                         std::vector<CssPropertyValue>& properties) {
  return ConsumeRangeShorthand(
      CssPropertyId::kAnimationRange,
      std::to_array({CssPropertyId::kAnimationRangeStart,
                     CssPropertyId::kAnimationRangeEnd}),
      AutoRange::kForbid, important, stream, context, local_context,
      properties);
}

scoped_refptr<const CssValue> ParseAnimationRangeEnd(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  return ConsumeCommaSeparatedList(stream, [&] {
    return ConsumeTimelineRange(stream, context, local_context, kEndOffset,
                                AutoRange::kForbid);
  });
}

scoped_refptr<const CssValue> ParseAnimationRangeStart(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  return ConsumeCommaSeparatedList(stream, [&] {
    return ConsumeTimelineRange(stream, context, local_context, kStartOffset,
                                AutoRange::kForbid);
  });
}

scoped_refptr<const CssValue> ParseAnimationTimeline(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  return ConsumeCommaSeparatedList(stream, [&] {
    return ConsumeAnimationTimeline(stream, context, local_context);
  });
}

scoped_refptr<const CssValue> ParseAnimationTimingFunction(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  return ConsumeCommaSeparatedList(stream, [&] {
    return ConsumeTimingFunction(stream, context, local_context);
  });
}

scoped_refptr<const CssValue> ParseAnimationTrigger(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  return ConsumeCommaSeparatedList(stream, [&] {
    return ConsumeAnimationTrigger(stream, context, local_context);
  });
}

bool ParseScrollTimeline(bool important,
                         CssTokenStream& stream,
                         const CssParserContext& context,
                         CssParserLocalContext& local_context,
                         std::vector<CssPropertyValue>& properties) {
  constexpr CssPropertyId kLonghands[] = {CssPropertyId::kScrollTimelineName,
                                          CssPropertyId::kScrollTimelineAxis};
  return ConsumeTimelineShorthand(CssPropertyId::kScrollTimeline, kLonghands,
                                  important, stream, context, local_context,
                                  properties);
}

scoped_refptr<const CssValue> ParseScrollTimelineAxis(CssTokenStream& stream,
                                                      const CssParserContext&,
                                                      CssParserLocalContext&) {
  return ConsumeCommaSeparatedList(stream,
                                   [&] { return ConsumeTimelineAxis(stream); });
}

scoped_refptr<const CssValue> ParseScrollTimelineName(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  return ConsumeCommaSeparatedList(stream, [&] {
    return ConsumeNoneOrDashedIdent(stream, context, local_context);
  });
}

scoped_refptr<const CssValue> ParseTimelineScope(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  if (scoped_refptr<const CssValue> none =
          ConsumeIdent<CssValueId::kNone>(stream)) {
    return none;
  }
  return ConsumeCommaSeparatedList(stream, [&] {
    return ConsumeDashedIdent(stream, context, local_context);
  });
}

bool ParseTimelineTrigger(bool important,
                          CssTokenStream& stream,
                          const CssParserContext& context,
                          CssParserLocalContext& local_context,
                          std::vector<CssPropertyValue>& properties) {
  constexpr std::array kLonghands = {
      CssPropertyId::kTimelineTriggerName,
      CssPropertyId::kTimelineTriggerSource,
      CssPropertyId::kTimelineTriggerActivationRangeStart,
      CssPropertyId::kTimelineTriggerActivationRangeEnd,
      CssPropertyId::kTimelineTriggerActiveRangeStart,
      CssPropertyId::kTimelineTriggerActiveRangeEnd,
  };
  const auto consume_range = [&](double default_offset, AutoRange auto_range) {
    return ConsumeTimelineRange(stream, context, local_context, default_offset,
                                auto_range);
  };
  std::vector<Values> lists(kLonghands.size());
  do {
    std::array<scoped_refptr<const CssValue>, kLonghands.size()> item;
    auto& [name, source, activation_start, activation_end, active_start,
           active_end] = item;
    name = ConsumeNoneOrDashedIdent(stream, context, local_context);
    source = ConsumeAnimationTimeline(stream, context, local_context);
    activation_start = consume_range(kStartOffset, AutoRange::kForbid);
    activation_end = consume_range(kEndOffset, AutoRange::kForbid);
    if (!activation_end) {
      activation_end = ImpliedRangeEnd(activation_start.get());
    }
    if (ConsumeSlashIncludingWhitespace(stream)) {
      active_start = consume_range(kStartOffset, AutoRange::kAllow);
      if (!active_start) {
        return false;
      }
      active_end = consume_range(kEndOffset, AutoRange::kAllow);
      if (!active_end) {
        active_end = ImpliedRangeEnd(active_start.get());
      }
    }
    for (size_t i = 0; i < item.size(); ++i) {
      lists[i].push_back(item[i] ? std::move(item[i])
                                 : InitialCssValue(kLonghands[i]));
    }
  } while (ConsumeCommaIncludingWhitespace(stream));
  AddLists(CssPropertyId::kTimelineTrigger, kLonghands, std::move(lists),
           important, properties);
  return true;
}

bool ParseTimelineTriggerActivationRange(
    bool important,
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context,
    std::vector<CssPropertyValue>& properties) {
  return ConsumeRangeShorthand(
      CssPropertyId::kTimelineTriggerActivationRange,
      std::to_array({CssPropertyId::kTimelineTriggerActivationRangeStart,
                     CssPropertyId::kTimelineTriggerActivationRangeEnd}),
      AutoRange::kForbid, important, stream, context, local_context,
      properties);
}

scoped_refptr<const CssValue> ParseTimelineTriggerActivationRangeEnd(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  return ParseAnimationRangeEnd(stream, context, local_context);
}

scoped_refptr<const CssValue> ParseTimelineTriggerActivationRangeStart(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  return ParseAnimationRangeStart(stream, context, local_context);
}

bool ParseTimelineTriggerActiveRange(
    bool important,
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context,
    std::vector<CssPropertyValue>& properties) {
  return ConsumeRangeShorthand(
      CssPropertyId::kTimelineTriggerActiveRange,
      std::to_array({CssPropertyId::kTimelineTriggerActiveRangeStart,
                     CssPropertyId::kTimelineTriggerActiveRangeEnd}),
      AutoRange::kAllow, important, stream, context, local_context, properties);
}

scoped_refptr<const CssValue> ParseTimelineTriggerActiveRangeEnd(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  return ConsumeCommaSeparatedList(stream, [&] {
    return ConsumeTimelineRange(stream, context, local_context, kEndOffset,
                                AutoRange::kAllow);
  });
}

scoped_refptr<const CssValue> ParseTimelineTriggerActiveRangeStart(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  return ConsumeCommaSeparatedList(stream, [&] {
    return ConsumeTimelineRange(stream, context, local_context, kStartOffset,
                                AutoRange::kAllow);
  });
}

scoped_refptr<const CssValue> ParseTimelineTriggerName(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  return ConsumeCommaSeparatedList(stream, [&] {
    return ConsumeNoneOrDashedIdent(stream, context, local_context);
  });
}

scoped_refptr<const CssValue> ParseTimelineTriggerSource(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  return ConsumeCommaSeparatedList(stream, [&] {
    return ConsumeAnimationTimeline(stream, context, local_context);
  });
}

bool ParseTransition(bool important,
                     CssTokenStream& stream,
                     const CssParserContext& context,
                     CssParserLocalContext& local_context,
                     std::vector<CssPropertyValue>& properties) {
  // transition-property comes last, as it takes nearly every identifier.
  constexpr CssPropertyId kLonghands[] = {
      CssPropertyId::kTransitionBehavior,
      CssPropertyId::kTransitionDuration,
      CssPropertyId::kTransitionTimingFunction,
      CssPropertyId::kTransitionDelay,
      CssPropertyId::kTransitionProperty,
  };
  std::vector<Values> lists =
      ConsumeAnimationItems(kLonghands, stream, context, local_context);
  if (lists.empty() || !IsValidPropertyList(lists.back())) {
    return false;
  }
  AddLists(CssPropertyId::kTransition, kLonghands, std::move(lists), important,
           properties);
  return true;
}

scoped_refptr<const CssValue> ParseTransitionBehavior(CssTokenStream& stream,
                                                      const CssParserContext&,
                                                      CssParserLocalContext&) {
  return ConsumeCommaSeparatedList(
      stream, [&] { return ConsumeTransitionBehavior(stream); });
}

scoped_refptr<const CssValue> ParseTransitionDelay(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  return ConsumeCommaSeparatedList(stream, [&] {
    return ConsumeTransitionTime(stream, context, local_context,
                                 CssValueRange::kAll);
  });
}

scoped_refptr<const CssValue> ParseTransitionDuration(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  return ConsumeCommaSeparatedList(stream, [&] {
    return ConsumeTransitionTime(stream, context, local_context,
                                 CssValueRange::kNonNegative);
  });
}

scoped_refptr<const CssValue> ParseTransitionProperty(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  scoped_refptr<const CssValue> list = ConsumeCommaSeparatedList(stream, [&] {
    return ConsumeTransitionProperty(stream, context, local_context);
  });
  return list && IsValidPropertyList(To<CssValueList>(*list).values())
             ? list
             : nullptr;
}

scoped_refptr<const CssValue> ParseTransitionTimingFunction(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  return ParseAnimationTimingFunction(stream, context, local_context);
}

bool ParseViewTimeline(bool important,
                       CssTokenStream& stream,
                       const CssParserContext& context,
                       CssParserLocalContext& local_context,
                       std::vector<CssPropertyValue>& properties) {
  constexpr CssPropertyId kLonghands[] = {CssPropertyId::kViewTimelineName,
                                          CssPropertyId::kViewTimelineAxis,
                                          CssPropertyId::kViewTimelineInset};
  return ConsumeTimelineShorthand(CssPropertyId::kViewTimeline, kLonghands,
                                  important, stream, context, local_context,
                                  properties);
}

scoped_refptr<const CssValue> ParseViewTimelineAxis(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  return ParseScrollTimelineAxis(stream, context, local_context);
}

scoped_refptr<const CssValue> ParseViewTimelineInset(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  return ConsumeCommaSeparatedList(stream, [&] {
    return ConsumeTimelineInset(stream, context, local_context);
  });
}

scoped_refptr<const CssValue> ParseViewTimelineName(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  return ParseScrollTimelineName(stream, context, local_context);
}

}  // namespace css_property_parsers

}  // namespace mitto
