// Copyright 2025 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Parses the conditions of if():
// https://drafts.csswg.org/css-values-5/#if-notation
//
// Upstream: third_party/blink/renderer/core/css/parser/css_if_parser.h
// Upstream: third_party/blink/renderer/core/css/parser/css_if_parser.cc

#ifndef MITTO_CSS_CSS_IF_PARSER_H_
#define MITTO_CSS_CSS_IF_PARSER_H_

#include <memory>

#include "mitto/css/css_parser_context.h"
#include "mitto/css/css_token_stream.h"
#include "mitto/css/media_query.h"

namespace mitto {

// CSSIfParser::ConsumeIfCondition(): consumes `else`, or a condition of
// supports(), media() and style() tests, with the whitespace after it. Returns
// null for anything else, and then leaves the stream anywhere in the block. The
// stream must have no whitespace next.
std::unique_ptr<ConditionalExpNode> ConsumeIfCondition(
    CssTokenStream& stream,
    const CssParserContext& context);

}  // namespace mitto

#endif  // MITTO_CSS_CSS_IF_PARSER_H_
