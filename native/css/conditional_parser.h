// Copyright 2025 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The conditions of @media, @container and if(), which put what each of them
// tests together with `and`, `or`, `not` and parentheses:
// https://drafts.csswg.org/mediaqueries-5/#typedef-media-condition
//
// Upstream: third_party/blink/renderer/core/css/parser/conditional_parser.h
// Upstream: third_party/blink/renderer/core/css/parser/conditional_parser.cc

#ifndef MITTO_CSS_CONDITIONAL_PARSER_H_
#define MITTO_CSS_CONDITIONAL_PARSER_H_

#include <memory>

#include "mitto/css/css_token_stream.h"
#include "mitto/css/media_query.h"

namespace mitto {

class ConditionalParser {
 public:
  enum class ParseMode {
    kNormal,
    // https://drafts.csswg.org/mediaqueries-5/#typedef-media-condition-without-or
    kWithoutOr,
  };

  virtual ~ConditionalParser() = default;

  // Consumes a condition with the whitespace after it, or returns null and
  // leaves the stream behind what it could not parse.
  std::unique_ptr<ConditionalExpNode> ConsumeCondition(
      CssTokenStream& stream,
      ParseMode parse_mode = ParseMode::kNormal);

 private:
  std::unique_ptr<ConditionalExpNode> ConsumeInner(CssTokenStream& stream);
  std::unique_ptr<ConditionalExpNode> ConsumeGeneralEnclosed(
      CssTokenStream& stream);

  // Each of these two consumes what one kind of condition tests, or returns
  // null and leaves the stream anywhere. The first is for what parentheses
  // hold, and the second for a function, which is the next token.
  virtual std::unique_ptr<ConditionalExpNode> ConsumeLeaf(
      CssTokenStream& stream) = 0;
  virtual std::unique_ptr<ConditionalExpNode> ConsumeFunction(
      CssTokenStream& stream) = 0;
};

}  // namespace mitto

#endif  // MITTO_CSS_CONDITIONAL_PARSER_H_
