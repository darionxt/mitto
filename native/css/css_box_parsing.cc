// Copyright 2017 The Chromium Authors
// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/css/properties/css_parsing_utils.cc
// Upstream: third_party/blink/renderer/core/css/properties/longhands/longhands_custom.cc

#include "mitto/css/css_box_parsing.h"

#include <stddef.h>

#include <limits>
#include <optional>
#include <utility>

#include "mitto/css/css_box_values.h"
#include "mitto/css/css_color_parsing.h"
#include "mitto/css/css_math_expression.h"
#include "mitto/css/css_parser_mode.h"
#include "mitto/css/css_primitive_value.h"
#include "mitto/css/css_property_id.h"
#include "mitto/css/css_shorthand_parsing.h"
#include "mitto/css/css_token.h"
#include "mitto/css/css_value_id.h"
#include "mitto/css/css_value_list.h"
#include "mitto/css/css_value_pair.h"

namespace mitto::css_parsing_utils {

namespace {

scoped_refptr<const CssValue> ConsumeSize(CssTokenStream& stream,
                                          const CssParserContext& context,
                                          CssParserLocalContext& local_context,
                                          UnitlessQuirk unitless) {
  const CssValueId id = stream.Peek().Id();
  if (id == CssValueId::kAuto || IsWidthOrHeightKeyword(id)) {
    return ConsumeIdent(stream);
  }
  return ConsumeLengthOrPercent(
      stream, context, local_context, CssValueRange::kNonNegative, unitless,
      CssAnchorQueryTypes::kAnchorSize, CssCalcSizeKeywords::kWithAuto);
}

scoped_refptr<const CssValue> ConsumeMaxSize(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context,
    UnitlessQuirk unitless) {
  const CssValueId id = stream.Peek().Id();
  if (id == CssValueId::kNone || IsWidthOrHeightKeyword(id)) {
    return ConsumeIdent(stream);
  }
  return ConsumeLengthOrPercent(
      stream, context, local_context, CssValueRange::kNonNegative, unitless,
      CssAnchorQueryTypes::kAnchorSize, CssCalcSizeKeywords::kWithoutAuto);
}

scoped_refptr<const CssValue> ConsumeMarginOrOffset(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context,
    UnitlessQuirk unitless,
    CssAnchorQueryTypes allowed_anchor_queries) {
  if (stream.Peek().Id() == CssValueId::kAuto) {
    return ConsumeIdent(stream);
  }
  return ConsumeLengthOrPercent(stream, context, local_context,
                                CssValueRange::kAll, unitless,
                                allowed_anchor_queries);
}

scoped_refptr<const CssValue> ConsumeNonNegativeLengthOrPercent(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  return ConsumeLengthOrPercent(stream, context, local_context,
                                CssValueRange::kNonNegative);
}

}  // namespace

scoped_refptr<const CssValue> ConsumeWidthOrHeight(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  return ConsumeSize(stream, context, local_context, UnitlessQuirk::kForbid);
}

scoped_refptr<const CssValue> ConsumeWidthOrHeightMaybeQuirky(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  return ConsumeSize(stream, context, local_context, UnitlessQuirk::kAllow);
}

scoped_refptr<const CssValue> ConsumeMaxWidthOrHeight(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  return ConsumeMaxSize(stream, context, local_context, UnitlessQuirk::kForbid);
}

scoped_refptr<const CssValue> ConsumeMaxWidthOrHeightMaybeQuirky(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  return ConsumeMaxSize(stream, context, local_context, UnitlessQuirk::kAllow);
}

// auto? [ none | <length [0,∞]> ]
scoped_refptr<const CssValue> ConsumeIntrinsicSizeLonghand(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  scoped_refptr<const CssValue> option =
      ConsumeIdent<CssValueId::kAuto>(stream);
  scoped_refptr<const CssValue> length_or_none =
      ConsumeNonNegativeLength(stream, context, local_context);
  if (!length_or_none) {
    length_or_none = ConsumeIdent<CssValueId::kNone>(stream);
  }
  if (!length_or_none || !option) {
    return length_or_none;
  }
  return base::MakeRefCounted<CssValueList>(
      CssValueList::Separator::kSpace,
      CssValueList::Values{std::move(option), std::move(length_or_none)});
}

scoped_refptr<const CssValue> ConsumeRatio(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  const CssTokenStream::State savepoint = stream.Save();
  scoped_refptr<const CssPrimitiveValue> first = ConsumeNumber(
      stream, context, local_context, CssValueRange::kNonNegative);
  if (!first) {
    return nullptr;
  }
  scoped_refptr<const CssPrimitiveValue> second;
  if (ConsumeSlashIncludingWhitespace(stream)) {
    second = ConsumeNumber(stream, context, local_context,
                           CssValueRange::kNonNegative);
    if (!second) {
      stream.Restore(savepoint);
      return nullptr;
    }
  } else {
    second = CssNumericLiteralValue::Create(1, CssUnit::kInteger);
  }
  return base::MakeRefCounted<CssRatioValue>(std::move(first),
                                             std::move(second));
}

scoped_refptr<const CssValue> ConsumeOffset(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  const bool in_shorthand =
      local_context.CurrentShorthand() != CssPropertyId::kInvalid;
  return ConsumeMarginOrOffset(
      stream, context, local_context,
      in_shorthand ? UnitlessQuirk::kForbid : UnitlessQuirk::kAllow,
      CssAnchorQueryTypes::kAll);
}

scoped_refptr<const CssValue> ConsumeLogicalOffset(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  return ConsumeMarginOrOffset(stream, context, local_context,
                               UnitlessQuirk::kForbid,
                               CssAnchorQueryTypes::kAll);
}

scoped_refptr<const CssValue> ConsumeMargin(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  return ConsumeMarginOrOffset(stream, context, local_context,
                               UnitlessQuirk::kAllow,
                               CssAnchorQueryTypes::kAnchorSize);
}

scoped_refptr<const CssValue> ConsumeLogicalMargin(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  return ConsumeMarginOrOffset(stream, context, local_context,
                               UnitlessQuirk::kForbid,
                               CssAnchorQueryTypes::kAnchorSize);
}

scoped_refptr<const CssValue> ConsumePadding(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  return ConsumeLengthOrPercent(stream, context, local_context,
                                CssValueRange::kNonNegative,
                                UnitlessQuirk::kAllow);
}

scoped_refptr<const CssValue> ConsumeLogicalPadding(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  return ConsumeNonNegativeLengthOrPercent(stream, context, local_context);
}

scoped_refptr<const CssValue> ConsumeScrollPadding(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  if (stream.Peek().Id() == CssValueId::kAuto) {
    return ConsumeIdent(stream);
  }
  // Blink puts the context in standard mode for this, which makes a difference
  // in no mode that parses these properties.
  return ConsumeNonNegativeLengthOrPercent(stream, context, local_context);
}

scoped_refptr<const CssValue> ConsumeNonNegativeLength(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  return ConsumeLength(stream, context, local_context,
                       CssValueRange::kNonNegative);
}

scoped_refptr<const CssValue> ConsumeSignedLength(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  return ConsumeLength(stream, context, local_context, CssValueRange::kAll);
}

scoped_refptr<const CssValue> ConsumeLineWidth(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context,
    UnitlessQuirk unitless) {
  if (scoped_refptr<const CssValue> keyword =
          ConsumeIdent<CssValueId::kThin, CssValueId::kMedium,
                       CssValueId::kThick>(stream)) {
    return keyword;
  }
  return ConsumeLength(stream, context, local_context,
                       CssValueRange::kNonNegative, unitless);
}

scoped_refptr<const CssValue> ParseBorderWidthSide(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  const CssPropertyId shorthand = local_context.CurrentShorthand();
  const bool allow_quirky_lengths = shorthand == CssPropertyId::kInvalid ||
                                    shorthand == CssPropertyId::kBorderWidth;
  return ConsumeLineWidth(
      stream, context, local_context,
      allow_quirky_lengths ? UnitlessQuirk::kAllow : UnitlessQuirk::kForbid);
}

scoped_refptr<const CssValue> ConsumeBorderColorSide(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  const CssPropertyId shorthand = local_context.CurrentShorthand();
  if (shorthand == CssPropertyId::kInvalid ||
      shorthand == CssPropertyId::kBorderColor) {
    return ConsumeColorMaybeQuirky(stream, context, local_context);
  }
  return ConsumeColor(stream, context, local_context);
}

BorderValues ConsumeBorderShorthand(CssTokenStream& stream,
                                    const CssParserContext& context,
                                    CssParserLocalContext& local_context) {
  BorderValues result;
  while (!result.width || !result.style || !result.color) {
    bool found = false;
    if (!result.width) {
      result.width = ParseBorderWidthSide(stream, context, local_context);
      found = result.width != nullptr;
    }
    if (!found && !result.style) {
      result.style = ParseLonghand(CssPropertyId::kBorderLeftStyle, context,
                                   local_context, stream);
      found = result.style != nullptr;
    }
    if (!found && !result.color) {
      result.color = ConsumeBorderColorSide(stream, context, local_context);
      found = result.color != nullptr;
    }
    if (!found) {
      break;
    }
    // As Blink has it, though CSS allows no comma here.
    ConsumeCommaIncludingWhitespace(stream);
  }
  if (!result.width && !result.style && !result.color) {
    return result;
  }
  if (!result.width) {
    result.width =
        base::MakeRefCounted<CssIdentifierValue>(CssValueId::kMedium);
  }
  if (!result.style) {
    result.style = base::MakeRefCounted<CssIdentifierValue>(CssValueId::kNone);
  }
  if (!result.color) {
    result.color =
        base::MakeRefCounted<CssIdentifierValue>(CssValueId::kCurrentcolor);
  }
  return result;
}

scoped_refptr<const CssValue> ParseBorderRadiusCorner(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  scoped_refptr<const CssValue> horizontal =
      ConsumeNonNegativeLengthOrPercent(stream, context, local_context);
  if (!horizontal) {
    return nullptr;
  }
  scoped_refptr<const CssValue> vertical =
      ConsumeNonNegativeLengthOrPercent(stream, context, local_context);
  if (!vertical) {
    vertical = horizontal;
  }
  return base::MakeRefCounted<CssValuePair>(
      std::move(horizontal), std::move(vertical),
      CssValuePair::IdenticalValuesPolicy::kDropIdenticalValues);
}

bool ConsumeRadii(
    std::array<scoped_refptr<const CssValue>, 4>& horizontal_radii,
    std::array<scoped_refptr<const CssValue>, 4>& vertical_radii,
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  const auto consume_radii =
      [&](std::array<scoped_refptr<const CssValue>, 4>& radii) {
        size_t count = 0;
        while (count < radii.size()) {
          radii[count] =
              ConsumeNonNegativeLengthOrPercent(stream, context, local_context);
          if (!radii[count]) {
            break;
          }
          ++count;
        }
        return count;
      };
  const size_t horizontal_count = consume_radii(horizontal_radii);
  if (horizontal_count == 0) {
    return false;
  }
  if (ConsumeSlashIncludingWhitespace(stream)) {
    if (consume_radii(vertical_radii) == 0) {
      return false;
    }
  } else if (const std::optional<CssPropertyName>& name =
                 local_context.UnresolvedPropertyName();
             horizontal_count == 2 && name &&
             name->id() == CssPropertyId::kAliasWebkitBorderRadius) {
    // `-webkit-border-radius: a b` is `border-radius: a / b`.
    vertical_radii[0] = std::move(horizontal_radii[1]);
    horizontal_radii[1] = nullptr;
  } else {
    Complete4Sides(horizontal_radii);
    vertical_radii = horizontal_radii;
    return true;
  }
  Complete4Sides(horizontal_radii);
  Complete4Sides(vertical_radii);
  return true;
}

scoped_refptr<const CssValue> ConsumeCornerShape(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  if (scoped_refptr<const CssValue> keyword =
          ConsumeIdent<CssValueId::kBevel, CssValueId::kNotch,
                       CssValueId::kRound, CssValueId::kScoop,
                       CssValueId::kSquircle, CssValueId::kSquare>(stream)) {
    return keyword;
  }
  if (stream.Peek().FunctionId() != CssValueId::kSuperellipse) {
    return nullptr;
  }
  scoped_refptr<const CssPrimitiveValue> param;
  {
    CssTokenStream::RestoringBlockGuard guard(stream);
    stream.ConsumeWhitespace();
    constexpr double kInfinity = std::numeric_limits<double>::infinity();
    if (ConsumeIdent<CssValueId::kNegativeInfinity>(stream)) {
      param = CssNumericLiteralValue::Create(-kInfinity, CssUnit::kNumber);
    } else if (ConsumeIdent<CssValueId::kInfinity>(stream)) {
      param = CssNumericLiteralValue::Create(kInfinity, CssUnit::kNumber);
    } else {
      param =
          ConsumeNumber(stream, context, local_context, CssValueRange::kAll);
    }
    if (!param || !guard.Release()) {
      return nullptr;
    }
  }
  stream.ConsumeWhitespace();
  return base::MakeRefCounted<CssSuperellipseValue>(std::move(param));
}

scoped_refptr<const CssIdentifierValue> ConsumeVisualBox(
    CssTokenStream& stream) {
  return ConsumeIdent<CssValueId::kContentBox, CssValueId::kPaddingBox,
                      CssValueId::kBorderBox>(stream);
}

}  // namespace mitto::css_parsing_utils
