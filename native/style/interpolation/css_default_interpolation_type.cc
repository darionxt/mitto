// Copyright 2015 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/style/interpolation/css_default_interpolation_type.h"

#include <utility>

#include "base/check.h"
#include "base/memory/ref_counted.h"
#include "base/memory/scoped_refptr.h"
#include "mitto/css/css_value_id.h"
#include "mitto/css/css_wide_keyword_value.h"
#include "mitto/style/interpolation/interpolation.h"
#include "mitto/style/interpolation/interpolation_environment.h"
#include "mitto/style/style_tree_id.h"

namespace mitto {

namespace {

// CSSDefaultNonInterpolableValue
class HeldValue final : public NonInterpolableValue {
 public:
  HeldValue(scoped_refptr<const CssValue> value,
            StyleTreeId tree,
            bool is_attr_tainted)
      : value_(std::move(value)),
        tree_(tree),
        is_attr_tainted_(is_attr_tainted) {
    DCHECK(value_);
  }

  const CssValue& value() const { return *value_; }
  StyleTreeId tree() const { return tree_; }
  bool is_attr_tainted() const { return is_attr_tainted_; }

 private:
  ~HeldValue() override = default;

  const scoped_refptr<const CssValue> value_;
  const StyleTreeId tree_;
  const bool is_attr_tainted_;
};

}  // namespace

InterpolationValue CssDefaultInterpolationType::MaybeConvertSingle(
    const KeyframeValue& keyframe,
    const InterpolationValue& underlying,
    InterpolationEnvironment& environment) const {
  if (keyframe.IsNeutral()) {
    return {};
  }
  scoped_refptr<const CssValue> value = environment.Resolve(keyframe);
  if (!value) {
    value = base::MakeRefCounted<CssWideKeywordValue>(CssValueId::kUnset);
  }
  return InterpolationValue(
      /*interpolable_value=*/nullptr,
      base::MakeRefCounted<HeldValue>(std::move(value), keyframe.tree,
                                      keyframe.is_attr_tainted));
}

PairwiseInterpolationValue CssDefaultInterpolationType::MaybeConvertPairwise(
    const KeyframeValue& start,
    const KeyframeValue& end,
    const InterpolationValue& underlying,
    InterpolationEnvironment& environment) const {
  return {};
}

InterpolationValue CssDefaultInterpolationType::MaybeConvertUnderlyingValue(
    InterpolationEnvironment& environment) const {
  return {};
}

void CssDefaultInterpolationType::Composite(
    InterpolationValue& underlying,
    double underlying_fraction,
    InterpolationValue value,
    double interpolation_fraction) const {
  underlying = std::move(value);
}

void CssDefaultInterpolationType::Apply(
    const InterpolationValue& value,
    InterpolationEnvironment& environment) const {
  const auto& held =
      static_cast<const HeldValue&>(*value.non_interpolable_value);
  environment.Apply(held.value(), held.tree(), held.is_attr_tainted());
}

}  // namespace mitto
