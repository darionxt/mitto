// Copyright 2016 The Chromium Authors
// Copyright 2017 The Chromium Authors
// Copyright 2022 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The calculations of the CSS Typed OM, which are the inner nodes of a tree of
// numeric values: sums, products, negations, inversions, min(), max() and
// clamp().
//
// Upstream: third_party/blink/renderer/core/css/cssom/css_math_value.h
// Upstream: third_party/blink/renderer/core/css/cssom/css_math_value.cc
// Upstream: third_party/blink/renderer/core/css/cssom/css_math_variadic.h
// Upstream: third_party/blink/renderer/core/css/cssom/css_math_sum.h
// Upstream: third_party/blink/renderer/core/css/cssom/css_math_sum.cc
// Upstream: third_party/blink/renderer/core/css/cssom/css_math_product.h
// Upstream: third_party/blink/renderer/core/css/cssom/css_math_product.cc
// Upstream: third_party/blink/renderer/core/css/cssom/css_math_min.h
// Upstream: third_party/blink/renderer/core/css/cssom/css_math_min.cc
// Upstream: third_party/blink/renderer/core/css/cssom/css_math_max.h
// Upstream: third_party/blink/renderer/core/css/cssom/css_math_max.cc
// Upstream: third_party/blink/renderer/core/css/cssom/css_math_negate.h
// Upstream: third_party/blink/renderer/core/css/cssom/css_math_negate.cc
// Upstream: third_party/blink/renderer/core/css/cssom/css_math_invert.h
// Upstream: third_party/blink/renderer/core/css/cssom/css_math_invert.cc
// Upstream: third_party/blink/renderer/core/css/cssom/css_math_clamp.h
// Upstream: third_party/blink/renderer/core/css/cssom/css_math_clamp.cc

#ifndef MITTO_DOM_CSSOM_CSS_MATH_VALUE_H_
#define MITTO_DOM_CSSOM_CSS_MATH_VALUE_H_

#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "base/memory/scoped_refptr.h"
#include "mitto/css/css_math_expression.h"
#include "mitto/css/css_value.h"
#include "mitto/dom/cssom/css_numeric_value.h"
#include "mitto/dom/cssom/css_numeric_value_type.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"
#include "v8/include/v8-local-handle.h"

namespace mitto {

namespace bindings {
class ExceptionState;
}  // namespace bindings

// https://drafts.css-houdini.org/css-typed-om-1/#cssmathvalue
class CSSMathValue : public CSSNumericValue {
 public:
  ~CSSMathValue() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
  scoped_refptr<const CssValue> ToCssValue() const final;

  // The member of the interface.
  std::u16string_view GetOperator() const;

  // The tree of the calculation, made with a stack of its own, since a page
  // may nest calculations as deep as it likes.
  std::shared_ptr<CssMathNode> ToMathNode() const final;

 protected:
  using CSSNumericValue::CSSNumericValue;

  // The values whose nodes make the node of this calculation, in their order.
  virtual std::vector<const CSSNumericValue*> MathOperands() const = 0;
  // The node of this calculation, made of the nodes of its operands, or null.
  virtual std::shared_ptr<CssMathNode> MathNodeOf(
      std::vector<std::shared_ptr<CssMathNode>> operands) const = 0;
};

// A calculation of one or more values.
class CSSMathVariadic : public CSSMathValue {
 public:
  ~CSSMathVariadic() override;

  void Trace(cppgc::Visitor* visitor) const override;
  bool EqualsValue(const CSSNumericValue& other) const final;

  CSSNumericArray* Values() const { return values_.Get(); }

 protected:
  CSSMathVariadic(Kind kind,
                  CSSNumericArray* values,
                  const CSSNumericValueType& type);

  std::vector<const CSSNumericValue*> MathOperands() const final;
  // The nodes of the values joined by `op`, the first one innermost.
  static std::shared_ptr<CssMathNode> ArithmeticNodeOf(
      CssMathOperator op,
      std::vector<std::shared_ptr<CssMathNode>> operands);
  // The values with a comma between them in the function `name`.
  void AppendFunctionText(std::u16string_view name,
                          std::u16string& result) const;

