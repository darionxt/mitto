// Copyright 2014 The Chromium Authors
// Copyright 2015 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/style/interpolation/interpolation.h"

#include <utility>
#include <vector>

#include "base/check.h"
#include "base/check_op.h"
#include "base/memory/stack_allocated.h"
#include "base/no_destructor.h"
#include "mitto/css/css_value.h"
#include "mitto/css/property_registration.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/interpolation/interpolable_value.h"
#include "mitto/style/interpolation/interpolation_environment.h"
#include "mitto/style/interpolation/interpolation_type.h"
#include "mitto/style/interpolation/interpolation_types_map.h"
#include "mitto/style/interpolation/interpolation_value.h"
#include "mitto/style/interpolation/registered_interpolation_types.h"

namespace mitto {

namespace {

using InterpolationTypes = base::span<const InterpolationType* const>;

// InterpolationTypesMap::Get(): the types that the property of `environment`
// has, those of a registered one by its syntax.
class TypesOfProperty {
  STACK_ALLOCATED();

 public:
  explicit TypesOfProperty(const InterpolationEnvironment& environment) {
    if (const PropertyRegistration* const registration =
            environment.registration()) {
      registered_types_ = InterpolationTypesOf(registration->Syntax());
      types_ = registered_types_;
    } else {
      types_ = InterpolationTypesOf(environment.property().id());
    }
  }
  TypesOfProperty(const TypesOfProperty&) = delete;
  TypesOfProperty& operator=(const TypesOfProperty&) = delete;

  InterpolationTypes types() const { return types_; }

 private:
  std::vector<const InterpolationType*> registered_types_;
  InterpolationTypes types_;
};

// TypedInterpolationValue, and what UnderlyingValueOwner holds.
struct TypedValue {
  STACK_ALLOCATED();

 public:
  explicit operator bool() const { return !!type; }

  // Null for no value.
  const InterpolationType* type = nullptr;
  InterpolationValue value;
};

// `typed` if it is of `type`, or else no value.
const InterpolationValue& ValueOfType(const TypedValue& typed,
                                      const InterpolationType* type) {
  static const base::NoDestructor<InterpolationValue> no_value;
  return typed.type == type ? typed.value : *no_value;
}

struct InterpolatedValue {
  STACK_ALLOCATED();

