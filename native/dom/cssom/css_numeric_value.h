// Copyright 2016 The Chromium Authors
// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The numeric values of the CSS Typed OM: a number with a unit, or a tree of
// calculations with such numbers as its leaves.
//
// Upstream: third_party/blink/renderer/core/css/cssom/css_numeric_value.h
// Upstream: third_party/blink/renderer/core/css/cssom/css_numeric_value.cc
// Upstream: third_party/blink/renderer/core/css/cssom/css_numeric_array.h
// Upstream: third_party/blink/renderer/core/css/cssom/css_numeric_sum_value.h

#ifndef MITTO_DOM_CSSOM_CSS_NUMERIC_VALUE_H_
#define MITTO_DOM_CSSOM_CSS_NUMERIC_VALUE_H_

#include <stddef.h>
#include <stdint.h>

#include <map>
#include <memory>
#include <optional>
#include <string>
#include <variant>
#include <vector>

#include "mitto/css/css_math_expression.h"
#include "mitto/css/css_primitive_value.h"
#include "mitto/css/css_token.h"
#include "mitto/dom/cssom/css_numeric_value_type.h"
#include "mitto/dom/cssom/css_style_value.h"
#include "mitto/dom/heap_vector.h"
#include "v8/include/cppgc/visitor.h"
#include "v8/include/v8-local-handle.h"

namespace v8 {
class Isolate;
class Object;
class Value;
}  // namespace v8

namespace mitto {

namespace bindings {
class ExceptionState;
}  // namespace bindings

class CSSMathSum;
class CSSNumericArray;
class CSSNumericValue;
class CSSUnitValue;

// https://drafts.css-houdini.org/css-typed-om-1/#typedefdef-cssnumberish
using CSSNumberish = std::variant<double, CSSNumericValue*>;

// https://drafts.css-houdini.org/css-typed-om-1/#create-a-sum-value
struct CSSNumericSumValue {
  // The power of each unit, none of them 0.
  using UnitMap = std::map<CssUnit, int>;

  struct Term {
    double value = 0;
    UnitMap units;
  };

  std::vector<Term> terms;
};

// https://drafts.css-houdini.org/css-typed-om-1/#numeric-value
class CSSNumericValue : public CSSStyleValue {
 public:
  // What a calculation stands in when its text is part of another's.
  enum class Wrapping {
    kCalc,
    kParentheses,
    // As an argument of min(), max() or clamp().
    kNone,
  };

  ~CSSNumericValue() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;

  // Null for what the Typed OM has no class for, such as anchor() or a size in
  // calc-size().
  static CSSNumericValue* FromCssValue(const CssPrimitiveValue& value);

  // https://drafts.css-houdini.org/css-typed-om-1/#rectify-a-numberish-value
  static CSSNumericValue* FromNumberish(const CSSNumberish& value);
  // Each of `values` so, in an array that a page gets to see only as the
  // values of the calculation made of it.
  static CSSNumericArray* FromNumberishes(
      const std::vector<CSSNumberish>& values);

  const CSSNumericValueType& NumericType() const { return type_; }

  // https://drafts.css-houdini.org/css-typed-om-1/#cssmath-negate
  virtual CSSNumericValue* Negate();
  // https://drafts.css-houdini.org/css-typed-om-1/#cssmath-invert
  // Null for 0.
  virtual CSSNumericValue* Invert();
  // nullopt for what no sum of terms gives.
  virtual std::optional<CSSNumericSumValue> SumValue() const = 0;
  // https://drafts.css-houdini.org/css-typed-om-1/#equal-numeric-value
  virtual bool EqualsValue(const CSSNumericValue& other) const = 0;
  // The value as a node of a calc(), or null for one that calc() cannot hold.
  virtual std::shared_ptr<CssMathNode> ToMathNode() const = 0;
  virtual void AppendCssText(Wrapping wrapping,
                             std::u16string& result) const = 0;
  // The value in `unit`, or null if it is a sum or of another type.
  CSSUnitValue* ToUnit(CssUnit unit) const;

  // The members of the interface.
  static CSSNumericValue* Parse(const std::u16string& css_text,
                                bindings::ExceptionState& exception_state);
  CSSNumericValue* Add(const std::vector<CSSNumberish>& values,
                       bindings::ExceptionState& exception_state);
  CSSNumericValue* Sub(const std::vector<CSSNumberish>& values,
                       bindings::ExceptionState& exception_state);
  CSSNumericValue* Mul(const std::vector<CSSNumberish>& values,
                       bindings::ExceptionState& exception_state);
  CSSNumericValue* Div(const std::vector<CSSNumberish>& values,
                       bindings::ExceptionState& exception_state);
  CSSNumericValue* Min(const std::vector<CSSNumberish>& values,
                       bindings::ExceptionState& exception_state);
  CSSNumericValue* Max(const std::vector<CSSNumberish>& values,
                       bindings::ExceptionState& exception_state);
  bool Equals(const std::vector<CSSNumberish>& values) const;
  CSSUnitValue* To(const std::u16string& unit,
                   bindings::ExceptionState& exception_state) const;
  CSSMathSum* ToSum(const std::vector<std::u16string>& units,
                    bindings::ExceptionState& exception_state) const;
  v8::Local<v8::Object> Type() const;
  std::u16string ToString() const final;

 protected:
  CSSNumericValue(Kind kind, const CSSNumericValueType& type);

 private:
  // The values that arithmetic of `kind` starts with: this one, or its own
  // values if it is such a calculation itself.
  CSSNumericArray* StartArithmetic(Kind kind);

  const CSSNumericValueType type_;
};

// https://drafts.css-houdini.org/css-typed-om-1/#cssnumericarray
class CSSNumericArray final : public bindings::ScriptWrappable {
 public:
  CSSNumericArray();
  ~CSSNumericArray() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
  void Trace(cppgc::Visitor* visitor) const override;

  // Only while nothing else has the array yet.
  void Append(CSSNumericValue* value) { values_.push_back(value); }

  size_t size() const { return values_.size(); }
  CSSNumericValue& operator[](size_t index) const { return *values_[index]; }

  // The members of the interface.
  uint32_t Length() const;
  CSSNumericValue* AnonymousIndexedGetter(uint32_t index) const;

 private:
  HeapVector<CSSNumericValue> values_;
};

// The unit that a name in an interface of the Typed OM is for, or kUnknown.
// https://drafts.css-houdini.org/css-typed-om-1/#create-a-cssunitvalue-from-a-pair
CssUnit NumericUnitFromName(const std::u16string& name);

// `value` from one unit in another, or nullopt if nothing converts them.
std::optional<double> ConvertNumericUnit(double value,
                                         CssUnit from,
                                         CssUnit to);

// The value that a page reads from an attribute that takes a CSSNumberish.
v8::Local<v8::Value> NumericValueToV8(CSSNumericValue* value);

}  // namespace mitto

#endif  // MITTO_DOM_CSSOM_CSS_NUMERIC_VALUE_H_
