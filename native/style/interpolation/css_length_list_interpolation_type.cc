// Copyright 2015 The Chromium Authors
// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/animation/css_length_list_interpolation_type.cc
// Upstream: third_party/blink/renderer/core/animation/css_position_axis_list_interpolation_type.cc
// Upstream: third_party/blink/renderer/core/animation/length_list_property_functions.cc

#include "mitto/style/interpolation/css_length_list_interpolation_type.h"

#include <stddef.h>

#include <memory>
#include <utility>

#include "base/check_op.h"
#include "base/memory/ref_counted.h"
#include "base/memory/scoped_refptr.h"
#include "base/notreached.h"
#include "mitto/css/css_identifier_value.h"
#include "mitto/css/css_property_id.h"
#include "mitto/css/css_value.h"
#include "mitto/css/css_value_id.h"
#include "mitto/css/css_value_list.h"
#include "mitto/css/css_value_pair.h"
#include "mitto/style/css_length_value.h"
#include "mitto/style/css_to_length_conversion_data.h"
#include "mitto/style/interpolation/interpolable_length.h"
#include "mitto/style/interpolation/interpolable_list.h"
#include "mitto/style/interpolation/interpolable_value.h"
#include "mitto/style/interpolation/interpolation_environment.h"
#include "mitto/style/interpolation/interpolation_value.h"
#include "mitto/style/length.h"
#include "mitto/style/style_builder.h"
#include "mitto/style/style_resolver_state.h"

