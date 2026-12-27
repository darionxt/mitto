// Copyright 2016 The Chromium Authors
// Copyright 2017 The Chromium Authors
// Copyright 2015 The Chromium Authors
// Copyright 2019 The Chromium Authors
// Copyright 2018 The Chromium Authors
// Copyright 2023 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/animation/css_angle_interpolation_type.cc
// Upstream: third_party/blink/renderer/core/animation/css_color_interpolation_type.cc
// Upstream: third_party/blink/renderer/core/animation/css_custom_length_interpolation_type.cc
// Upstream: third_party/blink/renderer/core/animation/css_custom_list_interpolation_type.cc
// Upstream: third_party/blink/renderer/core/animation/css_custom_transform_function_interpolation_type.cc
// Upstream: third_party/blink/renderer/core/animation/css_custom_transform_interpolation_type.cc
// Upstream: third_party/blink/renderer/core/animation/css_length_interpolation_type.cc
// Upstream: third_party/blink/renderer/core/animation/css_number_interpolation_type.cc
// Upstream: third_party/blink/renderer/core/animation/css_percentage_interpolation_type.cc
// Upstream: third_party/blink/renderer/core/animation/css_resolution_interpolation_type.cc
// Upstream: third_party/blink/renderer/core/animation/css_time_interpolation_type.cc
// Upstream: third_party/blink/renderer/core/animation/css_transform_interpolation_type.h
// Upstream: third_party/blink/renderer/core/animation/css_var_cycle_interpolation_type.cc
// Upstream: third_party/blink/renderer/core/animation/interpolation_types_map.cc

#include "mitto/style/interpolation/registered_interpolation_types.h"

#include <stddef.h>

#include <cmath>
#include <memory>
#include <optional>
#include <utility>
#include <vector>

#include "base/check_op.h"
#include "base/memory/raw_ptr_exclusion.h"
#include "base/memory/ref_counted.h"
#include "base/memory/scoped_refptr.h"
#include "base/notreached.h"
#include "mitto/css/color.h"
#include "mitto/css/css_color_values.h"
#include "mitto/css/css_function_value.h"
#include "mitto/css/css_identifier_value.h"
#include "mitto/css/css_length_resolver.h"
#include "mitto/css/css_primitive_value.h"
#include "mitto/css/css_syntax_definition.h"
#include "mitto/css/css_token.h"
#include "mitto/css/css_unparsed_declaration_value.h"
#include "mitto/css/css_value.h"
#include "mitto/css/css_value_id.h"
#include "mitto/css/css_value_list.h"
#include "mitto/css/css_variable_data.h"
#include "mitto/css/css_wide_keyword_value.h"
#include "mitto/style/css_length_conversion.h"
#include "mitto/style/css_to_length_conversion_data.h"
#include "mitto/style/interpolation/color_property_functions.h"
#include "mitto/style/interpolation/composite_operation.h"
#include "mitto/style/interpolation/css_color_interpolation_type.h"
#include "mitto/style/interpolation/css_default_interpolation_type.h"
#include "mitto/style/interpolation/interpolable_color.h"
#include "mitto/style/interpolation/interpolable_length.h"
#include "mitto/style/interpolation/interpolable_list.h"
#include "mitto/style/interpolation/interpolable_transform.h"
#include "mitto/style/interpolation/interpolable_value.h"
#include "mitto/style/interpolation/interpolation.h"
#include "mitto/style/interpolation/interpolation_environment.h"
#include "mitto/style/interpolation/interpolation_type.h"
#include "mitto/style/interpolation/interpolation_value.h"
#include "mitto/style/interpolation/registered_interpolation_type.h"
#include "mitto/style/style_color.h"
#include "mitto/style/style_resolver_state.h"
#include "mitto/style/style_tree_id.h"
#include "mitto/style/transform_blending.h"
#include "mitto/style/transform_operations.h"
#include "ui/gfx/geometry/size_f.h"

namespace mitto {

namespace {

// CSSVarCycleInterpolationType: a value that refers back to its own property.
// A keyframe that has one unsets the property all the way to the next one.
class CycleType final : public InterpolationType {
 public:
  constexpr CycleType() = default;
  ~CycleType() = default;

