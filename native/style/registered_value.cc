// Upstream: third_party/blink/renderer/core/css/resolver/style_builder_converter.cc

#include "mitto/style/registered_value.h"

#include <utility>

#include "mitto/css/css_color_values.h"
#include "mitto/css/css_function_value.h"
#include "mitto/css/css_identifier_value.h"
#include "mitto/css/css_parser_context.h"
#include "mitto/css/css_primitive_value.h"
#include "mitto/css/css_uri_value.h"
#include "mitto/css/css_value.h"
#include "mitto/css/css_value_id.h"
#include "mitto/css/css_value_list.h"
#include "mitto/css/css_variable_data.h"
#include "mitto/css/style_color.h"
#include "mitto/style/color_resolution.h"
#include "mitto/style/css_length_conversion.h"
#include "mitto/style/css_length_value.h"
#include "mitto/style/css_to_length_conversion_data.h"
#include "url/gurl.h"

namespace mitto {

namespace {

scoped_refptr<const CssValue> ComputePrimitiveValue(
    const CssPrimitiveValue& value,
    const CssToLengthConversionData& resolver) {
  if (const auto* const literal = DynamicTo<CssNumericLiteralValue>(&value);
      literal && (literal->unit() == CssUnit::kPixels ||
                  literal->IsPercentage() || literal->IsNumber())) {
    return base::WrapRefCounted(&value);
  }
  const auto* const math = DynamicTo<CssMathFunctionValue>(&value);
  if (value.IsLength() || value.IsPercentage() ||
      (math && math->Category() == CssCalcCategory::kLengthFunction)) {
    return CssValueOfLength(ConvertToLength(value, resolver.Unzoomed()),
                            /*zoom=*/1);
  }
  if (value.IsNumber()) {
    return CssNumericLiteralValue::Create(ComputeNumber(value, resolver),
                                          CssUnit::kNumber);
  }
  if (value.IsAngle()) {
    return CssNumericLiteralValue::Create(ComputeDegrees(value, resolver),
                                          CssUnit::kDegrees);
  }
  if (value.IsTime()) {
    return CssNumericLiteralValue::Create(ComputeSeconds(value, resolver),
                                          CssUnit::kSeconds);
  }
  if (value.IsResolution()) {
    return CssNumericLiteralValue::Create(ComputeDotsPerPixel(value, resolver),
                                          CssUnit::kDotsPerPixel);
  }
  return base::WrapRefCounted(&value);
}

bool IsColor(const CssValue& value) {
  if (const auto* const keyword = DynamicTo<CssIdentifierValue>(&value)) {
    return keyword->value_id() != CssValueId::kCurrentcolor &&
           IsColorKeyword(keyword->value_id());
  }
  return CssAlphaColorValue::Is(value) || CssColorMixValue::Is(value) ||
         CssRelativeColorValue::Is(value) || CssContrastColorValue::Is(value) ||
         CssUnresolvedColorValue::Is(value);
}

}  // namespace

scoped_refptr<const CssValue> ComputeRegisteredValue(
    const CssValue& value,
    const ColorContext& context,
    const CssParserContext* parser_context) {
  if (const auto* const list = DynamicTo<CssValueList>(&value)) {
    CssValueList::Values values;
    for (const scoped_refptr<const CssValue>& item : *list) {
      values.push_back(ComputeRegisteredValue(*item, context, parser_context));
    }
    if (const auto* const function = DynamicTo<CssFunctionValue>(&value)) {
      return base::MakeRefCounted<CssFunctionValue>(
          function->FunctionType(), function->separator(), std::move(values));
    }
    return base::MakeRefCounted<CssValueList>(list->separator(),
                                              std::move(values));
  }
  if (const auto* const primitive = DynamicTo<CssPrimitiveValue>(&value)) {
    return ComputePrimitiveValue(*primitive, context.length_resolver);
  }
  if (const auto* const uri = DynamicTo<CssUriValue>(&value)) {
    return parser_context ? uri->ComputedCssValue(parser_context->BaseUrl(),
                                                  parser_context->Encoding())
                          : uri->ComputedCssValue(GURL(), /*encoding=*/{});
  }
  if (const auto* const pair = DynamicTo<CssLightDarkValuePair>(&value)) {
    return ComputeRegisteredValue(
        context.is_dark ? pair->Dark() : pair->Light(), context,
        parser_context);
  }
  if (IsColor(value)) {
    return ResolveColorValue(value, context).ToCssValue();
  }
  return base::WrapRefCounted(&value);
}

scoped_refptr<const CssVariableData> RegisteredVariableData(
    const CssValue& value,
    bool is_animation_tainted,
    bool is_attr_tainted) {
  return CssVariableData::Create(value.CssText(), is_animation_tainted,
                                 is_attr_tainted, /*has_references=*/false);
}

}  // namespace mitto
