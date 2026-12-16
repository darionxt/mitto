// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The parsers of <position>: https://drafts.csswg.org/css-values/#position
//
// Upstream: third_party/blink/renderer/core/css/properties/css_parsing_utils.h

#ifndef MITTO_CSS_CSS_POSITION_PARSING_H_
#define MITTO_CSS_CSS_POSITION_PARSING_H_

#include <optional>

#include "base/memory/scoped_refptr.h"
#include "mitto/css/css_parsing_utils.h"
#include "mitto/css/css_shape_values.h"
#include "mitto/css/css_value.h"
#include "mitto/css/css_value_id.h"
#include "mitto/css/css_value_pair.h"

namespace mitto {

class CssParserContext;
class CssParserLocalContext;
class CssTokenStream;

namespace css_parsing_utils {

// Whether three values are a position, such as `left 10px top`, as they are
// for background-position alone.
enum class ThreeValuePosition { kAllow, kForbid };

// Each consumes a position, or returns nothing and leaves the stream anywhere.
// What follows a position that could be no more of it stays in the stream.
std::optional<CssPosition> ConsumePosition(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context,
    UnitlessQuirk unitless = UnitlessQuirk::kForbid,
    ThreeValuePosition three_values = ThreeValuePosition::kForbid);
// As a value of its own.
scoped_refptr<const CssValuePair> ConsumePositionPair(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context);
// A position of no more than two values, as transform-origin has it.
std::optional<CssPosition> ConsumeOneOrTwoValuedPosition(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context);

// The keywords that a component of a position may have used up: each of `left`
// and `right`, and of `top` and `bottom`, may come once.
struct PositionEdges {
  bool horizontal = false;
  bool vertical = false;
};
// One value of a position: <length-percentage>, `center` or an edge that is
// not used up, which it then is.
scoped_refptr<const CssValue> ConsumePositionComponent(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context,
    UnitlessQuirk unitless,
    PositionEdges& edges);

// One axis of a position, for a property such as -webkit-transform-origin-x:
// `start`, `end`, `center` or <length-percentage>.
scoped_refptr<const CssValue> ConsumePositionLonghand(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context,
    CssValueId start,
    CssValueId end);

}  // namespace css_parsing_utils

}  // namespace mitto

#endif  // MITTO_CSS_CSS_POSITION_PARSING_H_
