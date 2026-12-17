// Copyright 2025 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/css/conditional_parser.h"

#include <stddef.h>

#include <string>
#include <utility>

#include "base/compiler_specific.h"
#include "mitto/css/css_parsing_utils.h"
#include "mitto/css/css_token.h"

namespace mitto {

using css_parsing_utils::AtIdent;
using css_parsing_utils::ConsumeIfIdent;

std::unique_ptr<ConditionalExpNode> ConditionalParser::ConsumeCondition(
    CssTokenStream& stream,
    ParseMode parse_mode) {
  if (ConsumeIfIdent(stream, "not")) {
    return ConditionalExpNode::Not(ConsumeInner(stream));
  }
  std::unique_ptr<ConditionalExpNode> result = ConsumeInner(stream);
  if (AtIdent(stream.Peek(), "and")) {
    while (result && ConsumeIfIdent(stream, "and")) {
      result = ConditionalExpNode::And(std::move(result), ConsumeInner(stream));
    }
  } else if (result && AtIdent(stream.Peek(), "or") &&
             parse_mode != ParseMode::kWithoutOr) {
    while (result && ConsumeIfIdent(stream, "or")) {
      result = ConditionalExpNode::Or(std::move(result), ConsumeInner(stream));
    }
  }
  return result;
}

std::unique_ptr<ConditionalExpNode> ConditionalParser::ConsumeInner(
    CssTokenStream& stream) {
  if (stream.Peek().type == CssTokenType::kLeftParenthesis) {
    CssTokenStream::RestoringBlockGuard guard(stream);
    stream.ConsumeWhitespace();
    const CssTokenStream::State state = stream.Save();
    std::unique_ptr<ConditionalExpNode> node = ConsumeLeaf(stream);
    if (!node) {
      stream.Restore(state);
      node = ConsumeCondition(stream);
    }
    if (node && guard.Release()) {
      stream.ConsumeWhitespace();
      return ConditionalExpNode::Nested(std::move(node));
    }
  } else if (stream.Peek().type == CssTokenType::kFunction) {
    const CssTokenStream::State state = stream.Save();
    if (std::unique_ptr<ConditionalExpNode> function =
            ConsumeFunction(stream)) {
      stream.ConsumeWhitespace();
      return function;
    }
    stream.Restore(state);
  }
  return ConsumeGeneralEnclosed(stream);
}

// Not inlined, so that its locals stay out of the frames of ConsumeCondition()
// and ConsumeInner(), which recurse once for each parenthesis of a condition,
// as Blink's do: Chrome takes some 20,000 of them.
NOINLINE std::unique_ptr<ConditionalExpNode>
ConditionalParser::ConsumeGeneralEnclosed(CssTokenStream& stream) {
  if (stream.Peek().type != CssTokenType::kLeftParenthesis &&
      stream.Peek().type != CssTokenType::kFunction) {
    return nullptr;
  }
  const size_t start = stream.Offset();
  {
    const CssTokenStream::BlockGuard guard(stream);
    stream.ConsumeWhitespace();
    // <any-value> is optional in <general-enclosed>, so an empty block is fine.
    css_parsing_utils::ConsumeAnyValue(stream);
    if (!stream.AtEnd()) {
      return nullptr;
    }
  }
  std::u16string text(stream.StringRangeAt(start, stream.Offset() - start));
  stream.ConsumeWhitespace();
  return ConditionalExpNode::Unknown(std::move(text));
}

}  // namespace mitto