  // InterpolationType:
  InterpolationValue MaybeConvertSingle(
      const KeyframeValue& keyframe,
      const InterpolationValue& underlying,
      InterpolationEnvironment& environment) const override {
    return IsInCycle(keyframe, environment) ? Detected() : InterpolationValue();
  }
  PairwiseInterpolationValue MaybeConvertPairwise(
      const KeyframeValue& start,
      const KeyframeValue& end,
      const InterpolationValue& underlying,
      InterpolationEnvironment& environment) const override {
    // Always both, as this also finds which of the properties that a keyframe
    // refers to are in the circle.
    const bool is_start_in_cycle = IsInCycle(start, environment);
    const bool is_end_in_cycle = IsInCycle(end, environment);
    return is_start_in_cycle || is_end_in_cycle
               ? MaybeMergeSingles(Detected(), Detected())
               : PairwiseInterpolationValue();
  }
  InterpolationValue MaybeConvertUnderlyingValue(
      InterpolationEnvironment& environment) const override {
    return {};
  }
  void Composite(InterpolationValue& underlying,
                 double underlying_fraction,
                 InterpolationValue value,
                 double interpolation_fraction) const override {
    underlying = std::move(value);
  }
  void Apply(const InterpolationValue& value,
             InterpolationEnvironment& environment) const override {
    environment.Apply(
        *base::MakeRefCounted<CssWideKeywordValue>(CssValueId::kUnset),
        StyleTreeId(), /*is_attr_tainted=*/false);
  }

 private:
  // The value has nothing to say but that it is there.
  static InterpolationValue Detected() {
    return InterpolationValue(std::make_unique<InterpolableNumber>(0));
  }

  static bool IsInCycle(const KeyframeValue& keyframe,
                        const InterpolationEnvironment& environment) {
    return !keyframe.IsNeutral() && RefersToValues(*keyframe.value) &&
           !environment.Resolve(keyframe);
  }

  // As in Blink, `revert-rule` is not among those that do.
  static bool RefersToValues(const CssValue& value) {
    if (const auto* const declaration =
            DynamicTo<CssUnparsedDeclarationValue>(&value)) {
      return declaration->VariableData().NeedsVariableResolution();
    }
    const auto* const keyword = DynamicTo<CssWideKeywordValue>(&value);
    return keyword && (keyword->value_id() == CssValueId::kRevert ||
                       keyword->value_id() == CssValueId::kRevertLayer);
  }
};

// A number, or one of a unit that all the others of its kind come to.
class NumericType final : public RegisteredInterpolationType {
 public:
  using IsOfType = bool (CssPrimitiveValue::*)() const;
  using Compute = double (*)(const CssPrimitiveValue& value,
                             const CssLengthResolver& resolver);

  // kInteger as `unit` rounds what comes out.
  constexpr NumericType(IsOfType is_of_type, Compute compute, CssUnit unit)
      : is_of_type_(is_of_type), compute_(compute), unit_(unit) {}
  ~NumericType() = default;

  // RegisteredInterpolationType:
  InterpolationValue MaybeConvertNeutral(
      const InterpolationValue& underlying) const override {
    return InterpolationValue(std::make_unique<InterpolableNumber>(0));
  }
  InterpolationValue MaybeConvertValue(
      const CssValue& value,
      const InterpolationEnvironment& environment) const override {
    const auto* const primitive = DynamicTo<CssPrimitiveValue>(&value);
    return primitive && (primitive->*is_of_type_)()
               ? InterpolationValue(std::make_unique<InterpolableNumber>(
                     compute_(*primitive,
                              environment.state().LengthConversionData())))
               : InterpolationValue();
  }
  scoped_refptr<const CssValue> CreateCssValue(
      const InterpolableValue& value,
      const InterpolationEnvironment& environment) const override {
    const double number = static_cast<const InterpolableNumber&>(value).Value();
    return CssNumericLiteralValue::Create(
        unit_ == CssUnit::kInteger ? std::round(number) : number, unit_);
  }

 private:
  const IsOfType is_of_type_;
  const Compute compute_;
  const CssUnit unit_;
};

class ColorType final : public RegisteredInterpolationType {
 public:
  constexpr ColorType() = default;
  ~ColorType() = default;

  // InterpolationType:
  PairwiseInterpolationValue MaybeMergeSingles(
      InterpolationValue start,
      InterpolationValue end) const override {
    InterpolableColor::MakeCompatible(ToColor(start), ToColor(end));
    return PairwiseInterpolationValue(std::move(start.interpolable_value),
                                      std::move(end.interpolable_value));
  }
  void Composite(InterpolationValue& underlying,
                 double underlying_fraction,
                 InterpolationValue value,
                 double interpolation_fraction) const override {
    InterpolableColor::MakeCompatibleToComposite(ToColor(underlying),
                                                 ToColor(value));
    ToColor(underlying).Composite(underlying_fraction, ToColor(value));
  }

