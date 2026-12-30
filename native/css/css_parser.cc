// Copyright 2014 The Chromium Authors
// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/css/parser/css_parser.cc
// Upstream: third_party/blink/renderer/core/css/properties/css_parsing_utils.cc

#include "mitto/css/css_parser.h"

#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "base/check.h"
#include "base/memory/ref_counted.h"
#include "base/strings/strcat.h"
#include "mitto/css/css_color_values.h"
#include "mitto/css/css_parser_fast_paths.h"
#include "mitto/css/css_parser_impl.h"
#include "mitto/css/css_parser_mode.h"
#include "mitto/css/css_property.h"
#include "mitto/css/css_property_parser.h"
#include "mitto/css/css_property_parsing.h"
#include "mitto/css/css_property_value.h"
#include "mitto/css/css_supports_parser.h"
#include "mitto/css/css_token.h"
#include "mitto/css/css_token_stream.h"
#include "mitto/css/css_value.h"
#include "mitto/css/css_variable_parser.h"
#include "mitto/css/style_color.h"

namespace mitto {

namespace {

// Adds what `parser` parsed, if it did.
MutableCssPropertyValueSet::SetResult AddParsedProperties(
    MutableCssPropertyValueSet& declaration,
    CssParserImpl& parser,
    bool important) {
  std::vector<CssPropertyValue>& properties = parser.ParsedProperties();
  if (properties.empty()) {
    return MutableCssPropertyValueSet::SetResult::kParseError;
  }
  if (important) {
    for (CssPropertyValue& property : properties) {
      property.SetImportant();
    }
  }
  return declaration.AddParsedProperties(properties);
}

}  // namespace

MutableCssPropertyValueSet::SetResult ParseCssValue(
    MutableCssPropertyValueSet& declaration,
    CssPropertyId unresolved_property,
    std::u16string_view string,
    bool important,
    const CssParserContext& context) {
  if (string.empty()) {
    return MutableCssPropertyValueSet::SetResult::kParseError;
  }
  const scoped_refptr<const CssParserContext> mode_context =
      context.WithMode(declaration.mode());
  // Where the fast path has no value, the parser below gives the one that
  // Blink's others do.
  const CssPropertyId resolved_property =
      ResolveCssPropertyId(unresolved_property);
  if (scoped_refptr<const CssValue> value =
          FastPathParseValue(resolved_property, string, *mode_context)) {
    return declaration.SetLonghandProperty(CssPropertyValue(
        CssPropertyName(resolved_property), std::move(value), important));
  }
  const CssDeclarationHolder holder =
      CssDeclarationHolderForMode(declaration.mode());
  if (holder != CssDeclarationHolder::kStyle &&
      FastPathTakesKeyword(resolved_property, string, context.features())) {
    CssTokenStream stream(string);
    if (scoped_refptr<const CssValue> value =
            CssPropertyParser::ParseSingleValue(unresolved_property, stream,
                                                *mode_context)) {
      if (MayLockDisplay(resolved_property, *value)) {
        mode_context->DidNameDisplayLock();
      }
      if (resolved_property == CssPropertyId::kScrollInitialTarget) {
        mode_context->DidNameScrollSnapping();
      }
      return declaration.SetLonghandProperty(CssPropertyValue(
          CssPropertyName(resolved_property), std::move(value), important));
    }
  }
  CssParserImpl parser(mode_context);
  CssTokenStream stream(string);
  parser.ConsumeDeclarationValue(stream, unresolved_property,
                                 /*is_in_declaration_list=*/false, holder);
  return AddParsedProperties(declaration, parser, important);
}

MutableCssPropertyValueSet::SetResult ParseCssValueForCustomProperty(
    MutableCssPropertyValueSet& declaration,
    std::u16string_view property_name,
    std::u16string_view value,
    bool important,
    const CssParserContext& context,
    bool is_animation_tainted) {
  DCHECK(CssVariableParser::IsValidVariableName(property_name));
  if (value.empty()) {
    return MutableCssPropertyValueSet::SetResult::kParseError;
  }
  CssParserImpl parser(context.WithMode(declaration.mode()));
  CssTokenStream stream(value);
  parser.ConsumeVariableValue(stream, property_name,
                              /*allow_important_annotation=*/false,
                              is_animation_tainted);
  return AddParsedProperties(declaration, parser, important);
}

scoped_refptr<const CssValue> ParseCssSingleValue(
    CssPropertyId unresolved_property,
    std::u16string_view string,
    const CssParserContext& context) {
  if (string.empty()) {
    return nullptr;
  }
  if (scoped_refptr<const CssValue> value = FastPathParseValue(
          ResolveCssPropertyId(unresolved_property), string, context)) {
    return value;
  }
  CssTokenStream stream(string);
  return CssPropertyParser::ParseSingleValue(unresolved_property, stream,
                                             context);
}

scoped_refptr<const CssPropertyValueSet> ParseInlineStyleDeclaration(
    std::u16string_view string,
    const CssParserContext& context) {
  CssParserImpl parser(&context);
  CssTokenStream stream(string);
  parser.ConsumeDeclarationList(stream, CssDeclarationHolder::kStyle);
  return parser.TakePropertyValueSet();
}

bool ParseCssSupportsCondition(std::u16string_view condition,
                               const CssParserContext& context) {
  // As if it stood in parentheses:
  // https://drafts.csswg.org/css-conditional-3/#dom-css-supports-conditiontext-conditiontext
  const std::u16string wrapped = base::StrCat({u"(", condition, u")"});
  CssTokenStream stream(wrapped);
  // Quirky values and colors are not supported:
  // https://quirks.spec.whatwg.org/#css
  CssParserImpl parser(context.WithMode(CssParserMode::kHtmlStandardMode));
  return CssSupportsParser::ConsumeSupportsCondition(stream, parser) ==
             CssSupportsParser::Result::kSupported &&
         stream.AtEnd();
}

bool ParseColor(Color& color,
                std::u16string_view string,
                const bindings::RuntimeFeatureSet& features) {
  if (string.empty()) {
    return false;
  }

  // The regular color parsers don't resolve named colors, so explicitly
  // handle these first.
  Color named_color;
  if (named_color.SetNamedColor(string)) {
    color = named_color;
    return true;
  }

  if (FastPathParseColor(string, features, CssParserMode::kHtmlStandardMode,
                         color)) {
    return true;
  }

  const auto context = base::MakeRefCounted<CssParserContext>(
      CssParserContext::Options(features));
  CssTokenStream stream(string);
  const scoped_refptr<const CssValue> value =
      CssPropertyParser::ParseSingleValue(CssPropertyId::kColor, stream,
                                          *context);
  const auto* css_color = DynamicTo<CssColor>(value);
  if (!css_color) {
    return false;
  }
  color = css_color->Value();
  return true;
}

bool ParseSystemColor(Color& color, std::u16string_view string) {
  const std::optional<Color> system_color = DefaultSystemColor(string);
  if (!system_color) {
    return false;
  }
  color = *system_color;
  return true;
}

}  // namespace mitto
