// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/dom/cssom/style_value_factory.h"

#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "base/check_op.h"
#include "base/memory/scoped_refptr.h"
#include "mitto/bindings/per_isolate_data.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/bindings/v8_conversions.h"
#include "mitto/css/css_color_values.h"
#include "mitto/css/css_custom_ident_value.h"
#include "mitto/css/css_identifier_value.h"
#include "mitto/css/css_parser_impl.h"
#include "mitto/css/css_primitive_value.h"
#include "mitto/css/css_property_parser.h"
#include "mitto/css/css_property_value.h"
#include "mitto/css/css_scoped_keyword_value.h"
#include "mitto/css/css_token_stream.h"
#include "mitto/css/css_typed_om.h"
#include "mitto/css/css_unparsed_declaration_value.h"
#include "mitto/css/css_uri_value.h"
#include "mitto/css/css_url_data.h"
#include "mitto/css/css_value_id.h"
#include "mitto/css/css_value_list.h"
#include "mitto/css/css_value_pair.h"
#include "mitto/css/css_variable_data.h"
#include "mitto/css/css_variable_parser.h"
#include "mitto/dom/cssom/css_image_value.h"
#include "mitto/dom/cssom/css_keyword_value.h"
#include "mitto/dom/cssom/css_numeric_value.h"
#include "mitto/dom/cssom/css_position_value.h"
#include "mitto/dom/cssom/css_style_value.h"
#include "mitto/dom/cssom/css_transform_component.h"
#include "mitto/dom/cssom/css_transform_value.h"
#include "mitto/dom/cssom/css_unparsed_value.h"
#include "mitto/dom/cssom/css_unsupported_style_value.h"
#include "mitto/dom/execution_context.h"
#include "url/gurl.h"
#include "v8/include/v8-isolate.h"