  // RegisteredInterpolationType:
  InterpolationValue MaybeConvertNeutral(
      const InterpolationValue& underlying) const override {
    return InterpolationValue(
        std::make_unique<InterpolableColor>(Color::kTransparent));
  }
  InterpolationValue MaybeConvertValue(
      const CssValue& value,
      const InterpolationEnvironment& environment) const override {
    const std::optional<StyleColor> color =
        CssColorInterpolationType::MaybeConvertColor(value, environment);
    return color
               ? InterpolationValue(std::make_unique<InterpolableColor>(
                     *color, GetCurrentColorFor(environment.property().id(),
                                                environment.state().builder())))
               : InterpolationValue();
  }
  InterpolationValue MaybeConvertComputedValue(
      const CssValue& value,
      const InterpolationEnvironment& environment) const override {
    // As in Blink, a function that waits for currentcolor is none here.
    return DynamicTo<CssColor>(&value) || DynamicTo<CssIdentifierValue>(&value)
               ? MaybeConvertValue(value, environment)
               : InterpolationValue();
  }
  scoped_refptr<const CssValue> CreateCssValue(
      const InterpolableValue& value,
      const InterpolationEnvironment& environment) const override {
    return base::MakeRefCounted<CssColor>(
        static_cast<const InterpolableColor&>(value).Resolve());
  }

 private:
  static InterpolableColor& ToColor(const InterpolationValue& value) {
    return static_cast<InterpolableColor&>(*value.interpolable_value);
  }
};

class LengthType final : public RegisteredInterpolationType {
 public:
  constexpr LengthType() = default;
  ~LengthType() = default;

  // RegisteredInterpolationType:
  InterpolationValue MaybeConvertNeutral(
      const InterpolationValue& underlying) const override {
    return InterpolationValue(InterpolableLength::CreateNeutral());
  }
  InterpolationValue MaybeConvertValue(
      const CssValue& value,
      const InterpolationEnvironment& environment) const override {
    std::unique_ptr<InterpolableLength> length =
        InterpolableLength::MaybeConvertCssValue(value);
    return length && !length->HasPercentage()
               ? InterpolationValue(std::move(length))
               : InterpolationValue();
  }
  scoped_refptr<const CssValue> CreateCssValue(
      const InterpolableValue& value,
      const InterpolationEnvironment& environment) const override {
    return InterpolableLength::From(value).CreateCssValue();
  }
};

class LengthPercentageType final : public RegisteredInterpolationType {
 public:
  constexpr LengthPercentageType() = default;
  ~LengthPercentageType() = default;

  // InterpolationType:
  PairwiseInterpolationValue MaybeMergeSingles(
      InterpolationValue start,
      InterpolationValue end) const override {
    return InterpolableLength::MaybeMerge(
        InterpolableLength::From(std::move(start.interpolable_value)),
        InterpolableLength::From(std::move(end.interpolable_value)));
  }
  void Composite(InterpolationValue& underlying,
                 double underlying_fraction,
                 InterpolationValue value,
                 double interpolation_fraction) const override {
    // AddBeforeInterpolation() has added what is underneath.
    underlying = std::move(value);
  }

