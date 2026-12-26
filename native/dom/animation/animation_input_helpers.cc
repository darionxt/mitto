// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/dom/animation/animation_input_helpers.h"

#include "base/check.h"
#include "base/strings/strcat.h"
#include "base/strings/string_util.h"
#include "base/strings/utf_string_conversions.h"
#include "mitto/bindings/exception_state.h"
#include "mitto/css/css_length_resolver.h"
#include "mitto/css/css_parser.h"
#include "mitto/css/css_parser_context.h"
#include "mitto/css/css_value.h"
#include "mitto/css/css_value_list.h"
#include "mitto/css/css_variable_parser.h"
#include "mitto/css/media_values.h"
#include "mitto/dom/document.h"
#include "mitto/dom/media_query_list.h"
#include "mitto/dom/window.h"

namespace mitto {

CssPropertyId KeyframeAttributeToCssProperty(
    std::u16string_view attribute,
    const bindings::RuntimeFeatureSet& features) {
  if (CssVariableParser::IsValidVariableName(attribute)) {
    return CssPropertyId::kVariable;
  }
  // A property with a prefix has none.
  if (attribute.empty() || attribute.front() == u'-' ||
      base::IsAsciiUpper(attribute.front())) {
    return CssPropertyId::kInvalid;
  }
  if (attribute == u"cssFloat") {
    return CssPropertyId::kFloat;
  }
  if (attribute == u"cssOffset") {
    return CssPropertyId::kOffset;
  }

  std::u16string name;
  for (const char16_t c : attribute) {
    if (c == u'-') {
      return CssPropertyId::kInvalid;
    }
    if (base::IsAsciiUpper(c)) {
      name += u'-';
    }
    name += c;
  }
  return CssPropertyIdFromName(name, features);
}

std::u16string CssPropertyToKeyframeAttribute(const CssPropertyName& property) {
  switch (property.id()) {
    case CssPropertyId::kVariable:
      return property.custom_property_name();
    case CssPropertyId::kFloat:
      return u"cssFloat";
    case CssPropertyId::kOffset:
      return u"cssOffset";
    default:
      return base::ASCIIToUTF16(CssProperty::Get(property.id()).js_name);
  }
}

scoped_refptr<const TimingFunction> ParseTimingFunction(
    std::u16string_view easing,
    Document* document,
    bindings::ExceptionState& exception_state) {
  if (easing.empty()) {
    exception_state.ThrowTypeError("Easing may not be the empty string");
    return nullptr;
  }

  const scoped_refptr<const CssValue> value =
      ParseCssSingleValue(CssPropertyId::kTransitionTimingFunction, easing,
                          *DefaultCssParserContext());
  const auto* const list = DynamicTo<CssValueList>(value.get());
  if (!list) {
    DCHECK(!value || value->IsCssWideKeyword());
    exception_state.ThrowTypeError(base::StrCat(
        {"'", base::UTF16ToUTF8(easing), "' is not a valid value for easing"}));
    return nullptr;
  }
  if (list->size() > 1) {
    exception_state.ThrowTypeError("Easing may not be set to a list of values");
    return nullptr;
  }
  Window* const window = document ? document->DefaultView() : nullptr;
  const MediaValues media_values =
      window ? MediaValuesFor(*window) : MediaValues();
  return TimingFunction::FromCssValue(
      CssFixedLengthResolver(media_values.LengthSizes()), list->Item(0));
}

}  // namespace mitto
