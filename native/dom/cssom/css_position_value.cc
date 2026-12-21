// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/dom/cssom/css_position_value.h"

#include <utility>

#include "base/memory/ref_counted.h"
#include "base/strings/strcat.h"
#include "mitto/bindings/exception_state.h"
#include "mitto/bindings/v8_css_position_value.h"
#include "mitto/css/css_identifier_value.h"
#include "mitto/css/css_primitive_value.h"
#include "mitto/css/css_token.h"
#include "mitto/css/css_value_id.h"
#include "mitto/css/css_value_pair.h"
#include "mitto/dom/cssom/css_math_value.h"
#include "mitto/dom/cssom/css_numeric_value.h"
#include "mitto/dom/cssom/css_numeric_value_type.h"
#include "mitto/dom/cssom/css_unit_value.h"

namespace mitto {

namespace {

bool CheckCoordinate(const CSSNumericValue& value,
                     std::string_view name,
                     bindings::ExceptionState& exception_state) {
  if (value.NumericType().MatchesBaseTypePercentage(
          CSSNumericValueType::BaseType::kLength)) {
    return true;
  }
  exception_state.ThrowTypeError(base::StrCat(
      {"Must pass length or percentage to ", name, " in CSSPositionValue"}));
  return false;
}

// The coordinate that one side of a position is, or null.
CSSNumericValue* CoordinateFromCssValue(const CssValue& value) {
  const auto percentage = [](double number) {
    return CSSUnitValue::Create(number, CssUnit::kPercentage);
  };
  if (const auto* const side = DynamicTo<CssIdentifierValue>(&value)) {
    switch (side->value_id()) {
      case CssValueId::kLeft:
      case CssValueId::kTop:
        return percentage(0);
      case CssValueId::kCenter:
        return percentage(50);
      case CssValueId::kRight:
      case CssValueId::kBottom:
        return percentage(100);
      default:
        return nullptr;
    }
  }
  if (const auto* const primitive = DynamicTo<CssPrimitiveValue>(&value)) {
    return CSSNumericValue::FromCssValue(*primitive);
  }
  const auto* const pair = DynamicTo<CssValuePair>(&value);
  const auto* const side =
      pair ? DynamicTo<CssIdentifierValue>(&pair->First()) : nullptr;
  const auto* const primitive =
      pair ? DynamicTo<CssPrimitiveValue>(&pair->Second()) : nullptr;
  CSSNumericValue* const offset =
      side && primitive ? CSSNumericValue::FromCssValue(*primitive) : nullptr;
  if (!offset || side->value_id() == CssValueId::kLeft ||
      side->value_id() == CssValueId::kTop) {
    return offset;
  }
  auto* const values = bindings::MakeGarbageCollected<CSSNumericArray>();
  values->Append(percentage(100));
  values->Append(offset->Negate());
  return CSSMathSum::Create(values);
}

}  // namespace

// static
CSSPositionValue* CSSPositionValue::Create(
    CSSNumericValue* x,
    CSSNumericValue* y,
    bindings::ExceptionState& exception_state) {
  return CheckCoordinate(*x, "x", exception_state) &&
                 CheckCoordinate(*y, "y", exception_state)
             ? bindings::MakeGarbageCollected<CSSPositionValue>(x, y)
             : nullptr;
}

// static
CSSPositionValue* CSSPositionValue::FromCssValue(const CssValue& value) {
  const auto* const pair = DynamicTo<CssValuePair>(&value);
  if (!pair) {
    return nullptr;
  }
  CSSNumericValue* const x = CoordinateFromCssValue(pair->First());
  CSSNumericValue* const y = CoordinateFromCssValue(pair->Second());
  return x && y ? bindings::MakeGarbageCollected<CSSPositionValue>(x, y)
                : nullptr;
}

CSSPositionValue::CSSPositionValue(CSSNumericValue* x, CSSNumericValue* y)
    : CSSStyleValue(Kind::kPosition), x_(x), y_(y) {}

CSSPositionValue::~CSSPositionValue() = default;

const bindings::WrapperTypeInfo* CSSPositionValue::GetWrapperTypeInfo() const {
  return &bindings::V8CSSPositionValue::kWrapperTypeInfo;
}

void CSSPositionValue::Trace(cppgc::Visitor* visitor) const {
  CSSStyleValue::Trace(visitor);
  visitor->Trace(x_);
  visitor->Trace(y_);
}

scoped_refptr<const CssValue> CSSPositionValue::ToCssValue() const {
  scoped_refptr<const CssValue> x = x_->ToCssValue();
  scoped_refptr<const CssValue> y = y_->ToCssValue();
  return x && y ? base::MakeRefCounted<CssValuePair>(
                      std::move(x), std::move(y),
                      CssValuePair::IdenticalValuesPolicy::kKeepIdenticalValues)
                : nullptr;
}

void CSSPositionValue::SetX(CSSNumericValue* x,
                            bindings::ExceptionState& exception_state) {
  if (CheckCoordinate(*x, "x", exception_state)) {
    x_ = x;
  }
}

void CSSPositionValue::SetY(CSSNumericValue* y,
                            bindings::ExceptionState& exception_state) {
  if (CheckCoordinate(*y, "y", exception_state)) {
    y_ = y;
  }
}

}  // namespace mitto