  // RegisteredInterpolationType:
  InterpolationValue MaybeConvertNeutral(
      const InterpolationValue& underlying) const override {
    return InterpolationValue(InterpolableLength::CreateNeutral());
  }
  InterpolationValue MaybeConvertValue(
      const CssValue& value,
      const InterpolationEnvironment& environment) const override {
    return InterpolationValue(InterpolableLength::MaybeConvertCssValue(value));
  }
  InterpolationValue AddBeforeInterpolation(
      InterpolationValue value,
      const InterpolationValue& underlying,
      CompositeOperation composite) const override {
    return underlying ? InterpolableLength::AddTo(underlying, std::move(value))
                      : std::move(value);
  }
  scoped_refptr<const CssValue> CreateCssValue(
      const InterpolableValue& value,
      const InterpolationEnvironment& environment) const override {
    return InterpolableLength::From(value).CreateCssValue();
  }
};

bool IsTransformFunction(const CssValue& value) {
  const auto* const function = DynamicTo<CssFunctionValue>(&value);
  if (!function) {
    return false;
  }
  switch (function->FunctionType()) {
    case CssValueId::kMatrix:
    case CssValueId::kMatrix3d:
    case CssValueId::kPerspective:
    case CssValueId::kRotate:
    case CssValueId::kRotate3d:
    case CssValueId::kRotateX:
    case CssValueId::kRotateY:
    case CssValueId::kRotateZ:
    case CssValueId::kScale:
    case CssValueId::kScale3d:
    case CssValueId::kScaleX:
    case CssValueId::kScaleY:
    case CssValueId::kScaleZ:
    case CssValueId::kSkew:
    case CssValueId::kSkewX:
    case CssValueId::kSkewY:
    case CssValueId::kTranslate:
    case CssValueId::kTranslate3d:
    case CssValueId::kTranslateX:
    case CssValueId::kTranslateY:
    case CssValueId::kTranslateZ:
      return true;
    default:
      return false;
  }
}

// One transform function, or a list of them that goes over as a whole.
class TransformType final : public RegisteredInterpolationType {
 public:
  enum class Values { kFunction, kList };

  explicit constexpr TransformType(Values values) : values_(values) {}
  ~TransformType() = default;

  // InterpolationType:
  void Composite(InterpolationValue& underlying,
                 double underlying_fraction,
                 InterpolationValue value,
                 double interpolation_fraction) const override {
    // AddBeforeInterpolation() has added what is underneath.
    underlying = std::move(value);
  }
  bool IsDiscrete(const PairwiseInterpolationValue& pair) const override {
    return InterpolableTransform::IsDiscrete(pair);
  }

  // RegisteredInterpolationType:
  InterpolationValue MaybeConvertNeutral(
      const InterpolationValue& underlying) const override {
    return ValueOf(TransformOperations());
  }
  InterpolationValue MaybeConvertValue(
      const CssValue& value,
      const InterpolationEnvironment& environment) const override {
    if (values_ == Values::kFunction) {
      if (!IsTransformFunction(value)) {
        return {};
      }
    } else {
      const auto* const list = DynamicTo<CssValueList>(&value);
      if (!list || !IsTransformFunction(list->Item(0))) {
        return {};
      }
    }
    return ValueOf(CreateTransformOperations(
        value, environment.state().LengthConversionData().Unzoomed()));
  }
  InterpolationValue AddBeforeInterpolation(
      InterpolationValue value,
      const InterpolationValue& underlying,
      CompositeOperation composite) const override {
    if (!underlying) {
      return value;
    }
    // Two functions one after the other are no single one.
    return InterpolableTransform::AddTo(underlying, std::move(value),
                                        values_ == Values::kFunction
                                            ? CompositeOperation::kAccumulate
                                            : composite);
  }
  scoped_refptr<const CssValue> CreateCssValue(
      const InterpolableValue& value,
      const InterpolationEnvironment& environment) const override {
    const TransformOperations& operations =
        InterpolableTransform::From(value).operations();
    if (values_ == Values::kFunction) {
      // A neutral keyframe has the function underneath by now.
      CHECK_EQ(operations.size(), 1u);
      return ValueOf(operations.front());
    }
    if (operations.empty()) {
      return base::MakeRefCounted<CssIdentifierValue>(CssValueId::kNone);
    }
    CssValueList::Values functions;
    for (const TransformOperation& operation : operations) {
      functions.push_back(ValueOf(operation));
    }
    return base::MakeRefCounted<CssValueList>(CssValueList::Separator::kSpace,
                                              std::move(functions));
  }

 private:
  static InterpolationValue ValueOf(TransformOperations operations) {
    return InterpolationValue(std::make_unique<InterpolableTransform>(
        std::move(operations), BoxDependentMatrix::kDisallow));
  }
  static scoped_refptr<const CssValue> ValueOf(
      const TransformOperation& operation) {
    return operation.Value(/*zoom=*/1, gfx::SizeF());
  }

  const Values values_;
};

// Values that go over one by one, between lists of one length.
class ListType final : public RegisteredInterpolationType {
 public:
  constexpr ListType(const RegisteredInterpolationType& item_type,
                     CssValueList::Separator separator)
      : item_type_(item_type), separator_(separator) {}
  ~ListType() = default;

