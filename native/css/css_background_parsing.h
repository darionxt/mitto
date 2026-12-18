// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The parsers of backgrounds, masks and border images:
// https://drafts.csswg.org/css-backgrounds/ and
// https://drafts.fxtf.org/css-masking/
//
// Upstream: third_party/blink/renderer/core/css/properties/css_parsing_utils.h

#ifndef MITTO_CSS_CSS_BACKGROUND_PARSING_H_
#define MITTO_CSS_CSS_BACKGROUND_PARSING_H_

#include <optional>
#include <utility>
#include <vector>

#include "base/memory/scoped_refptr.h"
#include "mitto/css/css_parsing_utils.h"
#include "mitto/css/css_position_parsing.h"
#include "mitto/css/css_property_id.h"
#include "mitto/css/css_property_value.h"
#include "mitto/css/css_token_stream.h"
#include "mitto/css/css_value.h"
#include "mitto/css/css_value_id.h"
#include "mitto/css/css_value_list.h"

namespace mitto {

class CssParserContext;
class CssParserLocalContext;

namespace css_parsing_utils {

// What `consume` consumes, once or more with commas between, as a list, or
// null if any of them is null.
template <typename Consume>
scoped_refptr<const CssValue> ConsumeCommaSeparatedList(CssTokenStream& stream,
                                                        Consume consume) {
  CssValueList::Values values;
  do {
    scoped_refptr<const CssValue> value = consume();
    if (!value) {
      return nullptr;
    }
    values.push_back(std::move(value));
  } while (ConsumeCommaIncludingWhitespace(stream));
  return base::MakeRefCounted<CssValueList>(CssValueList::Separator::kComma,
                                            std::move(values));
}

// One layer of each property. All return null for anything else.
scoped_refptr<const CssValue> ConsumeBackgroundAttachment(
    CssTokenStream& stream);
scoped_refptr<const CssValue> ConsumeBackgroundBlendMode(
    CssTokenStream& stream);
// `border-area` is there only if `allows_border_area`.
scoped_refptr<const CssValue> ConsumeBackgroundClip(
    CssTokenStream& stream,
    const CssParserContext& context,
    bool allows_border_area);
scoped_refptr<const CssValue> ConsumeMaskComposite(CssTokenStream& stream);
scoped_refptr<const CssValue> ConsumeMaskMode(CssTokenStream& stream);
scoped_refptr<const CssValue> ConsumeCoordBoxOrNoClip(CssTokenStream& stream);
scoped_refptr<const CssValue> ConsumeRepeatStyle(CssTokenStream& stream);
// The boxes and the operators of the properties with a -webkit- prefix.
scoped_refptr<const CssValue> ConsumePrefixedBackgroundBox(
    CssTokenStream& stream,
    bool allows_text);
scoped_refptr<const CssValue> ConsumePrefixedMaskComposite(
    CssTokenStream& stream);
// One axis of a position, from `start` or `end`.
scoped_refptr<const CssValue> ConsumeBackgroundPositionLonghand(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context,
    CssValueId start,
    CssValueId end);

// The sizes of all layers, with a comma between two.
scoped_refptr<const CssValue> ParseBackgroundSize(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context);
scoped_refptr<const CssValue> ParseMaskSize(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context);

// The shorthands background and mask, as the local context says, and their
// positions, whose first longhand is the one of the x axis.
bool ParseBackgroundOrMask(bool important,
                           CssTokenStream& stream,
                           const CssParserContext& context,
                           CssParserLocalContext& local_context,
                           std::vector<CssPropertyValue>& properties);
bool ParseBackgroundOrMaskPosition(CssPropertyId shorthand,
                                   bool important,
                                   CssTokenStream& stream,
                                   const CssParserContext& context,
                                   CssParserLocalContext& local_context,
                                   ThreeValuePosition three_values,
                                   std::vector<CssPropertyValue>& properties);

// https://drafts.csswg.org/css-backgrounds/#border-images
struct BorderImageComponents {
  BorderImageComponents();
  BorderImageComponents(BorderImageComponents&&);
  BorderImageComponents& operator=(BorderImageComponents&&);
  ~BorderImageComponents();

  // Null where the value has none.
  scoped_refptr<const CssValue> source;
  scoped_refptr<const CssValue> slice;
  scoped_refptr<const CssValue> width;
  scoped_refptr<const CssValue> outset;
  scoped_refptr<const CssValue> repeat;
};
// Whether the middle of the image is there without `fill`.
enum class DefaultFill { kFill, kNoFill };
// Null for a value with none of them.
std::optional<BorderImageComponents> ConsumeBorderImageComponents(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context,
    DefaultFill default_fill);
scoped_refptr<const CssValue> ConsumeBorderImageRepeat(CssTokenStream& stream);
scoped_refptr<const CssValue> ConsumeBorderImageSlice(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context,
    DefaultFill default_fill);
scoped_refptr<const CssValue> ConsumeBorderImageWidth(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context);
scoped_refptr<const CssValue> ConsumeBorderImageOutset(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context);
// All of them in one value.
scoped_refptr<const CssValue> ConsumeWebkitBorderImage(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context);

}  // namespace css_parsing_utils

}  // namespace mitto

#endif  // MITTO_CSS_CSS_BACKGROUND_PARSING_H_
