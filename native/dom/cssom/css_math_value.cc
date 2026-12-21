// Copyright 2016 The Chromium Authors
// Copyright 2017 The Chromium Authors
// Copyright 2022 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/dom/cssom/css_math_value.h"

#include <stddef.h>

#include <algorithm>
#include <functional>
#include <utility>

#include "base/memory/ref_counted.h"
#include "base/notreached.h"
#include "base/numerics/wrapping_math.h"
#include "mitto/bindings/exception_state.h"
#include "mitto/bindings/v8_css_math_clamp.h"
#include "mitto/bindings/v8_css_math_invert.h"
#include "mitto/bindings/v8_css_math_max.h"
#include "mitto/bindings/v8_css_math_min.h"
#include "mitto/bindings/v8_css_math_negate.h"
#include "mitto/bindings/v8_css_math_product.h"
#include "mitto/bindings/v8_css_math_sum.h"
#include "mitto/bindings/v8_css_math_value.h"
#include "mitto/css/css_primitive_value.h"
#include "mitto/css/css_token.h"

namespace mitto {

namespace {

constexpr char kIncompatibleTypes[] = "Incompatible types";

// The calculation `T` of `values`, whose type is each one's put together with
// the next by `combine`, or null if two do not go together.
template <typename T, typename Combine>
T* CreateVariadic(CSSNumericArray* values, Combine combine) {
  CSSNumericValueType type = (*values)[0].NumericType();
  for (size_t i = 1; i < values->size(); ++i) {
    const std::optional<CSSNumericValueType> combined =
        combine(type, (*values)[i].NumericType());
    if (!combined) {
      return nullptr;
    }
    type = *combined;
  }
  return bindings::MakeGarbageCollected<T>(values, type);
}

bool CheckNotEmpty(const std::vector<CSSNumberish>& values,
                   bindings::ExceptionState& exception_state) {
  if (values.empty()) {
    exception_state.ThrowDOMException("SyntaxError",
                                      "Arguments can't be empty");
    return false;
  }
  return true;
}

// What `wrapping` puts around the text that comes while this lives.
class ScopedParentheses {
  STACK_ALLOCATED();

 public:
  ScopedParentheses(CSSNumericValue::Wrapping wrapping, std::u16string& result)
      : is_wrapped_(wrapping != CSSNumericValue::Wrapping::kNone),
        result_(result) {
    if (is_wrapped_) {
      result_ += wrapping == CSSNumericValue::Wrapping::kCalc ? u"calc(" : u"(";
    }
  }
  ScopedParentheses(const ScopedParentheses&) = delete;
  ScopedParentheses& operator=(const ScopedParentheses&) = delete;
  ~ScopedParentheses() {
    if (is_wrapped_) {
      result_ += u")";
    }
  }