 private:
  const cppgc::Member<CSSNumericArray> values_;
};

// https://drafts.css-houdini.org/css-typed-om-1/#cssmathsum
class CSSMathSum final : public CSSMathVariadic {
 public:
  // Null if the types of the values, of which there is at least one, do not go
  // together.
  static CSSMathSum* Create(CSSNumericArray* values);
  static CSSMathSum* CreateOrThrow(CSSNumericArray* values,
                                   bindings::ExceptionState& exception_state);
  // The constructor of the interface.
  static CSSMathSum* Create(const std::vector<CSSNumberish>& values,
                            bindings::ExceptionState& exception_state);

  CSSMathSum(CSSNumericArray* values, const CSSNumericValueType& type);
  ~CSSMathSum() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
  std::optional<CSSNumericSumValue> SumValue() const override;
  std::shared_ptr<CssMathNode> MathNodeOf(
      std::vector<std::shared_ptr<CssMathNode>> operands) const override;
  void AppendCssText(Wrapping wrapping, std::u16string& result) const override;
};

// https://drafts.css-houdini.org/css-typed-om-1/#cssmathproduct
class CSSMathProduct final : public CSSMathVariadic {
 public:
  // Null if the types of the values, of which there is at least one, do not go
  // together.
  static CSSMathProduct* Create(CSSNumericArray* values);
  static CSSMathProduct* CreateOrThrow(
      CSSNumericArray* values,
      bindings::ExceptionState& exception_state);
  // The constructor of the interface.
  static CSSMathProduct* Create(const std::vector<CSSNumberish>& values,
                                bindings::ExceptionState& exception_state);

  CSSMathProduct(CSSNumericArray* values, const CSSNumericValueType& type);
  ~CSSMathProduct() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
  std::optional<CSSNumericSumValue> SumValue() const override;
  std::shared_ptr<CssMathNode> MathNodeOf(
      std::vector<std::shared_ptr<CssMathNode>> operands) const override;
  void AppendCssText(Wrapping wrapping, std::u16string& result) const override;
};

// https://drafts.css-houdini.org/css-typed-om-1/#cssmathmin
class CSSMathMin final : public CSSMathVariadic {
 public:
  // Null if the types of the values, of which there is at least one, do not go
  // together.
  static CSSMathMin* Create(CSSNumericArray* values);
  static CSSMathMin* CreateOrThrow(CSSNumericArray* values,
                                   bindings::ExceptionState& exception_state);
  // The constructor of the interface.
  static CSSMathMin* Create(const std::vector<CSSNumberish>& values,
                            bindings::ExceptionState& exception_state);

  CSSMathMin(CSSNumericArray* values, const CSSNumericValueType& type);
  ~CSSMathMin() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
  std::optional<CSSNumericSumValue> SumValue() const override;
  std::shared_ptr<CssMathNode> MathNodeOf(
      std::vector<std::shared_ptr<CssMathNode>> operands) const override;
  void AppendCssText(Wrapping wrapping, std::u16string& result) const override;
};

// https://drafts.css-houdini.org/css-typed-om-1/#cssmathmax
class CSSMathMax final : public CSSMathVariadic {
 public:
  // Null if the types of the values, of which there is at least one, do not go
  // together.
  static CSSMathMax* Create(CSSNumericArray* values);
  static CSSMathMax* CreateOrThrow(CSSNumericArray* values,
                                   bindings::ExceptionState& exception_state);
  // The constructor of the interface.
  static CSSMathMax* Create(const std::vector<CSSNumberish>& values,
                            bindings::ExceptionState& exception_state);

  CSSMathMax(CSSNumericArray* values, const CSSNumericValueType& type);
  ~CSSMathMax() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
  std::optional<CSSNumericSumValue> SumValue() const override;
  std::shared_ptr<CssMathNode> MathNodeOf(
      std::vector<std::shared_ptr<CssMathNode>> operands) const override;
  void AppendCssText(Wrapping wrapping, std::u16string& result) const override;
};

// https://drafts.css-houdini.org/css-typed-om-1/#cssmathnegate
class CSSMathNegate final : public CSSMathValue {
 public:
  static CSSMathNegate* Create(CSSNumericValue* value);
  // The constructor of the interface.
  static CSSMathNegate* Create(const CSSNumberish& value);

