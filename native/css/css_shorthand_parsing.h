// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The grammars that shorthands share: each value goes to the parser of one of
// the longhands. They give no value for a shorthand whose grammar they do not
// meet, and leave what follows the last value they take to the caller.
//
// Upstream: third_party/blink/renderer/core/css/properties/css_parsing_utils.h

#ifndef MITTO_CSS_CSS_SHORTHAND_PARSING_H_
#define MITTO_CSS_CSS_SHORTHAND_PARSING_H_

#include <array>
#include <vector>

#include "base/memory/scoped_refptr.h"
#include "mitto/css/css_parser_context.h"
#include "mitto/css/css_property_id.h"
#include "mitto/css/css_property_value.h"
#include "mitto/css/css_token_stream.h"
#include "mitto/css/css_value.h"

namespace mitto::css_parsing_utils {

// One value, or one for each of two longhands.
bool ConsumeShorthandVia2Longhands(CssPropertyId shorthand,
                                   bool important,
                                   const CssParserContext& context,
                                   CssTokenStream& stream,
                                   std::vector<CssPropertyValue>& properties);
// One to four values, which go around a box from its top.
bool ConsumeShorthandVia4Longhands(CssPropertyId shorthand,
                                   bool important,
                                   const CssParserContext& context,
                                   CssTokenStream& stream,
                                   std::vector<CssPropertyValue>& properties);
// At most one value for each longhand, in any order. Those without one are
// set to the keyword initial.
bool ConsumeShorthandGreedilyViaLonghands(
    CssPropertyId shorthand,
    bool important,
    const CssParserContext& context,
    CssTokenStream& stream,
    std::vector<CssPropertyValue>& properties);
// The same, where InitialCssValue() says what those without one are set to.
bool ConsumeShorthandGreedilyWithInitialValues(
    CssPropertyId shorthand,
    bool important,
    const CssParserContext& context,
    CssTokenStream& stream,
    std::vector<CssPropertyValue>& properties);

// Sets each side that has no value to the one that CSS takes for it, of which
// the first must be there.
void Complete4Sides(std::array<scoped_refptr<const CssValue>, 4>& sides);

}  // namespace mitto::css_parsing_utils

#endif  // MITTO_CSS_CSS_SHORTHAND_PARSING_H_
