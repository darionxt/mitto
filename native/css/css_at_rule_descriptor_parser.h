// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Parses the value of a descriptor, a declaration of an at-rule that is no
// property's, such as src in @font-face.
//
// Known Gap: the descriptors of @font-face that take the values of a font
// property, numbers or percentages: font-style, font-weight, font-stretch,
// font-feature-settings, font-variation-settings, size-adjust and the
// overrides of metrics.
//
// Upstream: third_party/blink/renderer/core/css/parser/at_rule_descriptor_parser.h
// Upstream: third_party/blink/renderer/core/css/parser/at_rule_descriptor_parser.cc

#ifndef MITTO_CSS_CSS_AT_RULE_DESCRIPTOR_PARSER_H_
#define MITTO_CSS_CSS_AT_RULE_DESCRIPTOR_PARSER_H_

#include "base/memory/scoped_refptr.h"
#include "mitto/css/css_parser_context.h"
#include "mitto/css/css_property_id.h"
#include "mitto/css/css_token_stream.h"
#include "mitto/css/css_value.h"

namespace mitto {

// Each of these parses the value up to the end of the stream, or returns null
// and leaves the stream anywhere. `id` is the descriptor's property, as
// CssDescriptorIdFromName() gives it.

// https://drafts.csswg.org/css-fonts/#font-face-rule
scoped_refptr<const CssValue> ParseFontFaceDescriptor(
    CssPropertyId id,
    CssTokenStream& stream,
    const CssParserContext& context);

// https://drafts.css-houdini.org/css-properties-values-api-1/#at-property-rule
scoped_refptr<const CssValue> ParsePropertyDescriptor(
    CssPropertyId id,
    CssTokenStream& stream,
    const CssParserContext& context);

}  // namespace mitto

#endif  // MITTO_CSS_CSS_AT_RULE_DESCRIPTOR_PARSER_H_
