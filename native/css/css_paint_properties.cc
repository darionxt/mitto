// Copyright 2017 The Chromium Authors
// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The values of the properties of images, shapes, transforms, motion paths and
// SVG that have a grammar of their own, and of `content`, `cursor` and
// `list-style`.
//
// Upstream: third_party/blink/renderer/core/css/properties/css_parsing_utils.cc
// Upstream: third_party/blink/renderer/core/css/properties/longhands/longhands_custom.cc
// Upstream: third_party/blink/renderer/core/css/properties/shorthands/shorthands_custom.cc

#include <stddef.h>

#include <array>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "base/memory/scoped_refptr.h"
#include "base/notreached.h"
#include "base/numerics/safe_conversions.h"
#include "mitto/bindings/runtime_feature_set.h"
#include "mitto/css/css_axis_value.h"
#include "mitto/css/css_background_parsing.h"
#include "mitto/css/css_color_parsing.h"
#include "mitto/css/css_counter_content_value.h"
#include "mitto/css/css_custom_ident_value.h"
#include "mitto/css/css_identifier_value.h"
#include "mitto/css/css_image_parsing.h"
#include "mitto/css/css_image_values.h"
#include "mitto/css/css_math_expression.h"
#include "mitto/css/css_parser_context.h"
#include "mitto/css/css_parser_local_context.h"
#include "mitto/css/css_parser_mode.h"
#include "mitto/css/css_parsing_utils.h"
#include "mitto/css/css_position_parsing.h"
#include "mitto/css/css_primitive_value.h"
#include "mitto/css/css_property_id.h"
#include "mitto/css/css_property_parsers.h"
#include "mitto/css/css_property_value.h"
#include "mitto/css/css_shape_parsing.h"
#include "mitto/css/css_shape_values.h"
#include "mitto/css/css_text_parsing.h"
#include "mitto/css/css_token.h"
#include "mitto/css/css_token_stream.h"
#include "mitto/css/css_transform_parsing.h"
#include "mitto/css/css_uri_value.h"
#include "mitto/css/css_value.h"
#include "mitto/css/css_value_id.h"
#include "mitto/css/css_value_list.h"
#include "mitto/css/css_value_pair.h"
#include "mitto/css/css_wide_keyword_value.h"

