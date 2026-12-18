// Copyright 2024 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/css/css_attr_type.h"

#include <utility>

#include "base/memory/ref_counted.h"
#include "mitto/css/css_parsing_utils.h"
#include "mitto/css/css_primitive_value.h"
#include "mitto/css/css_string_value.h"
#include "mitto/css/css_value_id.h"

namespace mitto {

namespace {

bool IsDimensionUnit(CssUnit unit) {
  // A relative length has no category of its own, unlike an absolute one.
  if (IsLengthUnit(unit) || unit == CssUnit::kFlex) {
    return true;
  }
  switch (CssUnitCategoryOf(unit)) {
    case CssUnitCategory::kAngle:
    case CssUnitCategory::kTime:
    case CssUnitCategory::kFrequency:
    case CssUnitCategory::kPercent:
      return true;
    default:
      return false;
  }
}

// "%", "number", or a unit of a length, angle, time, frequency or flex.
std::optional<CssUnit> ConsumeDimensionUnit(CssTokenStream& stream) {
  const CssToken& token = stream.Peek();
  if (token.type == CssTokenType::kDelimiter && token.delimiter == '%') {
    stream.Consume();
    return CssUnit::kPercentage;
  }
  if (token.type != CssTokenType::kIdent) {
    return std::nullopt;
  }
  if (token.value == u"number") {
    stream.Consume();
    return CssUnit::kNumber;
  }
  const CssUnit unit =
      CssUnitFromName(stream.ConsumeIncludingWhitespace().value);
  return IsDimensionUnit(unit) ? unit : CssUnit::kUnknown;
}

}  // namespace

// static
std::optional<CssAttrType> CssAttrType::Consume(
    CssTokenStream& stream,
    const bindings::RuntimeFeatureSet& features) {
  CssAttrType type;
  if (stream.Peek().type == CssTokenType::kIdent &&
      stream.Peek().value == u"raw-string") {
    stream.Consume();
    return type;
  }
  type.dimension_unit_ = ConsumeDimensionUnit(stream);
  if (type.dimension_unit_) {
    return type;
  }
  if (stream.Peek().FunctionId() != CssValueId::kType) {
    return std::nullopt;
  }
  CssTokenStream::RestoringBlockGuard guard(stream);
  stream.ConsumeWhitespace();
  type.syntax_ = CssSyntaxDefinition::Consume(stream, features);
  if (!type.syntax_ || type.syntax_->ContainsUrlComponent() ||
      !guard.Release()) {
    return std::nullopt;
  }
  stream.ConsumeWhitespace();
  return type;
}

scoped_refptr<const CssValue> CssAttrType::Parse(
    std::u16string_view text,
    const CssParserContext& context,
    CssParserLocalContext& local_context) const {
  if (IsString()) {
    return base::MakeRefCounted<CssStringValue>(std::u16string(text));
  }
  if (syntax_) {
    return syntax_->Parse(text, context, local_context);
  }
  // As in Blink, whatever comes after the number does not matter.
  CssTokenStream stream(text);
  const scoped_refptr<const CssPrimitiveValue> number =
      css_parsing_utils::ConsumeNumber(stream, context, local_context,
                                       CssValueRange::kAll);
  const auto* const literal = DynamicTo<CssNumericLiteralValue>(number.get());
  if (!literal || *dimension_unit_ == CssUnit::kUnknown) {
    return nullptr;
  }
  return base::MakeRefCounted<CssNumericLiteralValue>(
      literal->ClampedDoubleValue(), *dimension_unit_);
}

CssAttrType::CssAttrType() = default;
CssAttrType::CssAttrType(const CssAttrType&) = default;
CssAttrType& CssAttrType::operator=(const CssAttrType&) = default;
CssAttrType::~CssAttrType() = default;

}  // namespace mitto
