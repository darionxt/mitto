// Copyright 2016 The Chromium Authors
// Copyright 2015 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// An image on its way to another, of which a cross-fade() stands in between:
// https://drafts.csswg.org/css-images-4/#interpolating-images
//
// Upstream: third_party/blink/renderer/core/animation/css_image_interpolation_type.h

#ifndef MITTO_STYLE_INTERPOLATION_INTERPOLABLE_IMAGE_H_
#define MITTO_STYLE_INTERPOLATION_INTERPOLABLE_IMAGE_H_

#include <memory>

#include "base/memory/scoped_refptr.h"
#include "mitto/style/interpolation/interpolable_value.h"
#include "mitto/style/interpolation/interpolation_value.h"

namespace mitto {

class CssValue;
class StyleImage;

class InterpolableImage final : public InterpolableValue {
 public:
  enum class Kinds { kUrls, kUrlsAndGradients };

  ~InterpolableImage() override;

  // `value` as the image that it is.
  static const InterpolableImage& From(const InterpolableValue& value);

  // Null for one of another kind, such as an image-set(). An image() of a color
  // counts as a gradient.
  static std::unique_ptr<InterpolableValue> MaybeConvertCssValue(
      const CssValue& value,
      Kinds kinds);
  // `image` may be null, for none.
  static std::unique_ptr<InterpolableValue> MaybeConvertStyleImage(
      const StyleImage* image,
      Kinds kinds);
  // No value if one of them is on its way already.
  static PairwiseInterpolationValue MaybeMerge(
      std::unique_ptr<InterpolableValue> start,
      std::unique_ptr<InterpolableValue> end);

  scoped_refptr<const CssValue> CreateCssValue() const;

  // InterpolableValue:
  std::unique_ptr<InterpolableValue> Clone() const override;
  std::unique_ptr<InterpolableValue> Interpolate(
      const InterpolableValue& to,
      double progress) const override;
  // Images do not add up, so a type puts one in the place of the other.
  void ScaleAndAdd(double scale, const InterpolableValue& other) override;

 private:
  InterpolableImage(scoped_refptr<const CssValue> start,
                    scoped_refptr<const CssValue> end,
                    double progress);

  // Both are the same object for an image that is not on its way.
  const scoped_refptr<const CssValue> start_;
  const scoped_refptr<const CssValue> end_;
  const double progress_;
};

}  // namespace mitto

#endif  // MITTO_STYLE_INTERPOLATION_INTERPOLABLE_IMAGE_H_
