// Copyright 2016 The Chromium Authors
// Copyright 2017 The Chromium Authors
// Copyright 2015 The Chromium Authors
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

namespace {

// The values that a property takes as literals.
enum class LiteralRange {
  kAll,
  kNonNegative,
  kInteger,
  kPositiveInteger,
  kNonNegativeIntegerOrLength,
  kFontWeight,
};

// LengthPropertyFunctions::GetValueRange() and the cases of Blink's
// IsValueOutOfRangeForProperty().
LiteralRange LiteralRangeOf(CssPropertyId property) {
  switch (property) {
    case CssPropertyId::kAnimationDuration:
    case CssPropertyId::kAnimationIterationCount:
    case CssPropertyId::kBackgroundSize:
    case CssPropertyId::kBlockSize:
    case CssPropertyId::kBorderBlockEndWidth:
    case CssPropertyId::kBorderBlockStartWidth:
    case CssPropertyId::kBorderBottomWidth:
    case CssPropertyId::kBorderImageOutset:
    case CssPropertyId::kBorderImageSlice:
    case CssPropertyId::kBorderImageWidth:
    case CssPropertyId::kBorderInlineEndWidth:
    case CssPropertyId::kBorderInlineStartWidth:
    case CssPropertyId::kBorderLeftWidth:
    case CssPropertyId::kBorderRightWidth:
    case CssPropertyId::kBorderTopWidth:
    case CssPropertyId::kColumnGap:
    case CssPropertyId::kColumnHeight:
    case CssPropertyId::kColumnRuleWidth:
    case CssPropertyId::kColumnWidth:
    case CssPropertyId::kFlexBasis:
    case CssPropertyId::kFlexGrow:
    case CssPropertyId::kFlexShrink:
    case CssPropertyId::kFlowTolerance:
    case CssPropertyId::kFontSize:
    case CssPropertyId::kFontSizeAdjust:
    case CssPropertyId::kFontStretch:
    case CssPropertyId::kGridAutoColumns:
    case CssPropertyId::kGridAutoRows:
    case CssPropertyId::kHeight:
    case CssPropertyId::kInlineSize:
    case CssPropertyId::kLineHeight:
    case CssPropertyId::kMaxBlockSize:
    case CssPropertyId::kMaxHeight:
    case CssPropertyId::kMaxInlineSize:
    case CssPropertyId::kMaxWidth:
    case CssPropertyId::kMinBlockSize:
    case CssPropertyId::kMinHeight:
    case CssPropertyId::kMinInlineSize:
    case CssPropertyId::kMinWidth:
    case CssPropertyId::kOutlineWidth:
    case CssPropertyId::kPaddingBlockEnd:
    case CssPropertyId::kPaddingBlockStart:
    case CssPropertyId::kPaddingBottom:
    case CssPropertyId::kPaddingInlineEnd:
    case CssPropertyId::kPaddingInlineStart:
    case CssPropertyId::kPaddingLeft:
    case CssPropertyId::kPaddingRight:
    case CssPropertyId::kPaddingTop:
    case CssPropertyId::kPathLength:
    case CssPropertyId::kPerspective:
    case CssPropertyId::kR:
    case CssPropertyId::kRowGap:
    case CssPropertyId::kRx:
    case CssPropertyId::kRy:
    case CssPropertyId::kScrollPaddingBlockEnd:
    case CssPropertyId::kScrollPaddingBlockStart:
    case CssPropertyId::kScrollPaddingBottom:
    case CssPropertyId::kScrollPaddingInlineEnd:
    case CssPropertyId::kScrollPaddingInlineStart:
    case CssPropertyId::kScrollPaddingLeft:
    case CssPropertyId::kScrollPaddingRight:
    case CssPropertyId::kScrollPaddingTop:
    case CssPropertyId::kShapeMargin:
    case CssPropertyId::kStrokeMiterlimit:
    case CssPropertyId::kStrokeWidth:
    case CssPropertyId::kTransitionDuration:
    case CssPropertyId::kWebkitBorderHorizontalSpacing:
    case CssPropertyId::kWebkitBorderVerticalSpacing:
    case CssPropertyId::kWidth:
      return LiteralRange::kNonNegative;
    case CssPropertyId::kMathDepth:
    case CssPropertyId::kOrder:
    case CssPropertyId::kReadingOrder:
    case CssPropertyId::kZIndex:
      return LiteralRange::kInteger;
    case CssPropertyId::kColumnCount:
    case CssPropertyId::kOrphans:
    case CssPropertyId::kWidows:
      return LiteralRange::kPositiveInteger;
    case CssPropertyId::kTabSize:
      return LiteralRange::kNonNegativeIntegerOrLength;
    case CssPropertyId::kFontWeight:
      return LiteralRange::kFontWeight;
    default:
      return LiteralRange::kAll;
  }
}

bool IsInRange(LiteralRange range, double value, CssUnit unit) {
  const bool is_integer = std::round(value) == value;
  switch (range) {
    case LiteralRange::kAll:
      return true;
    case LiteralRange::kNonNegative:
      return !(value < 0);
    case LiteralRange::kInteger:
      return is_integer;
    case LiteralRange::kPositiveInteger:
      return is_integer && !(value < 1);
    case LiteralRange::kNonNegativeIntegerOrLength:
      return !(value < 0) && (is_integer || unit != CssUnit::kNumber);
    case LiteralRange::kFontWeight:
      return !(value < 1 || value > 1000);
  }
}

}  // namespace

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

scoped_refptr<const CssValue> CSSUnitValue::ToCssValueForProperty(
    CssPropertyId property) const {
  const LiteralRange range = LiteralRangeOf(property);
  // No calc() holds a flexible length.
  if (unit_ == CssUnit::kFlex || IsInRange(range, value_, unit_)) {
    return ToCssValue();
  }
  const std::shared_ptr<CssMathNode> node = CreateMathLiteral(value_, unit_);
  node->is_nested_calc = true;
  return base::MakeRefCounted<CssMathFunctionValue>(CssMathFunction(
      node, range == LiteralRange::kInteger ? CssValueRange::kAll
                                            : CssValueRange::kNonNegative));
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
