// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// What the properties of text and lists share with one another, and shadows.
// As in Blink, where a name that css_properties.json5 gives as a parse_helper
// is here under that name.
//
// Upstream: third_party/blink/renderer/core/css/properties/css_parsing_utils.h

#ifndef MITTO_CSS_CSS_TEXT_PARSING_H_
#define MITTO_CSS_CSS_TEXT_PARSING_H_

#include "base/memory/scoped_refptr.h"
#include "mitto/css/css_custom_ident_value.h"
#include "mitto/css/css_parser_context.h"
#include "mitto/css/css_parser_local_context.h"
#include "mitto/css/css_token_stream.h"
#include "mitto/css/css_value.h"

namespace mitto::css_parsing_utils {

// The value of letter-spacing and word-spacing.
scoped_refptr<const CssValue> ParseSpacing(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context);
scoped_refptr<const CssValue> ConsumeTextFit(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context);
scoped_refptr<const CssValue> ConsumeHyphenateLimitChars(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context);
scoped_refptr<const CssValue> ConsumeInitialLetter(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context);
// The lines, in the order of the specification.
scoped_refptr<const CssValue> ConsumeTextDecorationLine(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context);
// The value of text-box-edge.
scoped_refptr<const CssValue> ConsumeTextBoxEdge(CssTokenStream& stream);

// Whether a shadow may have `inset` and a spread, as box-shadow's do.
enum class AllowInsetAndSpread { kAllow, kForbid };
// One shadow, or null with the stream anywhere.
scoped_refptr<const CssValue> ConsumeSingleShadow(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context,
    AllowInsetAndSpread inset_and_spread);
// `none` or a list of them.
scoped_refptr<const CssValue> ConsumeShadow(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context,
    AllowInsetAndSpread inset_and_spread);

// Counters, each with `default_value` where it has no number of its own.
scoped_refptr<const CssValue> ConsumeCounters(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context,
    int default_value);
// <counter-style-name>, whose name is in lower case if it is one that Chrome
// has itself.
scoped_refptr<const CssCustomIdentValue> ConsumeCounterStyleName(
    CssTokenStream& stream,
    const CssParserContext& context);
// symbols()
scoped_refptr<const CssValue> ConsumeCounterStyleSymbolsFunction(
    CssTokenStream& stream,
    const CssParserContext& context);

}  // namespace mitto::css_parsing_utils

#endif  // MITTO_CSS_CSS_TEXT_PARSING_H_
