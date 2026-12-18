// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The parsers of shapes, and of the boxes that they are in:
// https://drafts.csswg.org/css-shapes/
//
// Upstream: third_party/blink/renderer/core/css/properties/css_parsing_utils.h

#ifndef MITTO_CSS_CSS_SHAPE_PARSING_H_
#define MITTO_CSS_CSS_SHAPE_PARSING_H_

#include "base/memory/scoped_refptr.h"
#include "mitto/css/css_identifier_value.h"
#include "mitto/css/css_value.h"

namespace mitto {

class CssParserContext;
class CssParserLocalContext;
class CssTokenStream;

namespace css_parsing_utils {

// Each consumes what it returns with the whitespace after it, or returns null.

// <shape-box>, <coord-box> and <geometry-box>, and the last one with
// `half-border-box`, which border-shape takes too.
scoped_refptr<const CssIdentifierValue> ConsumeShapeBox(CssTokenStream& stream);
scoped_refptr<const CssIdentifierValue> ConsumeCoordBox(CssTokenStream& stream);
scoped_refptr<const CssIdentifierValue> ConsumeGeometryBox(
    CssTokenStream& stream);
scoped_refptr<const CssIdentifierValue> ConsumeGeometryBoxForBorderShape(
    CssTokenStream& stream);

// Which shapes a property takes beside circle(), ellipse(), inset() and
// polygon().
struct AllowedShapes {
  bool path = true;
  bool shape = true;
  bool rect = true;
  bool xywh = true;
};
// <basic-shape>, or null with the stream where it was.
scoped_refptr<const CssValue> ConsumeBasicShape(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context,
    AllowedShapes allowed = {});

// offset-path, and path() or `none` as `d` has it.
scoped_refptr<const CssValue> ConsumeOffsetPath(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context);
scoped_refptr<const CssValue> ConsumePathOrNone(CssTokenStream& stream);
scoped_refptr<const CssValue> ConsumeOffsetRotate(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context);

}  // namespace css_parsing_utils

}  // namespace mitto

#endif  // MITTO_CSS_CSS_SHAPE_PARSING_H_
