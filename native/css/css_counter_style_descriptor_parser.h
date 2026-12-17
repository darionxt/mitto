// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/css/parser/at_rule_counter_style_descriptor_parser.cc

#ifndef MITTO_CSS_CSS_COUNTER_STYLE_DESCRIPTOR_PARSER_H_
#define MITTO_CSS_CSS_COUNTER_STYLE_DESCRIPTOR_PARSER_H_

#include "base/memory/scoped_refptr.h"
#include "mitto/css/css_parser_context.h"
#include "mitto/css/css_property_id.h"
#include "mitto/css/css_token_stream.h"
#include "mitto/css/css_value.h"

namespace mitto {

// Parses the value of a descriptor of @counter-style up to the end of the
// stream, or returns null and leaves the stream anywhere. `id` is the
// descriptor's property, as CssDescriptorIdFromName() gives it:
// https://drafts.csswg.org/css-counter-styles/#the-counter-style-rule
//
// Known Gap: Blink also compares the bounds of a range and the weights of
// additive symbols where the width of the viewport or a font decides them, and
// refuses those out of order. mitto takes them.
scoped_refptr<const CssValue> ParseCounterStyleDescriptor(
    CssPropertyId id,
    CssTokenStream& stream,
    const CssParserContext& context);

}  // namespace mitto

#endif  // MITTO_CSS_CSS_COUNTER_STYLE_DESCRIPTOR_PARSER_H_
