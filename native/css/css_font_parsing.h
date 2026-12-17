// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// What the properties of fonts share with `font` and the descriptors of
// @font-face. As in Blink, where a name that css_properties.json5 gives as a
// parse_helper is here under that name.
//
// In a context of @font-face's mode, the weight, the stretch and the style may
// be `auto` or a range, whose ends may come in any order.
//
// Upstream: third_party/blink/renderer/core/css/properties/css_parsing_utils.h

#ifndef MITTO_CSS_CSS_FONT_PARSING_H_
#define MITTO_CSS_CSS_FONT_PARSING_H_

#include "base/memory/scoped_refptr.h"
#include "mitto/css/css_identifier_value.h"
#include "mitto/css/css_parser_context.h"
#include "mitto/css/css_parser_local_context.h"
#include "mitto/css/css_parsing_utils.h"
#include "mitto/css/css_token_stream.h"
#include "mitto/css/css_value.h"
#include "mitto/css/css_value_list.h"

namespace mitto::css_parsing_utils {

// Names of families, generic or not, apart by commas.
scoped_refptr<const CssValue> ConsumeFontFamily(
    CssTokenStream& stream,
    const CssParserContext& context);
// The same without the generic ones, so that each is a CssFontFamilyValue.
scoped_refptr<const CssValueList> ConsumeNonGenericFamilyNames(
    CssTokenStream& stream,
    const CssParserContext& context);
scoped_refptr<const CssValue> ConsumeFontSize(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context,
    UnitlessQuirk unitless = UnitlessQuirk::kForbid);
scoped_refptr<const CssValue> ConsumeFontWeight(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context);
scoped_refptr<const CssValue> ConsumeFontStyle(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context);
scoped_refptr<const CssValue> ConsumeFontStretch(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context);
// The part of it that `font` takes.
scoped_refptr<const CssIdentifierValue> ConsumeFontStretchKeywordOnly(
    CssTokenStream& stream,
    const CssParserContext& context);
scoped_refptr<const CssValue> ConsumeLineHeight(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context);

scoped_refptr<const CssValue> ConsumeFontFeatureSettings(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context);
// The descriptor, which unlike the property also takes `on`, `off` and a tag
// alone.
scoped_refptr<const CssValue> ConsumeFontVariationSettings(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context);
// Consumes a string of four characters of printable ASCII, the tag of a
// feature or an axis, or returns an empty one.
std::u16string ConsumeFontTag(CssTokenStream& stream);

scoped_refptr<const CssValue> ConsumeFontPalette(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context);
scoped_refptr<const CssValue> ConsumeMathDepth(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context);

}  // namespace mitto::css_parsing_utils

#endif  // MITTO_CSS_CSS_FONT_PARSING_H_
