// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The values of the properties of boxes that have a grammar of their own: their
// place and size, their borders and corners, their colors, and what they do
// with content that does not fit.
//
// Upstream: third_party/blink/renderer/core/css/properties/longhands/longhands_custom.cc
// Upstream: third_party/blink/renderer/core/css/properties/shorthands/shorthands_custom.cc

#include <stddef.h>

#include <array>
#include <optional>
#include <utility>
#include <vector>

#include "base/memory/scoped_refptr.h"
#include "mitto/css/css_box_parsing.h"
#include "mitto/css/css_color_parsing.h"
#include "mitto/css/css_identifier_value.h"
#include "mitto/css/css_initial_value.h"
#include "mitto/css/css_math_expression.h"
#include "mitto/css/css_parser_context.h"
#include "mitto/css/css_parser_local_context.h"
#include "mitto/css/css_parsing_utils.h"
#include "mitto/css/css_primitive_value.h"
#include "mitto/css/css_property_id.h"
#include "mitto/css/css_property_parsers.h"
#include "mitto/css/css_property_value.h"
#include "mitto/css/css_quad_value.h"
#include "mitto/css/css_text_parsing.h"
#include "mitto/css/css_token.h"
#include "mitto/css/css_token_stream.h"
#include "mitto/css/css_value.h"
#include "mitto/css/css_value_id.h"
#include "mitto/css/css_value_list.h"
#include "mitto/css/css_value_pair.h"
#include "mitto/css/style_property_shorthand.h"

