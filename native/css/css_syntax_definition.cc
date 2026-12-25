// Copyright 2016 The Chromium Authors
// Copyright 2018 The Chromium Authors
// Copyright 2026 The Chromium Authors
// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/css/css_syntax_definition.h"

#include <algorithm>
#include <array>
#include <string_view>
#include <utility>

#include "base/check.h"
#include "base/notreached.h"
#include "base/strings/utf_string_conversions.h"
#include "mitto/css/css_color_parsing.h"
#include "mitto/css/css_color_values.h"
#include "mitto/css/css_custom_ident_value.h"
#include "mitto/css/css_image_parsing.h"
#include "mitto/css/css_math_expression.h"
#include "mitto/css/css_parser_idioms.h"
#include "mitto/css/css_parser_mode.h"
#include "mitto/css/css_parsing_utils.h"
#include "mitto/css/css_serialization.h"
#include "mitto/css/css_token.h"
#include "mitto/css/css_tokenizer_input_stream.h"
#include "mitto/css/css_transform_parsing.h"
#include "mitto/css/css_unparsed_declaration_value.h"
#include "mitto/css/css_uri_value.h"
#include "mitto/css/css_value_list.h"
#include "mitto/css/css_variable_parser.h"

namespace mitto {

using css_parsing_utils::AtDelimiter;
using css_parsing_utils::ConsumeCommaIncludingWhitespace;
using css_parsing_utils::ConsumeIfDelimiter;

namespace {

// `image` with every url() that it can compute to as an image's.
scoped_refptr<const CssValue> AsRegisteredImage(
    scoped_refptr<const CssValue> image) {
  if (const auto* const url = DynamicTo<CssUriValue>(image)) {
    return base::MakeRefCounted<CssUriValue>(url->UrlData(),
                                             /*is_registered_image=*/true);
  }
  if (const auto* const pair = DynamicTo<CssLightDarkValuePair>(image)) {
    return base::MakeRefCounted<CssLightDarkValuePair>(
        AsRegisteredImage(&pair->Light()), AsRegisteredImage(&pair->Dark()));
  }
  return image;
}

struct TypeName {
  std::string_view name;
  CssSyntaxType type;
};

// The types that a name in "<" and ">" stands for.
constexpr auto kTypeNames = std::to_array<TypeName>({
    {"angle", CssSyntaxType::kAngle},
    {"color", CssSyntaxType::kColor},
    {"custom-ident", CssSyntaxType::kCustomIdent},
    {"image", CssSyntaxType::kImage},
    {"integer", CssSyntaxType::kInteger},
    {"length", CssSyntaxType::kLength},
    {"length-percentage", CssSyntaxType::kLengthPercentage},
    {"number", CssSyntaxType::kNumber},
    {"percentage", CssSyntaxType::kPercentage},
    {"resolution", CssSyntaxType::kResolution},
    {"string", CssSyntaxType::kString},
    {"time", CssSyntaxType::kTime},
    {"transform-function", CssSyntaxType::kTransformFunction},
    {"transform-list", CssSyntaxType::kTransformList},
    {"url", CssSyntaxType::kUrl},
});

CssSyntaxRepeat ConsumeSyntaxMultiplier(CssTokenStream& stream) {
  if (ConsumeIfDelimiter(stream, '#')) {
    return CssSyntaxRepeat::kCommaSeparated;
  }
  if (ConsumeIfDelimiter(stream, '+')) {
    return CssSyntaxRepeat::kSpaceSeparated;
  }
  return CssSyntaxRepeat::kNone;
}

// The names match in their own case alone, as in Blink.
std::optional<CssSyntaxType> TypeFromName(std::u16string_view name) {
  const auto found =
      std::ranges::find_if(kTypeNames, [&](const TypeName& type_name) {
        return std::ranges::equal(name, type_name.name);
      });
  return found != kTypeNames.end() ? std::optional(found->type) : std::nullopt;
}

std::optional<CssSyntaxType> ConsumeTypeName(CssTokenStream& stream) {
  const CssToken& token = stream.Peek();
  if (token.type != CssTokenType::kIdent) {
    return std::nullopt;
  }
  const std::optional<CssSyntaxType> type = TypeFromName(token.value);
  if (type) {
    stream.Consume();
  }
  return type;
}

// A component without its multiplier. It may leave the stream anywhere where
// it returns nullopt.
std::optional<CssSyntaxComponent> ConsumeSyntaxSingleComponent(
    CssTokenStream& stream,
    const bindings::RuntimeFeatureSet& features) {
  if (AtDelimiter(stream.Peek(), '<')) {
    stream.Consume();
    const std::optional<CssSyntaxType> type = ConsumeTypeName(stream);
    if (!type || !AtDelimiter(stream.Peek(), '>')) {
      return std::nullopt;
    }
    stream.Consume();
    return CssSyntaxComponent{.type = *type};
  }
  const CssToken& token = stream.Peek();
  if (token.type != CssTokenType::kIdent ||
      css_parsing_utils::IsCssWideKeyword(token.value, features) ||
      css_parsing_utils::IsDefaultKeyword(token.value)) {
    return std::nullopt;
  }
  return CssSyntaxComponent{
      .type = CssSyntaxType::kIdent,
      .ident = std::u16string(stream.Consume().value),
  };
}

std::optional<CssSyntaxComponent> ConsumeSyntaxComponent(
    CssTokenStream& stream,
    const bindings::RuntimeFeatureSet& features) {
  std::optional<CssSyntaxComponent> component =
      ConsumeSyntaxSingleComponent(stream, features);
  if (!component) {
    return std::nullopt;
  }
  component->repeat = ConsumeSyntaxMultiplier(stream);
  stream.ConsumeWhitespace();
  // A <transform-list> takes no multiplier.
  if (component->type == CssSyntaxType::kTransformList &&
      component->repeat != CssSyntaxRepeat::kNone) {
    return std::nullopt;
  }
  return component;
}

// The type of a syntax string whose "<" is consumed, with its ">".
std::optional<CssSyntaxType> ConsumeTypeName(CssTokenizerInputStream& input) {
  size_t length = 0;
  while (IsNameCodePoint(input.PeekWithoutReplacement(length))) {
    ++length;
  }
  if (input.PeekWithoutReplacement(length) != '>') {
    return std::nullopt;
  }
  const size_t start = input.Offset();
  input.Advance(length + 1);
  return TypeFromName(input.Range(start, length));
}

CssSyntaxRepeat ConsumeSyntaxMultiplier(CssTokenizerInputStream& input) {
  switch (input.NextInputChar()) {
    case '+':
      input.Advance();
      return CssSyntaxRepeat::kSpaceSeparated;
    case '#':
      input.Advance();
      return CssSyntaxRepeat::kCommaSeparated;
    default:
      return CssSyntaxRepeat::kNone;
  }
}

// A component of a syntax string, with its multiplier.
std::optional<CssSyntaxComponent> ConsumeSyntaxComponent(
    CssTokenizerInputStream& input,
    const bindings::RuntimeFeatureSet& features) {
  input.AdvanceUntilNonWhitespace();
  CssSyntaxComponent component;
  const char16_t first = input.NextInputChar();
  input.Advance();
  if (first == '<') {
    const std::optional<CssSyntaxType> type = ConsumeTypeName(input);
    if (!type) {
      return std::nullopt;
    }
    component.type = *type;
  } else if (!IsNameStartCodePoint(first) && first != '\\') {
    return std::nullopt;
  } else if (NextCssCharsAreIdentifier(first, input)) {
    input.PushBack();
    component.type = CssSyntaxType::kIdent;
    component.ident = ConsumeCssName(input);
    if (css_parsing_utils::IsCssWideKeyword(component.ident, features) ||
        css_parsing_utils::IsDefaultKeyword(component.ident)) {
      return std::nullopt;
    }
  }
  // Else it is a backslash that escapes nothing, which Blink's release build
  // takes as "*".
  if (component.type != CssSyntaxType::kTransformList) {
    component.repeat = ConsumeSyntaxMultiplier(input);
  }
  return component;
}

// One value of a component, without its multiplier.
scoped_refptr<const CssValue> ConsumeSingleType(
    const CssSyntaxComponent& component,
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  using enum CssSyntaxType;
  switch (component.type) {
    case kIdent:
      if (stream.Peek().type != CssTokenType::kIdent ||
          stream.Peek().value != component.ident) {
        return nullptr;
      }
      stream.ConsumeIncludingWhitespace();
      return base::MakeRefCounted<CssCustomIdentValue>(component.ident);
    // These three allow nothing of quirks mode, wherever they stand.
    case kLength:
      return css_parsing_utils::ConsumeLength(
          stream, *context.WithMode(CssParserMode::kHtmlStandardMode),
          local_context, CssValueRange::kAll);
    case kNumber:
      return css_parsing_utils::ConsumeNumber(stream, context, local_context,
                                              CssValueRange::kAll);
    case kPercentage:
      return css_parsing_utils::ConsumePercent(stream, context, local_context,
                                               CssValueRange::kAll);
    case kLengthPercentage:
      return css_parsing_utils::ConsumeLengthOrPercent(
          stream, *context.WithMode(CssParserMode::kHtmlStandardMode),
          local_context, CssValueRange::kAll);
    case kColor:
      return css_parsing_utils::ConsumeColor(
          stream, *context.WithMode(CssParserMode::kHtmlStandardMode),
          local_context);
    case kUrl: {
      scoped_refptr<const CssValue> url =
          css_parsing_utils::ConsumeUrl(stream, context);
      if (url) {
        // A var() may put it where an image goes.
        context.DidNameImage();
      }
      return url;
    }
    case kInteger:
      return css_parsing_utils::ConsumeInteger(stream, context, local_context);
    case kAngle:
      return css_parsing_utils::ConsumeAngle(stream, context, local_context);
    case kTime:
      return css_parsing_utils::ConsumeTime(stream, context, local_context,
                                            CssValueRange::kAll);
    case kResolution:
      return css_parsing_utils::ConsumeResolution(stream, context,
                                                  local_context);
    case kCustomIdent:
      return css_parsing_utils::ConsumeCustomIdent(stream, context,
                                                   local_context);
    case kString:
      return css_parsing_utils::ConsumeString(stream);
    case kImage:
      return AsRegisteredImage(
          css_parsing_utils::ConsumeImage(stream, context, local_context));
    case kTransformFunction:
      return css_parsing_utils::ConsumeTransformValue(stream, context,
                                                      local_context);
    case kTransformList:
      return css_parsing_utils::ConsumeTransformList(stream, context,
                                                     local_context);
    case kTokenStream:
      NOTREACHED();
  }
}

// What the whole stream is by one component.
scoped_refptr<const CssValue> ConsumeByComponent(
    const CssSyntaxComponent& component,
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  if (component.repeat == CssSyntaxRepeat::kNone) {
    scoped_refptr<const CssValue> value =
        ConsumeSingleType(component, stream, context, local_context);
    return stream.AtEnd() ? value : nullptr;
  }
  const bool has_commas = component.repeat == CssSyntaxRepeat::kCommaSeparated;
  CssValueList::Values values;
  do {
    scoped_refptr<const CssValue> value =
        ConsumeSingleType(component, stream, context, local_context);
    if (!value) {
      return nullptr;
    }
    values.push_back(std::move(value));
  } while (has_commas ? ConsumeCommaIncludingWhitespace(stream)
                      : !stream.AtEnd());
  if (!stream.AtEnd()) {
    return nullptr;
  }
  return base::MakeRefCounted<CssValueList>(
      has_commas ? CssValueList::Separator::kComma
                 : CssValueList::Separator::kSpace,
      std::move(values));
}

}  // namespace

std::u16string CssSyntaxComponent::ToString() const {
  std::u16string text;
  if (type == CssSyntaxType::kIdent) {
    SerializeIdentifier(ident, text);
  } else if (type == CssSyntaxType::kTokenStream) {
    text = u"*";
  } else {
    const auto found = std::ranges::find(kTypeNames, type, &TypeName::type);
    CHECK(found != kTypeNames.end());
    text = u"<" + base::ASCIIToUTF16(found->name) + u">";
  }
  switch (repeat) {
    case CssSyntaxRepeat::kNone:
      return text;
    case CssSyntaxRepeat::kSpaceSeparated:
      return text + u"+";
    case CssSyntaxRepeat::kCommaSeparated:
      return text + u"#";
  }
}

// static
std::optional<CssSyntaxDefinition> CssSyntaxDefinition::Consume(
    CssTokenStream& stream,
    const bindings::RuntimeFeatureSet& features) {
  if (ConsumeIfDelimiter(stream, '*')) {
    return CreateUniversal();
  }
  stream.EnsureLookAhead();
  const CssTokenStream::State savepoint = stream.Save();
  std::vector<CssSyntaxComponent> components;
  do {
    std::optional<CssSyntaxComponent> component =
        ConsumeSyntaxComponent(stream, features);
    if (!component) {
      stream.Restore(savepoint);
      return std::nullopt;
    }
    components.push_back(*std::move(component));
  } while (ConsumeIfDelimiter(stream, '|'));
  return CssSyntaxDefinition(std::move(components));
}

// static
std::optional<CssSyntaxDefinition> CssSyntaxDefinition::ConsumeComponent(
    CssTokenStream& stream,
    const bindings::RuntimeFeatureSet& features) {
  stream.EnsureLookAhead();
  const CssTokenStream::State savepoint = stream.Save();
  std::optional<CssSyntaxComponent> component =
      ConsumeSyntaxComponent(stream, features);
  if (!component) {
    stream.Restore(savepoint);
    return std::nullopt;
  }
  return CssSyntaxDefinition({*std::move(component)});
}

// static
std::optional<CssSyntaxDefinition> CssSyntaxDefinition::FromString(
    std::u16string_view string,
    const bindings::RuntimeFeatureSet& features) {
  CssTokenizerInputStream input(string);
  input.AdvanceUntilNonWhitespace();
  if (input.AtEnd()) {
    return std::nullopt;
  }
  if (input.NextInputChar() == '*') {
    input.Advance();
    input.AdvanceUntilNonWhitespace();
    return input.AtEnd() ? std::optional(CreateUniversal()) : std::nullopt;
  }
  std::vector<CssSyntaxComponent> components;
  while (true) {
    std::optional<CssSyntaxComponent> component =
        ConsumeSyntaxComponent(input, features);
    if (!component) {
      return std::nullopt;
    }
    components.push_back(std::move(*component));
    input.AdvanceUntilNonWhitespace();
    if (input.AtEnd()) {
      return CssSyntaxDefinition(std::move(components));
    }
    if (input.NextInputChar() != '|') {
      return std::nullopt;
    }
    input.Advance();
  }
}

// static
CssSyntaxDefinition CssSyntaxDefinition::CreateUniversal() {
  return CssSyntaxDefinition({CssSyntaxComponent()});
}

// static
CssSyntaxDefinition CssSyntaxDefinition::CreateNumeric() {
  return CssSyntaxDefinition({
      {.type = CssSyntaxType::kNumber},
      {.type = CssSyntaxType::kLength},
      {.type = CssSyntaxType::kPercentage},
      {.type = CssSyntaxType::kAngle},
      {.type = CssSyntaxType::kTime},
      {.type = CssSyntaxType::kResolution},
  });
}

CssSyntaxDefinition::CssSyntaxDefinition(
    std::vector<CssSyntaxComponent> components)
    : components_(std::move(components)) {
  DCHECK(!components_.empty());
}

CssSyntaxDefinition::CssSyntaxDefinition(const CssSyntaxDefinition&) = default;
CssSyntaxDefinition& CssSyntaxDefinition::operator=(
    const CssSyntaxDefinition&) = default;
CssSyntaxDefinition::CssSyntaxDefinition(CssSyntaxDefinition&&) = default;
CssSyntaxDefinition& CssSyntaxDefinition::operator=(CssSyntaxDefinition&&) =
    default;
CssSyntaxDefinition::~CssSyntaxDefinition() = default;

bool CssSyntaxDefinition::IsUniversal() const {
  return components_.size() == 1 &&
         components_.front().type == CssSyntaxType::kTokenStream;
}

bool CssSyntaxDefinition::ContainsUrlComponent() const {
  return std::ranges::contains(components_, CssSyntaxType::kUrl,
                               &CssSyntaxComponent::type);
}

scoped_refptr<const CssValue> CssSyntaxDefinition::Parse(
    std::u16string_view text,
    const CssParserContext& context,
    CssParserLocalContext& local_context) const {
  for (const CssSyntaxComponent& component : components_) {
    if (component.type == CssSyntaxType::kTokenStream) {
      return CssVariableParser::ParseUniversalSyntaxValue(
          text, context, /*is_animation_tainted=*/false);
    }
    CssTokenStream stream(text);
    stream.ConsumeWhitespace();
    if (scoped_refptr<const CssValue> value =
            ConsumeByComponent(component, stream, context, local_context)) {
      return value;
    }
  }
  return nullptr;
}

std::u16string CssSyntaxDefinition::ToString() const {
  std::u16string text;
  for (const CssSyntaxComponent& component : components_) {
    if (!text.empty()) {
      text += u" | ";
    }
    text += component.ToString();
  }
  return text;
}

}  // namespace mitto
