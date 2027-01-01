// Copyright 2016 The Chromium Authors
// Copyright 2015 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/dom/cssom/css_style_value.h"

#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/utf_string_conversions.h"
#include "mitto/bindings/exception_state.h"
#include "mitto/bindings/v8_css_style_value.h"
#include "mitto/css/css_parser_context.h"
#include "mitto/css/css_property.h"
#include "mitto/dom/cssom/style_value_factory.h"
#include "mitto/dom/execution_context.h"

namespace mitto {

namespace {

// https://drafts.css-houdini.org/css-typed-om-1/#parse-a-cssstylevalue
// Appends at least one value, or nothing with an exception.
void ParseStyleValue(const std::u16string& property,
                     const std::u16string& css_text,
                     CSSStyleValueVector& result,
                     bindings::ExceptionState& exception_state) {
  // That of the current realm, as Blink's bindings give a static operation.
  const scoped_refptr<const CssParserContext> context =
      ParserContextOf(ExecutionContext::Current());
  const std::optional<CssPropertyName> name =
      CssPropertyName::From(property, context->features());
  if (!name) {
    exception_state.ThrowTypeError("Invalid property name");
    return;
  }
  if (!AppendStyleValuesFromString(*name, css_text, *context, result)) {
    exception_state.ThrowTypeError(base::StrCat(
        {"The value provided ('", base::UTF16ToUTF8(css_text),
         "') could not be parsed as a '", base::UTF16ToUTF8(property), "'."}));
  }
}

}  // namespace

CSSStyleValue::CSSStyleValue(Kind kind) : kind_(kind) {}

CSSStyleValue::~CSSStyleValue() = default;

const bindings::WrapperTypeInfo* CSSStyleValue::GetWrapperTypeInfo() const {
  return &bindings::V8CSSStyleValue::kWrapperTypeInfo;
}

scoped_refptr<const CssValue> CSSStyleValue::ToCssValueForProperty(
    CssPropertyId property) const {
  return ToCssValue();
}

// static
CSSStyleValue* CSSStyleValue::Parse(const std::u16string& property,
                                    const std::u16string& css_text,
                                    bindings::ExceptionState& exception_state) {
  CSSStyleValueVector values;
  ParseStyleValue(property, css_text, values, exception_state);
  return values.empty() ? nullptr : values[0];
}

// static
HeapValueVector<cppgc::Member<CSSStyleValue>> CSSStyleValue::ParseAll(
    const std::u16string& property,
    const std::u16string& css_text,
    bindings::ExceptionState& exception_state) {
  CSSStyleValueVector values;
  ParseStyleValue(property, css_text, values, exception_state);
  return values.ToVector();
}

std::u16string CSSStyleValue::ToString() const {
  const scoped_refptr<const CssValue> value = ToCssValue();
  return value ? value->CssText() : std::u16string();
}

// static
void CSSStyleValue::ThrowIndexOutsideRange(
    uint32_t index,
    uint32_t size,
    bindings::ExceptionState& exception_state) {
  exception_state.ThrowRangeError(base::StrCat(
      {"The index provided (", base::NumberToString(index),
       ") is outside the range [0, ", base::NumberToString(size), "]."}));
}

}  // namespace mitto
