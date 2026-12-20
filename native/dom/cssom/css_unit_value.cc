// Copyright 2016 The Chromium Authors
// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/dom/cssom/css_unit_value.h"

#include "base/strings/strcat.h"
#include "base/strings/utf_string_conversions.h"
#include "mitto/bindings/exception_state.h"
#include "mitto/bindings/v8_css_unit_value.h"
#include "mitto/css/css_primitive_value.h"
#include "mitto/dom/cssom/css_math_value.h"

namespace mitto {

// static
CSSUnitValue* CSSUnitValue::Create(double value, CssUnit unit) {
  return bindings::MakeGarbageCollected<CSSUnitValue>(value, unit);
}

// static
CSSUnitValue* CSSUnitValue::Create(double value,
                                   const std::u16string& unit,
                                   bindings::ExceptionState& exception_state) {
  const CssUnit internal_unit = NumericUnitFromName(unit);
  if (internal_unit == CssUnit::kUnknown) {
    exception_state.ThrowTypeError(
        base::StrCat({"Invalid unit: ", base::UTF16ToUTF8(unit)}));
    return nullptr;
  }
  return Create(value, internal_unit);
}

// static
const CSSUnitValue* CSSUnitValue::From(const CSSNumericValue& value) {
  return value.GetKind() == Kind::kUnit
             ? static_cast<const CSSUnitValue*>(&value)
             : nullptr;
}

CSSUnitValue::CSSUnitValue(double value, CssUnit unit)
    : CSSNumericValue(Kind::kUnit, CSSNumericValueType(unit)),
      value_(value),
      unit_(unit) {}

CSSUnitValue::~CSSUnitValue() = default;

const bindings::WrapperTypeInfo* CSSUnitValue::GetWrapperTypeInfo() const {
  return &bindings::V8CSSUnitValue::kWrapperTypeInfo;
}

scoped_refptr<const CssValue> CSSUnitValue::ToCssValue() const {
  return CssNumericLiteralValue::Create(value_, unit_);
}

CSSNumericValue* CSSUnitValue::Negate() {
  return Create(-value_, unit_);
}

CSSNumericValue* CSSUnitValue::Invert() {
  if (unit_ != CssUnit::kNumber) {
    return CSSMathInvert::Create(this);
  }
  return value_ == 0 ? nullptr : Create(1.0 / value_, unit_);
}

std::optional<CSSNumericSumValue> CSSUnitValue::SumValue() const {
  CSSNumericSumValue::Term term{value_ * ConversionToCanonicalUnits(unit_)};
  if (unit_ != CssUnit::kNumber) {
    const CssUnit canonical = CanonicalUnitFor(CssUnitCategoryOf(unit_));
    term.units[canonical == CssUnit::kUnknown ? unit_ : canonical] = 1;
  }
  return CSSNumericSumValue{{std::move(term)}};
}

bool CSSUnitValue::EqualsValue(const CSSNumericValue& other) const {
  const CSSUnitValue* const other_value = From(other);
  return other_value && value_ == other_value->value_ &&
         unit_ == other_value->unit_;
}

std::shared_ptr<CssMathNode> CSSUnitValue::ToMathNode() const {
  // Blink makes a node of it, and crashes when that stands in a sum.
  return unit_ == CssUnit::kFlex ? nullptr : CreateMathLiteral(value_, unit_);
}

void CSSUnitValue::AppendCssText(Wrapping wrapping,
                                 std::u16string& result) const {
  result += ToCssValue()->CssText();
}

// static
std::u16string CSSUnitValue::UnitName(CssUnit unit) {
  switch (unit) {
    case CssUnit::kNumber:
      return u"number";
    case CssUnit::kPercentage:
      return u"percent";
    default:
      return base::ASCIIToUTF16(CssUnitName(unit));
  }
}

}  // namespace mitto
