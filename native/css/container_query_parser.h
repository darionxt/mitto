// Copyright 2021 The Chromium Authors
// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Parses the queries of @container and what style() in if() tests.
//
// Upstream: third_party/blink/renderer/core/css/parser/container_query_parser.h
// Upstream: third_party/blink/renderer/core/css/parser/container_query_parser.cc
// Upstream: third_party/blink/renderer/core/css/properties/css_parsing_utils.cc

#ifndef MITTO_CSS_CONTAINER_QUERY_PARSER_H_
#define MITTO_CSS_CONTAINER_QUERY_PARSER_H_

#include <memory>

#include "base/memory/scoped_refptr.h"
#include "mitto/css/container_query.h"
#include "mitto/css/css_parser_context.h"
#include "mitto/css/css_token_stream.h"
#include "mitto/css/media_query.h"

namespace mitto {

// ContainerQueryParser::ParseContainerQuerySet(): consumes a list of queries
// with the whitespace after it, or returns null and leaves the stream anywhere.
// The stream must have no whitespace next. What follows the list is left to the
// caller.
scoped_refptr<const ContainerQuerySet> ConsumeContainerQuerySet(
    CssTokenStream& stream,
    const CssParserContext& context);

// Consumes what a style() function holds, one <style-feature> or a condition of
// them, or returns null and leaves the stream anywhere in the block:
// https://drafts.csswg.org/css-conditional-5/#typedef-style-query
std::unique_ptr<ConditionalExpNode> ConsumeStyleQuery(
    CssTokenStream& stream,
    const CssParserContext& context);

}  // namespace mitto

#endif  // MITTO_CSS_CONTAINER_QUERY_PARSER_H_
