// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The parsers that properties of columns, gaps, containers and anchors share.
//
// Upstream: third_party/blink/renderer/core/css/properties/css_parsing_utils.h

#ifndef MITTO_CSS_CSS_LAYOUT_PARSING_H_
#define MITTO_CSS_CSS_LAYOUT_PARSING_H_

#include "base/memory/scoped_refptr.h"
#include "mitto/css/css_custom_ident_value.h"
#include "mitto/css/css_value.h"

namespace mitto {

class CssParserContext;
class CssParserLocalContext;
class CssTokenStream;

namespace css_parsing_utils {

// Each consumes what it returns with the whitespace after it, or returns null.

scoped_refptr<const CssValue> ConsumeColumnCount(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context);
// A width or a height of columns, which needs a unit in quirks mode too.
scoped_refptr<const CssValue> ConsumeColumnLength(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context);
scoped_refptr<const CssValue> ConsumeGapLength(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context);

// A container's name, which no word of a condition is.
scoped_refptr<const CssCustomIdentValue> ConsumeSingleContainerName(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context);
// The value of container-name.
scoped_refptr<const CssValue> ConsumeContainerName(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context);

// none | all | <dashed-ident>#, as anchor-scope and trigger-scope take it.
scoped_refptr<const CssValue> ConsumeNameScope(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context);
scoped_refptr<const CssValue> ConsumePositionTryFallbacks(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context);

}  // namespace css_parsing_utils

}  // namespace mitto

#endif  // MITTO_CSS_CSS_LAYOUT_PARSING_H_
