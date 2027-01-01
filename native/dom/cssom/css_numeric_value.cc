// Copyright 2016 The Chromium Authors
// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/dom/cssom/css_numeric_value.h"

#include <algorithm>
#include <functional>
#include <numeric>
#include <string_view>
#include <utility>

#include "base/check_op.h"
#include "base/numerics/safe_conversions.h"
#include "base/strings/strcat.h"
#include "base/strings/string_util.h"
#include "base/strings/utf_string_conversions.h"
#include "mitto/bindings/exception_state.h"
#include "mitto/bindings/v8_conversions.h"
#include "mitto/bindings/v8_css_numeric_array.h"
#include "mitto/bindings/v8_css_numeric_value.h"
#include "mitto/css/css_parser_context.h"
#include "mitto/css/css_parser_local_context.h"
#include "mitto/css/css_token_stream.h"
#include "mitto/css/css_value_id.h"
#include "mitto/dom/cssom/css_math_value.h"
#include "mitto/dom/cssom/css_unit_value.h"
#include "mitto/dom/document.h"
#include "mitto/dom/script_values.h"
#include "mitto/dom/window.h"
#include "v8/include/v8-container.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-primitive.h"

namespace mitto {

namespace {

// One value with the unit of them all, or null if they are not all plain
// values of one unit. As Blink's MaybeSimplifyAsUnitValue().
template <typename BinaryOperation>
CSSUnitValue* SimplifyAsUnitValue(const CSSNumericArray& values,
                                  const BinaryOperation& op) {
  const CSSUnitValue* const first = CSSUnitValue::From(values[0]);
  if (!first) {
    return nullptr;
  }
  double result = first->Value();
  for (size_t i = 1; i < values.size(); ++i) {
    const CSSUnitValue* const value = CSSUnitValue::From(values[i]);
    if (!value || value->InternalUnit() != first->InternalUnit()) {
      return nullptr;
    }
    result = op(result, value->Value());
  }
  return CSSUnitValue::Create(result, first->InternalUnit());
}

// The product of plain values of which at most one has a unit, or null. As
// Blink's MaybeMultiplyAsUnitValue().
CSSUnitValue* MultiplyAsUnitValue(const CSSNumericArray& values) {
  CssUnit unit = CssUnit::kNumber;
  double result = 1;
  for (size_t i = 0; i < values.size(); ++i) {
    const CSSUnitValue* const value = CSSUnitValue::From(values[i]);
    if (!value) {
      return nullptr;
    }
    if (value->InternalUnit() != CssUnit::kNumber) {
      if (unit != CssUnit::kNumber) {
        return nullptr;
      }
      unit = value->InternalUnit();
    }
    result *= value->Value();
  }
  return CSSUnitValue::Create(result, unit);
}

bool IsSum(CssMathOperator op) {
  return op == CssMathOperator::kAdd || op == CssMathOperator::kSubtract;
}

bool IsProduct(CssMathOperator op) {
  return op == CssMathOperator::kMultiply || op == CssMathOperator::kDivide;
}

// Whether `node`, the left side of a sum or product, is part of the same one
// as `root`. As Blink's CanCombineNodes().
bool CanCombineNodes(const CssMathNode& root, const CssMathNode& node) {
  return node.kind == CssMathNode::Kind::kOperation && !node.is_nested_calc &&
         ((IsSum(root.op) && IsSum(node.op)) ||
          (IsProduct(root.op) && IsProduct(node.op)));
}

CSSNumericValue* NodeToNumericValue(const CssMathNode& node);

// The values of a sum or product, whose tree has the first of them deepest on
// its left side, or null if one has none.
CSSNumericArray* CollectOperands(const CssMathNode& root) {
  std::vector<const CssMathNode*> operations{&root};
  while (CanCombineNodes(root, *operations.back()->operands[0])) {
    operations.push_back(operations.back()->operands[0].get());
  }
  auto* const values = bindings::MakeGarbageCollected<CSSNumericArray>();
  CSSNumericValue* const first =
      NodeToNumericValue(*operations.back()->operands[0]);
  if (!first) {
    return nullptr;
  }
  values->Append(first);
  for (auto it = operations.rbegin(); it != operations.rend(); ++it) {
    CSSNumericValue* value = NodeToNumericValue(*(*it)->operands[1]);
    if (!value) {
      return nullptr;
    }
    if ((*it)->op == CssMathOperator::kSubtract) {
      value = CSSMathNegate::Create(value);
    } else if ((*it)->op == CssMathOperator::kDivide) {
      value = CSSMathInvert::Create(value);
    }
    values->Append(value);
  }
  return values;
}

// The value of a parsed calculation, or null for what the Typed OM has no
// class for. As Blink's CalcToNumericValue().
CSSNumericValue* NodeToNumericValue(const CssMathNode& node) {
  if (node.kind == CssMathNode::Kind::kLiteral) {
    CSSUnitValue* const value = CSSUnitValue::Create(
        node.value,
        node.unit == CssUnit::kInteger ? CssUnit::kNumber : node.unit);
    if (!node.is_nested_calc) {
      return value;
    }
    // calc(1) is a sum of one value.
    auto* const values = bindings::MakeGarbageCollected<CSSNumericArray>();
    values->Append(value);
    return CSSMathSum::Create(values);
  }
  if (node.kind != CssMathNode::Kind::kOperation) {
    return nullptr;
  }
  switch (node.op) {
    case CssMathOperator::kInvert: {
      CSSNumericValue* const value = NodeToNumericValue(*node.operands[0]);
      return value ? CSSMathInvert::Create(value) : nullptr;
    }
    case CssMathOperator::kMin:
    case CssMathOperator::kMax:
    case CssMathOperator::kClamp: {
      auto* const values = bindings::MakeGarbageCollected<CSSNumericArray>();
      for (const std::shared_ptr<CssMathNode>& operand : node.operands) {
        CSSNumericValue* const value = NodeToNumericValue(*operand);
        if (!value) {
          return nullptr;
        }
        values->Append(value);
      }
      if (node.op == CssMathOperator::kMin) {
        return CSSMathMin::Create(values);
      }
      if (node.op == CssMathOperator::kMax) {
        return CSSMathMax::Create(values);
      }
      return CSSMathClamp::Create(&(*values)[0], &(*values)[1], &(*values)[2]);
    }
    case CssMathOperator::kAdd:
    case CssMathOperator::kSubtract: {
      CSSNumericArray* const values = CollectOperands(node);
      return values ? CSSMathSum::Create(values) : nullptr;
    }
    case CssMathOperator::kMultiply:
    case CssMathOperator::kDivide: {
      CSSNumericArray* const values = CollectOperands(node);
      return values ? CSSMathProduct::Create(values) : nullptr;
    }
    default:
      // Blink ends on those with one operand, such as sqrt(), where their
      // value waits for an element.
      return nullptr;
  }
}

// A term of a sum value that is a plain value.
struct UnitAmount {
  double value = 0;
  CssUnit unit = CssUnit::kNumber;
  bool is_used = false;
};

// As Blink's CSSNumericSumValueEntryToUnitValue().
std::optional<UnitAmount> TermToUnitAmount(
    const CSSNumericSumValue::Term& term) {
  if (term.units.empty()) {
    return UnitAmount{term.value, CssUnit::kNumber};
  }
  if (term.units.size() == 1 && term.units.begin()->second == 1) {
    return UnitAmount{term.value, term.units.begin()->first};
  }
  return std::nullopt;
}

bool IsValidUnit(CssUnit unit) {
  switch (unit) {
    case CssUnit::kUnknown:
    case CssUnit::kUserUnits:
    case CssUnit::kQuirkyEms:
    case CssUnit::kInteger:
      return false;
    default:
      return true;
  }
}

std::string_view BaseTypeName(CSSNumericValueType::BaseType type) {
  using BaseType = CSSNumericValueType::BaseType;
  switch (type) {
    case BaseType::kLength:
      return "length";
    case BaseType::kAngle:
      return "angle";
    case BaseType::kTime:
      return "time";
    case BaseType::kFrequency:
      return "frequency";
    case BaseType::kResolution:
      return "resolution";
    case BaseType::kFlex:
      return "flex";
    case BaseType::kPercent:
      return "percent";
  }
}

}  // namespace

CSSNumericValue::CSSNumericValue(Kind kind, const CSSNumericValueType& type)
    : CSSStyleValue(kind), type_(type) {}

CSSNumericValue::~CSSNumericValue() = default;

const bindings::WrapperTypeInfo* CSSNumericValue::GetWrapperTypeInfo() const {
  return &bindings::V8CSSNumericValue::kWrapperTypeInfo;
}

// static
CSSNumericValue* CSSNumericValue::FromCssValue(const CssPrimitiveValue& value) {
  if (const auto* const function = DynamicTo<CssMathFunctionValue>(&value)) {
    return NodeToNumericValue(function->function().root());
  }
  const auto& literal = To<CssNumericLiteralValue>(value);
  const CssUnit unit =
      literal.unit() == CssUnit::kInteger ? CssUnit::kNumber : literal.unit();
  return IsValidUnit(unit)
             ? CSSUnitValue::Create(literal.ClampedDoubleValue(), unit)
             : nullptr;
}

// static
CSSNumericValue* CSSNumericValue::FromNumberish(const CSSNumberish& value) {
  if (const double* const number = std::get_if<double>(&value)) {
    return CSSUnitValue::Create(*number, CssUnit::kNumber);
  }
  return std::get<CSSNumericValue*>(value);
}

// static
CSSNumericArray* CSSNumericValue::FromNumberishes(
    const std::vector<CSSNumberish>& values) {
  auto* const result = bindings::MakeGarbageCollected<CSSNumericArray>();
  for (const CSSNumberish& value : values) {
    result->Append(FromNumberish(value));
  }
  return result;
}

CSSNumericValue* CSSNumericValue::Negate() {
  return CSSMathNegate::Create(this);
}

CSSNumericValue* CSSNumericValue::Invert() {
  return CSSMathInvert::Create(this);
}

CSSUnitValue* CSSNumericValue::ToUnit(CssUnit unit) const {
  const std::optional<CSSNumericSumValue> sum = SumValue();
  if (!sum || sum->terms.size() != 1) {
    return nullptr;
  }
  const std::optional<UnitAmount> amount = TermToUnitAmount(sum->terms[0]);
  if (!amount) {
    return nullptr;
  }
  const std::optional<double> value =
      ConvertNumericUnit(amount->value, amount->unit, unit);
  return value ? CSSUnitValue::Create(*value, unit) : nullptr;
}

// static
CSSNumericValue* CSSNumericValue::Parse(
    const std::u16string& css_text,
    bindings::ExceptionState& exception_state) {
  CssTokenStream stream(css_text);
  stream.ConsumeWhitespace();
  switch (stream.Peek().type) {
    case CssTokenType::kNumber:
    case CssTokenType::kPercentage:
    case CssTokenType::kDimension: {
      const CssToken token = stream.ConsumeIncludingWhitespace();
      if (stream.AtEnd() && IsValidUnit(token.unit)) {
        return CSSUnitValue::Create(token.numeric_value, token.unit);
      }
      break;
    }
    case CssTokenType::kFunction: {
      switch (stream.Peek().FunctionId()) {
        case CssValueId::kCalc:
        case CssValueId::kWebkitCalc:
        case CssValueId::kMin:
        case CssValueId::kMax:
        case CssValueId::kClamp: {
          CssParserLocalContext local_context =
              CssParserLocalContext::WithoutProperty();
          CssMathOptions options;
          options.allow_percent = true;
          options.anchor_queries = CssAnchorQueryTypes::kAll;
          const std::optional<CssMathFunction> function =
              CssMathFunction::ConsumeCalculation(
                  stream,
                  *Window::Current().GetDocument().ElementSheetParserContext(),
                  local_context, CssValueRange::kAll, options);
          if (CSSNumericValue* const value =
                  function ? NodeToNumericValue(function->root()) : nullptr) {
            return value;
          }
          break;
        }
        default:
          break;
      }
      break;
    }
    default:
      break;
  }
  exception_state.ThrowDOMException("SyntaxError", "Invalid math expression");
  return nullptr;
}

CSSNumericArray* CSSNumericValue::StartArithmetic(Kind kind) {
  auto* const values = bindings::MakeGarbageCollected<CSSNumericArray>();
  if (GetKind() != kind) {
    values->Append(this);
    return values;
  }
  const CSSNumericArray& own =
      *static_cast<const CSSMathVariadic*>(this)->Values();
  for (size_t i = 0; i < own.size(); ++i) {
    values->Append(&own[i]);
  }
  return values;
}

CSSNumericValue* CSSNumericValue::Add(
    const std::vector<CSSNumberish>& values,
    bindings::ExceptionState& exception_state) {
  CSSNumericArray* const operands = StartArithmetic(Kind::kSum);
  for (const CSSNumberish& value : values) {
    operands->Append(FromNumberish(value));
  }
  if (CSSUnitValue* const result =
          SimplifyAsUnitValue(*operands, std::plus<double>())) {
    return result;
  }
  return CSSMathSum::CreateOrThrow(operands, exception_state);
}

CSSNumericValue* CSSNumericValue::Sub(
    const std::vector<CSSNumberish>& values,
    bindings::ExceptionState& exception_state) {
  CSSNumericArray* const operands = StartArithmetic(Kind::kSum);
  for (const CSSNumberish& value : values) {
    operands->Append(FromNumberish(value)->Negate());
  }
  if (CSSUnitValue* const result =
          SimplifyAsUnitValue(*operands, std::plus<double>())) {
    return result;
  }
  return CSSMathSum::CreateOrThrow(operands, exception_state);
}

CSSNumericValue* CSSNumericValue::Mul(
    const std::vector<CSSNumberish>& values,
    bindings::ExceptionState& exception_state) {
  CSSNumericArray* const operands = StartArithmetic(Kind::kProduct);
  for (const CSSNumberish& value : values) {
    operands->Append(FromNumberish(value));
  }
  if (CSSUnitValue* const result = MultiplyAsUnitValue(*operands)) {
    return result;
  }
  return CSSMathProduct::CreateOrThrow(operands, exception_state);
}

CSSNumericValue* CSSNumericValue::Div(
    const std::vector<CSSNumberish>& values,
    bindings::ExceptionState& exception_state) {
  CSSNumericArray* const operands = StartArithmetic(Kind::kProduct);
  for (const CSSNumberish& value : values) {
    CSSNumericValue* const inverted = FromNumberish(value)->Invert();
    if (!inverted) {
      exception_state.ThrowRangeError("Can't divide-by-zero");
      return nullptr;
    }
    operands->Append(inverted);
  }
  if (CSSUnitValue* const result = MultiplyAsUnitValue(*operands)) {
    return result;
  }
  return CSSMathProduct::CreateOrThrow(operands, exception_state);
}

CSSNumericValue* CSSNumericValue::Min(
    const std::vector<CSSNumberish>& values,
    bindings::ExceptionState& exception_state) {
  CSSNumericArray* const operands = StartArithmetic(Kind::kMin);
  for (const CSSNumberish& value : values) {
    operands->Append(FromNumberish(value));
  }
  if (CSSUnitValue *const result = SimplifyAsUnitValue(
          *operands, [](double a, double b) { return std::min(a, b); })) {
    return result;
  }
  return CSSMathMin::CreateOrThrow(operands, exception_state);
}

CSSNumericValue* CSSNumericValue::Max(
    const std::vector<CSSNumberish>& values,
    bindings::ExceptionState& exception_state) {
  CSSNumericArray* const operands = StartArithmetic(Kind::kMax);
  for (const CSSNumberish& value : values) {
    operands->Append(FromNumberish(value));
  }
  if (CSSUnitValue *const result = SimplifyAsUnitValue(
          *operands, [](double a, double b) { return std::max(a, b); })) {
    return result;
  }
  return CSSMathMax::CreateOrThrow(operands, exception_state);
}

bool CSSNumericValue::Equals(const std::vector<CSSNumberish>& values) const {
  return std::ranges::all_of(values, [this](const CSSNumberish& value) {
    return EqualsValue(*FromNumberish(value));
  });
}

CSSUnitValue* CSSNumericValue::To(
    const std::u16string& unit,
    bindings::ExceptionState& exception_state) const {
  const CssUnit target = NumericUnitFromName(unit);
  if (target == CssUnit::kUnknown) {
    exception_state.ThrowDOMException("SyntaxError",
                                      "Invalid unit for conversion");
    return nullptr;
  }
  CSSUnitValue* const result = ToUnit(target);
  if (!result) {
    exception_state.ThrowTypeError(
        base::StrCat({"Cannot convert to ", base::UTF16ToUTF8(unit)}));
  }
  return result;
}

CSSMathSum* CSSNumericValue::ToSum(
    const std::vector<std::u16string>& units,
    bindings::ExceptionState& exception_state) const {
  std::vector<CssUnit> targets;
  targets.reserve(units.size());
  for (const std::u16string& unit : units) {
    targets.push_back(NumericUnitFromName(unit));
    if (targets.back() == CssUnit::kUnknown) {
      exception_state.ThrowDOMException("SyntaxError",
                                        "Invalid unit for conversion");
      return nullptr;
    }
  }
  const std::optional<CSSNumericSumValue> sum = SumValue();
  if (!sum) {
    exception_state.ThrowTypeError("Invalid value for conversion");
    return nullptr;
  }
  std::vector<UnitAmount> amounts;
  amounts.reserve(sum->terms.size());
  for (const CSSNumericSumValue::Term& term : sum->terms) {
    const std::optional<UnitAmount> amount = TermToUnitAmount(term);
    if (!amount) {
      exception_state.ThrowTypeError("Invalid value for conversion");
      return nullptr;
    }
    amounts.push_back(*amount);
  }

  auto* const values = bindings::MakeGarbageCollected<CSSNumericArray>();
  if (targets.empty()) {
    std::ranges::sort(amounts, {}, [](const UnitAmount& amount) {
      return CSSUnitValue::UnitName(amount.unit);
    });
    for (const UnitAmount& amount : amounts) {
      values->Append(CSSUnitValue::Create(amount.value, amount.unit));
    }
    return CSSMathSum::CreateOrThrow(values, exception_state);
  }
  for (const CssUnit target : targets) {
    // Each term goes to the first unit that it converts to.
    double total = 0;
    for (UnitAmount& amount : amounts) {
      if (amount.is_used) {
        continue;
      }
      if (const std::optional<double> converted =
              ConvertNumericUnit(amount.value, amount.unit, target)) {
        total += *converted;
        amount.is_used = true;
      }
    }
    values->Append(CSSUnitValue::Create(total, target));
  }
  if (!std::ranges::all_of(amounts, &UnitAmount::is_used)) {
    exception_state.ThrowTypeError(
        "There were leftover terms that were not converted");
    return nullptr;
  }
  return CSSMathSum::CreateOrThrow(values, exception_state);
}

v8::Local<v8::Object> CSSNumericValue::Type() const {
  using BaseType = CSSNumericValueType::BaseType;
  v8::Isolate* const isolate = v8::Isolate::GetCurrent();
  std::vector<std::pair<std::string_view, v8::Local<v8::Value>>> members;
  const auto add_exponent = [&](BaseType type) {
    if (const int exponent = type_.Exponent(type)) {
      members.emplace_back(BaseTypeName(type),
                           v8::Integer::New(isolate, exponent));
    }
  };
  // A dictionary's members, in the order of their names.
  add_exponent(BaseType::kAngle);
  add_exponent(BaseType::kFlex);
  add_exponent(BaseType::kFrequency);
  add_exponent(BaseType::kLength);
  add_exponent(BaseType::kPercent);
  if (const std::optional<BaseType> hint = type_.PercentHint()) {
    members.emplace_back("percentHint", bindings::ToV8StringFromUtf8(
                                            isolate, BaseTypeName(*hint)));
  }
  add_exponent(BaseType::kResolution);
  add_exponent(BaseType::kTime);
  return PlainObject(isolate, members);
}

std::u16string CSSNumericValue::ToString() const {
  std::u16string result;
  AppendCssText(Wrapping::kCalc, result);
  return result;
}

CSSNumericArray::CSSNumericArray() = default;

CSSNumericArray::~CSSNumericArray() = default;

const bindings::WrapperTypeInfo* CSSNumericArray::GetWrapperTypeInfo() const {
  return &bindings::V8CSSNumericArray::kWrapperTypeInfo;
}

void CSSNumericArray::Trace(cppgc::Visitor* visitor) const {
  bindings::ScriptWrappable::Trace(visitor);
  visitor->Trace(values_);
}

uint32_t CSSNumericArray::Length() const {
  return base::checked_cast<uint32_t>(values_.size());
}

CSSNumericValue* CSSNumericArray::AnonymousIndexedGetter(uint32_t index) const {
  return index < values_.size() ? values_[index] : nullptr;
}

CssUnit NumericUnitFromName(const std::u16string& name) {
  if (base::EqualsCaseInsensitiveASCII(name, "number")) {
    return CssUnit::kNumber;
  }
  if (base::EqualsCaseInsensitiveASCII(name, "percent") || name == u"%") {
    return CssUnit::kPercentage;
  }
  const CssUnit unit = CssUnitFromName(name);
  return IsValidUnit(unit) ? unit : CssUnit::kUnknown;
}

std::optional<double> ConvertNumericUnit(double value,
                                         CssUnit from,
                                         CssUnit to) {
  if (from == to) {
    return value;
  }
  // By way of the canonical unit, which relative lengths have none of.
  const CssUnit canonical = CanonicalUnitFor(CssUnitCategoryOf(from));
  if (canonical == CssUnit::kUnknown ||
      canonical != CanonicalUnitFor(CssUnitCategoryOf(to))) {
    return std::nullopt;
  }
  return value *
         (ConversionToCanonicalUnits(from) / ConversionToCanonicalUnits(to));
}

v8::Local<v8::Value> NumericValueToV8(CSSNumericValue* value) {
  return value->ToV8(v8::Isolate::GetCurrent());
}

}  // namespace mitto