namespace mitto::css_property_parsers {

namespace {

using css_parsing_utils::AddExpandedPropertyForValue;
using css_parsing_utils::AddProperty;
using css_parsing_utils::ConsumeColor;
using css_parsing_utils::ConsumeCommaIncludingWhitespace;
using css_parsing_utils::ConsumeIdent;
using css_parsing_utils::ConsumeLength;
using css_parsing_utils::IsImplicitProperty;
using css_parsing_utils::UnitlessQuirk;

scoped_refptr<const CssIdentifierValue> Keyword(CssValueId id) {
  return base::MakeRefCounted<CssIdentifierValue>(id);
}

scoped_refptr<const CssValue> SpaceSeparated(CssValueList::Values values) {
  return base::MakeRefCounted<CssValueList>(CssValueList::Separator::kSpace,
                                            std::move(values));
}

// The sides of `rect()`.
scoped_refptr<const CssValue> ConsumeClipComponent(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  if (stream.Peek().Id() == CssValueId::kAuto) {
    return ConsumeIdent(stream);
  }
  return ConsumeLength(stream, context, local_context, CssValueRange::kAll,
                       UnitlessQuirk::kAllow);
}

// The kinds of keyword that `display` takes:
// https://drafts.csswg.org/css-display/#the-display-properties
//
// As in Blink, some are a range of the keywords, which css_value_keywords.json5
// keeps in this order for it.
bool IsDisplayBox(CssValueId id) {
  return id == CssValueId::kNone || id == CssValueId::kContents;
}

bool IsDisplayInternal(CssValueId id) {
  return id >= CssValueId::kTableRowGroup && id <= CssValueId::kRubyText;
}

bool IsDisplayLegacy(CssValueId id, const CssParserContext& context) {
  if (id == CssValueId::kInlineGridLanes) {
    return context.features().IsEnabled(
        bindings::RuntimeFeature::kCSSGridLanesLayout);
  }
  return id >= CssValueId::kInlineBlock && id <= CssValueId::kWebkitInlineFlex;
}

bool IsDisplayInside(CssValueId id, const CssParserContext& context) {
  if (id == CssValueId::kGridLanes) {
    return context.features().IsEnabled(
        bindings::RuntimeFeature::kCSSGridLanesLayout);
  }
  return (id >= CssValueId::kFlowRoot && id <= CssValueId::kGridLanes) ||
         id == CssValueId::kMath || id == CssValueId::kRuby;
}

bool IsDisplayOutside(CssValueId id) {
  return id == CssValueId::kInline || id == CssValueId::kBlock;
}

// A `display` of more than one keyword. Each is kInvalid if it is not there.
struct DisplayKeywords {
  CssValueId outside = CssValueId::kInvalid;
  CssValueId inside = CssValueId::kInvalid;
  CssValueId list_item = CssValueId::kInvalid;
};

// Sorts the keywords, of which there may be one of each kind, in any order.
std::optional<DisplayKeywords> SortDisplayKeywords(
    const std::vector<CssValueId>& ids,
    const CssParserContext& context) {
  DisplayKeywords result;
  for (const CssValueId id : ids) {
    CssValueId* keyword = nullptr;
    if (IsDisplayOutside(id)) {
      keyword = &result.outside;
    } else if (IsDisplayInside(id, context)) {
      keyword = &result.inside;
    } else if (id == CssValueId::kListItem) {
      keyword = &result.list_item;
    }
    if (!keyword || *keyword != CssValueId::kInvalid) {
      return std::nullopt;
    }
    *keyword = id;
  }
  return result;
}

// The single keyword for `inline` and `inside`.
CssValueId InlineDisplay(CssValueId inside) {
  switch (inside) {
    case CssValueId::kFlex:
      return CssValueId::kInlineFlex;
    case CssValueId::kFlowRoot:
      return CssValueId::kInlineBlock;
    case CssValueId::kGrid:
      return CssValueId::kInlineGrid;
    case CssValueId::kGridLanes:
      return CssValueId::kInlineGridLanes;
    case CssValueId::kTable:
      return CssValueId::kInlineTable;
    default:
      return CssValueId::kInvalid;
  }
}

// Leaves out what the other keywords imply, as serializing does.
void ShortenDisplayKeywords(DisplayKeywords& keywords) {
  const CssValueId outside = keywords.outside;
  const CssValueId inside = keywords.inside;
  const bool is_list_item = keywords.list_item != CssValueId::kInvalid;
  switch (inside) {
    case CssValueId::kFlow:
      if (outside != CssValueId::kInvalid || is_list_item) {
        keywords.inside = CssValueId::kInvalid;
      }
      break;
    case CssValueId::kFlex:
    case CssValueId::kFlowRoot:
    case CssValueId::kGrid:
    case CssValueId::kGridLanes:
    case CssValueId::kTable:
      if (outside == CssValueId::kBlock) {
        keywords.outside = CssValueId::kInvalid;
      } else if (outside == CssValueId::kInline && !is_list_item) {
        keywords.outside = CssValueId::kInvalid;
        keywords.inside = InlineDisplay(inside);
      }
      break;
    case CssValueId::kMath:
    case CssValueId::kRuby:
      if (outside == CssValueId::kInline) {
        keywords.outside = CssValueId::kInvalid;
      }
      break;
    default:
      break;
  }
  if (is_list_item && outside == CssValueId::kBlock) {
    keywords.outside = CssValueId::kInvalid;
  }
}

scoped_refptr<const CssValue> ParseDisplayMultipleKeywords(
    CssTokenStream& stream,
    CssValueId first,
    const CssParserContext& context) {
  std::vector<CssValueId> ids = {first};
  while (ids.size() < 3 && stream.Peek().Id() != CssValueId::kInvalid) {
    ids.push_back(ConsumeIdent(stream)->value_id());
  }
  std::optional<DisplayKeywords> keywords = SortDisplayKeywords(ids, context);
  if (!keywords) {
    return nullptr;
  }
  if (keywords->list_item != CssValueId::kInvalid &&
      keywords->inside != CssValueId::kInvalid &&
      keywords->inside != CssValueId::kFlow &&
      keywords->inside != CssValueId::kFlowRoot) {
    return nullptr;
  }
  ShortenDisplayKeywords(*keywords);
  CssValueList::Values values;
  for (const CssValueId id :
       {keywords->outside, keywords->inside, keywords->list_item}) {
    if (id != CssValueId::kInvalid) {
      values.push_back(Keyword(id));
    }
  }
  return values.size() == 1 ? values.front()
                            : SpaceSeparated(std::move(values));
}

// The shorthands that set the width, style and color of some sides.
struct BorderShorthands {
  CssPropertyId width;
  CssPropertyId style;
  CssPropertyId color;
};

// Sets them by the grammar of `border`.
bool ParseBorderOf(const BorderShorthands& shorthands,
                   bool important,
                   CssTokenStream& stream,
                   const CssParserContext& context,
                   CssParserLocalContext& local_context,
                   std::vector<CssPropertyValue>& properties) {
  const css_parsing_utils::BorderValues border =
      css_parsing_utils::ConsumeBorderShorthand(stream, context, local_context);
  if (!border.width) {
    return false;
  }
  AddExpandedPropertyForValue(shorthands.width, border.width, important,
                              context.features(), properties);
  AddExpandedPropertyForValue(shorthands.style, border.style, important,
                              context.features(), properties);
  AddExpandedPropertyForValue(shorthands.color, border.color, important,
                              context.features(), properties);
  return true;
}

}  // namespace

// auto || <ratio>
scoped_refptr<const CssValue> ParseAspectRatio(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  scoped_refptr<const CssValue> auto_value =
      ConsumeIdent<CssValueId::kAuto>(stream);
  scoped_refptr<const CssValue> ratio =
      css_parsing_utils::ConsumeRatio(stream, context, local_context);
  if (!ratio) {
    return auto_value;
  }
  if (!auto_value) {
    auto_value = ConsumeIdent<CssValueId::kAuto>(stream);
  }
  CssValueList::Values values;
  if (auto_value) {
    values.push_back(std::move(auto_value));
  }
  values.push_back(std::move(ratio));
  return SpaceSeparated(std::move(values));
}

scoped_refptr<const CssValue> ParseBoxShadow(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  return css_parsing_utils::ConsumeShadow(
      stream, context, local_context,
      css_parsing_utils::AllowInsetAndSpread::kAllow);
}

scoped_refptr<const CssValue> ParseClip(CssTokenStream& stream,
                                        const CssParserContext& context,
                                        CssParserLocalContext& local_context) {
  if (stream.Peek().Id() == CssValueId::kAuto) {
    return ConsumeIdent(stream);
  }
  if (stream.Peek().FunctionId() != CssValueId::kRect) {
    return nullptr;
  }
  std::array<scoped_refptr<const CssValue>, 4> sides;
  {
    CssTokenStream::RestoringBlockGuard guard(stream);
    stream.ConsumeWhitespace();
    // Commas go between all of the sides or, as in CSS 2, between none.
    bool needs_comma = false;
    for (size_t i = 0; i < sides.size(); ++i) {
      if (i == 1) {
        needs_comma = ConsumeCommaIncludingWhitespace(stream);
      } else if (i > 1 && needs_comma &&
                 !ConsumeCommaIncludingWhitespace(stream)) {
        return nullptr;
      }
      sides[i] = ConsumeClipComponent(stream, context, local_context);
      if (!sides[i]) {
        return nullptr;
      }
    }
    if (!guard.Release()) {
      return nullptr;
    }
  }
  stream.ConsumeWhitespace();
  return base::MakeRefCounted<CssQuadValue>(
      std::move(sides[0]), std::move(sides[1]), std::move(sides[2]),
      std::move(sides[3]),
      CssQuadValue::TypeForSerialization::kSerializeAsRect);
}

scoped_refptr<const CssValue> ParseDisplay(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  // Blink also takes layout() where CSSLayoutAPI is on, which Chrome leaves
  // off.
  const CssValueId id = stream.Peek().Id();
  if (id == CssValueId::kInvalid) {
    return nullptr;
  }
  scoped_refptr<const CssValue> value = ConsumeIdent(stream);
  if (stream.Peek().Id() != CssValueId::kInvalid) {
    return ParseDisplayMultipleKeywords(stream, id, context);
  }
  if (id == CssValueId::kFlow) {
    return Keyword(CssValueId::kBlock);
  }
  if (id == CssValueId::kListItem || IsDisplayBox(id) ||
      IsDisplayInternal(id) || IsDisplayLegacy(id, context) ||
      IsDisplayInside(id, context) || IsDisplayOutside(id)) {
    return value;
  }
  return nullptr;
}

// none | block | [ block-start || block-end ], as Blink has no more of it yet.
// Blink takes tokens to the end of the value, and so no `!important` but after
// none.
scoped_refptr<const CssValue> ParseMarginTrim(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  if (stream.Peek().Id() == CssValueId::kNone) {
    return ConsumeIdent(stream);
  }
  bool block_start = false;
  bool block_end = false;
  if (ConsumeIdent<CssValueId::kBlock>(stream)) {
    if (!stream.AtEnd()) {
      return nullptr;
    }
    block_start = true;
    block_end = true;
  }
  while (!stream.AtEnd()) {
    const scoped_refptr<const CssIdentifierValue> side =
        ConsumeIdent<CssValueId::kBlockStart, CssValueId::kBlockEnd>(stream);
    if (!side) {
      return nullptr;
    }
    bool& seen =
        side->value_id() == CssValueId::kBlockStart ? block_start : block_end;
    if (seen) {
      return nullptr;
    }
    seen = true;
  }
  if (!block_start && !block_end) {
    return nullptr;
  }
  if (block_start && block_end) {
    return SpaceSeparated({Keyword(CssValueId::kBlock)});
  }
  return SpaceSeparated(
      {Keyword(block_start ? CssValueId::kBlockStart : CssValueId::kBlockEnd)});
}

scoped_refptr<const CssValue> ParseOutlineColor(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  // As Blink has it, also in standards mode.
  if (stream.Peek().Id() == CssValueId::kWebkitFocusRingColor) {
    return ConsumeIdent(stream);
  }
  return ConsumeColor(stream, context, local_context);
}

scoped_refptr<const CssValue> ParseInternalVisitedOutlineColor(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  return ParseOutlineColor(stream, context, local_context);
}

// <visual-box> || <length>
scoped_refptr<const CssValue> ParseOverflowClipMargin(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  const CssTokenType type = stream.Peek().type;
  // As Blink has it, so that neither calc() nor 0 is a length here.
  if (type != CssTokenType::kIdent && type != CssTokenType::kDimension) {
    return nullptr;
  }
  scoped_refptr<const CssIdentifierValue> reference_box =
      css_parsing_utils::ConsumeVisualBox(stream);
  scoped_refptr<const CssPrimitiveValue> length =
      ConsumeLength(stream, context, local_context, CssValueRange::kAll);
  if (!reference_box) {
    reference_box = css_parsing_utils::ConsumeVisualBox(stream);
  }
  if (!reference_box && !length) {
    return nullptr;
  }
  if (reference_box && reference_box->value_id() == CssValueId::kPaddingBox) {
    reference_box = nullptr;
    if (!length) {
      length = CssNumericLiteralValue::Create(0, CssUnit::kPixels);
    }
  } else if (reference_box && length && length->GetValueIfKnown() == 0.0) {
    length = nullptr;
  }
  CssValueList::Values values;
  if (reference_box) {
    values.push_back(std::move(reference_box));
  }
  if (length) {
    values.push_back(std::move(length));
  }
  return SpaceSeparated(std::move(values));
}

scoped_refptr<const CssValue> ParseScrollbarColor(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  if (stream.Peek().Id() == CssValueId::kAuto) {
    return ConsumeIdent(stream);
  }
  scoped_refptr<const CssValue> thumb_color =
      ConsumeColor(stream, context, local_context);
  if (!thumb_color) {
    return nullptr;
  }
  scoped_refptr<const CssValue> track_color =
      ConsumeColor(stream, context, local_context);
  if (!track_color) {
    return nullptr;
  }
  return SpaceSeparated({std::move(thumb_color), std::move(track_color)});
}

scoped_refptr<const CssValue> ParseTabSize(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  if (scoped_refptr<const CssValue> number = css_parsing_utils::ConsumeNumber(
          stream, context, local_context, CssValueRange::kNonNegative)) {
    return number;
  }
  return ConsumeLength(stream, context, local_context,
                       CssValueRange::kNonNegative);
}

scoped_refptr<const CssValue> ParseZIndex(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  if (stream.Peek().Id() == CssValueId::kAuto) {
    return ConsumeIdent(stream);
  }
  return css_parsing_utils::ConsumeInteger(stream, context, local_context,
                                           CssValueRange::kInteger,
                                           /*is_percentage_allowed=*/false);
}

scoped_refptr<const CssValue> ParseZoom(CssTokenStream& stream,
                                        const CssParserContext& context,
                                        CssParserLocalContext& local_context) {
  if (stream.Peek().type == CssTokenType::kIdent) {
    return ConsumeIdent<CssValueId::kNormal>(stream);
  }
  if (scoped_refptr<const CssValue> percentage =
          css_parsing_utils::ConsumePercent(stream, context, local_context,
                                            CssValueRange::kNonNegative)) {
    return percentage;
  }
  return css_parsing_utils::ConsumeNumber(stream, context, local_context,
                                          CssValueRange::kNonNegative);
}

bool ParseBorder(bool important,
                 CssTokenStream& stream,
                 const CssParserContext& context,
                 CssParserLocalContext& local_context,
                 std::vector<CssPropertyValue>& properties) {
  if (!ParseBorderOf({.width = CssPropertyId::kBorderWidth,
                      .style = CssPropertyId::kBorderStyle,
                      .color = CssPropertyId::kBorderColor},
                     important, stream, context, local_context, properties)) {
    return false;
  }
  for (const CssPropertyId longhand :
       ShorthandForProperty(CssPropertyId::kBorderImage, context.features())
           .longhands) {
    AddProperty(longhand, CssPropertyId::kBorderImage,
                InitialCssValue(longhand), important,
                IsImplicitProperty::kImplicit, properties);
  }
  return true;
}

bool ParseBorderBlock(bool important,
                      CssTokenStream& stream,
                      const CssParserContext& context,
                      CssParserLocalContext& local_context,
                      std::vector<CssPropertyValue>& properties) {
  return ParseBorderOf({.width = CssPropertyId::kBorderBlockWidth,
                        .style = CssPropertyId::kBorderBlockStyle,
                        .color = CssPropertyId::kBorderBlockColor},
                       important, stream, context, local_context, properties);
}

bool ParseBorderInline(bool important,
                       CssTokenStream& stream,
                       const CssParserContext& context,
                       CssParserLocalContext& local_context,
                       std::vector<CssPropertyValue>& properties) {
  return ParseBorderOf({.width = CssPropertyId::kBorderInlineWidth,
                        .style = CssPropertyId::kBorderInlineStyle,
                        .color = CssPropertyId::kBorderInlineColor},
                       important, stream, context, local_context, properties);
}

bool ParseBorderRadius(bool important,
                       CssTokenStream& stream,
                       const CssParserContext& context,
                       CssParserLocalContext& local_context,
                       std::vector<CssPropertyValue>& properties) {
  std::array<scoped_refptr<const CssValue>, 4> horizontal_radii;
  std::array<scoped_refptr<const CssValue>, 4> vertical_radii;
  if (!css_parsing_utils::ConsumeRadii(horizontal_radii, vertical_radii, stream,
                                       context, local_context)) {
    return false;
  }
  constexpr std::array<CssPropertyId, 4> kCorners = {
      CssPropertyId::kBorderTopLeftRadius,
      CssPropertyId::kBorderTopRightRadius,
      CssPropertyId::kBorderBottomRightRadius,
      CssPropertyId::kBorderBottomLeftRadius,
  };
  for (size_t i = 0; i < kCorners.size(); ++i) {
    AddProperty(
        kCorners[i], CssPropertyId::kBorderRadius,
        base::MakeRefCounted<CssValuePair>(
            std::move(horizontal_radii[i]), std::move(vertical_radii[i]),
            CssValuePair::IdenticalValuesPolicy::kDropIdenticalValues),
        important, IsImplicitProperty::kNotImplicit, properties);
  }
  return true;
}

bool ParseBorderSpacing(bool important,
                        CssTokenStream& stream,
                        const CssParserContext& context,
                        CssParserLocalContext& local_context,
                        std::vector<CssPropertyValue>& properties) {
  scoped_refptr<const CssValue> horizontal =
      ConsumeLength(stream, context, local_context, CssValueRange::kNonNegative,
                    UnitlessQuirk::kAllow);
  if (!horizontal) {
    return false;
  }
  scoped_refptr<const CssValue> vertical =
      ConsumeLength(stream, context, local_context, CssValueRange::kNonNegative,
                    UnitlessQuirk::kAllow);
  if (!vertical) {
    vertical = horizontal;
  }
  AddProperty(CssPropertyId::kWebkitBorderHorizontalSpacing,
              CssPropertyId::kBorderSpacing, std::move(horizontal), important,
              IsImplicitProperty::kNotImplicit, properties);
  AddProperty(CssPropertyId::kWebkitBorderVerticalSpacing,
              CssPropertyId::kBorderSpacing, std::move(vertical), important,
              IsImplicitProperty::kNotImplicit, properties);
  return true;
}

}  // namespace mitto::css_property_parsers
