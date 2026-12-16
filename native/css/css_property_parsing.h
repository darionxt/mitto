// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Parses the value of each property by its own grammar, from a switch that the
// style generator writes: see properties.gni.
//
// Upstream: third_party/blink/renderer/core/css/properties/longhand.h
// Upstream: third_party/blink/renderer/core/css/properties/shorthand.h

#ifndef MITTO_CSS_CSS_PROPERTY_PARSING_H_
#define MITTO_CSS_CSS_PROPERTY_PARSING_H_

#include <vector>

#include "base/memory/scoped_refptr.h"
#include "mitto/css/css_parser_context.h"
#include "mitto/css/css_parser_local_context.h"
#include "mitto/css/css_property_id.h"
#include "mitto/css/css_property_value.h"
#include "mitto/css/css_token_stream.h"
#include "mitto/css/css_value.h"

namespace mitto {

// The value of a property that is no shorthand and that no keyword fast path
// handles, or null with the stream anywhere. It is null for a property that
// properties.gni says is a Known Gap.
scoped_refptr<const CssValue> ParseSingleValue(
    CssPropertyId property_id,
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context);

// Adds what a shorthand's value sets to `properties`, or returns false with
// some of it added and the stream anywhere. It is false for a Known Gap too.
bool ParseShorthand(CssPropertyId property_id,
                    bool important,
                    CssTokenStream& stream,
                    const CssParserContext& context,
                    CssParserLocalContext& local_context,
                    std::vector<CssPropertyValue>& properties);

// Whether properties.gni says that the property is a Known Gap.
bool IsPropertyUnparsed(CssPropertyId property_id);

}  // namespace mitto

#endif  // MITTO_CSS_CSS_PROPERTY_PARSING_H_