namespace mitto {

namespace {

// The value that `value` is whatever the property, or null.
CSSStyleValue* CreateWithoutProperty(const CssValue& value) {
  if (value.IsCssWideKeyword()) {
    return CSSKeywordValue::FromCssValue(value);
  }
  if (const auto* const unparsed =
          DynamicTo<CssUnparsedDeclarationValue>(&value)) {
    return CSSUnparsedValue::FromCssVariableData(unparsed->VariableData());
  }
  return nullptr;
}

// The value that `value`, which is one of those that the Typed OM has a class
// for, is in `property`, or null for another one.
CSSStyleValue* CreateFromSingleValue(CssPropertyId property,
                                     const CssValue& value) {
  if (IsA<CssIdentifierValue>(value) || IsA<CssCustomIdentValue>(value) ||
      IsA<CssScopedKeywordValue>(value)) {
    return CSSKeywordValue::FromCssValue(value);
  }
  if (const auto* const primitive = DynamicTo<CssPrimitiveValue>(&value)) {
    return CSSNumericValue::FromCssValue(*primitive);
  }
  if (IsA<CssColor>(value)) {
    return bindings::MakeGarbageCollected<CSSUnsupportedStyleValue>(
        std::nullopt, value.CssText());
  }
  // A url() may also name something else than an image, such as a clip path.
  // The value holds a copy of it, as Blink's CSSImageValue::Clone() makes one,
  // whose URL stays what it resolved to when the declaration's is resolved
  // again, as an adopted element's is.
  if (const auto* const url = DynamicTo<CssUriValue>(&value);
      url && (url->is_registered_image() ||
              TypedOmTypesOf(property).Has(CssTypedOmType::kImage))) {
    return bindings::MakeGarbageCollected<CSSImageValue>(
        base::MakeRefCounted<CssUriValue>(
            url->UrlData().MakeWithoutReferrer()));
  }
  return nullptr;
}

bool IsKeyword(const CssValue& value, CssValueId keyword) {
  const auto* const identifier = DynamicTo<CssIdentifierValue>(&value);
  return identifier && identifier->value_id() == keyword;
}

// The only value of the list `value`, or null.
const CssValue* OnlyItem(const CssValue& value) {
  const auto* const list = DynamicTo<CssValueList>(&value);
  return list && list->size() == 1 ? &list->Item(0) : nullptr;
}

// The value of a property whose values the parser keeps in a form that the
// Typed OM does not show, or null.
CSSStyleValue* CreateForProperty(CssPropertyId property,
                                 const CssValue& value) {
  const auto single = [property](const CssValue* single_value) {
    return single_value ? CreateFromSingleValue(property, *single_value)
                        : nullptr;
  };
  const bool is_identifier = IsA<CssIdentifierValue>(value);
  switch (property) {
    case CssPropertyId::kBorderBottomLeftRadius:
    case CssPropertyId::kBorderBottomRightRadius:
    case CssPropertyId::kBorderTopLeftRadius:
    case CssPropertyId::kBorderTopRightRadius:
    case CssPropertyId::kBorderEndEndRadius:
    case CssPropertyId::kBorderEndStartRadius:
    case CssPropertyId::kBorderStartEndRadius:
    case CssPropertyId::kBorderStartStartRadius: {
      // Always a pair, of which two equal ones are one value.
      const auto* const pair = DynamicTo<CssValuePair>(&value);
      return pair && pair->First() == pair->Second() &&
                     !pair->KeepIdenticalValues()
                 ? single(&pair->First())
                 : nullptr;
    }
    case CssPropertyId::kBackgroundSize:
    case CssPropertyId::kMaskSize: {
      // One value is a pair with auto.
      const auto* const pair = DynamicTo<CssValuePair>(&value);
      return pair && IsKeyword(pair->Second(), CssValueId::kAuto)
                 ? single(&pair->First())
                 : nullptr;
    }
    case CssPropertyId::kAccentColor:
    case CssPropertyId::kCaretColor:
      if (IsKeyword(value, CssValueId::kAuto)) {
        return single(&value);
      }
      [[fallthrough]];
    case CssPropertyId::kBackgroundColor:
    case CssPropertyId::kBorderBottomColor:
    case CssPropertyId::kBorderLeftColor:
    case CssPropertyId::kBorderRightColor:
    case CssPropertyId::kBorderTopColor:
    case CssPropertyId::kColor:
    case CssPropertyId::kColumnRuleColor:
    case CssPropertyId::kFloodColor:
    case CssPropertyId::kLightingColor:
    case CssPropertyId::kOutlineColor:
    case CssPropertyId::kStopColor:
    case CssPropertyId::kTextDecorationColor:
    case CssPropertyId::kTextEmphasisColor:
      // No other color is a value of its own.
      return IsKeyword(value, CssValueId::kCurrentcolor)
                 ? single(&value)
                 : bindings::MakeGarbageCollected<CSSUnsupportedStyleValue>(
                       CssPropertyName(property), value.CssText());
    case CssPropertyId::kClipPath:
    case CssPropertyId::kContain:
    case CssPropertyId::kContainerType:
    case CssPropertyId::kContainerName:
    case CssPropertyId::kTextDecorationLine:
    case CssPropertyId::kTextTransform:
      return single(is_identifier ? &value : OnlyItem(value));
    case CssPropertyId::kFontVariantEastAsian:
    case CssPropertyId::kFontVariantLigatures:
    case CssPropertyId::kFontVariantNumeric:
    case CssPropertyId::kAlignItems:
      return single(IsA<CssValueList>(value) ? OnlyItem(value) : &value);
    case CssPropertyId::kTextIndent:
      return single(is_identifier || IsA<CssPrimitiveValue>(value)
                        ? &value
                        : OnlyItem(value));
    case CssPropertyId::kGridAutoFlow:
    case CssPropertyId::kOffsetRotate:
    case CssPropertyId::kTransitionProperty:
    case CssPropertyId::kTouchAction:
      return single(OnlyItem(value));
    case CssPropertyId::kWillChange: {
      // Only auto, which may be in a list.
      if (is_identifier) {
        return single(&value);
      }
      const CssValue* const item = OnlyItem(value);
      return item && IsKeyword(*item, CssValueId::kAuto) ? single(item)
                                                         : nullptr;
    }
    case CssPropertyId::kTransform:
      return CSSTransformValue::FromCssValue(value);
    case CssPropertyId::kOffsetAnchor:
    case CssPropertyId::kOffsetPosition:
      if (is_identifier) {
        return single(&value);
      }
      [[fallthrough]];
    case CssPropertyId::kObjectPosition:
    case CssPropertyId::kPerspectiveOrigin:
    case CssPropertyId::kTransformOrigin:
      return CSSPositionValue::FromCssValue(value);
    default:
      return nullptr;
  }
}

// The value that `value` is in the property, or null if the Typed OM has none.
CSSStyleValue* CreateWithProperty(const CssPropertyName& name,
                                  const CssValue& value) {
  if (value.type() == CssValue::Type::kPendingSubstitution) {
    return nullptr;
  }
  if (CSSStyleValue* const style_value = CreateWithoutProperty(value)) {
    return style_value;
  }
  if (!name.IsCustomProperty() && TypedOmTypesOf(name.id()).empty()) {
    return bindings::MakeGarbageCollected<CSSUnsupportedStyleValue>(
        name, value.CssText());
  }
  if (CSSStyleValue* const style_value = CreateForProperty(name.id(), value)) {
    return style_value;
  }
  return CreateFromSingleValue(name.id(), value);
}

CSSStyleValue* CreateUnsupported(const CssPropertyName& name,
                                 const CssValue& value) {
  return bindings::MakeGarbageCollected<CSSUnsupportedStyleValue>(
      name, value.CssText());
}

}  // namespace

CSSStyleValue* StyleValueFromCssValue(const CssPropertyName& name,
                                      const CssValue& css_value) {
  CSSStyleValue* const style_value = CreateWithProperty(name, css_value);
  return style_value ? style_value : CreateUnsupported(name, css_value);
}

void AppendStyleValuesFromCssValue(const CssPropertyName& name,
                                   const CssValue& css_value,
                                   CSSStyleValueVector& result) {
  if (CSSStyleValue* const style_value = CreateWithProperty(name, css_value)) {
    result.push_back(style_value);
    return;
  }
  const auto* const list = DynamicTo<CssValueList>(&css_value);
  // A custom property's value is a list where its syntax says so. One
  // transform function is a list of its arguments, and no list of values:
  // https://github.com/w3c/css-houdini-drafts/issues/290
  if (!list || (name.IsCustomProperty()
                    ? !!CSSTransformComponent::FromCssValue(css_value)
                    : !CssProperty::Get(name.id()).IsRepeated())) {
    result.push_back(CreateUnsupported(name, css_value));
    return;
  }
  CSSStyleValueVector items;
  for (const scoped_refptr<const CssValue>& item : *list) {
    CSSStyleValue* const style_value = CreateWithProperty(name, *item);
    if (!style_value) {
      result.push_back(CreateUnsupported(name, css_value));
      return;
    }
    items.push_back(style_value);
  }
  for (size_t i = 0; i < items.size(); ++i) {
    result.push_back(items[i]);
  }
}

scoped_refptr<const CssParserContext> ParserContextOf(
    const ExecutionContext& context) {
  CssParserContext::Options options(
      bindings::PerIsolateData::From(v8::Isolate::GetCurrent())->features());
  options.base_url = GURL(context.Url());
  options.referrer = base::MakeRefCounted<CssReferrer>(
      options.base_url.GetAsReferrer().spec(), context.GetReferrerPolicy());
  options.is_html_document = true;
  options.is_secure_context = context.IsSecureContext();
  return base::MakeRefCounted<CssParserContext>(std::move(options));
}

bool AppendStyleValuesFromString(const CssPropertyName& name,
                                 std::u16string_view css_text,
                                 const CssParserContext& context,
                                 CSSStyleValueVector& result) {
  CssTokenStream stream(css_text);
  stream.EnsureLookAhead();
  const CssTokenStream::State start = stream.Save();
  std::vector<CssPropertyValue> properties;
  if (!name.IsCustomProperty() &&
      CssPropertyParser::ParseValue(
          name.id(), /*allow_important_annotation=*/false, stream, context,
          properties, CssDeclarationHolder::kStyle)) {
    if (properties.size() != 1) {
      // A shorthand has no value but its text.
      result.push_back(bindings::MakeGarbageCollected<CSSUnsupportedStyleValue>(
          name, std::u16string(css_text)));
      return true;
    }
    CSSStyleValueVector values;
    AppendStyleValuesFromCssValue(properties[0].name(), properties[0].Value(),
                                  values);
    for (size_t i = 0; i < values.size(); ++i) {
      const auto* const unsupported =
          CSSUnsupportedStyleValue::From(*values[i]);
      // The only one keeps the text that it was made from.
      result.push_back(values.size() == 1 && unsupported
                           ? unsupported->WithCssText(std::u16string(css_text))
                           : values[i]);
    }
    return true;
  }
  stream.Restore(start);
  bool important = false;
  const scoped_refptr<const CssVariableData> data =
      CssVariableParser::ConsumeUnparsedDeclaration(stream, {}, important,
                                                    context);
  if (!data) {
    return false;
  }
  if ((data->OriginalText().empty() || !name.IsCustomProperty()) &&
      !data->NeedsVariableResolution()) {
    return false;
  }
  result.push_back(CSSUnparsedValue::FromCssVariableData(*data));
  return true;
}

std::vector<CSSStyleValue*> ValuesForScript(const CSSStyleValueVector& values) {
  v8::Isolate* const isolate = v8::Isolate::GetCurrent();
  std::vector<CSSStyleValue*> result;
  for (size_t i = 0; i < values.size(); ++i) {
    bindings::ToV8(isolate, values[i]);
    result.push_back(values[i]);
  }
  return result;
}

}  // namespace mitto
