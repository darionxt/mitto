// Copyright 2016 The Chromium Authors
// Copyright 2015 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/animation/css_image_list_interpolation_type.cc
// Upstream: third_party/blink/renderer/core/animation/image_list_property_functions.h

#include "mitto/style/interpolation/css_image_list_interpolation_type.h"

#include <memory>
#include <utility>

#include "base/check_op.h"
#include "base/memory/ref_counted.h"
#include "base/memory/scoped_refptr.h"
#include "mitto/css/css_property_id.h"
#include "mitto/css/css_value.h"
#include "mitto/css/css_value_list.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/fill_layers.h"
#include "mitto/style/interpolation/interpolable_image.h"
#include "mitto/style/interpolation/interpolable_list.h"
#include "mitto/style/interpolation/interpolable_value.h"
#include "mitto/style/interpolation/interpolation_environment.h"
#include "mitto/style/interpolation/interpolation_value.h"
#include "mitto/style/style_builder.h"
#include "mitto/style/style_image.h"

namespace mitto {

namespace {

// Unlike one image of its own, one in a list goes over only if it is a url().
constexpr auto kKinds = InterpolableImage::Kinds::kUrls;

InterpolationValue ValueOf(InterpolableList::Items items) {
  return InterpolationValue(
      std::make_unique<InterpolableList>(std::move(items)));
}

}  // namespace

InterpolationValue CssImageListInterpolationType::MaybeConvertNeutral(
    const InterpolationValue& underlying) const {
  return underlying ? InterpolationValue(underlying.interpolable_value->Clone())
                    : InterpolationValue();
}

InterpolationValue CssImageListInterpolationType::MaybeConvertStyle(
    const ComputedStyle& style,
    const InterpolationEnvironment& environment) const {
  DCHECK_EQ(environment.property().id(), CssPropertyId::kBackgroundImage);
  InterpolableList::Items items;
  for (const FillLayer& layer : style.BackgroundLayers().Layers()) {
    if (!layer.set_properties.Has(FillLayer::Property::kImage)) {
      break;
    }
    std::unique_ptr<InterpolableValue> item =
        InterpolableImage::MaybeConvertStyleImage(layer.image.get(), kKinds);
    if (!item) {
      return {};
    }
    items.push_back(std::move(item));
  }
  return items.empty() ? InterpolationValue() : ValueOf(std::move(items));
}

InterpolationValue CssImageListInterpolationType::MaybeConvertValue(
    const CssValue& value,
    const InterpolationEnvironment& environment) const {
  InterpolableList::Items items;
  const auto append = [&items](const CssValue& image) {
    std::unique_ptr<InterpolableValue> item =
        InterpolableImage::MaybeConvertCssValue(image, kKinds);
    if (!item) {
      return false;
    }
    items.push_back(std::move(item));
    return true;
  };
  if (const auto* const layers = DynamicTo<CssValueList>(&value)) {
    for (const scoped_refptr<const CssValue>& image : *layers) {
      if (!append(*image)) {
        return {};
      }
    }
  } else if (!append(value)) {
    return {};
  }
  return ValueOf(std::move(items));
}

PairwiseInterpolationValue CssImageListInterpolationType::MaybeMergeSingles(
    InterpolationValue start,
    InterpolationValue end) const {
  return InterpolableList::MaybeMerge(std::move(start), std::move(end),
                                      InterpolableImage::MaybeMerge);
}

void CssImageListInterpolationType::Composite(
    InterpolationValue& underlying,
    double underlying_fraction,
    InterpolationValue value,
    double interpolation_fraction) const {
  underlying = std::move(value);
}

void CssImageListInterpolationType::Apply(
    const InterpolationValue& value,
    InterpolationEnvironment& environment) const {
  CssValueList::Values images;
  for (const std::unique_ptr<InterpolableValue>& item :
       InterpolableList::From(*value.interpolable_value).items()) {
    images.push_back(InterpolableImage::From(*item).CreateCssValue());
  }
  ApplyProperty(environment.property(),
                *base::MakeRefCounted<CssValueList>(
                    CssValueList::Separator::kComma, std::move(images)),
                environment.state());
}

}  // namespace mitto
