// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The parsers of transforms and filters:
// https://drafts.csswg.org/css-transforms-2/ and
// https://drafts.fxtf.org/filter-effects/
//
// Upstream: third_party/blink/renderer/core/css/properties/css_parsing_utils.h

#ifndef MITTO_CSS_CSS_TRANSFORM_PARSING_H_
#define MITTO_CSS_CSS_TRANSFORM_PARSING_H_

#include "base/memory/scoped_refptr.h"
#include "mitto/css/css_axis_value.h"
#include "mitto/css/css_value.h"

namespace mitto {

class CssParserContext;
class CssParserLocalContext;
class CssTokenStream;

namespace css_parsing_utils {

// <transform-function>, with the whitespace after it, or null.
scoped_refptr<const CssValue> ConsumeTransformValue(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context);
// `none` or <transform-list>.
scoped_refptr<const CssValue> ConsumeTransformList(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context);
// The axis of `rotate`, or null with the stream anywhere.
scoped_refptr<const CssAxisValue> ConsumeAxis(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context);

// `none` or <filter-value-list>.
scoped_refptr<const CssValue> ConsumeFilterFunctionList(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context);

}  // namespace css_parsing_utils

}  // namespace mitto

#endif  // MITTO_CSS_CSS_TRANSFORM_PARSING_H_