  CSSMathNegate(CSSNumericValue* value, const CSSNumericValueType& type);
  ~CSSMathNegate() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
  void Trace(cppgc::Visitor* visitor) const override;

  const CSSNumericValue& Operand() const { return *value_; }

  CSSNumericValue* Negate() override;
  std::optional<CSSNumericSumValue> SumValue() const override;
  bool EqualsValue(const CSSNumericValue& other) const override;
  std::vector<const CSSNumericValue*> MathOperands() const override;
  std::shared_ptr<CssMathNode> MathNodeOf(
      std::vector<std::shared_ptr<CssMathNode>> operands) const override;
  void AppendCssText(Wrapping wrapping, std::u16string& result) const override;

  // The members of the interface.
  v8::Local<v8::Value> Value() const { return NumericValueToV8(value_.Get()); }

 private:
  const cppgc::Member<CSSNumericValue> value_;
};

// https://drafts.css-houdini.org/css-typed-om-1/#cssmathinvert
class CSSMathInvert final : public CSSMathValue {
 public:
  static CSSMathInvert* Create(CSSNumericValue* value);
  // The constructor of the interface.
  static CSSMathInvert* Create(const CSSNumberish& value);

  CSSMathInvert(CSSNumericValue* value, const CSSNumericValueType& type);
  ~CSSMathInvert() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
  void Trace(cppgc::Visitor* visitor) const override;

  const CSSNumericValue& Operand() const { return *value_; }

  CSSNumericValue* Invert() override;
  std::optional<CSSNumericSumValue> SumValue() const override;
  bool EqualsValue(const CSSNumericValue& other) const override;
  std::vector<const CSSNumericValue*> MathOperands() const override;
  std::shared_ptr<CssMathNode> MathNodeOf(
      std::vector<std::shared_ptr<CssMathNode>> operands) const override;
  void AppendCssText(Wrapping wrapping, std::u16string& result) const override;

  // The members of the interface.
  v8::Local<v8::Value> Value() const { return NumericValueToV8(value_.Get()); }

 private:
  const cppgc::Member<CSSNumericValue> value_;
};

// https://drafts.css-houdini.org/css-typed-om-1/#cssmathclamp
class CSSMathClamp final : public CSSMathValue {
 public:
  // Null if the types of the three do not go together.
  static CSSMathClamp* Create(CSSNumericValue* lower,
                              CSSNumericValue* value,
                              CSSNumericValue* upper);
  // The constructor of the interface.
  static CSSMathClamp* Create(const CSSNumberish& lower,
                              const CSSNumberish& value,
                              const CSSNumberish& upper,
                              bindings::ExceptionState& exception_state);

  CSSMathClamp(CSSNumericValue* lower,
               CSSNumericValue* value,
               CSSNumericValue* upper,
               const CSSNumericValueType& type);
  ~CSSMathClamp() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
  void Trace(cppgc::Visitor* visitor) const override;

  std::optional<CSSNumericSumValue> SumValue() const override;
  bool EqualsValue(const CSSNumericValue& other) const override;
  std::vector<const CSSNumericValue*> MathOperands() const override;
  std::shared_ptr<CssMathNode> MathNodeOf(
      std::vector<std::shared_ptr<CssMathNode>> operands) const override;
  void AppendCssText(Wrapping wrapping, std::u16string& result) const override;

  // The members of the interface.
  v8::Local<v8::Value> Lower() const { return NumericValueToV8(lower_.Get()); }
  v8::Local<v8::Value> Value() const { return NumericValueToV8(value_.Get()); }
  v8::Local<v8::Value> Upper() const { return NumericValueToV8(upper_.Get()); }

 private:
  const cppgc::Member<CSSNumericValue> lower_;
  const cppgc::Member<CSSNumericValue> value_;
  const cppgc::Member<CSSNumericValue> upper_;
};

}  // namespace mitto

#endif  // MITTO_DOM_CSSOM_CSS_MATH_VALUE_H_
