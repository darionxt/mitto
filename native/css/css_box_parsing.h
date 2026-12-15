// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// What the properties of boxes share: sizes, offsets, margins, paddings,
// borders and corners. As in Blink, where a name that css_properties.json5
// gives as a parse_helper is here under that name.
//
// Upstream: third_party/blink/renderer/core/css/properties/css_parsing_utils.h

#ifndef MITTO_CSS_CSS_BOX_PARSING_H_
#define MITTO_CSS_CSS_BOX_PARSING_H_

#include <array>

#include "base/memory/scoped_refptr.h"
#include "mitto/css/css_identifier_value.h"
#include "mitto/css/css_parser_context.h"
#include "mitto/css/css_parser_local_context.h"
#include "mitto/css/css_parsing_utils.h"
#include "mitto/css/css_token_stream.h"
#include "mitto/css/css_value.h"

namespace mitto::css_parsing_utils {

// width, height and their minima, and the same in the flow's directions, which
// take no quirky lengths.
scoped_refptr<const CssValue> ConsumeWidthOrHeight(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context);
scoped_refptr<const CssValue> ConsumeWidthOrHeightMaybeQuirky(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context);
scoped_refptr<const CssValue> ConsumeMaxWidthOrHeight(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context);
scoped_refptr<const CssValue> ConsumeMaxWidthOrHeightMaybeQuirky(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context);
scoped_refptr<const CssValue> ConsumeIntrinsicSizeLonghand(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context);
// <ratio>, which may lack its second number.
scoped_refptr<const CssValue> ConsumeRatio(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context);

// top and the like, which take quirky lengths, but not in `inset`.
scoped_refptr<const CssValue> ConsumeOffset(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context);
// inset-block-start and the like.
scoped_refptr<const CssValue> ConsumeLogicalOffset(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context);
scoped_refptr<const CssValue> ConsumeMargin(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context);
scoped_refptr<const CssValue> ConsumeLogicalMargin(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context);
scoped_refptr<const CssValue> ConsumePadding(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context);
scoped_refptr<const CssValue> ConsumeLogicalPadding(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context);
scoped_refptr<const CssValue> ConsumeScrollPadding(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context);
// A length, of 0 or more or of any size.
scoped_refptr<const CssValue> ConsumeNonNegativeLength(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context);
scoped_refptr<const CssValue> ConsumeSignedLength(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context);

// <line-width>
scoped_refptr<const CssValue> ConsumeLineWidth(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context,
    UnitlessQuirk unitless = UnitlessQuirk::kForbid);
// A side of border-width and border-color, whose values are quirky but in
// shorthands such as `border`.
scoped_refptr<const CssValue> ParseBorderWidthSide(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context);
scoped_refptr<const CssValue> ConsumeBorderColorSide(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context);
// The width, style and color of `border`, in any order, with the initial
// value of each that is not there. `width` is null if none is.
struct BorderValues {
  scoped_refptr<const CssValue> width;
  scoped_refptr<const CssValue> style;
  scoped_refptr<const CssValue> color;
};
BorderValues ConsumeBorderShorthand(CssTokenStream& stream,
                                    const CssParserContext& context,
                                    CssParserLocalContext& local_context);

scoped_refptr<const CssValue> ParseBorderRadiusCorner(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context);
// The radii of border-radius from the top left corner on. Returns false
// without one.
bool ConsumeRadii(
    std::array<scoped_refptr<const CssValue>, 4>& horizontal_radii,
    std::array<scoped_refptr<const CssValue>, 4>& vertical_radii,
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context);
// <corner-shape-value>
scoped_refptr<const CssValue> ConsumeCornerShape(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context);

// <visual-box>
scoped_refptr<const CssIdentifierValue> ConsumeVisualBox(
    CssTokenStream& stream);

}  // namespace mitto::css_parsing_utils

#endif  // MITTO_CSS_CSS_BOX_PARSING_H_
