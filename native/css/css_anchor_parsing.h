// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// What the values of anchor positioning are made of, under the names of Blink's
// parsing helpers.
//
// Upstream: third_party/blink/renderer/core/css/properties/css_parsing_utils.h
// Upstream: third_party/blink/renderer/core/css/properties/css_parsing_utils.cc

#ifndef MITTO_CSS_CSS_ANCHOR_PARSING_H_
#define MITTO_CSS_CSS_ANCHOR_PARSING_H_

#include "base/memory/scoped_refptr.h"
#include "mitto/css/css_parser_context.h"
#include "mitto/css/css_parser_local_context.h"
#include "mitto/css/css_token_stream.h"
#include "mitto/css/css_value.h"
#include "mitto/css/css_value_id.h"

namespace mitto::css_parsing_utils {

// https://drafts.csswg.org/css-anchor-position-1/#typedef-position-area, or
// with `allow_any_keyword` a query for one, which may have `any` in it. A null
// answer may leave one keyword consumed.
scoped_refptr<const CssValue> ConsumePositionArea(CssTokenStream& stream,
                                                  bool allow_any_keyword);

// Whether the keyword alone stands for itself twice, rather than for itself and
// span-all.
bool IsRepeatedPositionAreaValue(CssValueId id);

// <dashed-ident> || <try-tactic>, as position-try-fallbacks takes it:
// https://drafts.csswg.org/css-anchor-position-1/#typedef-try-tactic
scoped_refptr<const CssValue> ConsumeDashedIdentOrTactic(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context);

// What anchored(fallback: ...) in @container compares with.
scoped_refptr<const CssValue> ConsumeAnchoredFallbackQueryValue(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context);

}  // namespace mitto::css_parsing_utils

#endif  // MITTO_CSS_CSS_ANCHOR_PARSING_H_