 public:
  TypedValue value;
  double underlying_fraction = 0;
};

// By the first of `types` that takes the keyframe's value in.
TypedValue ConvertKeyframe(const KeyframeValue& keyframe,
                           InterpolationTypes types,
                           const TypedValue& underlying,
                           InterpolationEnvironment& environment) {
  for (const InterpolationType* const type : types) {
    if (keyframe.IsNeutral() && underlying.type != type) {
      continue;
    }
    InterpolationValue value = type->MaybeConvertSingle(
        keyframe, ValueOfType(underlying, type), environment);
    if (value) {
      return {.type = type, .value = std::move(value)};
    }
  }
  DCHECK(keyframe.IsNeutral());
  return {};
}

TypedValue ConvertUnderlyingValue(InterpolationTypes types,
                                  InterpolationEnvironment& environment) {
  for (const InterpolationType* const type : types) {
    InterpolationValue value = type->MaybeConvertUnderlyingValue(environment);
    if (value) {
      return {.type = type, .value = std::move(value)};
    }
  }
  return {};
}

InterpolatedValue Interpolate(const Interpolation& interpolation,
                              InterpolationTypes types,
                              const TypedValue& underlying,
                              InterpolationEnvironment& environment) {
  const KeyframeValue& start = interpolation.start;
  const KeyframeValue& end = interpolation.end;
  const double fraction = interpolation.fraction;
  DCHECK_EQ(start.jumps_halfway, end.jumps_halfway);
  DCHECK_EQ(start.type, end.type);
  if (start.jumps_halfway) {
    // That of any value, which comes last.
    types = types.last(1u);
  } else if (start.type) {
    types = base::span_from_ref(start.type);
  }
  for (const InterpolationType* const type : types) {
    if ((start.IsNeutral() || end.IsNeutral()) && underlying.type != type) {
      continue;
    }
    PairwiseInterpolationValue pair = type->MaybeConvertPairwise(
        start, end, ValueOfType(underlying, type), environment);
    if (pair) {
      InterpolationValue value(pair.start->Interpolate(*pair.end, fraction),
                               std::move(pair.non_interpolable_value));
      value.is_attr_tainted = pair.is_attr_tainted;
      return {
          .value = {.type = type, .value = std::move(value)},
          .underlying_fraction = InterpolableNumber::Interpolate(
              start.UnderlyingFraction(), end.UnderlyingFraction(), fraction)};
    }
  }
  // No type takes both in, so that one gives way to the other halfway.
  const KeyframeValue& nearer = fraction < 0.5 ? start : end;
  return {.value = ConvertKeyframe(nearer, types, underlying, environment),
          .underlying_fraction = nearer.UnderlyingFraction()};
}

}  // namespace

KeyframeValue::KeyframeValue() = default;

KeyframeValue::KeyframeValue(scoped_refptr<const CssValue> value,
                             CompositeOperation composite,
                             StyleTreeId tree,
                             scoped_refptr<const ComputedStyle> style,
                             scoped_refptr<const ComputedStyle> controls_style)
    : value(std::move(value)),
      style(std::move(style)),
      controls_style(std::move(controls_style)),
      composite(composite),
      tree(tree) {
  DCHECK(this->value);
}

KeyframeValue::KeyframeValue(const KeyframeValue&) = default;

KeyframeValue::KeyframeValue(KeyframeValue&&) = default;

KeyframeValue& KeyframeValue::operator=(const KeyframeValue&) = default;

KeyframeValue& KeyframeValue::operator=(KeyframeValue&&) = default;

KeyframeValue::~KeyframeValue() = default;

Interpolation::Interpolation(CssPropertyName property,
                             KeyframeValue start,
                             KeyframeValue end,
                             double fraction)
    : property(std::move(property)),
      start(std::move(start)),
      end(std::move(end)),
      fraction(fraction) {}

Interpolation::Interpolation(const Interpolation&) = default;

Interpolation::Interpolation(Interpolation&&) = default;

Interpolation& Interpolation::operator=(const Interpolation&) = default;

Interpolation& Interpolation::operator=(Interpolation&&) = default;

Interpolation::~Interpolation() = default;

InterpolationWay FindInterpolationWay(const KeyframeValue& start,
                                      const KeyframeValue& end,
                                      InterpolationEnvironment& environment) {
  const TypesOfProperty types(environment);
  for (const InterpolationType* const type : types.types()) {
    if (const PairwiseInterpolationValue pair = type->MaybeConvertPairwise(
            start, end, /*underlying=*/{}, environment)) {
      return {.type = type, .is_smooth = !type->IsDiscrete(pair)};
    }
  }
  return {};
}

void ApplyInterpolationStack(base::span<const Interpolation* const> stack,
                             InterpolationEnvironment& environment) {
  DCHECK(!stack.empty());
  const TypesOfProperty types_of_property(environment);
  const InterpolationTypes types = types_of_property.types();
  TypedValue underlying;
  bool should_apply = false;
  if (stack.front()->DependsOnUnderlyingValue()) {
    underlying = ConvertUnderlyingValue(types, environment);
  } else {
    underlying =
        Interpolate(*stack.front(), types, /*underlying=*/{}, environment)
            .value;
    should_apply = stack.size() == 1;
    stack = stack.subspan(1u);
  }

  for (const Interpolation* const interpolation : stack) {
    DCHECK(interpolation->DependsOnUnderlyingValue());
    InterpolatedValue current =
        Interpolate(*interpolation, types, underlying, environment);
    // As in Blink, where none of these has a value, as at a neutral keyframe of
    // a discrete property, the first interpolation does not apply either.
    if (!current.value) {
      continue;
    }
    should_apply = true;
    if (underlying.type != current.value.type) {
      underlying = std::move(current.value);
    } else {
      underlying.value.is_attr_tainted |= current.value.value.is_attr_tainted;
      underlying.type->Composite(underlying.value, current.underlying_fraction,
                                 std::move(current.value.value),
                                 interpolation->fraction);
    }
  }
  if (should_apply && underlying) {
    underlying.type->Apply(underlying.value, environment);
  }
}

}  // namespace mitto
