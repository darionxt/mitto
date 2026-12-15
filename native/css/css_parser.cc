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
#include <vector>

#include "base/check.h"
#include "base/strings/strcat.h"
#include "mitto/css/css_color_function_parser.h"
#include "mitto/css/css_parser_fast_paths.h"
#include "mitto/css/css_parser_impl.h"
#include "mitto/css/css_parser_mode.h"
#include "mitto/css/css_property_parser.h"
#include "mitto/css/css_property_value.h"
#include "mitto/css/css_supports_parser.h"
#include "mitto/css/css_token.h"
#include "mitto/css/css_token_stream.h"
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

// css_parsing_utils::ConsumeColor() of an absolute color, for the color
// property in strict mode: a hex color or a color function that resolves
// when it is parsed. Its keywords, color-mix(), contrast-color(), alpha() and
// light-dark() give values that are not a CSSColor, so none here.
std::optional<Color> ConsumeAbsoluteColor(CssTokenStream& stream) {
  const CssToken& token = stream.Peek();
  // ParseHexColor().
  if (token.type == CssTokenType::kHash) {
    Color result;
    if (!Color::ParseHexColor(token.value, result)) {
      return std::nullopt;
    }
    stream.ConsumeIncludingWhitespace();
    return result;
  }

  // Parses the color inputs rgb(), rgba(), hsl(), hsla(), hwb(), lab(),
  // oklab(), lch(), oklch() and color(). https://www.w3.org/TR/css-color-4/
  ColorFunctionParser parser;
  return parser.ConsumeFunctionalSyntaxColor(stream);
}

}  // namespace

// Blink first tries the fast paths that give the values of some longhands
// without all of this, and the same ones.
MutableCssPropertyValueSet::SetResult ParseCssValue(
    MutableCssPropertyValueSet& declaration,
    CssPropertyId unresolved_property,
    std::u16string_view string,
    bool important,
    const CssParserContext& context) {
  if (string.empty()) {
    return MutableCssPropertyValueSet::SetResult::kParseError;
  }
  CssParserImpl parser(context.WithMode(declaration.mode()));
  CssTokenStream stream(string);
  parser.ConsumeDeclarationValue(
      stream, unresolved_property, /*is_in_declaration_list=*/false,
      CssDeclarationHolderForMode(declaration.mode()));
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

scoped_refptr<const CssPropertyValueSet> ParseInlineStyleDeclaration(
    std::u16string_view string,
    const CssParserContext& context) {
  CssParserImpl parser(&context);
  CssTokenStream stream(string);
  parser.ConsumeBlockContents(stream, CssDeclarationHolder::kStyle);
  return parser.TakePropertyValueSet();
}

bool ParseCssDeclarationList(MutableCssPropertyValueSet& declaration,
                             std::u16string_view string,
                             const CssParserContext& context) {
  CssParserImpl parser(&context);
  CssTokenStream stream(string);
  parser.ConsumeBlockContents(stream,
                              CssDeclarationHolderForMode(declaration.mode()));
  if (parser.ParsedProperties().empty()) {
    return false;
  }
  declaration.AddParsedProperties(parser.TakeFilteredProperties());
  return true;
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

bool ParseColor(Color& color, std::u16string_view string) {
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

  if (FastPathParseColor(string, color)) {
    return true;
  }

  // ParseSingleValue() of the color property: the value with whitespace
  // around it, and nothing else.
  CssTokenStream stream(string);
  stream.ConsumeWhitespace();
  const std::optional<Color> parsed = ConsumeAbsoluteColor(stream);
  if (!parsed) {
    return false;
  }
  stream.ConsumeWhitespace();
  if (!stream.AtEnd()) {
    return false;
  }
  color = *parsed;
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
