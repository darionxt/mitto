// Copyright 2015 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Parses and evaluates the condition of @supports and CSS.supports():
// https://drafts.csswg.org/css-conditional-4/#at-supports-ext
//
// Upstream: third_party/blink/renderer/core/css/parser/css_supports_parser.h
// Upstream: third_party/blink/renderer/core/css/parser/css_supports_parser.cc

#ifndef MITTO_CSS_CSS_SUPPORTS_PARSER_H_
#define MITTO_CSS_CSS_SUPPORTS_PARSER_H_

#include "base/memory/raw_ref.h"
#include "mitto/css/css_parser_impl.h"
#include "mitto/css/css_token_stream.h"

namespace mitto {

// Its functions take a stream with no whitespace next. Each consumes what it
// says is supported with the whitespace after it, and leaves the stream where
// it was otherwise.
class CssSupportsParser {
 public:
  enum class Result {
    // The condition is false, so the rule's children have no effect.
    kUnsupported,
    // The condition is true.
    kSupported,
    // It is no condition, so the whole rule goes.
    kParseFailure,
  };

  static Result ConsumeSupportsCondition(CssTokenStream& stream,
                                         CssParserImpl& parser);

 private:
  friend class CssSupportsParserTest;

  explicit CssSupportsParser(CssParserImpl& parser) : parser_(parser) {}

  // <supports-condition> = not <supports-in-parens>
  //                   | <supports-in-parens> [ and <supports-in-parens> ]*
  //                   | <supports-in-parens> [ or <supports-in-parens> ]*
  Result ConsumeSupportsCondition(CssTokenStream& stream);
  // <supports-in-parens> = ( <supports-condition> )
  //                    | <supports-feature>
  //                    | <general-enclosed>
  Result ConsumeSupportsInParens(CssTokenStream& stream);
  // <supports-feature> = <supports-selector-fn> | <supports-font-tech-fn>
  //                    | <supports-font-format-fn> | <supports-at-rule-fn>
  //                    | <supports-named-feature-fn> | <supports-decl>
  bool ConsumeSupportsFeature(CssTokenStream& stream);
  // <supports-selector-fn> = selector( <complex-selector> )
  bool ConsumeSupportsSelectorFn(CssTokenStream& stream);
  // <supports-font-tech-fn> = font-tech( <font-tech> )
  bool ConsumeFontTechFn(CssTokenStream& stream);
  // <supports-font-format-fn> = font-format( <font-format> )
  bool ConsumeFontFormatFn(CssTokenStream& stream);
  // <supports-at-rule-fn> = at-rule( <at-keyword-token> )
  // https://github.com/w3c/csswg-drafts/issues/2463#issuecomment-1016720310
  bool ConsumeAtRuleFn(CssTokenStream& stream);
  // <supports-named-feature-fn> = named-feature( <ident> )
  bool ConsumeNamedFeatureFn(CssTokenStream& stream);
  // blink-feature( <ident> ), for a sheet of the user agent alone: whether a
  // runtime feature of this name is on.
  bool ConsumeBlinkFeatureFn(CssTokenStream& stream);
  // <supports-decl> = ( <declaration> )
  bool ConsumeSupportsDecl(CssTokenStream& stream);
  // <general-enclosed> = [ <function-token> <any-value>? ) ]
  //                  | ( <any-value>? )
  bool ConsumeGeneralEnclosed(CssTokenStream& stream);

  const raw_ref<CssParserImpl> parser_;
};

}  // namespace mitto

#endif  // MITTO_CSS_CSS_SUPPORTS_PARSER_H_
