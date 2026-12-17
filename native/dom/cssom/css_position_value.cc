// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/dom/cssom/css_position_value.h"

#include <utility>

#include "base/memory/ref_counted.h"
#include "base/strings/strcat.h"
#include "mitto/bindings/exception_state.h"
#include "mitto/bindings/v8_css_position_value.h"
#include "mitto/css/css_value_pair.h"
#include "mitto/dom/cssom/css_numeric_value.h"
#include "mitto/dom/cssom/css_numeric_value_type.h"

namespace mitto {

namespace {

bool CheckCoordinate(const CSSNumericValue& value,
                     std::string_view name,
                     bindings::ExceptionState& exception_state) {
  if (value.NumericType().MatchesBaseTypePercentage(
          CSSNumericValueType::BaseType::kLength)) {
    return true;
  }
  exception_state.ThrowTypeError(
      base::StrCat({"Must pass length or percentage to ", name,
                    " in CSSPositionValue"}));
  return false;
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
