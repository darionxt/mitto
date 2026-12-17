// Copyright 2025 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/css/css_if_parser.h"

#include <utility>

#include "base/memory/raw_ref.h"
#include "base/memory/scoped_refptr.h"
#include "mitto/css/conditional_parser.h"
#include "mitto/css/container_query_parser.h"
#include "mitto/css/css_parser_impl.h"
#include "mitto/css/css_supports_parser.h"
#include "mitto/css/css_token.h"
#include "mitto/css/css_value_id.h"
#include "mitto/css/if_condition.h"
#include "mitto/css/media_query_parser.h"

namespace mitto {

namespace {

class IfConditionParser final : public ConditionalParser {
 public:
  explicit IfConditionParser(const CssParserContext& context)
      : context_(context) {}

 private:
  // Every test is a function.
  std::unique_ptr<ConditionalExpNode> ConsumeLeaf(
      CssTokenStream& stream) override {
    return nullptr;
  }

  // Blink takes what a function tests even if more follows it in the block, and
  // then leaves the stream in front of the function, where no colon is.
  std::unique_ptr<ConditionalExpNode> ConsumeFunction(
      CssTokenStream& stream) override {
    switch (stream.Peek().FunctionId()) {
      case CssValueId::kSupports:
        return ConsumeSupports(stream);
      case CssValueId::kMedia: {
        CssTokenStream::RestoringBlockGuard guard(stream);
        stream.ConsumeWhitespace();
        std::unique_ptr<ConditionalExpNode> condition =
            ConsumeMediaConditionOrFeature(
                stream, MediaQueryFeatures::From(context_->features()));
        if (!condition) {
          return nullptr;
        }
        guard.Release();
        return std::make_unique<IfTestMedia>(std::move(condition));
      }
      case CssValueId::kStyle: {
        CssTokenStream::RestoringBlockGuard guard(stream);
        stream.ConsumeWhitespace();
        std::unique_ptr<ConditionalExpNode> query =
            ConsumeStyleQuery(stream, *context_);
        if (!query) {
          return nullptr;
        }
        guard.Release();
        return ConditionalExpNode::Function(std::move(query), u"style");
      }
      default:
        return nullptr;
    }
  }

  // supports( <supports-condition> | <ident> : <declaration-value> )
  std::unique_ptr<ConditionalExpNode> ConsumeSupports(CssTokenStream& stream) {
    CssTokenStream::RestoringBlockGuard guard(stream);
    stream.ConsumeWhitespace();
    CssParserImpl parser(base::WrapRefCounted(&*context_));
    const CssSupportsParser::Result result =
        CssSupportsParser::ConsumeSupportsCondition(stream, parser);
    if (result != CssSupportsParser::Result::kParseFailure) {
      guard.Release();
      return std::make_unique<IfTestSupports>(
          result == CssSupportsParser::Result::kSupported);
    }
    if (stream.Peek().type == CssTokenType::kIdent &&
        parser.ConsumeSupportsDeclaration(stream) && guard.Release()) {
      return std::make_unique<IfTestSupports>(true);
    }
    return nullptr;
  }

  const raw_ref<const CssParserContext> context_;
};

}  // namespace

std::unique_ptr<ConditionalExpNode> ConsumeIfCondition(
    CssTokenStream& stream,
    const CssParserContext& context) {
  if (stream.Peek().Id() == CssValueId::kElse) {
    stream.ConsumeIncludingWhitespace();
    return std::make_unique<IfConditionElse>();
  }
  return IfConditionParser(context).ConsumeCondition(stream);
}

}  // namespace mitto
