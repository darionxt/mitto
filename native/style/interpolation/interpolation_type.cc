// Copyright 2025 The Chromium Authors
// Copyright 2015 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/style/interpolation/interpolation_type.h"

#include <utility>

#include "base/check.h"

namespace mitto {

PairwiseInterpolationValue InterpolationType::MaybeConvertPairwise(
    const KeyframeValue& start,
    const KeyframeValue& end,
    const InterpolationValue& underlying,
    InterpolationEnvironment& environment) const {
  InterpolationValue start_value =
      MaybeConvertSingle(start, underlying, environment);
  if (!start_value) {
    return {};
  }
  InterpolationValue end_value =
      MaybeConvertSingle(end, underlying, environment);
  if (!end_value) {
    return {};
  }
  const bool is_attr_tainted =
      start_value.is_attr_tainted || end_value.is_attr_tainted;
  PairwiseInterpolationValue pair =
      MaybeMergeSingles(std::move(start_value), std::move(end_value));
  pair.is_attr_tainted = is_attr_tainted;
  return pair;
}

bool InterpolationType::IsDiscrete(
    const PairwiseInterpolationValue& pair) const {
  return false;
}

void InterpolationType::Composite(InterpolationValue& underlying,
                                  double underlying_fraction,
                                  InterpolationValue value,
                                  double interpolation_fraction) const {
  DCHECK(!underlying.non_interpolable_value);
  DCHECK(!value.non_interpolable_value);
  underlying.interpolable_value->ScaleAndAdd(underlying_fraction,
                                             *value.interpolable_value);
}

PairwiseInterpolationValue InterpolationType::MaybeMergeSingles(
    InterpolationValue start,
    InterpolationValue end) const {
  DCHECK(!start.non_interpolable_value);
  DCHECK(!end.non_interpolable_value);
  return PairwiseInterpolationValue(std::move(start.interpolable_value),
                                    std::move(end.interpolable_value));
}

}  // namespace mitto