namespace mitto {

namespace {

// The value that a list of lengths stands for.
enum class Form {
  // Any number of lengths that are no less than 0.
  kDashes,
  // Two of them.
  kRadius,
  // A horizontal and a vertical position.
  kPosition,
  // One axis of the position of any number of layers.
  kPositionAxes,
  // A position and a depth.
  kTransformOrigin,
};

Form FormOf(CssPropertyId property_id) {
  switch (property_id) {
    case CssPropertyId::kBackgroundPositionX:
    case CssPropertyId::kBackgroundPositionY:
    case CssPropertyId::kWebkitMaskPositionX:
    case CssPropertyId::kWebkitMaskPositionY:
      return Form::kPositionAxes;
    case CssPropertyId::kBorderBottomLeftRadius:
    case CssPropertyId::kBorderBottomRightRadius:
    case CssPropertyId::kBorderTopLeftRadius:
    case CssPropertyId::kBorderTopRightRadius:
      return Form::kRadius;
    case CssPropertyId::kObjectPosition:
    case CssPropertyId::kOffsetAnchor:
    case CssPropertyId::kOffsetPosition:
    case CssPropertyId::kPerspectiveOrigin:
      return Form::kPosition;
    case CssPropertyId::kStrokeDasharray:
      return Form::kDashes;
    case CssPropertyId::kTransformOrigin:
      return Form::kTransformOrigin;
    default:
      NOTREACHED();
  }
}

std::unique_ptr<InterpolableLength> ConvertPositionAxis(const CssValue& value) {
  if (const auto* const pair = DynamicTo<CssValuePair>(&value)) {
    std::unique_ptr<InterpolableLength> offset =
        InterpolableLength::MaybeConvertCssValue(pair->Second());
    const CssValueId edge = To<CssIdentifierValue>(pair->First()).value_id();
    if (edge == CssValueId::kRight || edge == CssValueId::kBottom) {
      offset->SubtractFromOneHundredPercent();
    }
    return offset;
  }
  const auto* const identifier = DynamicTo<CssIdentifierValue>(&value);
  if (!identifier) {
    return InterpolableLength::MaybeConvertCssValue(value);
  }
  switch (identifier->value_id()) {
    case CssValueId::kLeft:
    case CssValueId::kTop:
      return InterpolableLength::CreatePercent(0);
    case CssValueId::kCenter:
      return InterpolableLength::CreatePercent(50);
    case CssValueId::kRight:
    case CssValueId::kBottom:
      return InterpolableLength::CreatePercent(100);
    default:
      NOTREACHED();
  }
}

// None for a value without lengths, such as `none` or `auto`, or with a dash
// that is the result of a calculation with numbers, such as calc(10).
InterpolableList::Items ConvertLengths(Form form, const CssValue& value) {
  InterpolableList::Items lengths;
  const auto* const list = DynamicTo<CssValueList>(&value);
  const auto* const pair = DynamicTo<CssValuePair>(&value);
  switch (form) {
    case Form::kDashes:
      if (list) {
        for (const scoped_refptr<const CssValue>& item : *list) {
          std::unique_ptr<InterpolableLength> length =
              InterpolableLength::MaybeConvertCssValue(*item);
          if (!length) {
            return {};
          }
          lengths.push_back(std::move(length));
        }
      }
      break;
    case Form::kRadius:
      if (pair) {
        lengths.push_back(
            InterpolableLength::MaybeConvertCssValue(pair->First()));
        lengths.push_back(
            InterpolableLength::MaybeConvertCssValue(pair->Second()));
      }
      break;
    case Form::kPosition:
      if (pair) {
        lengths.push_back(ConvertPositionAxis(pair->First()));
        lengths.push_back(ConvertPositionAxis(pair->Second()));
      }
      break;
    case Form::kPositionAxes:
      if (!list) {
        lengths.push_back(ConvertPositionAxis(value));
        break;
      }
      for (const scoped_refptr<const CssValue>& item : *list) {
        lengths.push_back(ConvertPositionAxis(*item));
      }
      break;
    case Form::kTransformOrigin: {
      const auto& origin = To<CssValueList>(value);
      DCHECK_GE(origin.size(), 2u);
      lengths.push_back(ConvertPositionAxis(origin.Item(0)));
      lengths.push_back(ConvertPositionAxis(origin.Item(1)));
      lengths.push_back(
          origin.size() > 2
              ? InterpolableLength::MaybeConvertCssValue(origin.Item(2))
              : InterpolableLength::CreatePixels(0));
      break;
    }
  }
  return lengths;
}

scoped_refptr<const CssValue> CreateCssValue(Form form,
                                             CssValueList::Values lengths) {
  switch (form) {
    case Form::kDashes:
    case Form::kPositionAxes:
      return base::MakeRefCounted<CssValueList>(CssValueList::Separator::kComma,
                                                std::move(lengths));
    case Form::kRadius:
    case Form::kPosition:
      DCHECK_EQ(lengths.size(), 2u);
      return base::MakeRefCounted<CssValuePair>(
          std::move(lengths[0]), std::move(lengths[1]),
          CssValuePair::IdenticalValuesPolicy::kKeepIdenticalValues);
    case Form::kTransformOrigin:
      DCHECK_EQ(lengths.size(), 3u);
      return base::MakeRefCounted<CssValueList>(CssValueList::Separator::kSpace,
                                                std::move(lengths));
  }
}

InterpolationValue ValueOf(InterpolableList::Items lengths) {
  return lengths.empty()
             ? InterpolationValue()
             : InterpolationValue(
                   std::make_unique<InterpolableList>(std::move(lengths)));
}

}  // namespace

InterpolationValue CssLengthListInterpolationType::MaybeConvertNeutral(
    const InterpolationValue& underlying) const {
  if (!underlying) {
    return {};
  }
  if (!is_additive_) {
    return InterpolationValue(underlying.interpolable_value->Clone());
  }
  const size_t length =
      InterpolableList::From(*underlying.interpolable_value).items().size();
  InterpolableList::Items lengths;
  for (size_t i = 0; i < length; ++i) {
    lengths.push_back(InterpolableLength::CreateNeutral());
  }
  return ValueOf(std::move(lengths));
}

InterpolationValue CssLengthListInterpolationType::MaybeConvertValue(
    const CssValue& value,
    const InterpolationEnvironment& environment) const {
  return ValueOf(ConvertLengths(FormOf(environment.property().id()), value));
}

PairwiseInterpolationValue CssLengthListInterpolationType::MaybeMergeSingles(
    InterpolationValue start,
    InterpolationValue end) const {
  return InterpolableList::MaybeMerge(
      std::move(start), std::move(end),
      [](std::unique_ptr<InterpolableValue> start_item,
         std::unique_ptr<InterpolableValue> end_item) {
        return InterpolableLength::MaybeMerge(
            InterpolableLength::From(std::move(start_item)),
            InterpolableLength::From(std::move(end_item)));
      });
}

void CssLengthListInterpolationType::Composite(
    InterpolationValue& underlying,
    double underlying_fraction,
    InterpolationValue value,
    double interpolation_fraction) const {
  if (!is_additive_) {
    underlying = std::move(value);
    return;
  }
  InterpolableList::Composite(underlying, underlying_fraction, std::move(value),
                              [](const InterpolableValue& a,
                                 const InterpolableValue& b) { return true; });
}

void CssLengthListInterpolationType::Apply(
    const InterpolationValue& value,
    InterpolationEnvironment& environment) const {
  StyleResolverState& state = environment.state();
  const CssToLengthConversionData& resolver = state.LengthConversionData();
  const Form form = FormOf(environment.property().id());
  const Length::ValueRange range =
      form == Form::kDashes || form == Form::kRadius
          ? Length::ValueRange::kNonNegative
          : Length::ValueRange::kAll;
  CssValueList::Values lengths;
  for (const std::unique_ptr<InterpolableValue>& item :
       InterpolableList::From(*value.interpolable_value).items()) {
    lengths.push_back(CssValueOfLength(
        InterpolableLength::From(*item).CreateLength(resolver, range),
        resolver.zoom()));
  }
  ApplyProperty(environment.property(),
                *CreateCssValue(form, std::move(lengths)), state);
}

}  // namespace mitto
