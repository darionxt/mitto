// Copyright 2017 The Chromium Authors
// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The values of the properties of backgrounds, masks and border images.
//
// Upstream: third_party/blink/renderer/core/css/properties/css_parsing_utils.cc
// Upstream: third_party/blink/renderer/core/css/properties/longhands/longhands_custom.cc
// Upstream: third_party/blink/renderer/core/css/properties/shorthands/shorthands_custom.cc

#include <optional>
#include <utility>
#include <vector>

#include "base/memory/scoped_refptr.h"
#include "mitto/css/css_background_parsing.h"
#include "mitto/css/css_box_parsing.h"
#include "mitto/css/css_image_parsing.h"
#include "mitto/css/css_initial_value.h"
#include "mitto/css/css_parser_context.h"
#include "mitto/css/css_parser_local_context.h"
#include "mitto/css/css_parsing_utils.h"
#include "mitto/css/css_position_parsing.h"
#include "mitto/css/css_property_id.h"
#include "mitto/css/css_property_parsers.h"
#include "mitto/css/css_property_value.h"
#include "mitto/css/css_shape_parsing.h"
#include "mitto/css/css_token_stream.h"
#include "mitto/css/css_value.h"
#include "mitto/css/css_value_id.h"

namespace mitto::css_property_parsers {

namespace {

using css_parsing_utils::BorderImageComponents;
using css_parsing_utils::ConsumeCommaSeparatedList;
using css_parsing_utils::DefaultFill;
using css_parsing_utils::ThreeValuePosition;

scoped_refptr<const CssValue> ParseImages(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  return ConsumeCommaSeparatedList(stream, [&] {
    return css_parsing_utils::ConsumeImageOrNone(stream, context,
                                                 local_context);
  });
}

scoped_refptr<const CssValue> ParseRepeatStyles(CssTokenStream& stream) {
  return ConsumeCommaSeparatedList(
      stream, [&] { return css_parsing_utils::ConsumeRepeatStyle(stream); });
}

scoped_refptr<const CssValue> ParsePositionsX(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  return ConsumeCommaSeparatedList(stream, [&] {
    return css_parsing_utils::ConsumeBackgroundPositionLonghand(
        stream, context, local_context, CssValueId::kLeft, CssValueId::kRight);
  });
}

scoped_refptr<const CssValue> ParsePositionsY(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  return ConsumeCommaSeparatedList(stream, [&] {
    return css_parsing_utils::ConsumeBackgroundPositionLonghand(
        stream, context, local_context, CssValueId::kTop, CssValueId::kBottom);
  });
}

// The longhands of a border image, in the order of BorderImageComponents.
struct BorderImageLonghands {
  CssPropertyId source;
  CssPropertyId slice;
  CssPropertyId width;
  CssPropertyId outset;
  CssPropertyId repeat;
};

bool ParseBorderImageShorthand(CssPropertyId shorthand,
                               const BorderImageLonghands& longhands,
                               DefaultFill default_fill,
                               bool important,
                               CssTokenStream& stream,
                               const CssParserContext& context,
                               CssParserLocalContext& local_context,
                               std::vector<CssPropertyValue>& properties) {
  std::optional<BorderImageComponents> components =
      css_parsing_utils::ConsumeBorderImageComponents(
          stream, context, local_context, default_fill);
  if (!components) {
    return false;
  }
  const auto add = [&](CssPropertyId longhand,
                       scoped_refptr<const CssValue> value) {
    css_parsing_utils::AddProperty(
        longhand, shorthand,
        value ? std::move(value) : InitialCssValue(longhand), important,
        css_parsing_utils::IsImplicitProperty::kNotImplicit, properties);
  };
  add(longhands.source, std::move(components->source));
  add(longhands.slice, std::move(components->slice));
  add(longhands.width, std::move(components->width));
  add(longhands.outset, std::move(components->outset));
  add(longhands.repeat, std::move(components->repeat));
  return true;
}

}  // namespace

bool ParseBackground(bool important,
                     CssTokenStream& stream,
                     const CssParserContext& context,
                     CssParserLocalContext& local_context,
                     std::vector<CssPropertyValue>& properties) {
  return css_parsing_utils::ParseBackgroundOrMask(important, stream, context,
                                                  local_context, properties);
}

scoped_refptr<const CssValue> ParseBackgroundAttachment(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  return ConsumeCommaSeparatedList(stream, [&] {
    return css_parsing_utils::ConsumeBackgroundAttachment(stream);
  });
}

scoped_refptr<const CssValue> ParseBackgroundBlendMode(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  return ConsumeCommaSeparatedList(stream, [&] {
    return css_parsing_utils::ConsumeBackgroundBlendMode(stream);
  });
}

// -webkit-background-clip does not take `border-area`.
scoped_refptr<const CssValue> ParseBackgroundClip(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  return ConsumeCommaSeparatedList(stream, [&] {
    return css_parsing_utils::ConsumeBackgroundClip(
        stream, context,
        /*allows_border_area=*/!local_context.UseAliasParsing());
  });
}

scoped_refptr<const CssValue> ParseBackgroundImage(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  return ParseImages(stream, context, local_context);
}

// -webkit-background-origin also takes `border`, `padding` and `content`:
// https://crbug.com/604023
scoped_refptr<const CssValue> ParseBackgroundOrigin(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  return ConsumeCommaSeparatedList(
      stream, [&]() -> scoped_refptr<const CssValue> {
        if (local_context.UseAliasParsing()) {
          return css_parsing_utils::ConsumePrefixedBackgroundBox(
              stream, /*allows_text=*/false);
        }
        return css_parsing_utils::ConsumeVisualBox(stream);
      });
}

bool ParseBackgroundPosition(bool important,
                             CssTokenStream& stream,
                             const CssParserContext& context,
                             CssParserLocalContext& local_context,
                             std::vector<CssPropertyValue>& properties) {
  return css_parsing_utils::ParseBackgroundOrMaskPosition(
      CssPropertyId::kBackgroundPosition, important, stream, context,
      local_context, ThreeValuePosition::kAllow, properties);
}

scoped_refptr<const CssValue> ParseBackgroundPositionX(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  return ParsePositionsX(stream, context, local_context);
}

scoped_refptr<const CssValue> ParseBackgroundPositionY(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  return ParsePositionsY(stream, context, local_context);
}

scoped_refptr<const CssValue> ParseBackgroundRepeat(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  return ParseRepeatStyles(stream);
}

bool ParseBorderImage(bool important,
                      CssTokenStream& stream,
                      const CssParserContext& context,
                      CssParserLocalContext& local_context,
                      std::vector<CssPropertyValue>& properties) {
  return ParseBorderImageShorthand(
      CssPropertyId::kBorderImage,
      {.source = CssPropertyId::kBorderImageSource,
       .slice = CssPropertyId::kBorderImageSlice,
       .width = CssPropertyId::kBorderImageWidth,
       .outset = CssPropertyId::kBorderImageOutset,
       .repeat = CssPropertyId::kBorderImageRepeat},
      DefaultFill::kNoFill, important, stream, context, local_context,
      properties);
}

scoped_refptr<const CssValue> ParseBorderImageRepeat(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  return css_parsing_utils::ConsumeBorderImageRepeat(stream);
}

scoped_refptr<const CssValue> ParseBorderImageSlice(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  return css_parsing_utils::ConsumeBorderImageSlice(
      stream, context, local_context, DefaultFill::kNoFill);
}

bool ParseMask(bool important,
               CssTokenStream& stream,
               const CssParserContext& context,
               CssParserLocalContext& local_context,
               std::vector<CssPropertyValue>& properties) {
  return css_parsing_utils::ParseBackgroundOrMask(important, stream, context,
                                                  local_context, properties);
}

scoped_refptr<const CssValue> ParseMaskClip(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  return ConsumeCommaSeparatedList(
      stream, [&]() -> scoped_refptr<const CssValue> {
        if (local_context.UseAliasParsing()) {
          return css_parsing_utils::ConsumePrefixedBackgroundBox(
              stream, /*allows_text=*/true);
        }
        return css_parsing_utils::ConsumeCoordBoxOrNoClip(stream);
      });
}

scoped_refptr<const CssValue> ParseMaskComposite(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  return ConsumeCommaSeparatedList(stream, [&] {
    return local_context.UseAliasParsing()
               ? css_parsing_utils::ConsumePrefixedMaskComposite(stream)
               : css_parsing_utils::ConsumeMaskComposite(stream);
  });
}

scoped_refptr<const CssValue> ParseMaskImage(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  return ParseImages(stream, context, local_context);
}

scoped_refptr<const CssValue> ParseMaskMode(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  return ConsumeCommaSeparatedList(
      stream, [&] { return css_parsing_utils::ConsumeMaskMode(stream); });
}

scoped_refptr<const CssValue> ParseMaskOrigin(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  return ConsumeCommaSeparatedList(
      stream, [&]() -> scoped_refptr<const CssValue> {
        if (local_context.UseAliasParsing()) {
          return css_parsing_utils::ConsumePrefixedBackgroundBox(
              stream, /*allows_text=*/false);
        }
        return css_parsing_utils::ConsumeCoordBox(stream);
      });
}

// Only -webkit-mask-position takes three values.
bool ParseMaskPosition(bool important,
                       CssTokenStream& stream,
                       const CssParserContext& context,
                       CssParserLocalContext& local_context,
                       std::vector<CssPropertyValue>& properties) {
  return css_parsing_utils::ParseBackgroundOrMaskPosition(
      CssPropertyId::kMaskPosition, important, stream, context, local_context,
      local_context.UseAliasParsing() ? ThreeValuePosition::kAllow
                                      : ThreeValuePosition::kForbid,
      properties);
}

scoped_refptr<const CssValue> ParseMaskRepeat(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  return ParseRepeatStyles(stream);
}

bool ParseWebkitMaskBoxImage(bool important,
                             CssTokenStream& stream,
                             const CssParserContext& context,
                             CssParserLocalContext& local_context,
                             std::vector<CssPropertyValue>& properties) {
  return ParseBorderImageShorthand(
      CssPropertyId::kWebkitMaskBoxImage,
      {.source = CssPropertyId::kWebkitMaskBoxImageSource,
       .slice = CssPropertyId::kWebkitMaskBoxImageSlice,
       .width = CssPropertyId::kWebkitMaskBoxImageWidth,
       .outset = CssPropertyId::kWebkitMaskBoxImageOutset,
       .repeat = CssPropertyId::kWebkitMaskBoxImageRepeat},
      DefaultFill::kFill, important, stream, context, local_context,
      properties);
}

scoped_refptr<const CssValue> ParseWebkitMaskBoxImageRepeat(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  return css_parsing_utils::ConsumeBorderImageRepeat(stream);
}

scoped_refptr<const CssValue> ParseWebkitMaskBoxImageSlice(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  return css_parsing_utils::ConsumeBorderImageSlice(
      stream, context, local_context, DefaultFill::kNoFill);
}

scoped_refptr<const CssValue> ParseWebkitMaskPositionX(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  return ParsePositionsX(stream, context, local_context);
}

scoped_refptr<const CssValue> ParseWebkitMaskPositionY(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  return ParsePositionsY(stream, context, local_context);
}

}  // namespace mitto::css_property_parsers
