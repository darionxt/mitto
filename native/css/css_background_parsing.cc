// Copyright (C) 2012 Nokia Corporation and/or its subsidiary(-ies)
//
// This library is free software; you can redistribute it and/or
// modify it under the terms of the GNU Library General Public
// License as published by the Free Software Foundation; either
// version 2 of the License, or (at your option) any later version.
//
// This library is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
// Library General Public License for more details.
//
// You should have received a copy of the GNU Library General Public License
// along with this library; see the file COPYING.LIB.  If not, write to
// the Free Software Foundation, Inc., 51 Franklin Street, Fifth Floor,
// Boston, MA 02110-1301, USA.
//
// Copyright 2017 The Chromium Authors
// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/css/css_border_image.cc
// Upstream: third_party/blink/renderer/core/css/properties/css_parsing_utils.cc
// Upstream: third_party/blink/renderer/core/css/properties/css_parsing_utils.h
// Upstream: third_party/blink/renderer/core/css/properties/shorthands/shorthands_custom.cc

#include "mitto/css/css_background_parsing.h"

#include <stddef.h>

#include <array>

#include "base/check.h"
#include "base/check_op.h"
#include "base/containers/span.h"
#include "base/notreached.h"
#include "mitto/css/css_border_image_slice_value.h"
#include "mitto/css/css_box_parsing.h"
#include "mitto/css/css_color_parsing.h"
#include "mitto/css/css_identifier_value.h"
#include "mitto/css/css_image_parsing.h"
#include "mitto/css/css_initial_value.h"
#include "mitto/css/css_math_expression.h"
#include "mitto/css/css_parser_context.h"
#include "mitto/css/css_parser_local_context.h"
#include "mitto/css/css_parser_mode.h"
#include "mitto/css/css_primitive_value.h"
#include "mitto/css/css_quad_value.h"
#include "mitto/css/css_repeat_style_value.h"
#include "mitto/css/css_shape_parsing.h"
#include "mitto/css/css_shape_values.h"
#include "mitto/css/css_shorthand_parsing.h"
#include "mitto/css/css_token.h"
#include "mitto/css/css_value_pair.h"
#include "mitto/css/css_wide_keyword_value.h"
#include "mitto/css/style_property_shorthand.h"

