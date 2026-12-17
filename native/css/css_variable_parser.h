// Copyright 2015 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Parses values that stay text until style is computed: custom properties, and
// any value with var(), env(), attr(), if() or a call of an author's function
// in it.
//
// Upstream: third_party/blink/renderer/core/css/parser/css_variable_parser.h
// Upstream: third_party/blink/renderer/core/css/parser/css_variable_parser.cc

#ifndef MITTO_CSS_CSS_VARIABLE_PARSER_H_
#define MITTO_CSS_CSS_VARIABLE_PARSER_H_

#include <stddef.h>

#include <string>
#include <string_view>
#include <vector>

#include "base/memory/scoped_refptr.h"
#include "mitto/css/css_parser_context.h"
#include "mitto/css/css_token.h"
#include "mitto/css/css_token_stream.h"
#include "mitto/css/css_unparsed_declaration_value.h"
#include "mitto/css/css_value.h"
#include "mitto/css/css_variable_data.h"

namespace mitto {

class CssVariableParser {
 public:
  struct Options {
    bool allow_important_annotation = false;
    bool is_animation_tainted = false;
    // Whether a value without a reference is an error.
    bool must_contain_variable_reference = false;
    // Whether a {} block must be the whole value, as in every property but a
    // custom one: https://github.com/w3c/csswg-drafts/issues/9317
    bool restricted_value = false;
    // Whether a comma outside any block ends the value too.
    bool comma_ends_declaration = false;
  };

  // Consumes a declaration's value without taking it for any property's, and
  // returns its text without the whitespace and comments around it, and
  // without `!important`, which `important` gets. Returns null for what no
  // declaration may hold, such as a stray "}", and then leaves the stream
  // anywhere in the block it was in.
  static scoped_refptr<const CssVariableData> ConsumeUnparsedDeclaration(
      CssTokenStream& stream,
      const Options& options,
      bool& important,
      const CssParserContext& context);

  // A custom property's value that is no CSS-wide keyword, without
  // `!important`.
  static scoped_refptr<const CssUnparsedDeclarationValue> ParseDeclarationValue(
      std::u16string_view text,
      bool is_animation_tainted,
      const CssParserContext& context);
  // A custom property's value with any `!important` and what follows it left
  // out, or a CSS-wide keyword, as style(--a: inherit !important) takes it.
  static scoped_refptr<const CssValue> ParseDeclarationIncludingCssWide(
      CssTokenStream& stream,
      const CssParserContext& context);
  // The value of a custom property registered with the syntax "*".
  static scoped_refptr<const CssUnparsedDeclarationValue>
  ParseUniversalSyntaxValue(std::u16string_view text,
                            const CssParserContext& context,
                            bool is_animation_tainted);

  // The texts of the arguments of a --name() that parsed, as many as the
  // function takes at most, without the {} around one.
  // https://drafts.csswg.org/css-values-5/#component-function-commas
  static std::vector<std::u16string> ConsumeFunctionArguments(
      CssTokenStream& stream,
      size_t max_count);

  // Whether the name or ident is a custom property's, such as "--a".
  static bool IsValidVariableName(const CssToken& token);
  static bool IsValidVariableName(std::u16string_view name);
  // Whether the next tokens are a custom property's name and a colon. The
  // stream must have no whitespace next.
  static bool StartsCustomPropertyDeclaration(CssTokenStream& stream);

  static std::u16string_view StripTrailingWhitespaceAndComments(
      std::u16string_view text);
};

}  // namespace mitto

#endif  // MITTO_CSS_CSS_VARIABLE_PARSER_H_
