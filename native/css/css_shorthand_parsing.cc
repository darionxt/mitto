// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/css/properties/css_parsing_utils.cc

#include "mitto/css/css_shorthand_parsing.h"

#include <stddef.h>

#include <utility>

#include "base/check_op.h"
#include "base/containers/span.h"
#include "base/memory/raw_ref.h"
#include "mitto/css/css_initial_value.h"
#include "mitto/css/css_parser_local_context.h"
#include "mitto/css/css_parsing_utils.h"
#include "mitto/css/css_value_id.h"
#include "mitto/css/css_wide_keyword_value.h"
#include "mitto/css/style_property_shorthand.h"

namespace mitto::css_parsing_utils {

namespace {

// Parses a longhand's value as a part of `shorthand`.
class LonghandParser {
  STACK_ALLOCATED();

 public:
  LonghandParser(const StylePropertyShorthand& shorthand,
                 const CssParserContext& context,
                 CssTokenStream& stream)
      : context_(context),
        stream_(stream),
        // One for them all, as it counts the random() values among them.
        local_context_(CssPropertyName(shorthand.longhands.front()),
                       shorthand.id) {}

  scoped_refptr<const CssValue> Parse(CssPropertyId longhand) {
    local_context_.SetUnresolvedProperty(CssPropertyName(longhand));
    return ParseLonghand(longhand, *context_, local_context_, *stream_);
  }

 private:
  const raw_ref<const CssParserContext> context_;
  const raw_ref<CssTokenStream> stream_;
  CssParserLocalContext local_context_;
};

bool ConsumeGreedily(CssPropertyId shorthand_id,
                     bool important,
                     const CssParserContext& context,
                     CssTokenStream& stream,
                     std::vector<CssPropertyValue>& properties,
                     scoped_refptr<const CssValue> (*initial)(CssPropertyId)) {
  const StylePropertyShorthand shorthand =
      ShorthandForProperty(shorthand_id, context.features());
  const base::span<const CssPropertyId> longhands = shorthand.longhands;
  std::vector<scoped_refptr<const CssValue>> values(longhands.size());
  LonghandParser parser(shorthand, context, stream);
  bool found_any = false;
  bool found_longhand;
  do {
    found_longhand = false;
    for (size_t i = 0; i < longhands.size() && !found_longhand; ++i) {
      if (!values[i]) {
        values[i] = parser.Parse(longhands[i]);
        found_longhand = values[i] != nullptr;
      }
    }
    found_any |= found_longhand;
  } while (found_longhand && !stream.AtEnd());
  if (!found_any) {
    return false;
  }
  for (size_t i = 0; i < longhands.size(); ++i) {
    AddProperty(longhands[i], shorthand.id,
                values[i] ? std::move(values[i]) : initial(longhands[i]),
                important, IsImplicitProperty::kNotImplicit, properties);
  }
  return true;
}

}  // namespace

bool ConsumeShorthandVia2Longhands(CssPropertyId shorthand_id,
                                   bool important,
                                   const CssParserContext& context,
                                   CssTokenStream& stream,
                                   std::vector<CssPropertyValue>& properties) {
  const StylePropertyShorthand shorthand =
      ShorthandForProperty(shorthand_id, context.features());
  const base::span<const CssPropertyId> longhands = shorthand.longhands;
  CHECK_EQ(longhands.size(), 2u);
  LonghandParser parser(shorthand, context, stream);
  scoped_refptr<const CssValue> start = parser.Parse(longhands[0]);
  if (!start) {
    return false;
  }
  scoped_refptr<const CssValue> end = parser.Parse(longhands[1]);
  if (!end) {
    end = start;
  }
  AddProperty(longhands[0], shorthand.id, std::move(start), important,
              IsImplicitProperty::kNotImplicit, properties);
  AddProperty(longhands[1], shorthand.id, std::move(end), important,
              IsImplicitProperty::kNotImplicit, properties);
  return true;
}

bool ConsumeShorthandVia4Longhands(CssPropertyId shorthand_id,
                                   bool important,
                                   const CssParserContext& context,
                                   CssTokenStream& stream,
                                   std::vector<CssPropertyValue>& properties) {
  const StylePropertyShorthand shorthand =
      ShorthandForProperty(shorthand_id, context.features());
  const base::span<const CssPropertyId> longhands = shorthand.longhands;
  CHECK_EQ(longhands.size(), 4u);
  LonghandParser parser(shorthand, context, stream);
  std::array<scoped_refptr<const CssValue>, 4> sides;
  for (size_t i = 0; i < sides.size(); ++i) {
    sides[i] = parser.Parse(longhands[i]);
    if (!sides[i]) {
      break;
    }
  }
  if (!sides[0]) {
    return false;
  }
  Complete4Sides(sides);
  for (size_t i = 0; i < sides.size(); ++i) {
    AddProperty(longhands[i], shorthand.id, std::move(sides[i]), important,
                IsImplicitProperty::kNotImplicit, properties);
  }
  return true;
}

bool ConsumeShorthandGreedilyViaLonghands(
    CssPropertyId shorthand,
    bool important,
    const CssParserContext& context,
    CssTokenStream& stream,
    std::vector<CssPropertyValue>& properties) {
  return ConsumeGreedily(
      shorthand, important, context, stream, properties,
      [](CssPropertyId) -> scoped_refptr<const CssValue> {
        return base::MakeRefCounted<CssWideKeywordValue>(CssValueId::kInitial);
      });
}

bool ConsumeShorthandGreedilyWithInitialValues(
    CssPropertyId shorthand,
    bool important,
    const CssParserContext& context,
    CssTokenStream& stream,
    std::vector<CssPropertyValue>& properties) {
  return ConsumeGreedily(shorthand, important, context, stream, properties,
                         &InitialCssValue);
}

void Complete4Sides(std::array<scoped_refptr<const CssValue>, 4>& sides) {
  DCHECK(sides[0]);
  if (!sides[1]) {
    sides[1] = sides[0];
  }
  if (!sides[2]) {
    sides[2] = sides[0];
  }
  if (!sides[3]) {
    sides[3] = sides[1];
  }
}

}  // namespace mitto::css_parsing_utils
