// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The parsers of the grid properties: https://drafts.csswg.org/css-grid-2/
//
// Upstream: third_party/blink/renderer/core/css/properties/css_parsing_utils.h

#ifndef MITTO_CSS_CSS_GRID_PARSING_H_
#define MITTO_CSS_CSS_GRID_PARSING_H_

#include "base/memory/scoped_refptr.h"
#include "mitto/css/css_value.h"

namespace mitto {

class CssParserContext;
class CssParserLocalContext;
class CssTokenStream;

namespace css_parsing_utils {

// <grid-line>, or null with the stream where it was.
scoped_refptr<const CssValue> ConsumeGridLine(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context);

// `none`, a list of tracks, or `subgrid` with names, as grid-template-rows and
// grid-template-columns take them. Null with the stream anywhere.
scoped_refptr<const CssValue> ConsumeGridTemplatesRowsOrColumns(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context);

}  // namespace css_parsing_utils

}  // namespace mitto

#endif  // MITTO_CSS_CSS_GRID_PARSING_H_
