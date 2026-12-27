// Copyright 2016 The Chromium Authors
// Copyright 2015 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/style/interpolation/interpolable_length.h"

#include <algorithm>
#include <iterator>
#include <optional>
#include <utility>

#include "base/check.h"
#include "base/memory/ptr_util.h"
#include "base/memory/ref_counted.h"
#include "base/memory/scoped_refptr.h"
#include "base/notreached.h"
#include "mitto/css/css_identifier_value.h"
#include "mitto/css/css_length_resolver.h"
#include "mitto/css/css_math_expression.h"
#include "mitto/css/css_primitive_value.h"
#include "mitto/css/css_token.h"
#include "mitto/css/css_value.h"
#include "mitto/css/css_value_clamping.h"
#include "mitto/css/css_value_pair.h"
#include "mitto/style/calculation_value.h"
#include "mitto/style/css_length_conversion.h"
#include "mitto/style/css_length_value.h"
#include "mitto/style/interpolation/length_property_functions.h"

namespace mitto {

namespace {

using NodePtr = std::shared_ptr<CssMathNode>;

// In the order of Blink's CSSPrimitiveValue::LengthUnitType, in which a sum of
// them is written.
constexpr std::array<CssUnit, InterpolableLength::kUnitCount> kUnits = {
    CssUnit::kPixels,
    CssUnit::kPercentage,
    CssUnit::kEms,
    CssUnit::kExs,
    CssUnit::kCaps,
    CssUnit::kRcaps,
    CssUnit::kRems,
    CssUnit::kRexs,
    CssUnit::kRchs,
    CssUnit::kChs,
    CssUnit::kViewportWidth,
    CssUnit::kViewportHeight,
    CssUnit::kViewportInlineSize,
    CssUnit::kViewportBlockSize,
    CssUnit::kViewportMin,
    CssUnit::kViewportMax,
};
constexpr size_t kPixels = 0;
constexpr size_t kPercentage = 1;

// Of the units that are fixed amounts of pixels, those of a pixel. As Blink's
// UnitTypeToLengthUnitType(), it takes the user agent's quirky ems for ems.
std::optional<size_t> IndexOfUnit(CssUnit unit) {
  const auto it = std::ranges::find(
      kUnits, unit == CssUnit::kQuirkyEms ? CssUnit::kEms : unit);
  if (it != kUnits.end()) {
    return static_cast<size_t>(std::distance(kUnits.begin(), it));
  }
  return CssUnitCategoryOf(unit) == CssUnitCategory::kLength
             ? std::optional<size_t>(kPixels)
             : std::nullopt;
}

CssValueId KeywordOf(const Length& length) {
  switch (length.GetType()) {
    case Length::kAuto:
      return CssValueId::kAuto;
    case Length::kMinContent:
      return CssValueId::kMinContent;
    case Length::kMaxContent:
      return CssValueId::kMaxContent;
    case Length::kFitContent:
      return CssValueId::kFitContent;
    case Length::kStretch:
      return CssValueId::kStretch;
    case Length::kContent:
      return CssValueId::kContent;
    default:
      return CssValueId::kInvalid;
  }
}

const Length& LengthOf(CssValueId keyword) {
  switch (keyword) {
    case CssValueId::kAuto:
      return Length::Auto();
    case CssValueId::kMinContent:
    case CssValueId::kWebkitMinContent:
      return Length::MinContent();
    case CssValueId::kMaxContent:
    case CssValueId::kWebkitMaxContent:
      return Length::MaxContent();
    case CssValueId::kFitContent:
    case CssValueId::kWebkitFitContent:
      return Length::FitContent();
    case CssValueId::kStretch:
    case CssValueId::kWebkitFillAvailable:
      return Length::Stretch();
    case CssValueId::kContent:
      return Length::Content();
    default:
      NOTREACHED();
  }
}

NodePtr NumberNode(double number) {
  return CreateMathLiteral(number, CssUnit::kNumber);
}

double ClampToRange(double value, Length::ValueRange range) {
  return range == Length::ValueRange::kNonNegative ? std::max(value, 0.0)
                                                   : value;
}

CssValueRange ValueRangeOf(Length::ValueRange range) {
  return range == Length::ValueRange::kNonNegative ? CssValueRange::kNonNegative
                                                   : CssValueRange::kAll;
}

}  // namespace

InterpolableLength::InterpolableLength(
    std::variant<Amounts, Keyword, Expression> value)
    : value_(std::move(value)) {}

InterpolableLength::~InterpolableLength() = default;

// static
std::unique_ptr<InterpolableLength> InterpolableLength::CreatePixels(
    double pixels) {
  Amounts amounts;
  amounts.values[kPixels] = pixels;
  amounts.has_unit.set(kPixels);
  return base::WrapUnique(new InterpolableLength(amounts));
}

// static
std::unique_ptr<InterpolableLength> InterpolableLength::CreatePercent(
    double percent) {
  Amounts amounts;
  amounts.values[kPercentage] = percent;
  amounts.has_unit.set(kPercentage);
  return base::WrapUnique(new InterpolableLength(amounts));
}

// static
std::unique_ptr<InterpolableLength> InterpolableLength::CreateNeutral() {
  return base::WrapUnique(new InterpolableLength(Amounts()));
}

// static
std::unique_ptr<InterpolableLength> InterpolableLength::CreateKeyword(
    CssValueId keyword,
    EInterpolateSize interpolate_size) {
  auto length = base::WrapUnique(
      new InterpolableLength(Keyword{.id = keyword, .is_interpolable = false}));
  length->SetInterpolateSize(interpolate_size);
  return length;
}

// static
InterpolableLength& InterpolableLength::From(InterpolableValue& value) {
  return static_cast<InterpolableLength&>(value);
}

// static
const InterpolableLength& InterpolableLength::From(
    const InterpolableValue& value) {
  return static_cast<const InterpolableLength&>(value);
}

// static
std::unique_ptr<InterpolableLength> InterpolableLength::From(
    std::unique_ptr<InterpolableValue> value) {
  return base::WrapUnique(static_cast<InterpolableLength*>(value.release()));
}

// static
std::unique_ptr<InterpolableLength> InterpolableLength::MaybeConvertCssValue(
    const CssValue& value) {
  const auto* const primitive = DynamicTo<CssPrimitiveValue>(&value);
  if (!primitive) {
    return nullptr;
  }
  const auto* const math = DynamicTo<CssMathFunctionValue>(primitive);
  if (!primitive->IsLength() && !primitive->IsPercentage() &&
      !(math && math->Category() == CssCalcCategory::kLengthFunction)) {
    return nullptr;
  }

  NodePtr node;
  if (math) {
    node = std::make_shared<CssMathNode>(math->function().root());
  } else {
    const auto& literal = *DynamicTo<CssNumericLiteralValue>(primitive);
    node = CreateMathLiteral(literal.DoubleValue(), literal.unit());
  }
  Amounts amounts;
  if (Accumulate(*node, /*multiplier=*/1, amounts)) {
    return base::WrapUnique(new InterpolableLength(amounts));
  }
  return base::WrapUnique(new InterpolableLength(std::move(node)));
}

// static
std::unique_ptr<InterpolableLength> InterpolableLength::ConvertPositionAxis(
    const CssValue& value) {
  if (const auto* const pair = DynamicTo<CssValuePair>(&value)) {
    std::unique_ptr<InterpolableLength> offset =
        MaybeConvertCssValue(pair->Second());
    const CssValueId edge = To<CssIdentifierValue>(pair->First()).value_id();
    if (edge == CssValueId::kRight || edge == CssValueId::kBottom) {
      offset->SubtractFromOneHundredPercent();
    }
    return offset;
  }
  const auto* const identifier = DynamicTo<CssIdentifierValue>(&value);
  if (!identifier) {
    return MaybeConvertCssValue(value);
  }
  switch (identifier->value_id()) {
    case CssValueId::kLeft:
    case CssValueId::kTop:
      return CreatePercent(0);
    case CssValueId::kCenter:
      return CreatePercent(50);
    case CssValueId::kRight:
    case CssValueId::kBottom:
      return CreatePercent(100);
    default:
      NOTREACHED();
  }
}

// static
std::unique_ptr<InterpolableLength> InterpolableLength::MaybeConvertLength(
    const Length& length,
    CssPropertyId property_id,
    float zoom,
    EInterpolateSize interpolate_size) {
  if (!length.CanConvertToCalculation()) {
    const CssValueId keyword = KeywordOf(length);
    return IsInterpolableSizeKeyword(property_id, keyword)
               ? CreateKeyword(keyword, interpolate_size)
               : nullptr;
  }
  if (length.IsCalculated() && length.GetCalculationValue().IsExpression()) {
    return MaybeConvertCssValue(*CssValueOfLength(length, zoom));
  }
  const PixelsAndPercent sum = length.GetPixelsAndPercent();
  Amounts amounts;
  amounts.values[kPixels] = sum.pixels / zoom;
  amounts.has_unit[kPixels] = sum.has_explicit_pixels;
  amounts.values[kPercentage] = sum.percent;
  amounts.has_unit[kPercentage] = sum.has_explicit_percent;
  return base::WrapUnique(new InterpolableLength(amounts));
}

// Adds `multiplier` times the node to `amounts`, or returns false for one that
// is no sum of them. As Blink's AccumulateLengthArray().
// static
bool InterpolableLength::Accumulate(const CssMathNode& node,
                                    double multiplier,
                                    Amounts& amounts) {
  if (node.kind == CssMathNode::Kind::kLiteral) {
    const std::optional<size_t> index = IndexOfUnit(node.unit);
    if (!index) {
      return false;
    }
    const double scale =
        *index == kPixels ? ConversionToCanonicalUnits(node.unit) : 1;
    amounts.values[*index] += node.value * scale * multiplier;
    amounts.has_unit.set(*index);
    return true;
  }
  if (node.kind != CssMathNode::Kind::kOperation) {
    return false;
  }
  const auto is_number = [](const CssMathNode& operand) {
    return operand.kind == CssMathNode::Kind::kLiteral &&
           operand.category == CssCalcCategory::kNumber;
  };
  switch (node.op) {
    case CssMathOperator::kAdd:
    case CssMathOperator::kSubtract:
      return Accumulate(*node.operands[0], multiplier, amounts) &&
             Accumulate(
                 *node.operands[1],
                 node.op == CssMathOperator::kAdd ? multiplier : -multiplier,
                 amounts);
    case CssMathOperator::kMultiply:
      for (const size_t number : {0u, 1u}) {
        if (is_number(*node.operands[number])) {
          return Accumulate(*node.operands[1 - number],
                            multiplier * node.operands[number]->value, amounts);
        }
      }
      return false;
    default:
      return false;
  }
}

// static
bool InterpolableLength::CanMerge(const InterpolableLength& start,
                                  const InterpolableLength& end) {
  const auto* const start_keyword = std::get_if<Keyword>(&start.value_);
  const auto* const end_keyword = std::get_if<Keyword>(&end.value_);
  if (start_keyword && end_keyword) {
    return false;
  }
  if (start_keyword && !end.IsCalcSize()) {
    return start_keyword->is_interpolable;
  }
  if (end_keyword && !start.IsCalcSize()) {
    return end_keyword->is_interpolable;
  }
  if (std::holds_alternative<Amounts>(start.value_) &&
      std::holds_alternative<Amounts>(end.value_)) {
    return true;
  }
  // Whether the types and, of a calc-size(), the bases go together.
  return !!CreateSimplifiedMathOperationOfSizes(
      CssMathOperator::kAdd, start.AsExpression(), end.AsExpression());
}

// static
PairwiseInterpolationValue InterpolableLength::MaybeMerge(
    std::unique_ptr<InterpolableLength> start,
    std::unique_ptr<InterpolableLength> end) {
  if (!CanMerge(*start, *end)) {
    return {};
  }
  if (start->HasPercentage() || end->HasPercentage()) {
    start->AddZeroPercent();
    end->AddZeroPercent();
  }
  return PairwiseInterpolationValue(std::move(start), std::move(end));
}

std::unique_ptr<InterpolableValue> InterpolableLength::Clone() const {
  return base::WrapUnique(new InterpolableLength(value_));
}

// static
InterpolationValue InterpolableLength::AddTo(
    const InterpolationValue& underlying,
    InterpolationValue value) {
  InterpolableLength& length = From(*value.interpolable_value);
  const InterpolableLength& underlying_length =
      From(*underlying.interpolable_value);
  if (length.IsNeutral()) {
    value.interpolable_value = underlying_length.Clone();
  } else if (CanMerge(underlying_length, length)) {
    length.Add(underlying_length);
  }
  return value;
}

Length InterpolableLength::CreateLength(const CssLengthResolver& resolver,
                                        Length::ValueRange range) const {
  if (const auto* const keyword = std::get_if<Keyword>(&value_)) {
    return LengthOf(keyword->id);
  }
  if (const auto* const expression = std::get_if<Expression>(&value_)) {
    // Beside a percentage of background-position, which may be of less than
    // nothing, no other property's changes by this.
    const auto value = base::MakeRefCounted<CssMathFunctionValue>(
        CssMathFunction(*expression, ValueRangeOf(range)),
        CssMathFunctionValue::PercentageBase::kAny);
    return value->IsLength() && !value->function().InvolvesLayout()
               ? ComputeLength<Length>(*value, resolver)
               : Length(ConvertToCalculationValue(*value, resolver));
  }

  const Amounts& amounts = std::get<Amounts>(value_);
  double pixels = 0;
  for (size_t i = 0; i < kUnitCount; ++i) {
    const double value = ClampCssNumber(amounts.values[i]);
    if (i != kPercentage && value != 0) {
      pixels += resolver.ComputedPixels(value, kUnits[i]);
    }
  }
  pixels = ClampCssNumber(pixels);
  const double percentage = ClampCssNumber(amounts.values[kPercentage]);
  if (percentage == 0 && !amounts.has_unit[kPercentage]) {
    return Length::Fixed(ClampToCssLengthRange(ClampToRange(pixels, range)));
  }
  if (pixels == 0) {
    return Length::Percent(ClampToRange(percentage, range));
  }
  return Length(base::MakeRefCounted<CalculationValue>(
      PixelsAndPercent{.pixels = percentage == 0 ? ClampToCssLengthRange(pixels)
                                                 : ClampToFloat(pixels),
                       .percent = ClampToFloat(percentage),
                       .has_explicit_pixels = true,
                       .has_explicit_percent = true},
      range));
}

scoped_refptr<const CssPrimitiveValue> InterpolableLength::CreateCssValue()
    const {
  const auto* const amounts = std::get_if<Amounts>(&value_);
  if (amounts && amounts->has_unit.count() <= 1) {
    for (size_t i = 0; i < kUnitCount; ++i) {
      if (amounts->has_unit[i]) {
        return CssNumericLiteralValue::Create(amounts->values[i], kUnits[i]);
      }
    }
    return CssNumericLiteralValue::Create(0, CssUnit::kPixels);
  }
  Expression expression = AsExpression();
  if (amounts && expression->kind == CssMathNode::Kind::kLiteral) {
    return CssNumericLiteralValue::Create(expression->value, expression->unit);
  }
  return base::MakeRefCounted<CssMathFunctionValue>(
      CssMathFunction(std::move(expression), CssValueRange::kAll));
}

bool InterpolableLength::IsNeutral() const {
  const auto* const amounts = std::get_if<Amounts>(&value_);
  return amounts && amounts->has_unit.none();
}

bool InterpolableLength::HasPercentage() const {
  if (const auto* const amounts = std::get_if<Amounts>(&value_)) {
    return amounts->has_unit[kPercentage];
  }
  const auto* const expression = std::get_if<Expression>(&value_);
  return expression &&
         CssMathFunction(*expression, CssValueRange::kAll).HasPercentage();
}

void InterpolableLength::SetInterpolateSize(EInterpolateSize interpolate_size) {
  if (auto* const keyword = std::get_if<Keyword>(&value_)) {
    keyword->is_interpolable =
        interpolate_size == EInterpolateSize::kAllowKeywords;
  }
}

void InterpolableLength::Add(const InterpolableLength& other) {
  auto* const amounts = std::get_if<Amounts>(&value_);
  const auto* const other_amounts = std::get_if<Amounts>(&other.value_);
  if (amounts && other_amounts) {
    for (size_t i = 0; i < kUnitCount; ++i) {
      amounts->values[i] += other_amounts->values[i];
    }
    amounts->has_unit |= other_amounts->has_unit;
    return;
  }
  Expression sum = CreateSimplifiedMathOperationOfSizes(
      CssMathOperator::kAdd, AsExpression(), other.AsExpression());
  CHECK(sum);
  value_ = std::move(sum);
}

std::unique_ptr<InterpolableValue> InterpolableLength::Interpolate(
    const InterpolableValue& to,
    double progress) const {
  const InterpolableLength& to_length = From(to);
  const auto* const from_amounts = std::get_if<Amounts>(&value_);
  const auto* const to_amounts = std::get_if<Amounts>(&to_length.value_);
  if (from_amounts && to_amounts) {
    Amounts result;
    for (size_t i = 0; i < kUnitCount; ++i) {
      const double from_value = from_amounts->values[i];
      result.values[i] =
          from_value + (to_amounts->values[i] - from_value) * progress;
    }
    result.has_unit = from_amounts->has_unit | to_amounts->has_unit;
    return base::WrapUnique(new InterpolableLength(result));
  }
  const auto multiply = [](const InterpolableLength& length, double factor) {
    return CreateSimplifiedMathOperationOfSizes(
        CssMathOperator::kMultiply, length.AsExpression(), NumberNode(factor));
  };
  Expression sum = CreateSimplifiedMathOperationOfSizes(
      CssMathOperator::kAdd, multiply(*this, 1 - progress),
      multiply(to_length, progress));
  CHECK(sum);
  return base::WrapUnique(new InterpolableLength(std::move(sum)));
}

void InterpolableLength::ScaleAndAdd(double scale,
                                     const InterpolableValue& other) {
  if (auto* const amounts = std::get_if<Amounts>(&value_)) {
    for (double& value : amounts->values) {
      value *= scale;
    }
  } else {
    value_ = CreateSimplifiedMathOperationOfSizes(
        CssMathOperator::kMultiply, AsExpression(), NumberNode(scale));
  }
  Add(From(other));
}

bool InterpolableLength::IsCalcSize() const {
  const auto* const expression = std::get_if<Expression>(&value_);
  return expression && (*expression)->kind == CssMathNode::Kind::kOperation &&
         (*expression)->op == CssMathOperator::kCalcSize;
}

InterpolableLength::Expression InterpolableLength::AsExpression() const {
  if (const auto* const expression = std::get_if<Expression>(&value_)) {
    return *expression;
  }
  if (const auto* const keyword = std::get_if<Keyword>(&value_)) {
    constexpr auto kCalcSize = CssMathNode::KeywordContext::kCalcSize;
    return CreateMathOperation(
        CssMathOperator::kCalcSize,
        {CreateMathKeyword(keyword->id, kCalcSize),
         CreateMathKeyword(CssValueId::kSize, kCalcSize)});
  }
  const Amounts& amounts = std::get<Amounts>(value_);
  Expression sum;
  for (size_t i = 0; i < kUnitCount; ++i) {
    if (amounts.values[i] == 0 &&
        !(i == kPercentage && amounts.has_unit[kPercentage])) {
      continue;
    }
    NodePtr node = CreateMathLiteral(amounts.values[i], kUnits[i]);
    sum = sum ? CreateMathOperation(CssMathOperator::kAdd,
                                    {std::move(sum), std::move(node)})
              : std::move(node);
  }
  return sum ? sum : CreateMathLiteral(0, CssUnit::kPixels);
}

void InterpolableLength::SubtractFromOneHundredPercent() {
  if (auto* const amounts = std::get_if<Amounts>(&value_)) {
    for (double& value : amounts->values) {
      value *= -1;
    }
    amounts->values[kPercentage] += 100;
    amounts->has_unit.set(kPercentage);
    return;
  }
  value_ = CreateSimplifiedMathOperationOfSizes(
      CssMathOperator::kSubtract, CreateMathLiteral(100, CssUnit::kPercentage),
      AsExpression());
}

void InterpolableLength::AddZeroPercent() {
  if (HasPercentage()) {
    return;
  }
  if (auto* const amounts = std::get_if<Amounts>(&value_)) {
    amounts->has_unit.set(kPercentage);
    return;
  }
  value_ = CreateSimplifiedMathOperationOfSizes(
      CssMathOperator::kAdd, AsExpression(),
      CreateMathLiteral(0, CssUnit::kPercentage));
}

}  // namespace mitto
