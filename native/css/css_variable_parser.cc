// Copyright 2015 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/css/css_variable_parser.h"

#include <stddef.h>

#include <algorithm>
#include <optional>
#include <utility>

#include "base/check.h"
#include "mitto/css/css_attr_type.h"
#include "mitto/css/css_if_parser.h"
#include "mitto/css/css_parser_idioms.h"
#include "mitto/css/css_parsing_utils.h"
#include "mitto/css/css_property_parser.h"
#include "mitto/css/css_value_id.h"

namespace mitto {

namespace {

using Feature = CssVariableData::Feature;
using Features = CssVariableData::Features;

// See below.
bool ConsumeUnparsedValue(CssTokenStream& stream,
                          bool restricted_value,
                          CssTokenType stop_type,
                          Features& features,
                          const CssParserContext& context);

// The rest of a function that ends with ", <declaration-value>?", from its
// comma, which is the next token.
bool ConsumeCommaAndFallback(CssTokenStream& stream,
                             Features& features,
                             const CssParserContext& context) {
  if (stream.Peek().type != CssTokenType::kComma) {
    return false;
  }
  stream.Consume();
  return ConsumeUnparsedValue(stream, /*restricted_value=*/false,
                              CssTokenType::kEndOfFile, features, context) &&
         stream.AtEnd();
}

// var( <custom-property-name> , <declaration-value>? ), and inherit() alike.
bool ConsumeVariableReference(CssTokenStream& stream,
                              Features& features,
                              const CssParserContext& context) {
  CssTokenStream::BlockGuard guard(stream);
  stream.ConsumeWhitespace();
  if (!CssVariableParser::IsValidVariableName(stream.Peek())) {
    return false;
  }
  stream.ConsumeIncludingWhitespace();
  return stream.AtEnd() || ConsumeCommaAndFallback(stream, features, context);
}

// env( <custom-ident> <integer [0,∞]>* , <declaration-value>? )
bool ConsumeEnvVariableReference(CssTokenStream& stream,
                                 Features& features,
                                 const CssParserContext& context) {
  CssTokenStream::BlockGuard guard(stream);
  stream.ConsumeWhitespace();
  if (stream.Peek().type != CssTokenType::kIdent) {
    return false;
  }
  stream.ConsumeIncludingWhitespace();
  if (context.features().IsEnabled(
          bindings::RuntimeFeature::kViewportSegments)) {
    while (stream.Peek().type == CssTokenType::kNumber) {
      const CssToken index = stream.ConsumeIncludingWhitespace();
      if (index.numeric_value_type != CssNumericValueType::kInteger ||
          index.numeric_value < 0) {
        return false;
      }
    }
  }
  return stream.AtEnd() || ConsumeCommaAndFallback(stream, features, context);
}

// attr( <declaration-value> , <declaration-value>? ), which is all that is
// checked with CSSArgumentGrammar:
// https://drafts.csswg.org/css-values-5/#attr-notation
bool ConsumeCommonArgumentGrammar(CssTokenStream& stream,
                                  Features& features,
                                  const CssParserContext& context) {
  CssTokenStream::BlockGuard guard(stream);
  stream.ConsumeWhitespace();
  const size_t start = stream.Offset();
  // ConsumeUnparsedValue() takes an empty value, which is an error here.
  if (!ConsumeUnparsedValue(stream, /*restricted_value=*/false,
                            CssTokenType::kComma, features, context) ||
      stream.Offset() == start) {
    return false;
  }
  return stream.AtEnd() || ConsumeCommaAndFallback(stream, features, context);
}

// attr( <attr-name> <attr-type>? , <declaration-value>? )
bool ConsumeAttributeReference(CssTokenStream& stream,
                               Features& features,
                               const CssParserContext& context) {
  CssTokenStream::BlockGuard guard(stream);
  stream.ConsumeWhitespace();
  if (stream.Peek().type != CssTokenType::kIdent) {
    return false;
  }
  stream.ConsumeIncludingWhitespace();
  if (stream.AtEnd()) {
    return true;
  }
  const std::optional<CssAttrType> type =
      CssAttrType::Consume(stream, context.features());
  if (stream.AtEnd() && type) {
    return true;
  }
  return ConsumeCommaAndFallback(stream, features, context);
}

// if( [ <if-condition> : <declaration-value>? ; ]+ ), where the last semicolon
// may be left out: https://drafts.csswg.org/css-values-5/#if-notation
bool ConsumeIf(CssTokenStream& stream,
               Features& features,
               const CssParserContext& context) {
  CssTokenStream::BlockGuard guard(stream);
  stream.ConsumeWhitespace();
  while (ConsumeIfCondition(stream, context)) {
    if (stream.Peek().type != CssTokenType::kColon) {
      return false;
    }
    stream.ConsumeIncludingWhitespace();
    if (!ConsumeUnparsedValue(stream, /*restricted_value=*/false,
                              CssTokenType::kEndOfFile, features, context)) {
      return false;
    }
    if (stream.AtEnd()) {
      return true;
    }
    if (stream.Peek().type != CssTokenType::kSemicolon) {
      return false;
    }
    stream.ConsumeIncludingWhitespace();
    if (stream.AtEnd()) {
      return true;
    }
  }
  return false;
}

// -internal-auto-base( <declaration-value> , <declaration-value> ), which the
// user agent style sheets use for a control with and without its own look.
bool ConsumeInternalAutoBase(CssTokenStream& stream,
                             Features& features,
                             const CssParserContext& context) {
  CssTokenStream::BlockGuard guard(stream);
  stream.ConsumeWhitespace();
  if (!ConsumeUnparsedValue(stream, /*restricted_value=*/false,
                            CssTokenType::kComma, features, context) ||
      stream.Peek().type != CssTokenType::kComma) {
    return false;
  }
  stream.ConsumeIncludingWhitespace();
  return ConsumeUnparsedValue(stream, /*restricted_value=*/false,
                              CssTokenType::kComma, features, context) &&
         stream.AtEnd();
}

// One argument of an author's function, which has no comma or {} block outside
// any other block unless such a block is all of it:
// https://drafts.csswg.org/css-values-5/#component-function-commas
bool ConsumeCustomFunctionArgument(CssTokenStream& stream,
                                   Features& features,
                                   const CssParserContext& context) {
  if (stream.Peek().type == CssTokenType::kLeftBrace) {
    CssTokenStream::BlockGuard guard(stream);
    stream.ConsumeWhitespace();
    // An empty value is an error.
    return !stream.AtEnd() &&
           ConsumeUnparsedValue(stream, /*restricted_value=*/false,
                                CssTokenType::kEndOfFile, features, context) &&
           stream.AtEnd();
  }
  // What looks like a custom property's declaration is reserved for arguments
  // with names: https://github.com/w3c/csswg-drafts/issues/11749
  return !CssVariableParser::StartsCustomPropertyDeclaration(stream) &&
         ConsumeUnparsedValue(stream, /*restricted_value=*/true,
                              CssTokenType::kComma, features, context);
}

// --name( <declaration-value># )
bool ConsumeCustomFunction(CssTokenStream& stream,
                           Features& features,
                           const CssParserContext& context) {
  CssTokenStream::BlockGuard guard(stream);
  stream.ConsumeWhitespace();
  while (!stream.AtEnd()) {
    if (!ConsumeCustomFunctionArgument(stream, features, context)) {
      return false;
    }
    if (stream.Peek().type == CssTokenType::kComma) {
      stream.ConsumeIncludingWhitespace();
      // ConsumeUnparsedValue() takes an empty value, which is an error here.
      if (stream.AtEnd() || stream.Peek().type == CssTokenType::kComma) {
        return false;
      }
    } else if (!stream.AtEnd()) {
      // Something that no value holds, such as a "!".
      return false;
    }
  }
  return true;
}

// Consumes a function that stands for a value yet to come, if the next token,
// which starts a block, is one. Returns nullopt if not, and then whether the
// function follows its grammar.
std::optional<bool> ConsumeSubstitutionFunction(
    CssTokenStream& stream,
    Features& features,
    const CssParserContext& context) {
  const CssToken& token = stream.Peek();
  switch (token.FunctionId()) {
    case CssValueId::kInvalid:
      if (!css_parsing_utils::IsDashedFunctionName(token) ||
          !context.features().IsEnabled(
              bindings::RuntimeFeature::kCSSFunctions)) {
        return std::nullopt;
      }
      return ConsumeCustomFunction(stream, features, context);
    case CssValueId::kVar:
    case CssValueId::kInherit:
      return ConsumeVariableReference(stream, features, context);
    case CssValueId::kEnv:
      return ConsumeEnvVariableReference(stream, features, context);
    case CssValueId::kAttr:
      return context.features().IsEnabled(
                 bindings::RuntimeFeature::kCSSArgumentGrammar)
                 ? ConsumeCommonArgumentGrammar(stream, features, context)
                 : ConsumeAttributeReference(stream, features, context);
    case CssValueId::kInternalAutoBase:
      if (!IsUaSheetBehavior(context.mode())) {
        return std::nullopt;
      }
      return ConsumeInternalAutoBase(stream, features, context);
    case CssValueId::kIf:
      return ConsumeIf(stream, features, context);
    default:
      return std::nullopt;
  }
}

// Consumes a <declaration-value>, up to the end of the stream, a `stop_type`,
// a semicolon or a "!" outside any block, and checks that each reference in it
// follows its grammar. Returns false for an error, such as a stray ")". Takes
// an empty value.
//
// `restricted_value` is as in CssVariableParser::Options: a {} block is an
// error in `foo {}` and `{} foo`, but not in `{ foo }` or `foo [{}]`.
bool ConsumeUnparsedValue(CssTokenStream& stream,
                          bool restricted_value,
                          CssTokenType stop_type,
                          Features& features,
                          const CssParserContext& context) {
  size_t block_stack_size = 0;
  size_t top_level_component_values = 0;
  bool has_top_level_brace = false;
  bool error = false;

  while (true) {
    const CssToken& token = stream.Peek();
    if (token.type == CssTokenType::kEndOfFile) {
      break;
    }
    features.PutAll(CssVariableData::ExtractFeatures(token));
    const bool at_top_level = block_stack_size == 0;

    if (token.block_type == CssBlockType::kBlockStart) {
      if (token.FunctionId() == CssValueId::kInherit &&
          !context.features().IsEnabled(
              bindings::RuntimeFeature::kCSSInheritFunction)) {
        return false;
      }
      if (const std::optional<bool> consumed =
              ConsumeSubstitutionFunction(stream, features, context)) {
        error = error || !*consumed;
        features.Put(Feature::kReferences);
        continue;
      }
      ++block_stack_size;
    } else if (token.block_type == CssBlockType::kBlockEnd) {
      if (at_top_level) {
        break;
      }
      --block_stack_size;
    } else if (token.type == stop_type && at_top_level) {
      return !error;
    } else {
      switch (token.type) {
        case CssTokenType::kDelimiter:
          if (token.delimiter == '!' && at_top_level) {
            return !error;
          }
          break;
        case CssTokenType::kRightParenthesis:
        case CssTokenType::kRightBrace:
        case CssTokenType::kRightBracket:
        case CssTokenType::kBadString:
        case CssTokenType::kBadUrl:
          error = true;
          break;
        case CssTokenType::kSemicolon:
          if (at_top_level) {
            return !error;
          }
          break;
        default:
          break;
      }
    }

    // Within a block the rest of it has to go first, so that the caller finds
    // the stream in the block that it was in.
    if (error && at_top_level) {
      return false;
    }

    if (restricted_value && at_top_level) {
      ++top_level_component_values;
      if (token.type == CssTokenType::kLeftBrace) {
        has_top_level_brace = true;
      }
      if (has_top_level_brace && top_level_component_values > 1) {
        return false;
      }
    }

    stream.ConsumeRaw();
  }
  return !error;
}

// The text up to a token of one of `types` outside any block, or to the end of
// the block that the stream is in.
template <CssTokenType... types>
std::u16string_view ConsumeTextUntil(CssTokenStream& stream) {
  stream.EnsureLookAhead();
  const size_t start = stream.LookAheadOffset();
  stream.SkipUntilPeekedTypeIs<types...>();
  return stream.StringRangeAt(start, stream.LookAheadOffset() - start);
}

}  // namespace

// static
scoped_refptr<const CssVariableData>
CssVariableParser::ConsumeUnparsedDeclaration(CssTokenStream& stream,
                                              const Options& options,
                                              bool& important,
                                              const CssParserContext& context) {
  stream.ConsumeWhitespace();
  stream.EnsureLookAhead();
  const size_t start = stream.LookAheadOffset();

  Features features;
  if (!ConsumeUnparsedValue(stream, options.restricted_value,
                            options.comma_ends_declaration
                                ? CssTokenType::kComma
                                : CssTokenType::kEndOfFile,
                            features, context)) {
    return nullptr;
  }
  if (options.must_contain_variable_reference &&
      !features.Has(Feature::kReferences)) {
    return nullptr;
  }
  stream.EnsureLookAhead();
  const size_t end = stream.LookAheadOffset();

  important = css_parsing_utils::MaybeConsumeImportant(
      stream, options.allow_important_annotation);
  if (!stream.AtEnd() && !(options.comma_ends_declaration &&
                           stream.Peek().type == CssTokenType::kComma)) {
    return nullptr;
  }

  const std::u16string_view text = stream.StringRangeAt(start, end - start);
  if (text.size() > CssVariableData::kMaxVariableLength) {
    return nullptr;
  }
  if (features.Has(Feature::kUrls)) {
    context.DidNameImage();
  }
  return base::MakeRefCounted<CssVariableData>(
      StripTrailingWhitespaceAndComments(text), options.is_animation_tainted,
      /*is_attr_tainted=*/false, features);
}

// static
scoped_refptr<const CssValue>
CssVariableParser::ParseDeclarationIncludingCssWide(
    CssTokenStream& stream,
    const CssParserContext& context) {
  stream.EnsureLookAhead();
  bool important = false;
  if (scoped_refptr<const CssValue> css_wide =
          CssPropertyParser::ConsumeCssWideKeyword(
              stream, context, /*allow_important_annotation=*/true,
              important)) {
    return css_wide;
  }
  scoped_refptr<const CssVariableData> data = ConsumeUnparsedDeclaration(
      stream, {.allow_important_annotation = true}, important, context);
  if (!data) {
    return nullptr;
  }
  return base::MakeRefCounted<CssUnparsedDeclarationValue>(std::move(data),
                                                           &context);
}

// static
scoped_refptr<const CssUnparsedDeclarationValue>
CssVariableParser::ParseDeclarationValue(std::u16string_view text,
                                         bool is_animation_tainted,
                                         const CssParserContext& context) {
  CssTokenStream stream(text);
  bool important = false;
  scoped_refptr<const CssVariableData> data = ConsumeUnparsedDeclaration(
      stream, {.is_animation_tainted = is_animation_tainted}, important,
      context);
  if (!data) {
    return nullptr;
  }
  return base::MakeRefCounted<CssUnparsedDeclarationValue>(std::move(data),
                                                           &context);
}

// static
scoped_refptr<const CssUnparsedDeclarationValue>
CssVariableParser::ParseUniversalSyntaxValue(std::u16string_view text,
                                             const CssParserContext& context,
                                             bool is_animation_tainted) {
  CssTokenStream stream(text);
  stream.EnsureLookAhead();
  bool important = false;
  if (CssPropertyParser::ConsumeCssWideKeyword(
          stream, context, /*allow_important_annotation=*/false, important)) {
    return nullptr;
  }
  return ParseDeclarationValue(text, is_animation_tainted, context);
}

// static
std::vector<std::u16string> CssVariableParser::ConsumeFunctionArguments(
    CssTokenStream& stream,
    size_t max_count) {
  std::vector<std::u16string> arguments;
  while (arguments.size() < max_count) {
    stream.ConsumeWhitespace();
    if (stream.AtEnd() ||
        (!arguments.empty() && stream.Peek().type != CssTokenType::kComma)) {
      break;
    }
    if (stream.Peek().type == CssTokenType::kComma) {
      stream.ConsumeIncludingWhitespace();
    }
    if (stream.Peek().type == CssTokenType::kLeftBrace) {
      const CssTokenStream::BlockGuard guard(stream);
      stream.ConsumeWhitespace();
      arguments.emplace_back(ConsumeTextUntil<>(stream));
    } else {
      arguments.emplace_back(ConsumeTextUntil<CssTokenType::kComma>(stream));
    }
  }
  return arguments;
}

// static
bool CssVariableParser::IsValidVariableName(const CssToken& token) {
  return token.type == CssTokenType::kIdent && IsValidVariableName(token.value);
}

// static
bool CssVariableParser::IsValidVariableName(std::u16string_view name) {
  return name.size() >= 3 && name.starts_with(u"--");
}

// static
bool CssVariableParser::StartsCustomPropertyDeclaration(
    CssTokenStream& stream) {
  if (!IsValidVariableName(stream.Peek())) {
    return false;
  }
  const CssTokenStream::State state = stream.Save();
  stream.ConsumeIncludingWhitespace();
  const bool result = stream.Peek().type == CssTokenType::kColon;
  stream.Restore(state);
  return result;
}

// static
std::u16string_view CssVariableParser::StripTrailingWhitespaceAndComments(
    std::u16string_view text) {
  // Blink takes this way for a string of 8 bits a character, and then strips
  // an escaped space at the end too, unlike in the way below. It goes by how it
  // holds the whole input, and this by the value's own characters.
  if (std::ranges::none_of(text,
                           [](char16_t c) { return c == '/' || c > 0xFF; })) {
    while (!text.empty() && IsHtmlSpace(text.back())) {
      text.remove_suffix(1);
    }
    return text;
  }

  // A comment or string may have no end, so only a scan from the start tells
  // what is in one.
  enum class State { kDefault, kInSingleQuote, kInDoubleQuote, kInComment };
  State state = State::kDefault;
  size_t length = 0;
  for (size_t i = 0; i < text.size(); ++i) {
    const char16_t c = text[i];
    const bool has_next = i + 1 < text.size();
    if (state == State::kInComment) {
      if (c == '*' && has_next && text[i + 1] == '/') {
        ++i;
        state = State::kDefault;
      }
      continue;
    }
    if (state == State::kDefault && IsHtmlSpace(c)) {
      continue;
    }
    if (c == '\\' && has_next) {
      ++i;
      if (state == State::kDefault) {
        length = i + 1;
      }
      continue;
    }
    if (state == State::kDefault && c == '/' && has_next &&
        text[i + 1] == '*') {
      ++i;
      state = State::kInComment;
      continue;
    }
    length = i + 1;
    if (state == State::kDefault) {
      if (c == '\'') {
        state = State::kInSingleQuote;
      } else if (c == '"') {
        state = State::kInDoubleQuote;
      }
    } else if ((state == State::kInSingleQuote && c == '\'') ||
               (state == State::kInDoubleQuote && c == '"')) {
      state = State::kDefault;
    }
  }
  return text.substr(0, length);
}

}  // namespace mitto