  // InterpolationType:
  PairwiseInterpolationValue MaybeMergeSingles(
      InterpolationValue start,
      InterpolationValue end) const override {
    if (ItemsOf(start).size() != ItemsOf(end).size()) {
      return {};
    }
    return InterpolableList::MaybeMerge(
        std::move(start), std::move(end),
        [this](std::unique_ptr<InterpolableValue> start_item,
               std::unique_ptr<InterpolableValue> end_item) {
          return item_type_.MaybeMergeSingles(
              InterpolationValue(std::move(start_item)),
              InterpolationValue(std::move(end_item)));
        },
        InterpolableList::LengthMatching::kEqual);
  }
  void Composite(InterpolationValue& underlying,
                 double underlying_fraction,
                 InterpolationValue value,
                 double interpolation_fraction) const override {
    const InterpolableList::Items& items = ItemsOf(value);
    const InterpolableList::Items& underlying_items = ItemsOf(underlying);
    if (items.size() != underlying_items.size()) {
      underlying = std::move(value);
      return;
    }
    InterpolableList::Items sum;
    for (size_t i = 0; i < items.size(); ++i) {
      InterpolationValue item(underlying_items[i]->Clone());
      item_type_.Composite(item, underlying_fraction,
                           InterpolationValue(items[i]->Clone()),
                           interpolation_fraction);
      sum.push_back(std::move(item.interpolable_value));
    }
    underlying.interpolable_value =
        std::make_unique<InterpolableList>(std::move(sum));
  }

  // RegisteredInterpolationType:
  InterpolationValue MaybeConvertNeutral(
      const InterpolationValue& underlying) const override {
    if (!underlying) {
      return {};
    }
    InterpolableList::Items items;
    for (size_t i = 0; i < ItemsOf(underlying).size(); ++i) {
      items.push_back(
          item_type_.MaybeConvertNeutral(/*underlying=*/{}).interpolable_value);
    }
    return ValueOf(std::move(items));
  }
  InterpolationValue MaybeConvertValue(
      const CssValue& value,
      const InterpolationEnvironment& environment) const override {
    return MaybeConvertItems(value, environment,
                             &RegisteredInterpolationType::MaybeConvertValue);
  }
  InterpolationValue MaybeConvertComputedValue(
      const CssValue& value,
      const InterpolationEnvironment& environment) const override {
    return MaybeConvertItems(
        value, environment,
        &RegisteredInterpolationType::MaybeConvertComputedValue);
  }
  InterpolationValue AddBeforeInterpolation(
      InterpolationValue value,
      const InterpolationValue& underlying,
      CompositeOperation composite) const override {
    if (!underlying || ItemsOf(value).size() != ItemsOf(underlying).size()) {
      return value;
    }
    InterpolableList::Items sum;
    for (size_t i = 0; i < ItemsOf(value).size(); ++i) {
      sum.push_back(item_type_
                        .AddBeforeInterpolation(
                            InterpolationValue(ItemsOf(value)[i]->Clone()),
                            InterpolationValue(ItemsOf(underlying)[i]->Clone()),
                            composite)
                        .interpolable_value);
    }
    InterpolationValue result = ValueOf(std::move(sum));
    // As in Blink, where the value goes into the list underneath.
    result.is_attr_tainted = underlying.is_attr_tainted;
    return result;
  }
  scoped_refptr<const CssValue> CreateCssValue(
      const InterpolableValue& value,
      const InterpolationEnvironment& environment) const override {
    CssValueList::Values values;
    for (const std::unique_ptr<InterpolableValue>& item :
         InterpolableList::From(value).items()) {
      values.push_back(item_type_.CreateCssValue(*item, environment));
    }
    return base::MakeRefCounted<CssValueList>(separator_, std::move(values));
  }

 private:
  using ConvertItem = InterpolationValue (RegisteredInterpolationType::*)(
      const CssValue& value,
      const InterpolationEnvironment& environment) const;

  static const InterpolableList::Items& ItemsOf(
      const InterpolationValue& value) {
    return InterpolableList::From(std::as_const(*value.interpolable_value))
        .items();
  }
  static InterpolationValue ValueOf(InterpolableList::Items items) {
    return InterpolationValue(
        std::make_unique<InterpolableList>(std::move(items)));
  }

  InterpolationValue MaybeConvertItems(
      const CssValue& value,
      const InterpolationEnvironment& environment,
      ConvertItem convert_item) const {
    const auto* const list = DynamicTo<CssValueList>(&value);
    if (!list) {
      return {};
    }
    InterpolableList::Items items;
    for (const scoped_refptr<const CssValue>& item : *list) {
      InterpolationValue converted =
          (item_type_.*convert_item)(*item, environment);
      if (!converted) {
        return {};
      }
      items.push_back(std::move(converted.interpolable_value));
    }
    return ValueOf(std::move(items));
  }

