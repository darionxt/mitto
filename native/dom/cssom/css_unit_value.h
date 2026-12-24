// Copyright 2016 The Chromium Authors
// Copyright 2017 The Chromium Authors
// Copyright 2015 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// CSSUnitValue: a number with a unit, a percentage or a plain number.
//
// Upstream: third_party/blink/renderer/core/css/cssom/css_unit_value.h
// Upstream: third_party/blink/renderer/core/css/cssom/css_unit_value.cc
// Upstream: third_party/blink/renderer/core/animation/length_property_functions.cc

#ifndef MITTO_DOM_CSSOM_CSS_UNIT_VALUE_H_
#define MITTO_DOM_CSSOM_CSS_UNIT_VALUE_H_

#include <memory>
#include <optional>
#include <string>

#include "base/memory/scoped_refptr.h"
#include "mitto/css/css_math_expression.h"
#include "mitto/css/css_token.h"
#include "mitto/css/css_value.h"
#include "mitto/dom/cssom/css_numeric_value.h"

namespace mitto {

namespace bindings {
class ExceptionState;
}  // namespace bindings

// https://drafts.css-houdini.org/css-typed-om-1/#cssunitvalue
class CSSUnitValue final : public CSSNumericValue {
 public:
  // `unit` is one that a page can name, as in the next one.
  static CSSUnitValue* Create(double value, CssUnit unit = CssUnit::kNumber);
  // The constructor of the interface.
  static CSSUnitValue* Create(double value,
                              const std::u16string& unit,
                              bindings::ExceptionState& exception_state);
  // `value` as one, or null if it is a calculation.
  static const CSSUnitValue* From(const CSSNumericValue& value);

  CSSUnitValue(double value, CssUnit unit);
  ~CSSUnitValue() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;

  CssUnit InternalUnit() const { return unit_; }

  // CSSStyleValue:
  scoped_refptr<const CssValue> ToCssValue() const override;
  // A value that the property has no literal for, such as -1px for a width,
  // is a calc() of it, which computes to the nearest one that it has.
  scoped_refptr<const CssValue> ToCssValueForProperty(
      CssPropertyId property) const override;

  // CSSNumericValue:
  CSSNumericValue* Negate() override;
  CSSNumericValue* Invert() override;
  std::optional<CSSNumericSumValue> SumValue() const override;
  bool EqualsValue(const CSSNumericValue& other) const override;
  std::shared_ptr<CssMathNode> ToMathNode() const override;
  void AppendCssText(Wrapping wrapping, std::u16string& result) const override;

  // The members of the interface.
  double Value() const { return value_; }
  void SetValue(double value) { value_ = value; }
  std::u16string Unit() const { return UnitName(unit_); }

  // What the interface calls `unit`.
  static std::u16string UnitName(CssUnit unit);

 private:
  double value_;
  const CssUnit unit_;
};

}  // namespace mitto

#endif  // MITTO_DOM_CSSOM_CSS_UNIT_VALUE_H_