 private:
  const bool is_wrapped_;
  std::u16string& result_;
};

CSSNumericValueType TypeOfUnits(const CSSNumericSumValue::UnitMap& units) {
  CSSNumericValueType type;
  for (const auto& [unit, exponent] : units) {
    // Without percent hints, any two types go together.
    type = *CSSNumericValueType::Multiply(type,
                                          CSSNumericValueType(unit, exponent));
  }
  return type;
}

// Whether the types of all the terms go together, as Blink's
// CanCreateNumericTypeFromSumValue().
bool HasNumericType(const CSSNumericSumValue& sum) {
  const CSSNumericValueType first = TypeOfUnits(sum.terms.front().units);
  return std::ranges::all_of(
      sum.terms, [&first](const CSSNumericSumValue::Term& term) {
        return CSSNumericValueType::Add(first, TypeOfUnits(term.units))
            .has_value();
      });
}

CSSNumericSumValue::UnitMap MultiplyUnits(
    CSSNumericSumValue::UnitMap a,
    const CSSNumericSumValue::UnitMap& b) {
  for (const auto& [unit, exponent] : b) {
    const auto [it, is_new] = a.try_emplace(unit, exponent);
    if (is_new) {
      continue;
    }
    it->second = base::WrappingAdd(it->second, exponent);
    if (it->second == 0) {
      a.erase(it);
    }
  }
  return a;
}

// The first of the values that comes before every other one by `compare`, if
// each of them is one term of the same units.
template <typename Compare>
std::optional<CSSNumericSumValue> MostOf(const CSSNumericArray& values,
                                         Compare compare) {
  std::optional<CSSNumericSumValue> most;
  for (size_t i = 0; i < values.size(); ++i) {
    std::optional<CSSNumericSumValue> sum = values[i].SumValue();
    if (!sum || sum->terms.size() != 1 ||
        (most && sum->terms[0].units != most->terms[0].units)) {
      return std::nullopt;
    }
    if (!most || compare(sum->terms[0].value, most->terms[0].value)) {
      most = std::move(sum);
    }
  }
  return most;
}

// The operands of a function, or nothing if one of them has no node.
std::optional<std::vector<std::shared_ptr<CssMathNode>>> NodesOf(
    const std::vector<const CSSNumericValue*>& values) {
  std::vector<std::shared_ptr<CssMathNode>> nodes;
  nodes.reserve(values.size());
  for (const CSSNumericValue* const value : values) {
    nodes.push_back(value->ToMathNode());
    if (!nodes.back()) {
      return std::nullopt;
    }
  }
  return nodes;
}

}  // namespace

CSSMathValue::~CSSMathValue() = default;

const bindings::WrapperTypeInfo* CSSMathValue::GetWrapperTypeInfo() const {
  return &bindings::V8CSSMathValue::kWrapperTypeInfo;
}

scoped_refptr<const CssValue> CSSMathValue::ToCssValue() const {
  std::shared_ptr<CssMathNode> node = ToMathNode();
  return node ? base::MakeRefCounted<CssMathFunctionValue>(
                    CssMathFunction(std::move(node), CssValueRange::kAll))
              : nullptr;
}

std::u16string_view CSSMathValue::GetOperator() const {
  switch (GetKind()) {
    case Kind::kSum:
      return u"sum";
    case Kind::kProduct:
      return u"product";
    case Kind::kNegate:
      return u"negate";
    case Kind::kInvert:
      return u"invert";
    case Kind::kMin:
      return u"min";
    case Kind::kMax:
      return u"max";
    case Kind::kClamp:
      return u"clamp";
    case Kind::kUnparsed:
    case Kind::kKeyword:
    case Kind::kUnit:
    case Kind::kTransform:
    case Kind::kPosition:
    case Kind::kImage:
    case Kind::kUnsupported:
      break;
  }
  NOTREACHED();
}

CSSMathVariadic::CSSMathVariadic(Kind kind,
                                 CSSNumericArray* values,
                                 const CSSNumericValueType& type)
    : CSSMathValue(kind, type), values_(values) {}

CSSMathVariadic::~CSSMathVariadic() = default;

void CSSMathVariadic::Trace(cppgc::Visitor* visitor) const {
  CSSMathValue::Trace(visitor);
  visitor->Trace(values_);
}

bool CSSMathVariadic::EqualsValue(const CSSNumericValue& other) const {
  if (GetKind() != other.GetKind()) {
    return false;
  }
  const CSSNumericArray& values = *values_;
  const CSSNumericArray& other_values =
      *static_cast<const CSSMathVariadic&>(other).values_;
  if (values.size() != other_values.size()) {
    return false;
  }
  for (size_t i = 0; i < values.size(); ++i) {
    if (!values[i].EqualsValue(other_values[i])) {
      return false;
    }
  }
  return true;
}

std::shared_ptr<CssMathNode> CSSMathVariadic::ToArithmeticNode(
    CssMathOperator op) const {
  std::shared_ptr<CssMathNode> node = (*values_)[0].ToMathNode();
  for (size_t i = 1; node && i < values_->size(); ++i) {
    std::shared_ptr<CssMathNode> next = (*values_)[i].ToMathNode();
    if (!next) {
      return nullptr;
    }
    node = CreateMathOperation(op, {std::move(node), std::move(next)});
  }
  return node;
}

std::shared_ptr<CssMathNode> CSSMathVariadic::ToComparisonNode(
    CssMathOperator op) const {
  std::vector<const CSSNumericValue*> values;
  for (size_t i = 0; i < values_->size(); ++i) {
    values.push_back(&(*values_)[i]);
  }
  std::optional<std::vector<std::shared_ptr<CssMathNode>>> nodes =
      NodesOf(values);
  return nodes ? CreateMathOperation(op, *std::move(nodes)) : nullptr;
}

void CSSMathVariadic::AppendFunctionText(std::u16string_view name,
                                         std::u16string& result) const {
  result += name;
  result += u"(";
  for (size_t i = 0; i < values_->size(); ++i) {
    if (i) {
      result += u", ";
    }
    (*values_)[i].AppendCssText(Wrapping::kNone, result);
  }
  result += u")";
}

// static
CSSMathSum* CSSMathSum::Create(CSSNumericArray* values) {
  return CreateVariadic<CSSMathSum>(values, &CSSNumericValueType::Add);
}

// static
CSSMathSum* CSSMathSum::CreateOrThrow(
    CSSNumericArray* values,
    bindings::ExceptionState& exception_state) {
  CSSMathSum* const result = Create(values);
  if (!result) {
    exception_state.ThrowTypeError(kIncompatibleTypes);
  }
  return result;
}

// static
CSSMathSum* CSSMathSum::Create(const std::vector<CSSNumberish>& values,
                               bindings::ExceptionState& exception_state) {
  return CheckNotEmpty(values, exception_state)
             ? CreateOrThrow(FromNumberishes(values), exception_state)
             : nullptr;
}

CSSMathSum::CSSMathSum(CSSNumericArray* values, const CSSNumericValueType& type)
    : CSSMathVariadic(Kind::kSum, values, type) {}

CSSMathSum::~CSSMathSum() = default;

const bindings::WrapperTypeInfo* CSSMathSum::GetWrapperTypeInfo() const {
  return &bindings::V8CSSMathSum::kWrapperTypeInfo;
}

std::optional<CSSNumericSumValue> CSSMathSum::SumValue() const {
  CSSNumericSumValue sum;
  for (size_t i = 0; i < Values()->size(); ++i) {
    const std::optional<CSSNumericSumValue> child = (*Values())[i].SumValue();
    if (!child) {
      return std::nullopt;
    }
    for (const CSSNumericSumValue::Term& term : child->terms) {
      const auto same_units = std::ranges::find(
          sum.terms, term.units, &CSSNumericSumValue::Term::units);
      if (same_units == sum.terms.end()) {
        sum.terms.push_back(term);
      } else {
        same_units->value += term.value;
      }
    }
  }
  return HasNumericType(sum) ? std::optional(std::move(sum)) : std::nullopt;
}

std::shared_ptr<CssMathNode> CSSMathSum::ToMathNode() const {
  return ToArithmeticNode(CssMathOperator::kAdd);
}

void CSSMathSum::AppendCssText(Wrapping wrapping,
                               std::u16string& result) const {
  const ScopedParentheses parentheses(wrapping, result);
  (*Values())[0].AppendCssText(Wrapping::kParentheses, result);
  for (size_t i = 1; i < Values()->size(); ++i) {
    const CSSNumericValue& value = (*Values())[i];
    const bool is_negated = value.GetKind() == Kind::kNegate;
    result += is_negated ? u" - " : u" + ";
    (is_negated ? static_cast<const CSSMathNegate&>(value).Operand() : value)
        .AppendCssText(Wrapping::kParentheses, result);
  }
}

// static
CSSMathProduct* CSSMathProduct::Create(CSSNumericArray* values) {
  return CreateVariadic<CSSMathProduct>(values, &CSSNumericValueType::Multiply);
}

// static
CSSMathProduct* CSSMathProduct::CreateOrThrow(
    CSSNumericArray* values,
    bindings::ExceptionState& exception_state) {
  CSSMathProduct* const result = Create(values);
  if (!result) {
    exception_state.ThrowTypeError(kIncompatibleTypes);
  }
  return result;
}

// static
CSSMathProduct* CSSMathProduct::Create(
    const std::vector<CSSNumberish>& values,
    bindings::ExceptionState& exception_state) {
  return CheckNotEmpty(values, exception_state)
             ? CreateOrThrow(FromNumberishes(values), exception_state)
             : nullptr;
}

CSSMathProduct::CSSMathProduct(CSSNumericArray* values,
                               const CSSNumericValueType& type)
    : CSSMathVariadic(Kind::kProduct, values, type) {}

CSSMathProduct::~CSSMathProduct() = default;

const bindings::WrapperTypeInfo* CSSMathProduct::GetWrapperTypeInfo() const {
  return &bindings::V8CSSMathProduct::kWrapperTypeInfo;
}

std::optional<CSSNumericSumValue> CSSMathProduct::SumValue() const {
  // It starts with 1, which changes nothing.
  CSSNumericSumValue sum{{{.value = 1}}};
  for (size_t i = 0; i < Values()->size(); ++i) {
    const std::optional<CSSNumericSumValue> child = (*Values())[i].SumValue();
    // Where both have terms of several units, some term of their product has
    // units that no value has, whatever multiplies it later. Blink multiplies
    // them all out, which takes memory that doubles with each such sum, before
    // its callers find that term and fail as they do for no terms at all.
    if (!child || (sum.terms.size() > 1 && child->terms.size() > 1)) {
      return std::nullopt;
    }
    CSSNumericSumValue product;
    for (const CSSNumericSumValue::Term& a : sum.terms) {
      for (const CSSNumericSumValue::Term& b : child->terms) {
        product.terms.push_back(
            {a.value * b.value, MultiplyUnits(a.units, b.units)});
      }
    }
    sum = std::move(product);
  }
  return sum;
}

std::shared_ptr<CssMathNode> CSSMathProduct::ToMathNode() const {
  return ToArithmeticNode(CssMathOperator::kMultiply);
}

void CSSMathProduct::AppendCssText(Wrapping wrapping,
                                   std::u16string& result) const {
  const ScopedParentheses parentheses(wrapping, result);
  (*Values())[0].AppendCssText(Wrapping::kParentheses, result);
  for (size_t i = 1; i < Values()->size(); ++i) {
    const CSSNumericValue& value = (*Values())[i];
    const bool is_inverted = value.GetKind() == Kind::kInvert;
    result += is_inverted ? u" / " : u" * ";
    (is_inverted ? static_cast<const CSSMathInvert&>(value).Operand() : value)
        .AppendCssText(Wrapping::kParentheses, result);
  }
}

// static
CSSMathMin* CSSMathMin::Create(CSSNumericArray* values) {
  return CreateVariadic<CSSMathMin>(values, &CSSNumericValueType::Add);
}

// static
CSSMathMin* CSSMathMin::CreateOrThrow(
    CSSNumericArray* values,
    bindings::ExceptionState& exception_state) {
  CSSMathMin* const result = Create(values);
  if (!result) {
    exception_state.ThrowTypeError(kIncompatibleTypes);
  }
  return result;
}

// static
CSSMathMin* CSSMathMin::Create(const std::vector<CSSNumberish>& values,
                               bindings::ExceptionState& exception_state) {
  return CheckNotEmpty(values, exception_state)
             ? CreateOrThrow(FromNumberishes(values), exception_state)
             : nullptr;
}

CSSMathMin::CSSMathMin(CSSNumericArray* values, const CSSNumericValueType& type)
    : CSSMathVariadic(Kind::kMin, values, type) {}

CSSMathMin::~CSSMathMin() = default;

const bindings::WrapperTypeInfo* CSSMathMin::GetWrapperTypeInfo() const {
  return &bindings::V8CSSMathMin::kWrapperTypeInfo;
}

std::optional<CSSNumericSumValue> CSSMathMin::SumValue() const {
  return MostOf(*Values(), std::less<double>());
}

std::shared_ptr<CssMathNode> CSSMathMin::ToMathNode() const {
  return ToComparisonNode(CssMathOperator::kMin);
}

void CSSMathMin::AppendCssText(Wrapping wrapping,
                               std::u16string& result) const {
  AppendFunctionText(u"min", result);
}

// static
CSSMathMax* CSSMathMax::Create(CSSNumericArray* values) {
  return CreateVariadic<CSSMathMax>(values, &CSSNumericValueType::Add);
}

// static
CSSMathMax* CSSMathMax::CreateOrThrow(
    CSSNumericArray* values,
    bindings::ExceptionState& exception_state) {
  CSSMathMax* const result = Create(values);
  if (!result) {
    exception_state.ThrowTypeError(kIncompatibleTypes);
  }
  return result;
}

// static
CSSMathMax* CSSMathMax::Create(const std::vector<CSSNumberish>& values,
                               bindings::ExceptionState& exception_state) {
  return CheckNotEmpty(values, exception_state)
             ? CreateOrThrow(FromNumberishes(values), exception_state)
             : nullptr;
}

CSSMathMax::CSSMathMax(CSSNumericArray* values, const CSSNumericValueType& type)
    : CSSMathVariadic(Kind::kMax, values, type) {}

CSSMathMax::~CSSMathMax() = default;

const bindings::WrapperTypeInfo* CSSMathMax::GetWrapperTypeInfo() const {
  return &bindings::V8CSSMathMax::kWrapperTypeInfo;
}

std::optional<CSSNumericSumValue> CSSMathMax::SumValue() const {
  return MostOf(*Values(), std::greater<double>());
}

std::shared_ptr<CssMathNode> CSSMathMax::ToMathNode() const {
  return ToComparisonNode(CssMathOperator::kMax);
}

void CSSMathMax::AppendCssText(Wrapping wrapping,
                               std::u16string& result) const {
  AppendFunctionText(u"max", result);
}

// static
CSSMathNegate* CSSMathNegate::Create(CSSNumericValue* value) {
  return bindings::MakeGarbageCollected<CSSMathNegate>(value,
                                                       value->NumericType());
}

// static
CSSMathNegate* CSSMathNegate::Create(const CSSNumberish& value) {
  return Create(FromNumberish(value));
}

CSSMathNegate::CSSMathNegate(CSSNumericValue* value,
                             const CSSNumericValueType& type)
    : CSSMathValue(Kind::kNegate, type), value_(value) {}

CSSMathNegate::~CSSMathNegate() = default;

const bindings::WrapperTypeInfo* CSSMathNegate::GetWrapperTypeInfo() const {
  return &bindings::V8CSSMathNegate::kWrapperTypeInfo;
}

void CSSMathNegate::Trace(cppgc::Visitor* visitor) const {
  CSSMathValue::Trace(visitor);
  visitor->Trace(value_);
}

CSSNumericValue* CSSMathNegate::Negate() {
  return value_.Get();
}

std::optional<CSSNumericSumValue> CSSMathNegate::SumValue() const {
  std::optional<CSSNumericSumValue> sum = value_->SumValue();
  if (sum) {
    for (CSSNumericSumValue::Term& term : sum->terms) {
      term.value = -term.value;
    }
  }
  return sum;
}

bool CSSMathNegate::EqualsValue(const CSSNumericValue& other) const {
  return other.GetKind() == Kind::kNegate &&
         value_->EqualsValue(
             static_cast<const CSSMathNegate&>(other).Operand());
}

std::shared_ptr<CssMathNode> CSSMathNegate::ToMathNode() const {
  std::shared_ptr<CssMathNode> node = value_->ToMathNode();
  return node ? CreateSimplifiedMathOperation(
                    CssMathOperator::kMultiply,
                    CreateMathLiteral(-1, CssUnit::kNumber), std::move(node))
              : nullptr;
}

void CSSMathNegate::AppendCssText(Wrapping wrapping,
                                  std::u16string& result) const {
  const ScopedParentheses parentheses(wrapping, result);
  result += u"-";
  value_->AppendCssText(Wrapping::kParentheses, result);
}

// static
CSSMathInvert* CSSMathInvert::Create(CSSNumericValue* value) {
  return bindings::MakeGarbageCollected<CSSMathInvert>(
      value, value->NumericType().NegateExponents());
}

// static
CSSMathInvert* CSSMathInvert::Create(const CSSNumberish& value) {
  return Create(FromNumberish(value));
}

CSSMathInvert::CSSMathInvert(CSSNumericValue* value,
                             const CSSNumericValueType& type)
    : CSSMathValue(Kind::kInvert, type), value_(value) {}

CSSMathInvert::~CSSMathInvert() = default;

const bindings::WrapperTypeInfo* CSSMathInvert::GetWrapperTypeInfo() const {
  return &bindings::V8CSSMathInvert::kWrapperTypeInfo;
}

void CSSMathInvert::Trace(cppgc::Visitor* visitor) const {
  CSSMathValue::Trace(visitor);
  visitor->Trace(value_);
}

CSSNumericValue* CSSMathInvert::Invert() {
  return value_.Get();
}

std::optional<CSSNumericSumValue> CSSMathInvert::SumValue() const {
  std::optional<CSSNumericSumValue> sum = value_->SumValue();
  if (!sum || sum->terms.size() != 1) {
    return std::nullopt;
  }
  CSSNumericSumValue::Term& term = sum->terms[0];
  for (auto& [unit, exponent] : term.units) {
    exponent = base::WrappingSub(0, exponent);
  }
  term.value = 1.0 / term.value;
  return sum;
}

bool CSSMathInvert::EqualsValue(const CSSNumericValue& other) const {
  // Blink asks for a CSSMathNegate here, so an inversion equals a negation of
  // the same value, and not another inversion of it.
  return other.GetKind() == Kind::kNegate &&
         value_->EqualsValue(
             static_cast<const CSSMathNegate&>(other).Operand());
}

std::shared_ptr<CssMathNode> CSSMathInvert::ToMathNode() const {
  std::shared_ptr<CssMathNode> node = value_->ToMathNode();
  return node ? CreateMathOperation(
                    CssMathOperator::kDivide,
                    {CreateMathLiteral(1, CssUnit::kNumber), std::move(node)})
              : nullptr;
}

void CSSMathInvert::AppendCssText(Wrapping wrapping,
                                  std::u16string& result) const {
  const ScopedParentheses parentheses(wrapping, result);
  result += u"1 / ";
  value_->AppendCssText(Wrapping::kParentheses, result);
}

// static
CSSMathClamp* CSSMathClamp::Create(CSSNumericValue* lower,
                                   CSSNumericValue* value,
                                   CSSNumericValue* upper) {
  const std::optional<CSSNumericValueType> first =
      CSSNumericValueType::Add(lower->NumericType(), value->NumericType());
  const std::optional<CSSNumericValueType> type =
      first ? CSSNumericValueType::Add(*first, upper->NumericType())
            : std::nullopt;
  return type ? bindings::MakeGarbageCollected<CSSMathClamp>(lower, value,
                                                             upper, *type)
              : nullptr;
}

// static
CSSMathClamp* CSSMathClamp::Create(const CSSNumberish& lower,
                                   const CSSNumberish& value,
                                   const CSSNumberish& upper,
                                   bindings::ExceptionState& exception_state) {
  CSSMathClamp* const result =
      Create(FromNumberish(lower), FromNumberish(value), FromNumberish(upper));
  if (!result) {
    exception_state.ThrowTypeError(kIncompatibleTypes);
  }
  return result;
}

CSSMathClamp::CSSMathClamp(CSSNumericValue* lower,
                           CSSNumericValue* value,
                           CSSNumericValue* upper,
                           const CSSNumericValueType& type)
    : CSSMathValue(Kind::kClamp, type),
      lower_(lower),
      value_(value),
      upper_(upper) {}

CSSMathClamp::~CSSMathClamp() = default;

const bindings::WrapperTypeInfo* CSSMathClamp::GetWrapperTypeInfo() const {
  return &bindings::V8CSSMathClamp::kWrapperTypeInfo;
}

void CSSMathClamp::Trace(cppgc::Visitor* visitor) const {
  CSSMathValue::Trace(visitor);
  visitor->Trace(lower_);
  visitor->Trace(value_);
  visitor->Trace(upper_);
}

std::optional<CSSNumericSumValue> CSSMathClamp::SumValue() const {
  const std::optional<CSSNumericSumValue> lower = lower_->SumValue();
  std::optional<CSSNumericSumValue> value = value_->SumValue();
  const std::optional<CSSNumericSumValue> upper = upper_->SumValue();
  for (const auto* const sum : {&lower, &std::as_const(value), &upper}) {
    if (!*sum || (*sum)->terms.size() != 1 ||
        (*sum)->terms[0].units != lower->terms[0].units) {
      return std::nullopt;
    }
  }
  value->terms[0].value =
      std::max(lower->terms[0].value,
               std::min(value->terms[0].value, upper->terms[0].value));
  return value;
}

bool CSSMathClamp::EqualsValue(const CSSNumericValue& other) const {
  if (other.GetKind() != Kind::kClamp) {
    return false;
  }
  const auto& other_clamp = static_cast<const CSSMathClamp&>(other);
  return lower_->EqualsValue(*other_clamp.lower_) &&
         value_->EqualsValue(*other_clamp.value_) &&
         upper_->EqualsValue(*other_clamp.upper_);
}

std::shared_ptr<CssMathNode> CSSMathClamp::ToMathNode() const {
  std::optional<std::vector<std::shared_ptr<CssMathNode>>> nodes =
      NodesOf({lower_.Get(), value_.Get(), upper_.Get()});
  return nodes ? CreateMathOperation(CssMathOperator::kClamp, *std::move(nodes))
               : nullptr;
}

void CSSMathClamp::AppendCssText(Wrapping wrapping,
                                 std::u16string& result) const {
  result += u"clamp(";
  lower_->AppendCssText(Wrapping::kNone, result);
  result += u", ";
  value_->AppendCssText(Wrapping::kNone, result);
  result += u", ";
  upper_->AppendCssText(Wrapping::kNone, result);
  result += u")";
}

}  // namespace mitto