  // One of the objects below.
  RAW_PTR_EXCLUSION const RegisteredInterpolationType& item_type_;
  const CssValueList::Separator separator_;
};

constexpr CycleType kCycle;
constexpr CssDefaultInterpolationType kDefault;

constexpr NumericType kAngle(&CssPrimitiveValue::IsAngle,
                             &ComputeUnclampedDegrees,
                             CssUnit::kDegrees);
constexpr ColorType kColor;
constexpr NumericType kInteger(&CssPrimitiveValue::IsNumber,
                               &ComputeNumber,
                               CssUnit::kInteger);
constexpr LengthType kLength;
constexpr LengthPercentageType kLengthPercentage;
constexpr NumericType kNumber(&CssPrimitiveValue::IsNumber,
                              &ComputeNumber,
                              CssUnit::kNumber);
constexpr NumericType kPercentage(&CssPrimitiveValue::IsPercentage,
                                  &ComputePercentage,
                                  CssUnit::kPercentage);
constexpr NumericType kResolution(&CssPrimitiveValue::IsResolution,
                                  &ComputeDotsPerPixel,
                                  CssUnit::kDotsPerPixel);
constexpr NumericType kTime(&CssPrimitiveValue::IsTime,
                            &ComputeSeconds,
                            CssUnit::kSeconds);
constexpr TransformType kTransformFunction(TransformType::Values::kFunction);
constexpr TransformType kTransformList(TransformType::Values::kList);

// The type of a value, and of a list of such values, for any one of them.
template <const auto& type>
const InterpolationType* TypeFor(CssSyntaxRepeat repeat) {
  static constexpr ListType kSpaceSeparated(type,
                                            CssValueList::Separator::kSpace);
  static constexpr ListType kCommaSeparated(type,
                                            CssValueList::Separator::kComma);
  switch (repeat) {
    case CssSyntaxRepeat::kNone:
      return &type;
    case CssSyntaxRepeat::kSpaceSeparated:
      return &kSpaceSeparated;
    case CssSyntaxRepeat::kCommaSeparated:
      return &kCommaSeparated;
  }
  NOTREACHED();
}

// Null for a component whose values never go over smoothly.
const InterpolationType* TypeOf(const CssSyntaxComponent& component) {
  switch (component.type) {
    case CssSyntaxType::kAngle:
      return TypeFor<kAngle>(component.repeat);
    case CssSyntaxType::kColor:
      return TypeFor<kColor>(component.repeat);
    case CssSyntaxType::kInteger:
      return TypeFor<kInteger>(component.repeat);
    case CssSyntaxType::kLength:
      return TypeFor<kLength>(component.repeat);
    case CssSyntaxType::kLengthPercentage:
      return TypeFor<kLengthPercentage>(component.repeat);
    case CssSyntaxType::kNumber:
      return TypeFor<kNumber>(component.repeat);
    case CssSyntaxType::kPercentage:
      return TypeFor<kPercentage>(component.repeat);
    case CssSyntaxType::kResolution:
      return TypeFor<kResolution>(component.repeat);
    case CssSyntaxType::kTime:
      return TypeFor<kTime>(component.repeat);
    case CssSyntaxType::kTransformFunction:
      // <transform-function>+ is a <transform-list>.
      return component.repeat == CssSyntaxRepeat::kSpaceSeparated
                 ? &kTransformList
                 : TypeFor<kTransformFunction>(component.repeat);
    case CssSyntaxType::kTransformList:
      return &kTransformList;
    case CssSyntaxType::kCustomIdent:
    case CssSyntaxType::kIdent:
    case CssSyntaxType::kImage:
    case CssSyntaxType::kString:
    case CssSyntaxType::kTokenStream:
    case CssSyntaxType::kUrl:
      return nullptr;
  }
  NOTREACHED();
}

}  // namespace

std::vector<const InterpolationType*> InterpolationTypesOf(
    const CssSyntaxDefinition& syntax) {
  std::vector<const InterpolationType*> types = {&kCycle};
  for (const CssSyntaxComponent& component : syntax.Components()) {
    if (const InterpolationType* const type = TypeOf(component)) {
      types.push_back(type);
    }
  }
  types.push_back(&kDefault);
  return types;
}

}  // namespace mitto