namespace mitto {

namespace css_property_parsers {

namespace {

using bindings::RuntimeFeature;
using css_parsing_utils::ConsumeIdent;

scoped_refptr<const CssIdentifierValue> Keyword(CssValueId id) {
  return base::MakeRefCounted<CssIdentifierValue>(id);
}

scoped_refptr<const CssValue> SpaceSeparated(CssValueList::Values values) {
  return base::MakeRefCounted<CssValueList>(CssValueList::Separator::kSpace,
                                            std::move(values));
}

void AddLonghand(CssPropertyId longhand,
                 CssPropertyId shorthand,
                 scoped_refptr<const CssValue> value,
                 bool important,
                 std::vector<CssPropertyValue>& properties) {
  css_parsing_utils::AddProperty(
      longhand, shorthand, std::move(value), important,
      css_parsing_utils::IsImplicitProperty::kNotImplicit, properties);
}

// A position that may stand where the property also takes `keywords`.
template <CssValueId... keywords>
scoped_refptr<const CssValue> ConsumeKeywordOrPosition(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  if (scoped_refptr<const CssValue> keyword =
          ConsumeIdent<keywords...>(stream)) {
    return keyword;
  }
  return css_parsing_utils::ConsumePositionPair(stream, context, local_context);
}

// <length-percentage> as an attribute of an SVG element has it, where a number
// without a unit is one of user units.
scoped_refptr<const CssValue> ConsumeSvgLength(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context,
    CssValueRange range) {
  return css_parsing_utils::ConsumeLengthOrPercent(
      stream, *context.WithMode(CssParserMode::kSvgAttributeMode),
      local_context, range);
}

scoped_refptr<const CssValue> ConsumeMarker(CssTokenStream& stream,
                                            const CssParserContext& context) {
  if (stream.Peek().Id() == CssValueId::kNone) {
    return ConsumeIdent(stream);
  }
  return css_parsing_utils::ConsumeUrl(stream, context);
}

// counter() or counters(), or null for anything else.
scoped_refptr<const CssValue> ConsumeCounterContent(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  const CssValueId function = stream.Peek().FunctionId();
  if (function != CssValueId::kCounter && function != CssValueId::kCounters) {
    return nullptr;
  }
  scoped_refptr<const CssCustomIdentValue> identifier;
  scoped_refptr<const CssValue> list_style;
  std::optional<std::u16string> separator;
  {
    CssTokenStream::RestoringBlockGuard guard(stream);
    stream.ConsumeWhitespace();
    identifier =
        css_parsing_utils::ConsumeCustomIdent(stream, context, local_context);
    if (!identifier) {
      return nullptr;
    }
    if (function == CssValueId::kCounters) {
      if (!css_parsing_utils::ConsumeCommaIncludingWhitespace(stream) ||
          stream.Peek().type != CssTokenType::kString) {
        return nullptr;
      }
      separator = stream.ConsumeIncludingWhitespace().value;
    }
    if (!css_parsing_utils::ConsumeCommaIncludingWhitespace(stream)) {
      list_style = base::MakeRefCounted<CssCustomIdentValue>(u"decimal");
    } else if (stream.Peek().Id() == CssValueId::kNone) {
      // As CSS 2.1 has it: https://github.com/w3c/csswg-drafts/issues/5795
      stream.ConsumeIncludingWhitespace();
      list_style = base::MakeRefCounted<CssCustomIdentValue>(u"none");
    } else {
      list_style = css_parsing_utils::ConsumeCounterStyleSymbolsFunction(
          stream, context);
      if (!list_style) {
        list_style =
            css_parsing_utils::ConsumeCounterStyleName(stream, context);
      }
    }
    if (!list_style || !guard.Release()) {
      return nullptr;
    }
  }
  stream.ConsumeWhitespace();
  return base::MakeRefCounted<CssCounterContentValue>(
      std::move(identifier), std::move(list_style), std::move(separator));
}

// <content-replacement> | <content-list> has an image, a quote, a string or a
// counter at each place.
scoped_refptr<const CssValue> ConsumeContentItem(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  if (scoped_refptr<const CssValue> image =
          css_parsing_utils::ConsumeImage(stream, context, local_context)) {
    return image;
  }
  if (scoped_refptr<const CssValue> quote =
          ConsumeIdent<CssValueId::kOpenQuote, CssValueId::kCloseQuote,
                       CssValueId::kNoOpenQuote, CssValueId::kNoCloseQuote>(
              stream)) {
    return quote;
  }
  if (scoped_refptr<const CssValue> string =
          css_parsing_utils::ConsumeString(stream)) {
    return string;
  }
  return ConsumeCounterContent(stream, context, local_context);
}

// A shape with the box that a border may follow it along.
scoped_refptr<const CssValue> ConsumeShapeAndGeometryBox(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  scoped_refptr<const CssValue> shape =
      css_parsing_utils::ConsumeBasicShape(stream, context, local_context);
  if (!shape) {
    return nullptr;
  }
  scoped_refptr<const CssValue> box =
      css_parsing_utils::ConsumeGeometryBoxForBorderShape(stream);
  if (!box) {
    return shape;
  }
  return base::MakeRefCounted<CssValuePair>(
      std::move(shape), std::move(box),
      CssValuePair::IdenticalValuesPolicy::kKeepIdenticalValues);
}

// A shape and a box, which may come first. The text leaves out the box
// `implied` after a shape.
scoped_refptr<const CssValue> ShapeWithBox(
    scoped_refptr<const CssValue> shape,
    scoped_refptr<const CssIdentifierValue> box,
    CssValueId implied) {
  CssValueList::Values values;
  const bool needs_box = box && (!shape || box->value_id() != implied);
  if (shape) {
    values.push_back(std::move(shape));
  }
  if (needs_box) {
    values.push_back(std::move(box));
  }
  return values.empty() ? nullptr : SpaceSeparated(std::move(values));
}

// The axis that points the other way, for one of three known numbers of which
// one alone is not zero and is negative, or null for any other.
scoped_refptr<const CssAxisValue> OppositeAxis(const CssAxisValue& axis) {
  constexpr std::array<CssValueId, 3> kNames = {CssValueId::kX, CssValueId::kY,
                                                CssValueId::kZ};
  std::optional<CssValueId> name;
  for (size_t i = 0; i < kNames.size(); ++i) {
    const auto* const number =
        DynamicTo<CssNumericLiteralValue>(axis.vector()[i].get());
    if (!number || number->DoubleValue() > 0 ||
        (number->DoubleValue() < 0 && name)) {
      return nullptr;
    }
    if (number->DoubleValue() < 0) {
      name = kNames[i];
    }
  }
  return name ? base::MakeRefCounted<CssAxisValue>(*name) : nullptr;
}

scoped_refptr<const CssPrimitiveValue> Negated(
    scoped_refptr<const CssPrimitiveValue> angle) {
  if (const auto* const literal =
          DynamicTo<CssNumericLiteralValue>(angle.get())) {
    return CssNumericLiteralValue::Create(-literal->DoubleValue(),
                                          literal->unit());
  }
  return To<CssMathFunctionValue>(*angle).Negated();
}

const CssNumericLiteralValue* AsLiteral(
    const scoped_refptr<const CssPrimitiveValue>& value) {
  return DynamicTo<CssNumericLiteralValue>(value.get());
}

}  // namespace

scoped_refptr<const CssValue> ParseBorderShape(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  if (stream.Peek().Id() == CssValueId::kNone) {
    return ConsumeIdent(stream);
  }
  scoped_refptr<const CssValue> outer =
      ConsumeShapeAndGeometryBox(stream, context, local_context);
  if (!outer) {
    return nullptr;
  }
  scoped_refptr<const CssValue> inner =
      ConsumeShapeAndGeometryBox(stream, context, local_context);
  // Without boxes the two shapes are not the same, since each has another box
  // that it implies.
  if (!inner || (IsA<CssValuePair>(*outer) && IsA<CssValuePair>(*inner) &&
                 *outer == *inner)) {
    return outer;
  }
  return SpaceSeparated({std::move(outer), std::move(inner)});
}

scoped_refptr<const CssValue> ParseClipPath(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  if (stream.Peek().Id() == CssValueId::kNone) {
    return ConsumeIdent(stream);
  }
  if (scoped_refptr<const CssValue> url =
          css_parsing_utils::ConsumeUrl(stream, context)) {
    return url;
  }
  scoped_refptr<const CssIdentifierValue> box =
      css_parsing_utils::ConsumeGeometryBox(stream);
  scoped_refptr<const CssValue> shape =
      css_parsing_utils::ConsumeBasicShape(stream, context, local_context);
  if (shape && !box) {
    box = css_parsing_utils::ConsumeGeometryBox(stream);
  }
  return ShapeWithBox(std::move(shape), std::move(box), CssValueId::kBorderBox);
}

// normal | none | [ <content-replacement> | <content-list> ]
//   [ / [ <string> | <counter> ]+ ]?
scoped_refptr<const CssValue> ParseContent(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  if (scoped_refptr<const CssValue> keyword =
          ConsumeIdent<CssValueId::kNone, CssValueId::kNormal>(stream)) {
    return keyword;
  }
  CssValueList::Values values;
  bool has_alternative_text = false;
  do {
    if (scoped_refptr<const CssValue> value =
            ConsumeContentItem(stream, context, local_context)) {
      values.push_back(std::move(value));
      continue;
    }
    if (!css_parsing_utils::ConsumeSlashIncludingWhitespace(stream)) {
      break;
    }
    if (values.empty()) {
      return nullptr;
    }
    has_alternative_text = true;
  } while (!stream.AtEnd() && !has_alternative_text);
  if (values.empty()) {
    return nullptr;
  }
  CssValueList::Values parts;
  parts.push_back(SpaceSeparated(std::move(values)));
  if (has_alternative_text) {
    const bool allows_counters =
        context.features().IsEnabled(RuntimeFeature::kCSSAltCounter);
    CssValueList::Values alternatives;
    do {
      scoped_refptr<const CssValue> alternative;
      if (allows_counters) {
        alternative = ConsumeCounterContent(stream, context, local_context);
      }
      if (!alternative) {
        alternative = css_parsing_utils::ConsumeString(stream);
      }
      if (!alternative) {
        break;
      }
      alternatives.push_back(std::move(alternative));
    } while (!stream.AtEnd());
    if (alternatives.empty()) {
      return nullptr;
    }
    parts.push_back(SpaceSeparated(std::move(alternatives)));
  }
  return base::MakeRefCounted<CssValueList>(CssValueList::Separator::kSlash,
                                            std::move(parts));
}

// [ <url> | <image-set()> [ <number> <number> ]? , ]* <keyword>
scoped_refptr<const CssValue> ParseCursor(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  CssValueList::Values values;
  while (scoped_refptr<const CssValue> image = css_parsing_utils::ConsumeImage(
             stream, context, local_context, {.generated = false})) {
    std::optional<CssCursorImageValue::HotSpot> hot_spot;
    if (const scoped_refptr<const CssPrimitiveValue> x =
            css_parsing_utils::ConsumeNumber(stream, context, local_context,
                                             CssValueRange::kAll)) {
      const scoped_refptr<const CssPrimitiveValue> y =
          css_parsing_utils::ConsumeNumber(stream, context, local_context,
                                           CssValueRange::kAll);
      const std::optional<double> known_x = x->GetValueIfKnown();
      const std::optional<double> known_y =
          y ? y->GetValueIfKnown() : std::nullopt;
      if (!known_x || !known_y) {
        return nullptr;
      }
      hot_spot = {.x = base::saturated_cast<int>(*known_x),
                  .y = base::saturated_cast<int>(*known_y)};
    }
    values.push_back(
        base::MakeRefCounted<CssCursorImageValue>(std::move(image), hot_spot));
    if (!css_parsing_utils::ConsumeCommaIncludingWhitespace(stream)) {
      return nullptr;
    }
  }

  const CssValueId id = stream.Peek().Id();
  scoped_refptr<const CssValue> keyword;
  if (id == CssValueId::kHand) {
    if (!IsQuirksModeBehavior(context.mode())) {
      return nullptr;
    }
    stream.ConsumeIncludingWhitespace();
    keyword = Keyword(CssValueId::kPointer);
  } else if ((id >= CssValueId::kAuto && id <= CssValueId::kWebkitZoomOut) ||
             id == CssValueId::kCopy || id == CssValueId::kNone) {
    keyword = ConsumeIdent(stream);
  } else {
    return nullptr;
  }
  if (values.empty()) {
    return keyword;
  }
  values.push_back(std::move(keyword));
  return base::MakeRefCounted<CssValueList>(CssValueList::Separator::kComma,
                                            std::move(values));
}

scoped_refptr<const CssValue> ParseCx(CssTokenStream& stream,
                                      const CssParserContext& context,
                                      CssParserLocalContext& local_context) {
  return ConsumeSvgLength(stream, context, local_context, CssValueRange::kAll);
}

scoped_refptr<const CssValue> ParseCy(CssTokenStream& stream,
                                      const CssParserContext& context,
                                      CssParserLocalContext& local_context) {
  return ConsumeSvgLength(stream, context, local_context, CssValueRange::kAll);
}

scoped_refptr<const CssValue> ParseD(CssTokenStream& stream,
                                     const CssParserContext& context,
                                     CssParserLocalContext& local_context) {
  return css_parsing_utils::ConsumePathOrNone(stream);
}

scoped_refptr<const CssValue> ParseImageOrientation(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  return ConsumeIdent<CssValueId::kFromImage, CssValueId::kNone>(stream);
}

bool ParseListStyle(bool important,
                    CssTokenStream& stream,
                    const CssParserContext& context,
                    CssParserLocalContext& local_context,
                    std::vector<CssPropertyValue>& properties) {
  constexpr std::array<CssPropertyId, 3> kLonghands = {
      CssPropertyId::kListStylePosition, CssPropertyId::kListStyleImage,
      CssPropertyId::kListStyleType};
  std::array<scoped_refptr<const CssValue>, kLonghands.size()> values;
  // `none` may be of the image or of the type, or of both.
  scoped_refptr<const CssValue> none;
  const auto consume_one = [&] {
    if (!none) {
      none = ConsumeIdent<CssValueId::kNone>(stream);
      if (none) {
        return true;
      }
    }
    for (size_t i = 0; i < kLonghands.size(); ++i) {
      if (values[i]) {
        continue;
      }
      values[i] = css_parsing_utils::ParseLonghand(kLonghands[i], context,
                                                   local_context, stream);
      if (values[i]) {
        return true;
      }
    }
    return false;
  };
  bool found_any = false;
  while (consume_one()) {
    found_any = true;
    if (stream.AtEnd()) {
      break;
    }
  }
  if (!found_any) {
    return false;
  }
  auto& [position, image, type] = values;
  if (none) {
    if (!type) {
      type = std::move(none);
    } else if (!image) {
      image = std::move(none);
    } else {
      return false;
    }
  }
  for (size_t i = 0; i < kLonghands.size(); ++i) {
    AddLonghand(kLonghands[i], CssPropertyId::kListStyle,
                values[i] ? std::move(values[i])
                          : base::MakeRefCounted<CssWideKeywordValue>(
                                CssValueId::kInitial),
                important, properties);
  }
  return true;
}

bool ParseMarker(bool important,
                 CssTokenStream& stream,
                 const CssParserContext& context,
                 CssParserLocalContext& local_context,
                 std::vector<CssPropertyValue>& properties) {
  const scoped_refptr<const CssValue> marker = css_parsing_utils::ParseLonghand(
      CssPropertyId::kMarkerStart, context, local_context, stream);
  if (!marker) {
    return false;
  }
  for (const CssPropertyId longhand :
       {CssPropertyId::kMarkerStart, CssPropertyId::kMarkerMid,
        CssPropertyId::kMarkerEnd}) {
    AddLonghand(longhand, CssPropertyId::kMarker, marker, important,
                properties);
  }
  return true;
}

scoped_refptr<const CssValue> ParseMarkerEnd(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  return ConsumeMarker(stream, context);
}

scoped_refptr<const CssValue> ParseMarkerMid(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  return ConsumeMarker(stream, context);
}

scoped_refptr<const CssValue> ParseMarkerStart(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  return ConsumeMarker(stream, context);
}

scoped_refptr<const CssValue> ParseObjectPosition(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  return css_parsing_utils::ConsumePositionPair(stream, context, local_context);
}

scoped_refptr<const CssValue> ParseObjectViewBox(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  if (stream.Peek().Id() == CssValueId::kNone) {
    return ConsumeIdent(stream);
  }
  scoped_refptr<const CssValue> shape = css_parsing_utils::ConsumeBasicShape(
      stream, context, local_context, {.path = false, .shape = false});
  return shape && IsA<CssRectangleValue>(*shape) ? shape : nullptr;
}

// [ <offset-position>? [ <offset-path> [ <offset-distance> ||
//   <offset-rotate> ]? ]? ]! [ / <offset-anchor> ]?
bool ParseOffset(bool important,
                 CssTokenStream& stream,
                 const CssParserContext& context,
                 CssParserLocalContext& local_context,
                 std::vector<CssPropertyValue>& properties) {
  scoped_refptr<const CssValue> position =
      ParseOffsetPosition(stream, context, local_context);
  scoped_refptr<const CssValue> path =
      css_parsing_utils::ConsumeOffsetPath(stream, context, local_context);
  scoped_refptr<const CssValue> distance;
  scoped_refptr<const CssValue> rotate;
  if (path) {
    distance = ParseOffsetDistance(stream, context, local_context);
    rotate =
        css_parsing_utils::ConsumeOffsetRotate(stream, context, local_context);
    if (rotate && !distance) {
      distance = ParseOffsetDistance(stream, context, local_context);
    }
  }
  scoped_refptr<const CssValue> anchor;
  if (css_parsing_utils::ConsumeSlashIncludingWhitespace(stream)) {
    anchor = ParseOffsetAnchor(stream, context, local_context);
    if (!anchor) {
      return false;
    }
  }
  if (!position && !path) {
    return false;
  }
  const auto add = [&](CssPropertyId longhand,
                       scoped_refptr<const CssValue> value) {
    AddLonghand(longhand, CssPropertyId::kOffset, std::move(value), important,
                properties);
  };
  const auto or_keyword = [](scoped_refptr<const CssValue> value,
                             CssValueId keyword) {
    return value ? std::move(value) : Keyword(keyword);
  };
  add(CssPropertyId::kOffsetPosition,
      or_keyword(std::move(position), CssValueId::kNormal));
  add(CssPropertyId::kOffsetPath,
      or_keyword(std::move(path), CssValueId::kNone));
  add(CssPropertyId::kOffsetDistance,
      distance ? std::move(distance)
               : CssNumericLiteralValue::Create(0, CssUnit::kPixels));
  add(CssPropertyId::kOffsetRotate,
      or_keyword(std::move(rotate), CssValueId::kAuto));
  add(CssPropertyId::kOffsetAnchor,
      or_keyword(std::move(anchor), CssValueId::kAuto));
  return true;
}

scoped_refptr<const CssValue> ParseOffsetAnchor(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  return ConsumeKeywordOrPosition<CssValueId::kAuto>(stream, context,
                                                     local_context);
}

scoped_refptr<const CssValue> ParseOffsetDistance(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  return css_parsing_utils::ConsumeLengthOrPercent(
      stream, context, local_context, CssValueRange::kAll);
}

scoped_refptr<const CssValue> ParseOffsetPosition(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  return ConsumeKeywordOrPosition<CssValueId::kAuto, CssValueId::kNormal>(
      stream, context, local_context);
}

// normal | [ fill || stroke || markers ], of which the value keeps only what
// the order needs.
scoped_refptr<const CssValue> ParsePaintOrder(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  if (stream.Peek().Id() == CssValueId::kNormal) {
    return ConsumeIdent(stream);
  }
  std::vector<CssValueId> order;
  while (const scoped_refptr<const CssIdentifierValue> part =
             ConsumeIdent<CssValueId::kFill, CssValueId::kStroke,
                          CssValueId::kMarkers>(stream)) {
    if (std::ranges::contains(order, part->value_id())) {
      return nullptr;
    }
    order.push_back(part->value_id());
  }
  if (order.empty()) {
    return nullptr;
  }
  // What comes second without being said.
  const CssValueId implied = order.front() == CssValueId::kFill
                                 ? CssValueId::kStroke
                                 : CssValueId::kFill;
  CssValueList::Values values = {Keyword(order.front())};
  if (order.size() > 1 && order[1] != implied) {
    values.push_back(Keyword(order[1]));
  }
  return SpaceSeparated(std::move(values));
}

// -webkit-perspective also takes a number of pixels without a unit.
scoped_refptr<const CssValue> ParsePerspective(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  if (stream.Peek().Id() == CssValueId::kNone) {
    return ConsumeIdent(stream);
  }
  if (scoped_refptr<const CssValue> length = css_parsing_utils::ConsumeLength(
          stream, context, local_context, CssValueRange::kNonNegative)) {
    return length;
  }
  if (!local_context.UseAliasParsing()) {
    return nullptr;
  }
  const scoped_refptr<const CssPrimitiveValue> number =
      css_parsing_utils::ConsumeNumber(stream, context, local_context,
                                       CssValueRange::kNonNegative);
  const std::optional<double> pixels =
      number ? number->GetValueIfKnown() : std::nullopt;
  return pixels ? CssNumericLiteralValue::Create(*pixels, CssUnit::kPixels)
                : nullptr;
}

scoped_refptr<const CssValue> ParsePerspectiveOrigin(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  return css_parsing_utils::ConsumePositionPair(stream, context, local_context);
}

scoped_refptr<const CssValue> ParseR(CssTokenStream& stream,
                                     const CssParserContext& context,
                                     CssParserLocalContext& local_context) {
  return ConsumeSvgLength(stream, context, local_context,
                          CssValueRange::kNonNegative);
}

// none | <angle> | [ x | y | z | <number>{3} ] && <angle>
scoped_refptr<const CssValue> ParseRotate(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  if (stream.Peek().Id() == CssValueId::kNone) {
    return ConsumeIdent(stream);
  }
  const auto consume_angle = [&] {
    return css_parsing_utils::ConsumeAngle(stream, context, local_context);
  };
  scoped_refptr<const CssPrimitiveValue> angle = consume_angle();
  scoped_refptr<const CssAxisValue> axis =
      css_parsing_utils::ConsumeAxis(stream, context, local_context);
  if (axis && !angle) {
    angle = consume_angle();
  }
  if (!angle) {
    return nullptr;
  }
  CssValueList::Values values;
  if (axis) {
    if (scoped_refptr<const CssAxisValue> opposite = OppositeAxis(*axis)) {
      axis = std::move(opposite);
      angle = Negated(std::move(angle));
    }
    // A rotation about the z axis is one in two dimensions.
    if (axis->Name() != CssValueId::kZ) {
      values.push_back(std::move(axis));
    }
  }
  values.push_back(std::move(angle));
  return SpaceSeparated(std::move(values));
}

scoped_refptr<const CssValue> ParseRx(CssTokenStream& stream,
                                      const CssParserContext& context,
                                      CssParserLocalContext& local_context) {
  if (stream.Peek().Id() == CssValueId::kAuto) {
    return ConsumeIdent(stream);
  }
  return ConsumeSvgLength(stream, context, local_context,
                          CssValueRange::kNonNegative);
}

scoped_refptr<const CssValue> ParseRy(CssTokenStream& stream,
                                      const CssParserContext& context,
                                      CssParserLocalContext& local_context) {
  if (stream.Peek().Id() == CssValueId::kAuto) {
    return ConsumeIdent(stream);
  }
  return ConsumeSvgLength(stream, context, local_context,
                          CssValueRange::kNonNegative);
}

// none | [ <number> | <percentage> ]{1,3}, without what the rest implies.
scoped_refptr<const CssValue> ParseScale(CssTokenStream& stream,
                                         const CssParserContext& context,
                                         CssParserLocalContext& local_context) {
  if (stream.Peek().Id() == CssValueId::kNone) {
    return ConsumeIdent(stream);
  }
  const auto consume_factor = [&] {
    return css_parsing_utils::ConsumeNumberOrPercent(
        stream, context, local_context, CssValueRange::kAll);
  };
  scoped_refptr<const CssPrimitiveValue> x = consume_factor();
  if (!x) {
    return nullptr;
  }
  scoped_refptr<const CssPrimitiveValue> y = consume_factor();
  scoped_refptr<const CssPrimitiveValue> z = y ? consume_factor() : nullptr;
  if (z && AsLiteral(z) && AsLiteral(z)->DoubleValue() == 1) {
    z.reset();
  }
  if (y && !z && AsLiteral(x) && AsLiteral(y) &&
      AsLiteral(x)->DoubleValue() == AsLiteral(y)->DoubleValue()) {
    y.reset();
  }
  CssValueList::Values values = {std::move(x)};
  if (y) {
    values.push_back(std::move(y));
  }
  if (z) {
    values.push_back(std::move(z));
  }
  return SpaceSeparated(std::move(values));
}

scoped_refptr<const CssValue> ParseShapeMargin(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  return css_parsing_utils::ConsumeLengthOrPercent(
      stream, context, local_context, CssValueRange::kNonNegative);
}

scoped_refptr<const CssValue> ParseShapeOutside(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  if (scoped_refptr<const CssValue> image =
          css_parsing_utils::ConsumeImageOrNone(stream, context,
                                                local_context)) {
    return image;
  }
  const bool allows_paths = context.features().IsEnabled(
      RuntimeFeature::kCSSShapeOutsidePathAndShapeSupport);
  const bool allows_rects = context.features().IsEnabled(
      RuntimeFeature::kCSSShapeOutsideRectAndXywhSupport);
  scoped_refptr<const CssIdentifierValue> box =
      css_parsing_utils::ConsumeShapeBox(stream);
  scoped_refptr<const CssValue> shape =
      css_parsing_utils::ConsumeBasicShape(stream, context, local_context,
                                           {.path = allows_paths,
                                            .shape = allows_paths,
                                            .rect = allows_rects,
                                            .xywh = allows_rects});
  if (shape && !box) {
    box = css_parsing_utils::ConsumeShapeBox(stream);
  }
  return ShapeWithBox(std::move(shape), std::move(box), CssValueId::kMarginBox);
}

// none | <dasharray>, whose lengths may have commas or whitespace between.
scoped_refptr<const CssValue> ParseStrokeDasharray(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  if (stream.Peek().Id() == CssValueId::kNone) {
    return ConsumeIdent(stream);
  }
  const scoped_refptr<const CssParserContext> svg_context =
      context.WithMode(CssParserMode::kSvgAttributeMode);
  CssValueList::Values dashes;
  bool needs_dash = true;
  while (scoped_refptr<const CssValue> dash =
             css_parsing_utils::ConsumeLengthOrPercent(
                 stream, *svg_context, local_context,
                 CssValueRange::kNonNegative)) {
    dashes.push_back(std::move(dash));
    needs_dash = css_parsing_utils::ConsumeCommaIncludingWhitespace(stream);
  }
  if (needs_dash) {
    return nullptr;
  }
  return base::MakeRefCounted<CssValueList>(CssValueList::Separator::kComma,
                                            std::move(dashes));
}

scoped_refptr<const CssValue> ParseStrokeDashoffset(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  return ConsumeSvgLength(stream, context, local_context, CssValueRange::kAll);
}

scoped_refptr<const CssValue> ParseStrokeMiterlimit(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  return css_parsing_utils::ConsumeNumber(stream, context, local_context,
                                          CssValueRange::kNonNegative);
}

scoped_refptr<const CssValue> ParseStrokeWidth(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  return ConsumeSvgLength(stream, context, local_context,
                          CssValueRange::kNonNegative);
}

scoped_refptr<const CssValue> ParseTransformOrigin(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  std::optional<CssPosition> position =
      css_parsing_utils::ConsumeOneOrTwoValuedPosition(stream, context,
                                                       local_context);
  if (!position) {
    return nullptr;
  }
  CssValueList::Values values = {std::move(position->x),
                                 std::move(position->y)};
  if (scoped_refptr<const CssValue> z = css_parsing_utils::ConsumeLength(
          stream, context, local_context, CssValueRange::kAll)) {
    values.push_back(std::move(z));
  }
  return SpaceSeparated(std::move(values));
}

// none | <length-percentage> [ <length-percentage> <length>? ]?, without a
// zero at the end.
scoped_refptr<const CssValue> ParseTranslate(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  if (stream.Peek().Id() == CssValueId::kNone) {
    return ConsumeIdent(stream);
  }
  const auto consume_offset = [&] {
    return css_parsing_utils::ConsumeLengthOrPercent(
        stream, context, local_context, CssValueRange::kAll);
  };
  scoped_refptr<const CssPrimitiveValue> x = consume_offset();
  if (!x) {
    return nullptr;
  }
  scoped_refptr<const CssPrimitiveValue> y = consume_offset();
  scoped_refptr<const CssPrimitiveValue> z =
      y ? css_parsing_utils::ConsumeLength(stream, context, local_context,
                                           CssValueRange::kAll)
        : nullptr;
  if (z && z->GetValueIfKnown() == 0.0) {
    z.reset();
  }
  if (y && !z && y->GetValueIfKnown() == 0.0 && !y->HasPercentage()) {
    y.reset();
  }
  CssValueList::Values values = {std::move(x)};
  if (y) {
    values.push_back(std::move(y));
  }
  if (z) {
    values.push_back(std::move(z));
  }
  return SpaceSeparated(std::move(values));
}

// [ above | below | right | left ] <length-percentage>? <image>?
scoped_refptr<const CssValue> ParseWebkitBoxReflect(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  const scoped_refptr<const CssIdentifierValue> direction =
      ConsumeIdent<CssValueId::kAbove, CssValueId::kBelow, CssValueId::kLeft,
                   CssValueId::kRight>(stream);
  if (!direction) {
    return nullptr;
  }
  scoped_refptr<const CssPrimitiveValue> offset =
      css_parsing_utils::ConsumeLengthOrPercent(stream, context, local_context,
                                                CssValueRange::kAll);
  scoped_refptr<const CssValue> mask;
  if (offset) {
    mask = css_parsing_utils::ConsumeWebkitBorderImage(stream, context,
                                                       local_context);
  } else {
    offset = CssNumericLiteralValue::Create(0, CssUnit::kPixels);
  }
  return base::MakeRefCounted<CssReflectValue>(
      direction->value_id(), std::move(offset), std::move(mask));
}

scoped_refptr<const CssValue> ParseWebkitPerspectiveOriginX(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  return css_parsing_utils::ConsumePositionLonghand(
      stream, context, local_context, CssValueId::kLeft, CssValueId::kRight);
}

scoped_refptr<const CssValue> ParseWebkitPerspectiveOriginY(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  return css_parsing_utils::ConsumePositionLonghand(
      stream, context, local_context, CssValueId::kTop, CssValueId::kBottom);
}

scoped_refptr<const CssValue> ParseWebkitTransformOriginX(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  return css_parsing_utils::ConsumePositionLonghand(
      stream, context, local_context, CssValueId::kLeft, CssValueId::kRight);
}

scoped_refptr<const CssValue> ParseWebkitTransformOriginY(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  return css_parsing_utils::ConsumePositionLonghand(
      stream, context, local_context, CssValueId::kTop, CssValueId::kBottom);
}

scoped_refptr<const CssValue> ParseWebkitTransformOriginZ(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  return css_parsing_utils::ConsumeLength(stream, context, local_context,
                                          CssValueRange::kAll);
}

scoped_refptr<const CssValue> ParseX(CssTokenStream& stream,
                                     const CssParserContext& context,
                                     CssParserLocalContext& local_context) {
  return ConsumeSvgLength(stream, context, local_context, CssValueRange::kAll);
}

scoped_refptr<const CssValue> ParseY(CssTokenStream& stream,
                                     const CssParserContext& context,
                                     CssParserLocalContext& local_context) {
  return ConsumeSvgLength(stream, context, local_context, CssValueRange::kAll);
}

}  // namespace css_property_parsers

}  // namespace mitto
