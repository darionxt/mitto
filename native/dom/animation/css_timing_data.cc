// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/dom/animation/css_timing_data.h"

#include "mitto/css/css_primitive_value.h"
#include "mitto/css/media_values.h"
#include "mitto/style/css_length_conversion.h"

namespace mitto {

CssTimingData::CssTimingData(const StyleAnimationData* data) : data_(data) {}

CssTimingData::CssTimingData(const CssTimingData&) = default;

CssTimingData& CssTimingData::operator=(const CssTimingData&) = default;

CssTimingData::~CssTimingData() = default;

scoped_refptr<const TimingFunction> CssTimingData::Easing(size_t index) const {
  // The computed value has no relative lengths left.
  return TimingFunction::FromCssValue(
      CssFixedLengthResolver(MediaValues().LengthSizes()),
      *Item(Part::kTimingFunction, index));
}

size_t CssTimingData::CountOf(Part part) const {
  return AnimationParts(data_.get()).Count(part);
}

scoped_refptr<const CssValue> CssTimingData::Item(Part part,
                                                  size_t index) const {
  return AnimationParts(data_.get()).Item(part, index);
}

AnimationTimeDelta CssTimingData::TimeAt(Part part, size_t index) const {
  return AnimationTimeDelta::FromSeconds(
      To<CssNumericLiteralValue>(*Item(part, index)).DoubleValue());
}

}  // namespace mitto
