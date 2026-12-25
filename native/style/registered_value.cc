// Copyright (C) 2013 Google Inc. All rights reserved.
//
//     * Redistributions of source code must retain the above copyright
// notice, this list of conditions and the following disclaimer.
//     * Redistributions in binary form must reproduce the above
// copyright notice, this list of conditions and the following disclaimer
// in the documentation and/or other materials provided with the
// distribution.
//     * Neither the name of Google Inc. nor the names of its
// contributors may be used to endorse or promote products derived from
// this software without specific prior written permission.
//
// THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS
// "AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT
// LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR
// A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT
// OWNER OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL,
// SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT
// LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE,
// DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
// THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
//
// Upstream: third_party/blink/renderer/core/css/resolver/style_builder_converter.cc

#include "mitto/style/registered_value.h"

#include <utility>

#include "mitto/css/css_color_values.h"
#include "mitto/css/css_function_value.h"
#include "mitto/css/css_identifier_value.h"
#include "mitto/css/css_image_values.h"
#include "mitto/css/css_parser_context.h"
#include "mitto/css/css_primitive_value.h"
#include "mitto/css/css_string_value.h"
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

// Blink's CSSImageSetValue is a list, of which the computed value keeps only
// the options.
scoped_refptr<const CssValue> OptionsOf(const CssImageSetValue& image_set) {
  CssValueList::Values options;
  for (const CssImageSetValue::Option& option : image_set.Options()) {
    CssValueList::Values values = {option.image, option.resolution};
    if (option.type) {
      values.push_back(base::MakeRefCounted<CssFunctionValue>(
          CssValueId::kType, CssValueList::Separator::kComma,
          CssValueList::Values{
              base::MakeRefCounted<CssStringValue>(*option.type)}));
    }
    options.push_back(base::MakeRefCounted<CssValueList>(
        CssValueList::Separator::kSpace, std::move(values)));
  }
  return base::MakeRefCounted<CssValueList>(CssValueList::Separator::kComma,
                                            std::move(options));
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
  if (const auto* const image_set = DynamicTo<CssImageSetValue>(&value)) {
    return OptionsOf(*image_set);
  }
  if (const auto* const primitive = DynamicTo<CssPrimitiveValue>(&value)) {
    return ComputePrimitiveValue(*primitive, context.length_resolver);
  }
  // An <image> is no CSSURIValue in Blink, so its URL stays as written.
  if (const auto* const uri = DynamicTo<CssUriValue>(&value);
      uri && !uri->is_registered_image()) {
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
  std::u16string text = value.CssText();
  if (text.size() > CssVariableData::kMaxVariableLength) {
    return nullptr;
  }
  return CssVariableData::Create(std::move(text), is_animation_tainted,
                                 is_attr_tainted, /*has_references=*/false);
}

}  // namespace mitto