namespace mitto::css_parsing_utils {

namespace {

using IdenticalValuesPolicy = CssValuePair::IdenticalValuesPolicy;

bool IsKeyword(const CssValue& value, CssValueId id) {
  const auto* const identifier = DynamicTo<CssIdentifierValue>(&value);
  return identifier && identifier->value_id() == id;
}

// The value itself if there is one, as Blink keeps the layers of a property
// in a list only if there are more.
scoped_refptr<const CssValue> SingleValueOrList(CssValueList::Values values) {
  if (values.size() == 1) {
    return std::move(values.front());
  }
  return base::MakeRefCounted<CssValueList>(CssValueList::Separator::kComma,
                                            std::move(values));
}

// A property with a -webkit- prefix takes one size for both axes.
scoped_refptr<const CssValue> ConsumeBackgroundSize(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context,
    bool is_legacy) {
  if (scoped_refptr<const CssValue> keyword =
          ConsumeIdent<CssValueId::kContain, CssValueId::kCover>(stream)) {
    return keyword;
  }
  const auto consume_size = [&]() -> scoped_refptr<const CssValue> {
    if (scoped_refptr<const CssValue> keyword =
            ConsumeIdent<CssValueId::kAuto>(stream)) {
      return keyword;
    }
    return ConsumeLengthOrPercent(stream, context, local_context,
                                  CssValueRange::kNonNegative);
  };
  scoped_refptr<const CssValue> horizontal = consume_size();
  if (!horizontal) {
    return nullptr;
  }
  scoped_refptr<const CssValue> vertical;
  if (!stream.AtEnd()) {
    vertical = consume_size();
  } else if (is_legacy) {
    vertical = horizontal;
  }
  if (!vertical) {
    // As in Blink, where a comma after the size changes what it means.
    if (is_legacy) {
      return horizontal;
    }
    vertical = base::MakeRefCounted<CssIdentifierValue>(CssValueId::kAuto);
  }
  if (IsKeyword(*horizontal, CssValueId::kAuto) &&
      IsKeyword(*vertical, CssValueId::kAuto)) {
    return horizontal;
  }
  return base::MakeRefCounted<CssValuePair>(
      std::move(horizontal), std::move(vertical),
      IdenticalValuesPolicy::kKeepIdenticalValues);
}

// A layer of a property of background or mask that does not need to know of
// the others.
scoped_refptr<const CssValue> ConsumeBackgroundComponent(
    CssPropertyId property,
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  switch (property) {
    case CssPropertyId::kBackgroundClip:
      return ConsumeBackgroundClip(stream, context,
                                   /*allows_border_area=*/true);
    case CssPropertyId::kBackgroundAttachment:
      return ConsumeBackgroundAttachment(stream);
    case CssPropertyId::kBackgroundOrigin:
      return ConsumeVisualBox(stream);
    case CssPropertyId::kBackgroundImage:
    case CssPropertyId::kMaskImage:
      return ConsumeImageOrNone(stream, context, local_context);
    case CssPropertyId::kBackgroundColor:
      return ConsumeColor(stream, context, local_context);
    case CssPropertyId::kMaskClip:
      return local_context.UseAliasParsing()
                 ? ConsumePrefixedBackgroundBox(stream, /*allows_text=*/true)
                 : ConsumeCoordBoxOrNoClip(stream);
    case CssPropertyId::kMaskOrigin:
      return local_context.UseAliasParsing()
                 ? ConsumePrefixedBackgroundBox(stream, /*allows_text=*/false)
                 : ConsumeCoordBox(stream);
    case CssPropertyId::kBackgroundRepeat:
    case CssPropertyId::kMaskRepeat:
      return ConsumeRepeatStyle(stream);
    case CssPropertyId::kMaskComposite:
      return ConsumeMaskComposite(stream);
    case CssPropertyId::kMaskMode:
      return ConsumeMaskMode(stream);
    default:
      NOTREACHED();
  }
}

bool IsPositionX(CssPropertyId property) {
  return property == CssPropertyId::kBackgroundPositionX ||
         property == CssPropertyId::kWebkitMaskPositionX;
}
bool IsPositionY(CssPropertyId property) {
  return property == CssPropertyId::kBackgroundPositionY ||
         property == CssPropertyId::kWebkitMaskPositionY;
}
bool IsSize(CssPropertyId property) {
  return property == CssPropertyId::kBackgroundSize ||
         property == CssPropertyId::kMaskSize;
}
bool IsOrigin(CssPropertyId property) {
  return property == CssPropertyId::kBackgroundOrigin ||
         property == CssPropertyId::kMaskOrigin;
}
bool IsClip(CssPropertyId property) {
  return property == CssPropertyId::kBackgroundClip ||
         property == CssPropertyId::kMaskClip;
}

// What one layer of background or mask says, by the index of the longhand.
// Null for those that it leaves out.
using Layer = std::vector<scoped_refptr<const CssValue>>;

// Consumes one layer, or returns nullopt for what is none.
std::optional<Layer> ConsumeLayer(base::span<const CssPropertyId> longhands,
                                  CssTokenStream& stream,
                                  const CssParserContext& context,
                                  CssParserLocalContext& local_context) {
  Layer layer(longhands.size());
  bool found_any = false;
  bool found_property;
  do {
    found_property = false;
    // Whether a size may follow, which the position has to be right before.
    bool is_after_position = false;
    for (size_t i = 0; i < longhands.size(); ++i) {
      const CssPropertyId longhand = longhands[i];
      // A position sets both of its longhands at once.
      if (layer[i] || IsPositionY(longhand)) {
        continue;
      }
      if (IsPositionX(longhand)) {
        std::optional<CssPosition> position =
            ConsumePosition(stream, context, local_context,
                            UnitlessQuirk::kForbid, ThreeValuePosition::kAllow);
        if (!position) {
          continue;
        }
        is_after_position = true;
        CHECK(IsPositionY(longhands[i + 1]));
        layer[i] = std::move(position->x);
        layer[i + 1] = std::move(position->y);
      } else if (IsSize(longhand)) {
        if (!ConsumeSlashIncludingWhitespace(stream)) {
          continue;
        }
        layer[i] = ConsumeBackgroundSize(stream, context, local_context,
                                         /*is_legacy=*/false);
        if (!layer[i] || !is_after_position) {
          return std::nullopt;
        }
      } else {
        layer[i] = ConsumeBackgroundComponent(longhand, stream, context,
                                              local_context);
      }
      if (layer[i]) {
        found_property = true;
        found_any = true;
      }
    }
  } while (found_property && !stream.AtEnd() &&
           stream.Peek().type != CssTokenType::kComma);
  return found_any ? std::optional(std::move(layer)) : std::nullopt;
}

// `border-area` alone or with `text`, which background-origin does not have.
bool IsBorderAreaClip(const CssValue* clip) {
  return clip && (IsKeyword(*clip, CssValueId::kBorderArea) ||
                  IsA<CssValuePair>(*clip));
}

// What a longhand that the layer leaves out is set to.
scoped_refptr<const CssValue> ImpliedValue(
    CssPropertyId shorthand,
    CssPropertyId longhand,
    const scoped_refptr<const CssValue>& origin,
    const scoped_refptr<const CssValue>& clip) {
  if (IsClip(longhand) && origin) {
    return origin;
  }
  // https://drafts.csswg.org/css-backgrounds-4/#propdef-background
  if (longhand == CssPropertyId::kBackgroundOrigin &&
      IsBorderAreaClip(clip.get())) {
    return base::MakeRefCounted<CssIdentifierValue>(CssValueId::kBorderBox);
  }
  return shorthand == CssPropertyId::kMask
             ? InitialCssValue(longhand)
             : base::MakeRefCounted<CssWideKeywordValue>(CssValueId::kInitial);
}

scoped_refptr<const CssIdentifierValue> ConsumeRepeatStyleIdent(
    CssTokenStream& stream) {
  return ConsumeIdent<CssValueId::kRepeat, CssValueId::kNoRepeat,
                      CssValueId::kRound, CssValueId::kSpace>(stream);
}

// One to four values that `consume` consumes, as the four sides of a box.
template <typename Consume>
scoped_refptr<const CssQuadValue> ConsumeQuad(Consume consume) {
  std::array<scoped_refptr<const CssValue>, 4> sides;
  for (scoped_refptr<const CssValue>& side : sides) {
    side = consume();
    if (!side) {
      break;
    }
  }
  if (!sides[0]) {
    return nullptr;
  }
  Complete4Sides(sides);
  return base::MakeRefCounted<CssQuadValue>(
      std::move(sides[0]), std::move(sides[1]), std::move(sides[2]),
      std::move(sides[3]),
      CssQuadValue::TypeForSerialization::kSerializeAsQuad);
}

// Consumes a slice with the width and the outset after it. Leaves the stream
// where it was and returns false without one, and returns false in the middle
// of one that does not go on as it must.
bool ConsumeBorderImageSizes(CssTokenStream& stream,
                             const CssParserContext& context,
                             CssParserLocalContext& local_context,
                             DefaultFill default_fill,
                             BorderImageComponents& components) {
  stream.EnsureLookAhead();
  const CssTokenStream::State start = stream.Save();
  components.slice =
      ConsumeBorderImageSlice(stream, context, local_context, default_fill);
  if (!components.slice) {
    stream.Restore(start);
    return false;
  }
  if (!ConsumeSlashIncludingWhitespace(stream)) {
    return true;
  }
  components.width = ConsumeBorderImageWidth(stream, context, local_context);
  if (ConsumeSlashIncludingWhitespace(stream)) {
    components.outset =
        ConsumeBorderImageOutset(stream, context, local_context);
    if (components.outset) {
      return true;
    }
  } else if (components.width) {
    return true;
  }
  stream.Restore(start);
  return false;
}

// An image may be larger than its area, which makes what its percentages are of
// negative. As in Blink, a value says so if it comes from a declaration of both
// positions alone, and not from one of them or from `background`.
void AllowNegativePercentageBase(scoped_refptr<const CssValue>& position) {
  if (const auto* const function =
          DynamicTo<CssMathFunctionValue>(position.get())) {
    position = base::MakeRefCounted<CssMathFunctionValue>(
        function->function(), CssMathFunctionValue::PercentageBase::kAny);
  }
}

}  // namespace

scoped_refptr<const CssValue> ConsumeBackgroundAttachment(
    CssTokenStream& stream) {
  return ConsumeIdent<CssValueId::kScroll, CssValueId::kFixed,
                      CssValueId::kLocal>(stream);
}

scoped_refptr<const CssValue> ConsumeBackgroundBlendMode(
    CssTokenStream& stream) {
  return ConsumeIdent<
      CssValueId::kNormal, CssValueId::kMultiply, CssValueId::kScreen,
      CssValueId::kOverlay, CssValueId::kDarken, CssValueId::kLighten,
      CssValueId::kColorDodge, CssValueId::kColorBurn, CssValueId::kHardLight,
      CssValueId::kSoftLight, CssValueId::kDifference, CssValueId::kExclusion,
      CssValueId::kHue, CssValueId::kSaturation, CssValueId::kColor,
      CssValueId::kLuminosity>(stream);
}

scoped_refptr<const CssValue> ConsumeBackgroundClip(
    CssTokenStream& stream,
    const CssParserContext& context,
    bool allows_border_area) {
  if (scoped_refptr<const CssValue> box = ConsumeVisualBox(stream)) {
    return box;
  }
  allows_border_area =
      allows_border_area &&
      context.features().IsEnabled(
          bindings::RuntimeFeature::kCSSBackgroundClipBorderArea);
  scoped_refptr<const CssValue> text = ConsumeIdent<CssValueId::kText>(stream);
  scoped_refptr<const CssValue> border_area;
  if (allows_border_area) {
    border_area = ConsumeIdent<CssValueId::kBorderArea>(stream);
  }
  if (!text) {
    text = ConsumeIdent<CssValueId::kText>(stream);
  }
  if (text && border_area) {
    return base::MakeRefCounted<CssValuePair>(
        std::move(border_area), std::move(text),
        IdenticalValuesPolicy::kDropIdenticalValues);
  }
  return text ? text : border_area;
}

scoped_refptr<const CssValue> ConsumeMaskComposite(CssTokenStream& stream) {
  return ConsumeIdent<CssValueId::kAdd, CssValueId::kSubtract,
                      CssValueId::kIntersect, CssValueId::kExclude>(stream);
}

scoped_refptr<const CssValue> ConsumeMaskMode(CssTokenStream& stream) {
  return ConsumeIdent<CssValueId::kAlpha, CssValueId::kLuminance,
                      CssValueId::kMatchSource>(stream);
}

scoped_refptr<const CssValue> ConsumeCoordBoxOrNoClip(CssTokenStream& stream) {
  if (stream.Peek().Id() == CssValueId::kNoClip) {
    return ConsumeIdent(stream);
  }
  return ConsumeCoordBox(stream);
}

scoped_refptr<const CssValue> ConsumeRepeatStyle(CssTokenStream& stream) {
  if (const scoped_refptr<const CssIdentifierValue> axis =
          ConsumeIdent<CssValueId::kRepeatX, CssValueId::kRepeatY>(stream)) {
    return base::MakeRefCounted<CssRepeatStyleValue>(axis->value_id());
  }
  const scoped_refptr<const CssIdentifierValue> x =
      ConsumeRepeatStyleIdent(stream);
  if (!x) {
    return nullptr;
  }
  const scoped_refptr<const CssIdentifierValue> y =
      ConsumeRepeatStyleIdent(stream);
  return base::MakeRefCounted<CssRepeatStyleValue>(
      x->value_id(), y ? y->value_id() : x->value_id());
}

scoped_refptr<const CssValue> ConsumePrefixedBackgroundBox(
    CssTokenStream& stream,
    bool allows_text) {
  if (allows_text && stream.Peek().Id() == CssValueId::kText) {
    return ConsumeIdent(stream);
  }
  return ConsumeIdent<CssValueId::kBorder, CssValueId::kBorderBox,
                      CssValueId::kContent, CssValueId::kContentBox,
                      CssValueId::kPadding, CssValueId::kPaddingBox>(stream);
}

scoped_refptr<const CssValue> ConsumePrefixedMaskComposite(
    CssTokenStream& stream) {
  return ConsumeIdent<CssValueId::kClear, CssValueId::kCopy,
                      CssValueId::kSourceOver, CssValueId::kSourceIn,
                      CssValueId::kSourceOut, CssValueId::kSourceAtop,
                      CssValueId::kDestinationOver, CssValueId::kDestinationIn,
                      CssValueId::kDestinationOut, CssValueId::kDestinationAtop,
                      CssValueId::kXor, CssValueId::kPlusLighter>(stream);
}

scoped_refptr<const CssValue> ConsumeBackgroundPositionLonghand(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context,
    CssValueId start,
    CssValueId end) {
  if (!context.features().IsEnabled(
          bindings::RuntimeFeature::kSideRelativeBackgroundPosition)) {
    return ConsumePositionLonghand(stream, context, local_context, start, end);
  }
  const CssValueId id = stream.Peek().Id();
  scoped_refptr<const CssValue> origin;
  if (id == start || id == end || id == CssValueId::kCenter) {
    origin = ConsumeIdent(stream);
  }
  if (origin && id == CssValueId::kCenter) {
    return origin;
  }
  scoped_refptr<const CssValue> offset = ConsumeLengthOrPercent(
      stream, context, local_context, CssValueRange::kAll);
  if (origin && offset) {
    return base::MakeRefCounted<CssValuePair>(
        std::move(origin), std::move(offset),
        IdenticalValuesPolicy::kDropIdenticalValues);
  }
  return origin ? origin : offset;
}

scoped_refptr<const CssValue> ParseBackgroundSize(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  return ConsumeCommaSeparatedList(stream, [&] {
    return ConsumeBackgroundSize(stream, context, local_context,
                                 local_context.UseAliasParsing());
  });
}

scoped_refptr<const CssValue> ParseMaskSize(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  return ConsumeCommaSeparatedList(stream, [&] {
    return ConsumeBackgroundSize(stream, context, local_context,
                                 /*is_legacy=*/false);
  });
}

bool ParseBackgroundOrMask(bool important,
                           CssTokenStream& stream,
                           const CssParserContext& context,
                           CssParserLocalContext& local_context,
                           std::vector<CssPropertyValue>& properties) {
  const CssPropertyId shorthand = local_context.CurrentShorthand();
  CHECK(shorthand == CssPropertyId::kBackground ||
        shorthand == CssPropertyId::kMask);
  const base::span<const CssPropertyId> longhands =
      ShorthandForProperty(shorthand, context.features()).longhands;

  std::vector<CssValueList::Values> values(longhands.size());
  bool has_color = false;
  do {
    std::optional<Layer> layer =
        ConsumeLayer(longhands, stream, context, local_context);
    // The last layer alone may have a color.
    if (!layer || has_color) {
      return false;
    }
    scoped_refptr<const CssValue> origin;
    scoped_refptr<const CssValue> clip;
    for (size_t i = 0; i < longhands.size(); ++i) {
      if (IsOrigin(longhands[i])) {
        origin = (*layer)[i];
      } else if (longhands[i] == CssPropertyId::kBackgroundClip) {
        clip = (*layer)[i];
      } else if (longhands[i] == CssPropertyId::kBackgroundColor) {
        has_color = (*layer)[i] != nullptr;
      }
    }
    for (size_t i = 0; i < longhands.size(); ++i) {
      values[i].push_back(
          (*layer)[i] ? std::move((*layer)[i])
                      : ImpliedValue(shorthand, longhands[i], origin, clip));
    }
  } while (ConsumeCommaIncludingWhitespace(stream));

  for (size_t i = 0; i < longhands.size(); ++i) {
    AddProperty(longhands[i], shorthand,
                longhands[i] == CssPropertyId::kBackgroundColor
                    ? std::move(values[i].back())
                    : SingleValueOrList(std::move(values[i])),
                important, IsImplicitProperty::kNotImplicit, properties);
  }
  return true;
}

bool ParseBackgroundOrMaskPosition(CssPropertyId shorthand,
                                   bool important,
                                   CssTokenStream& stream,
                                   const CssParserContext& context,
                                   CssParserLocalContext& local_context,
                                   ThreeValuePosition three_values,
                                   std::vector<CssPropertyValue>& properties) {
  CssValueList::Values x;
  CssValueList::Values y;
  do {
    std::optional<CssPosition> position = ConsumePosition(
        stream, context, local_context, UnitlessQuirk::kAllow, three_values);
    if (!position) {
      return false;
    }
    AllowNegativePercentageBase(position->x);
    AllowNegativePercentageBase(position->y);
    x.push_back(std::move(position->x));
    y.push_back(std::move(position->y));
  } while (ConsumeCommaIncludingWhitespace(stream));
  const base::span<const CssPropertyId> longhands =
      ShorthandForProperty(shorthand, context.features()).longhands;
  CHECK_EQ(longhands.size(), 2u);
  AddProperty(longhands[0], shorthand, SingleValueOrList(std::move(x)),
              important, IsImplicitProperty::kNotImplicit, properties);
  AddProperty(longhands[1], shorthand, SingleValueOrList(std::move(y)),
              important, IsImplicitProperty::kNotImplicit, properties);
  return true;
}

BorderImageComponents::BorderImageComponents() = default;
BorderImageComponents::BorderImageComponents(BorderImageComponents&&) = default;
BorderImageComponents& BorderImageComponents::operator=(
    BorderImageComponents&&) = default;
BorderImageComponents::~BorderImageComponents() = default;

std::optional<BorderImageComponents> ConsumeBorderImageComponents(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context,
    DefaultFill default_fill) {
  std::optional<BorderImageComponents> result(std::in_place);
  BorderImageComponents& components = *result;
  do {
    if (!components.source) {
      components.source = ConsumeImageOrNone(stream, context, local_context);
      if (components.source) {
        continue;
      }
    }
    if (!components.repeat) {
      components.repeat = ConsumeBorderImageRepeat(stream);
      if (components.repeat) {
        continue;
      }
    }
    if (components.slice ||
        !ConsumeBorderImageSizes(stream, context, local_context, default_fill,
                                 components)) {
      break;
    }
  } while (!stream.AtEnd());
  if (!components.source && !components.repeat && !components.slice) {
    return std::nullopt;
  }
  return result;
}

scoped_refptr<const CssValue> ConsumeBorderImageRepeat(CssTokenStream& stream) {
  const auto consume_keyword = [&] {
    return ConsumeIdent<CssValueId::kStretch, CssValueId::kRepeat,
                        CssValueId::kSpace, CssValueId::kRound>(stream);
  };
  scoped_refptr<const CssValue> horizontal = consume_keyword();
  if (!horizontal) {
    return nullptr;
  }
  scoped_refptr<const CssValue> vertical = consume_keyword();
  if (!vertical) {
    vertical = horizontal;
  }
  return base::MakeRefCounted<CssValuePair>(
      std::move(horizontal), std::move(vertical),
      IdenticalValuesPolicy::kDropIdenticalValues);
}

scoped_refptr<const CssValue> ConsumeBorderImageSlice(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context,
    DefaultFill default_fill) {
  const bool is_fill_first = ConsumeIdent<CssValueId::kFill>(stream) != nullptr;
  scoped_refptr<const CssQuadValue> slices =
      ConsumeQuad([&]() -> scoped_refptr<const CssValue> {
        if (scoped_refptr<const CssValue> percentage = ConsumePercent(
                stream, context, local_context, CssValueRange::kNonNegative)) {
          return percentage;
        }
        return ConsumeNumber(stream, context, local_context,
                             CssValueRange::kNonNegative);
      });
  if (!slices) {
    return nullptr;
  }
  const bool is_fill_last = ConsumeIdent<CssValueId::kFill>(stream) != nullptr;
  if (is_fill_first && is_fill_last) {
    return nullptr;
  }
  return base::MakeRefCounted<CssBorderImageSliceValue>(
      std::move(slices),
      is_fill_first || is_fill_last || default_fill == DefaultFill::kFill);
}

scoped_refptr<const CssValue> ConsumeBorderImageWidth(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  const scoped_refptr<const CssParserContext> standard_context =
      context.WithMode(CssParserMode::kHtmlStandardMode);
  return ConsumeQuad([&]() -> scoped_refptr<const CssValue> {
    if (scoped_refptr<const CssValue> number = ConsumeNumber(
            stream, context, local_context, CssValueRange::kNonNegative)) {
      return number;
    }
    if (scoped_refptr<const CssValue> length =
            ConsumeLengthOrPercent(stream, *standard_context, local_context,
                                   CssValueRange::kNonNegative)) {
      return length;
    }
    return ConsumeIdent<CssValueId::kAuto>(stream);
  });
}

scoped_refptr<const CssValue> ConsumeBorderImageOutset(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  const scoped_refptr<const CssParserContext> standard_context =
      context.WithMode(CssParserMode::kHtmlStandardMode);
  return ConsumeQuad([&]() -> scoped_refptr<const CssValue> {
    if (scoped_refptr<const CssValue> number = ConsumeNumber(
            stream, context, local_context, CssValueRange::kNonNegative)) {
      return number;
    }
    return ConsumeLength(stream, *standard_context, local_context,
                         CssValueRange::kNonNegative);
  });
}

scoped_refptr<const CssValue> ConsumeWebkitBorderImage(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  std::optional<BorderImageComponents> components =
      ConsumeBorderImageComponents(stream, context, local_context,
                                   DefaultFill::kFill);
  if (!components) {
    return nullptr;
  }
  auto& [source, slice, width, outset, repeat] = *components;
  CssValueList::Values values;
  if (source) {
    values.push_back(std::move(source));
  }
  if (width || outset) {
    CssValueList::Values sizes;
    for (scoped_refptr<const CssValue>* size : {&slice, &width, &outset}) {
      if (*size) {
        sizes.push_back(std::move(*size));
      }
    }
    values.push_back(base::MakeRefCounted<CssValueList>(
        CssValueList::Separator::kSlash, std::move(sizes)));
  } else if (slice) {
    values.push_back(std::move(slice));
  }
  if (repeat) {
    values.push_back(std::move(repeat));
  }
  return base::MakeRefCounted<CssValueList>(CssValueList::Separator::kSpace,
                                            std::move(values));
}

}  // namespace mitto::css_parsing_utils
