// Copyright 2025 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/animation/css_border_shape_interpolation_type.cc

#include "mitto/style/interpolation/css_border_shape_interpolation_type.h"

#include <stddef.h>

#include <array>
#include <memory>
#include <utility>

#include "base/check_op.h"
#include "base/memory/ref_counted.h"
#include "base/memory/scoped_refptr.h"
#include "mitto/css/css_identifier_value.h"
#include "mitto/css/css_value.h"
#include "mitto/css/css_value_id.h"
#include "mitto/css/css_value_list.h"
#include "mitto/css/css_value_pair.h"
#include "mitto/style/css_to_length_conversion_data.h"
#include "mitto/style/interpolation/interpolable_list.h"
#include "mitto/style/interpolation/interpolable_shape.h"
#include "mitto/style/interpolation/interpolable_value.h"
#include "mitto/style/interpolation/interpolation_environment.h"
#include "mitto/style/interpolation/interpolation_value.h"
#include "mitto/style/interpolation/shape_interpolation_functions.h"
#include "mitto/style/style_builder.h"
#include "mitto/style/style_resolver_state.h"

namespace mitto {

namespace {

// What of the outer and of the inner shape does not go over. `none` has no
// shapes and nothing of this.
class BorderShapeForms final : public NonInterpolableValue {
 public:
  using Forms = std::array<scoped_refptr<const NonInterpolableValue>, 2>;

  explicit BorderShapeForms(Forms forms) : forms_(std::move(forms)) {}

  static const Forms& Of(const InterpolationValue& value) {
    return static_cast<const BorderShapeForms&>(*value.non_interpolable_value)
        .forms_;
  }

 private:
  ~BorderShapeForms() override = default;

  const Forms forms_;
};

InterpolationValue NoShapes() {
  return InterpolationValue(
      std::make_unique<InterpolableList>(InterpolableList::Items()));
}

// Whether two values have shapes that go over into each other, or none.
bool AreCompatible(const InterpolationValue& a, const InterpolationValue& b) {
  if (!a.non_interpolable_value || !b.non_interpolable_value) {
    return !a.non_interpolable_value && !b.non_interpolable_value;
  }
  const BorderShapeForms::Forms& a_forms = BorderShapeForms::Of(a);
  const BorderShapeForms::Forms& b_forms = BorderShapeForms::Of(b);
  return AreShapesCompatible(*a_forms[0], *b_forms[0]) &&
         AreShapesCompatible(*a_forms[1], *b_forms[1]);
}

ShapeInBox BoxedShapeOf(const CssValue& value, CssValueId default_box) {
  const auto* const pair = DynamicTo<CssValuePair>(&value);
  return pair
             ? ShapeInBox{.shape = base::WrapRefCounted(&pair->First()),
                          .box =
                              To<CssIdentifierValue>(pair->Second()).value_id()}
             : ShapeInBox{.shape = base::WrapRefCounted(&value),
                          .box = default_box};
}

}  // namespace

InterpolationValue CssBorderShapeInterpolationType::MaybeConvertNeutral(
    const InterpolationValue& underlying) const {
  if (!underlying) {
    return {};
  }
  InterpolableList::Items shapes;
  for (const std::unique_ptr<InterpolableValue>& shape :
       InterpolableList::From(*underlying.interpolable_value).items()) {
    shapes.push_back(InterpolableShape::From(*shape).CreateNeutral());
  }
  return InterpolationValue(
      std::make_unique<InterpolableList>(std::move(shapes)),
      underlying.non_interpolable_value);
}

InterpolationValue CssBorderShapeInterpolationType::MaybeConvertValue(
    const CssValue& value,
    const InterpolationEnvironment& environment) const {
  if (CssIdentifierValue::Is(value)) {
    return NoShapes();
  }
  std::array<ShapeInBox, 2> shapes;
  if (const auto* const list = DynamicTo<CssValueList>(&value)) {
    DCHECK_EQ(list->size(), 2u);
    shapes = {BoxedShapeOf(list->First(), CssValueId::kBorderBox),
              BoxedShapeOf(list->Last(), CssValueId::kPaddingBox)};
  } else {
    shapes.fill(BoxedShapeOf(value, CssValueId::kHalfBorderBox));
  }

  InterpolableList::Items items;
  BorderShapeForms::Forms forms;
  for (size_t i = 0; i < shapes.size(); ++i) {
    InterpolationValue shape = ConvertBasicShape(shapes[i]);
    if (!shape) {
      shape = ConvertShapeCommands(shapes[i],
                                   environment.state().LengthConversionData());
    }
    if (!shape) {
      return {};
    }
    items.push_back(std::move(shape.interpolable_value));
    forms[i] = std::move(shape.non_interpolable_value);
  }
  return InterpolationValue(
      std::make_unique<InterpolableList>(std::move(items)),
      base::MakeRefCounted<BorderShapeForms>(std::move(forms)));
}

PairwiseInterpolationValue CssBorderShapeInterpolationType::MaybeMergeSingles(
    InterpolationValue start,
    InterpolationValue end) const {
  if (!AreCompatible(start, end)) {
    return {};
  }
  return PairwiseInterpolationValue(std::move(start.interpolable_value),
                                    std::move(end.interpolable_value),
                                    std::move(start.non_interpolable_value));
}

void CssBorderShapeInterpolationType::Composite(
    InterpolationValue& underlying,
    double underlying_fraction,
    InterpolationValue value,
    double interpolation_fraction) const {
  if (!AreCompatible(underlying, value)) {
    underlying = std::move(value);
    return;
  }
  underlying.interpolable_value->ScaleAndAdd(underlying_fraction,
                                             *value.interpolable_value);
}

void CssBorderShapeInterpolationType::Apply(
    const InterpolationValue& value,
    InterpolationEnvironment& environment) const {
  StyleResolverState& state = environment.state();
  if (!value.non_interpolable_value) {
    ApplyProperty(environment.property(),
                  *base::MakeRefCounted<CssIdentifierValue>(CssValueId::kNone),
                  state);
    return;
  }
  const InterpolableList::Items& items =
      InterpolableList::From(*value.interpolable_value).items();
  const BorderShapeForms::Forms& forms = BorderShapeForms::Of(value);
  CssValueList::Values shapes;
  for (size_t i = 0; i < forms.size(); ++i) {
    const ShapeInBox shape =
        CreateShape(*items[i], *forms[i], state.LengthConversionData());
    shapes.push_back(base::MakeRefCounted<CssValuePair>(
        shape.shape, base::MakeRefCounted<CssIdentifierValue>(shape.box),
        CssValuePair::IdenticalValuesPolicy::kKeepIdenticalValues));
  }
  ApplyProperty(environment.property(),
                *base::MakeRefCounted<CssValueList>(
                    CssValueList::Separator::kSpace, std::move(shapes)),
                state);
}

}  // namespace mitto
