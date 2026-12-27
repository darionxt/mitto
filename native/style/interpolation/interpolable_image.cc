// Copyright 2016 The Chromium Authors
// Copyright 2015 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/animation/css_image_interpolation_type.cc

#include "mitto/style/interpolation/interpolable_image.h"

#include <utility>

#include "base/check_op.h"
#include "base/memory/ptr_util.h"
#include "base/memory/ref_counted.h"
#include "base/notreached.h"
#include "mitto/css/css_image_values.h"
#include "mitto/css/css_primitive_value.h"
#include "mitto/css/css_token.h"
#include "mitto/css/css_uri_value.h"
#include "mitto/css/css_value.h"
#include "mitto/style/style_image.h"

namespace mitto {

InterpolableImage::InterpolableImage(scoped_refptr<const CssValue> start,
                                     scoped_refptr<const CssValue> end,
                                     double progress)
    : start_(std::move(start)), end_(std::move(end)), progress_(progress) {}

InterpolableImage::~InterpolableImage() = default;

// static
const InterpolableImage& InterpolableImage::From(
    const InterpolableValue& value) {
  return static_cast<const InterpolableImage&>(value);
}

// static
std::unique_ptr<InterpolableValue> InterpolableImage::MaybeConvertCssValue(
    const CssValue& value,
    Kinds kinds) {
  // CSSValue::IsGradientValue()
  const bool is_gradient = CssGradientValue::Is(value) ||
                           CssDeprecatedGradientValue::Is(value) ||
                           CssColorImageValue::Is(value);
  if (!CssUriValue::Is(value) &&
      !(is_gradient && kinds == Kinds::kUrlsAndGradients)) {
    return nullptr;
  }
  scoped_refptr<const CssValue> image = base::WrapRefCounted(&value);
  return base::WrapUnique(new InterpolableImage(image, image, /*progress=*/1));
}

// static
std::unique_ptr<InterpolableValue> InterpolableImage::MaybeConvertStyleImage(
    const StyleImage* image,
    Kinds kinds) {
  return image ? MaybeConvertCssValue(image->Value(), kinds) : nullptr;
}

// static
PairwiseInterpolationValue InterpolableImage::MaybeMerge(
    std::unique_ptr<InterpolableValue> start,
    std::unique_ptr<InterpolableValue> end) {
  const InterpolableImage& from = From(*start);
  const InterpolableImage& to = From(*end);
  if (from.start_ != from.end_ || to.start_ != to.end_) {
    return {};
  }
  return PairwiseInterpolationValue(base::WrapUnique(new InterpolableImage(
                                        from.start_, to.end_, /*progress=*/0)),
                                    base::WrapUnique(new InterpolableImage(
                                        from.start_, to.end_, /*progress=*/1)));
}

scoped_refptr<const CssValue> InterpolableImage::CreateCssValue() const {
  if (start_ == end_ || progress_ <= 0) {
    return start_;
  }
  if (progress_ >= 1) {
    return end_;
  }
  return base::MakeRefCounted<CssCrossfadeValue>(
      CssCrossfadeValue::Syntax::kStandard, start_, end_,
      CssNumericLiteralValue::Create(100.0 - progress_ * 100.0,
                                     CssUnit::kPercentage));
}

std::unique_ptr<InterpolableValue> InterpolableImage::Clone() const {
  return base::WrapUnique(new InterpolableImage(start_, end_, progress_));
}

std::unique_ptr<InterpolableValue> InterpolableImage::Interpolate(
    const InterpolableValue& to,
    double progress) const {
  const InterpolableImage& other = From(to);
  DCHECK_EQ(start_, other.start_);
  DCHECK_EQ(end_, other.end_);
  return base::WrapUnique(new InterpolableImage(
      start_, end_,
      InterpolableNumber::Interpolate(progress_, other.progress_, progress)));
}

void InterpolableImage::ScaleAndAdd(double scale,
                                    const InterpolableValue& other) {
  NOTREACHED();
}

}  // namespace mitto
