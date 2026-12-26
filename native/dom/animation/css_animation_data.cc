// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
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

#include "mitto/dom/animation/css_animation_data.h"

#include <limits>

#include "base/check.h"
#include "base/notreached.h"
#include "mitto/css/css_custom_ident_value.h"
#include "mitto/css/css_identifier_value.h"
#include "mitto/css/css_primitive_value.h"
#include "mitto/css/css_string_value.h"
#include "mitto/css/css_value_id.h"
#include "mitto/css/media_values.h"
#include "mitto/dom/animation/animation_time_delta.h"
#include "mitto/style/css_length_conversion.h"

namespace mitto {

namespace {

CssValueId KeywordOf(const CssValue& value) {
  const auto* const keyword = DynamicTo<CssIdentifierValue>(&value);
  return keyword ? keyword->value_id() : CssValueId::kInvalid;
}

AnimationTimeDelta ToTime(const CssValue& value) {
  return AnimationTimeDelta::FromSeconds(
      To<CssNumericLiteralValue>(value).DoubleValue());
}

Timing::PlaybackDirection ToDirection(const CssValue& value) {
  switch (KeywordOf(value)) {
    case CssValueId::kNormal:
      return Timing::PlaybackDirection::kNormal;
    case CssValueId::kReverse:
      return Timing::PlaybackDirection::kReverse;
    case CssValueId::kAlternate:
      return Timing::PlaybackDirection::kAlternate;
    case CssValueId::kAlternateReverse:
      return Timing::PlaybackDirection::kAlternateReverse;
    default:
      NOTREACHED();
  }
}

Timing::FillMode ToFillMode(const CssValue& value) {
  switch (KeywordOf(value)) {
    case CssValueId::kNone:
      return Timing::FillMode::kNone;
    case CssValueId::kForwards:
      return Timing::FillMode::kForwards;
    case CssValueId::kBackwards:
      return Timing::FillMode::kBackwards;
    case CssValueId::kBoth:
      return Timing::FillMode::kBoth;
    default:
      NOTREACHED();
  }
}

}  // namespace

CssAnimationData::CssAnimationData(const StyleAnimationData* data)
    : data_(data) {}

CssAnimationData::CssAnimationData(const CssAnimationData&) = default;

CssAnimationData& CssAnimationData::operator=(const CssAnimationData&) =
    default;

CssAnimationData::~CssAnimationData() = default;

size_t CssAnimationData::Count() const {
  return AnimationParts(data_.get()).Count(Part::kName);
}

std::optional<std::u16string> CssAnimationData::Name(size_t index) const {
  const scoped_refptr<const CssValue> name = Item(Part::kName, index);
  if (const auto* const string = DynamicTo<CssStringValue>(name.get())) {
    return string->Value();
  }
  if (const auto* const ident = DynamicTo<CssCustomIdentValue>(name.get())) {
    return ident->Value();
  }
  return std::nullopt;
}

bool CssAnimationData::HasStringForName(size_t index) const {
  return CssStringValue::Is(*Item(Part::kName, index));
}

Timing CssAnimationData::ConvertToTiming(size_t index) const {
  Timing timing;
  timing.start_delay = ToTime(*Item(Part::kDelayStart, index));
  if (const scoped_refptr<const CssValue> duration =
          Item(Part::kDuration, index);
      CssNumericLiteralValue::Is(*duration)) {
    timing.iteration_duration = ToTime(*duration);
  }
  timing.timing_function = Easing(index);
  const scoped_refptr<const CssValue> iteration_count =
      Item(Part::kIterationCount, index);
  const auto* const count =
      DynamicTo<CssNumericLiteralValue>(iteration_count.get());
  timing.iteration_count =
      count ? count->DoubleValue() : std::numeric_limits<double>::infinity();
  timing.direction = ToDirection(*Item(Part::kDirection, index));
  timing.fill_mode = ToFillMode(*Item(Part::kFillMode, index));
  timing.AssertValid();
  return timing;
}

bool CssAnimationData::IsPaused(size_t index) const {
  return KeywordOf(*Item(Part::kPlayState, index)) == CssValueId::kPaused;
}

CssAnimationData::TimelineKind CssAnimationData::Timeline(size_t index) const {
  switch (KeywordOf(*Item(Part::kTimeline, index))) {
    case CssValueId::kAuto:
      return TimelineKind::kDocument;
    case CssValueId::kNone:
      return TimelineKind::kNone;
    default:
      return TimelineKind::kScroll;
  }
}

CompositeOperation CssAnimationData::Composition(size_t index) const {
  return ToCompositeOperation(*Item(Part::kComposition, index));
}

scoped_refptr<const TimingFunction> CssAnimationData::Easing(
    size_t index) const {
  // The computed value has no relative lengths left.
  return TimingFunction::FromCssValue(
      CssFixedLengthResolver(MediaValues().LengthSizes()),
      *Item(Part::kTimingFunction, index));
}

scoped_refptr<const CssValue> CssAnimationData::Item(Part part,
                                                     size_t index) const {
  return AnimationParts(data_.get()).Item(part, index);
}

CompositeOperation ToCompositeOperation(const CssValue& value) {
  switch (KeywordOf(value)) {
    case CssValueId::kReplace:
      return CompositeOperation::kReplace;
    case CssValueId::kAdd:
      return CompositeOperation::kAdd;
    case CssValueId::kAccumulate:
      return CompositeOperation::kAccumulate;
    default:
      NOTREACHED();
  }
}

}  // namespace mitto
