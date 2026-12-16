// Copyright 2017 The Chromium Authors
// Copyright 2019 The Chromium Authors
// Copyright 2023 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The values of the properties of text, lists and counters that have a grammar
// of their own, and of `color-scheme` and `dynamic-range-limit`.
//
// Upstream: third_party/blink/renderer/core/css/properties/css_parsing_utils.cc
// Upstream: third_party/blink/renderer/core/css/properties/longhands/longhands_custom.cc
// Upstream: third_party/blink/renderer/core/css/properties/shorthands/shorthands_custom.cc
// Upstream: third_party/blink/renderer/core/css/white_space.h

#include <optional>
#include <utility>
#include <vector>

#include "base/memory/scoped_refptr.h"
#include "base/numerics/safe_conversions.h"
#include "mitto/css/css_custom_ident_value.h"
#include "mitto/css/css_identifier_value.h"
#include "mitto/css/css_math_expression.h"
#include "mitto/css/css_parser_context.h"
#include "mitto/css/css_parser_local_context.h"
#include "mitto/css/css_parser_mode.h"
#include "mitto/css/css_parsing_utils.h"
#include "mitto/css/css_primitive_value.h"
#include "mitto/css/css_property_id.h"
#include "mitto/css/css_property_parsers.h"
#include "mitto/css/css_property_value.h"
#include "mitto/css/css_shorthand_parsing.h"
#include "mitto/css/css_string_value.h"
#include "mitto/css/css_text_parsing.h"
#include "mitto/css/css_text_values.h"
#include "mitto/css/css_token.h"
#include "mitto/css/css_token_stream.h"
#include "mitto/css/css_value.h"
#include "mitto/css/css_value_id.h"
#include "mitto/css/css_value_list.h"
#include "mitto/css/css_value_pair.h"

namespace mitto::css_property_parsers {

namespace {

using css_parsing_utils::AddProperty;
using css_parsing_utils::ConsumeIdent;
using css_parsing_utils::ConsumeLengthOrPercent;
using css_parsing_utils::IsImplicitProperty;
using css_parsing_utils::UnitlessQuirk;

scoped_refptr<const CssIdentifierValue> Keyword(CssValueId id) {
  return base::MakeRefCounted<CssIdentifierValue>(id);
}

scoped_refptr<const CssValue> SpaceSeparated(CssValueList::Values values) {
  return base::MakeRefCounted<CssValueList>(CssValueList::Separator::kSpace,
                                            std::move(values));
}

// The longhands that a keyword of `white-space` stands for, from when it was a
// longhand itself: https://drafts.csswg.org/css-text-4/#white-space-property
struct WhiteSpaceLonghands {
  CssValueId collapse;
  CssValueId text_wrap_mode;
};

std::optional<WhiteSpaceLonghands> WhiteSpaceLonghandsOf(CssValueId id) {
  switch (id) {
    case CssValueId::kNormal:
      return WhiteSpaceLonghands(CssValueId::kCollapse, CssValueId::kWrap);
    case CssValueId::kNowrap:
      return WhiteSpaceLonghands(CssValueId::kCollapse, CssValueId::kNowrap);
    case CssValueId::kPre:
      return WhiteSpaceLonghands(CssValueId::kPreserve, CssValueId::kNowrap);
    case CssValueId::kPreLine:
      return WhiteSpaceLonghands(CssValueId::kPreserveBreaks,
                                 CssValueId::kWrap);
    case CssValueId::kPreWrap:
      return WhiteSpaceLonghands(CssValueId::kPreserve, CssValueId::kWrap);
    case CssValueId::kBreakSpaces:
      return WhiteSpaceLonghands(CssValueId::kBreakSpaces, CssValueId::kWrap);
    default:
      return std::nullopt;
  }
}

// Whether the value ends here, but for an `!important`.
bool IsAtEndOfValue(CssTokenStream& stream) {
  if (stream.AtEnd()) {
    return true;
  }
  stream.ConsumeWhitespace();
  return css_parsing_utils::AtDelimiter(stream.Peek(), '!');
}

// A part of text-underline-position.
scoped_refptr<const CssValue> ConsumeUnderlineFrom(CssTokenStream& stream) {
  return ConsumeIdent<CssValueId::kFromFont, CssValueId::kUnder>(stream);
}

// The limits that dynamic-range-limit-mix() mixes, each with how much of it.
scoped_refptr<const CssValue> ConsumeDynamicRangeLimitMix(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  std::vector<CssDynamicRangeLimitMixValue::Part> parts;
  bool are_all_zero = true;
  {
    const CssTokenStream::BlockGuard guard(stream);
    stream.ConsumeWhitespace();
    do {
      scoped_refptr<const CssValue> limit =
          ParseDynamicRangeLimit(stream, context, local_context);
      if (!limit) {
        return nullptr;
      }
      scoped_refptr<const CssPrimitiveValue> percentage =
          css_parsing_utils::ConsumePercent(stream, context, local_context,
                                            CssValueRange::kNonNegative);
      if (!percentage) {
        return nullptr;
      }
      const auto* literal = DynamicTo<CssNumericLiteralValue>(percentage.get());
      // In a float, as in Blink, so that 100.000001% is 100%.
      const float literal_percentage =
          literal ? base::saturated_cast<float>(literal->DoubleValue()) : 0;
      if (literal_percentage > 100.f) {
        return nullptr;
      }
      are_all_zero &= literal && literal_percentage == 0.f;
      parts.emplace_back(std::move(limit), std::move(percentage));
    } while (css_parsing_utils::ConsumeCommaIncludingWhitespace(stream));
    if (!stream.AtEnd()) {
      return nullptr;
    }
  }
  stream.ConsumeWhitespace();
  return are_all_zero ? nullptr
                      : base::MakeRefCounted<CssDynamicRangeLimitMixValue>(
                            std::move(parts));
}

}  // namespace

scoped_refptr<const CssValue> ParseBaselineShift(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  if (scoped_refptr<const CssValue> keyword =
          ConsumeIdent<CssValueId::kBaseline, CssValueId::kSub,
                       CssValueId::kSuper>(stream)) {
    return keyword;
  }
  // A number alone is a length here, as in an attribute of SVG.
  return ConsumeLengthOrPercent(
      stream, *context.WithMode(CssParserMode::kSvgAttributeMode),
      local_context, CssValueRange::kAll);
}

// normal | [ light | dark | <custom-ident> ]+ && only?
scoped_refptr<const CssValue> ParseColorScheme(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  if (stream.Peek().Id() == CssValueId::kNormal) {
    return ConsumeIdent(stream);
  }
  scoped_refptr<const CssValue> only;
  CssValueList::Values values;
  do {
    if (stream.Peek().Id() == CssValueId::kNormal) {
      return nullptr;
    }
    if (scoped_refptr<const CssValue> keyword =
            ConsumeIdent<CssValueId::kOnly>(stream)) {
      if (only) {
        return nullptr;
      }
      if (!values.empty()) {
        values.push_back(std::move(keyword));
        return SpaceSeparated(std::move(values));
      }
      only = std::move(keyword);
      continue;
    }
    scoped_refptr<const CssValue> value =
        ConsumeIdent<CssValueId::kDark, CssValueId::kLight>(stream);
    if (!value) {
      value =
          css_parsing_utils::ConsumeCustomIdent(stream, context, local_context);
    }
    if (!value) {
      break;
    }
    values.push_back(std::move(value));
  } while (!stream.AtEnd());
  if (values.empty()) {
    return nullptr;
  }
  if (only) {
    values.push_back(std::move(only));
  }
  return SpaceSeparated(std::move(values));
}

scoped_refptr<const CssValue> ParseCounterIncrement(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  return css_parsing_utils::ConsumeCounters(stream, context, local_context,
                                            /*default_value=*/1);
}

// Blink also takes reversed() where CSSCounterResetReversed is on, which Chrome
// leaves off.
scoped_refptr<const CssValue> ParseCounterReset(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  return css_parsing_utils::ConsumeCounters(stream, context, local_context,
                                            /*default_value=*/0);
}

scoped_refptr<const CssValue> ParseCounterSet(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  return css_parsing_utils::ConsumeCounters(stream, context, local_context,
                                            /*default_value=*/0);
}

scoped_refptr<const CssValue> ParseDynamicRangeLimit(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  if (scoped_refptr<const CssValue> keyword =
          ConsumeIdent<CssValueId::kStandard, CssValueId::kNoLimit,
                       CssValueId::kConstrained>(stream)) {
    return keyword;
  }
  if (stream.Peek().FunctionId() != CssValueId::kDynamicRangeLimitMix) {
    return nullptr;
  }
  return ConsumeDynamicRangeLimitMix(stream, context, local_context);
}

scoped_refptr<const CssValue> ParseHyphenateCharacter(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  if (stream.Peek().Id() == CssValueId::kAuto) {
    return ConsumeIdent(stream);
  }
  return css_parsing_utils::ConsumeString(stream);
}

// Whether an editable element with no text keeps the height of a line.
scoped_refptr<const CssValue> ParseInternalEmptyLineHeight(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  return ConsumeIdent<CssValueId::kFabricated, CssValueId::kNone>(stream);
}

// none | <counter-style> | <string>
scoped_refptr<const CssValue> ParseListStyleType(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  if (stream.Peek().Id() == CssValueId::kNone) {
    return ConsumeIdent(stream);
  }
  if (scoped_refptr<const CssValue> symbols =
          css_parsing_utils::ConsumeCounterStyleSymbolsFunction(stream,
                                                                context)) {
    return symbols;
  }
  if (scoped_refptr<const CssValue> name =
          css_parsing_utils::ConsumeCounterStyleName(stream, context)) {
    return name;
  }
  return css_parsing_utils::ConsumeString(stream);
}

// auto | none | [ <string> <string> ]+
scoped_refptr<const CssValue> ParseQuotes(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  if (scoped_refptr<const CssValue> keyword =
          ConsumeIdent<CssValueId::kAuto, CssValueId::kNone>(stream)) {
    return keyword;
  }
  CssValueList::Values quotes;
  while (scoped_refptr<const CssValue> quote =
             css_parsing_utils::ConsumeString(stream)) {
    quotes.push_back(std::move(quote));
  }
  return quotes.empty() || quotes.size() % 2 != 0
             ? nullptr
             : SpaceSeparated(std::move(quotes));
}

scoped_refptr<const CssValue> ParseRubyOverhang(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  // What `spaces` was called before:
  // https://drafts.csswg.org/css-ruby-1/#ruby-overhang
  if (ConsumeIdent<CssValueId::kNone>(stream)) {
    return Keyword(CssValueId::kSpaces);
  }
  return ConsumeIdent<CssValueId::kAuto, CssValueId::kSpaces>(stream);
}

scoped_refptr<const CssValue> ParseRubyPosition(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  return ConsumeIdent<CssValueId::kOver, CssValueId::kUnder>(stream);
}

scoped_refptr<const CssValue> ParseTextBoxEdge(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  return css_parsing_utils::ConsumeTextBoxEdge(stream);
}

// auto | <length-percentage>{1,2}
scoped_refptr<const CssValue> ParseTextDecorationInset(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  if (stream.Peek().Id() == CssValueId::kAuto) {
    return ConsumeIdent(stream);
  }
  scoped_refptr<const CssValue> start = ConsumeLengthOrPercent(
      stream, context, local_context, CssValueRange::kAll);
  if (!start) {
    return nullptr;
  }
  scoped_refptr<const CssValue> end = ConsumeLengthOrPercent(
      stream, context, local_context, CssValueRange::kAll);
  if (!end) {
    end = start;
  }
  return base::MakeRefCounted<CssValuePair>(
      std::move(start), std::move(end),
      CssValuePair::IdenticalValuesPolicy::kDropIdenticalValues);
}

// none | all | [ start || end ]
//
// Chrome 155 has this property on and later ones have it off.
scoped_refptr<const CssValue> ParseTextDecorationSkipSpaces(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  if (stream.Peek().Id() == CssValueId::kNone) {
    return ConsumeIdent(stream);
  }
  // As in Blink, every value but `none` is a list.
  if (scoped_refptr<const CssValue> all =
          ConsumeIdent<CssValueId::kAll>(stream)) {
    return SpaceSeparated({std::move(all)});
  }
  scoped_refptr<const CssValue> start =
      ConsumeIdent<CssValueId::kStart>(stream);
  scoped_refptr<const CssValue> end = ConsumeIdent<CssValueId::kEnd>(stream);
  if (!start) {
    start = ConsumeIdent<CssValueId::kStart>(stream);
  }
  CssValueList::Values values;
  if (start) {
    values.push_back(std::move(start));
  }
  if (end) {
    values.push_back(std::move(end));
  }
  return values.empty() ? nullptr : SpaceSeparated(std::move(values));
}

scoped_refptr<const CssValue> ParseTextDecorationThickness(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  if (scoped_refptr<const CssValue> keyword =
          ConsumeIdent<CssValueId::kFromFont, CssValueId::kAuto>(stream)) {
    return keyword;
  }
  return ConsumeLengthOrPercent(stream, context, local_context,
                                CssValueRange::kAll);
}

// [ over | under ] && [ right | left ]?
//
// Blink also takes `auto` where TextEmphasisPositionAuto is on, which Chrome
// leaves off.
scoped_refptr<const CssValue> ParseTextEmphasisPosition(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  const auto consume_side = [&stream] {
    return ConsumeIdent<CssValueId::kRight, CssValueId::kLeft>(stream);
  };
  scoped_refptr<const CssValue> side = consume_side();
  scoped_refptr<const CssValue> over_or_under =
      ConsumeIdent<CssValueId::kOver, CssValueId::kUnder>(stream);
  if (!over_or_under) {
    return nullptr;
  }
  if (!side) {
    side = consume_side();
  }
  CssValueList::Values values = {std::move(over_or_under)};
  if (side) {
    values.push_back(std::move(side));
  }
  return SpaceSeparated(std::move(values));
}

// none | <string> | [ [ filled | open ] ||
// [ dot | circle | double-circle | triangle | sesame ] ]
scoped_refptr<const CssValue> ParseTextEmphasisStyle(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  if (stream.Peek().Id() == CssValueId::kNone) {
    return ConsumeIdent(stream);
  }
  if (scoped_refptr<const CssValue> string =
          css_parsing_utils::ConsumeString(stream)) {
    return string;
  }
  const auto consume_fill = [&stream] {
    return ConsumeIdent<CssValueId::kFilled, CssValueId::kOpen>(stream);
  };
  scoped_refptr<const CssValue> fill = consume_fill();
  scoped_refptr<const CssValue> shape =
      ConsumeIdent<CssValueId::kDot, CssValueId::kCircle,
                   CssValueId::kDoubleCircle, CssValueId::kTriangle,
                   CssValueId::kSesame>(stream);
  if (!fill) {
    fill = consume_fill();
  }
  if (fill && shape) {
    return SpaceSeparated({std::move(fill), std::move(shape)});
  }
  return fill ? fill : shape;
}

// <length-percentage> && hanging? && each-line?
scoped_refptr<const CssValue> ParseTextIndent(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  scoped_refptr<const CssValue> length;
  scoped_refptr<const CssValue> hanging;
  scoped_refptr<const CssValue> each_line;
  bool found_one;
  do {
    found_one = false;
    if (!length) {
      length =
          ConsumeLengthOrPercent(stream, context, local_context,
                                 CssValueRange::kAll, UnitlessQuirk::kAllow);
      found_one |= length != nullptr;
    }
    if (!hanging) {
      hanging = ConsumeIdent<CssValueId::kHanging>(stream);
      found_one |= hanging != nullptr;
    }
    if (!each_line) {
      each_line = ConsumeIdent<CssValueId::kEachLine>(stream);
      found_one |= each_line != nullptr;
    }
  } while (found_one);
  if (!length || (!hanging && !each_line)) {
    return length;
  }
  CssValueList::Values values = {std::move(length)};
  if (hanging) {
    values.push_back(std::move(hanging));
  }
  if (each_line) {
    values.push_back(std::move(each_line));
  }
  return SpaceSeparated(std::move(values));
}

scoped_refptr<const CssValue> ParseTextJustify(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  // What `inter-character` was called before:
  // https://drafts.csswg.org/css-text-3/#valdef-text-justify-distribute
  if (ConsumeIdent<CssValueId::kDistribute>(stream)) {
    return Keyword(CssValueId::kInterCharacter);
  }
  return ConsumeIdent<CssValueId::kAuto, CssValueId::kNone,
                      CssValueId::kInterWord, CssValueId::kInterCharacter>(
      stream);
}

scoped_refptr<const CssValue> ParseTextOverflow(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  if (scoped_refptr<const CssValue> keyword =
          ConsumeIdent<CssValueId::kClip, CssValueId::kEllipsis>(stream)) {
    return keyword;
  }
  return context.features().IsEnabled(
             bindings::RuntimeFeature::kTextOverflowString)
             ? css_parsing_utils::ConsumeString(stream)
             : nullptr;
}

scoped_refptr<const CssValue> ParseTextShadow(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  return css_parsing_utils::ConsumeShadow(
      stream, context, local_context,
      css_parsing_utils::AllowInsetAndSpread::kForbid);
}

// Blink also takes full-width, full-size-kana and more than one keyword, where
// features are on that Chrome leaves off.
scoped_refptr<const CssValue> ParseTextTransform(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  if (stream.Peek().Id() == CssValueId::kNone) {
    return ConsumeIdent(stream);
  }
  scoped_refptr<const CssValue> keyword =
      ConsumeIdent<CssValueId::kMathAuto, CssValueId::kCapitalize,
                   CssValueId::kUppercase, CssValueId::kLowercase>(stream);
  return keyword ? SpaceSeparated({std::move(keyword)}) : nullptr;
}

scoped_refptr<const CssValue> ParseTextUnderlineOffset(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  if (stream.Peek().Id() == CssValueId::kAuto) {
    return ConsumeIdent(stream);
  }
  return ConsumeLengthOrPercent(stream, context, local_context,
                                CssValueRange::kAll);
}

// auto | [ from-font | under ] || [ left | right ]
scoped_refptr<const CssValue> ParseTextUnderlinePosition(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  if (stream.Peek().Id() == CssValueId::kAuto) {
    return ConsumeIdent(stream);
  }
  scoped_refptr<const CssValue> from = ConsumeUnderlineFrom(stream);
  scoped_refptr<const CssValue> side =
      ConsumeIdent<CssValueId::kLeft, CssValueId::kRight>(stream);
  if (side && !from) {
    from = ConsumeUnderlineFrom(stream);
  }
  CssValueList::Values values;
  if (from) {
    values.push_back(std::move(from));
  }
  if (side) {
    values.push_back(std::move(side));
  }
  return values.empty() ? nullptr : SpaceSeparated(std::move(values));
}

scoped_refptr<const CssValue> ParseVerticalAlign(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  // As in Blink, a range of the keywords, which css_value_keywords.json5 keeps
  // in this order for it.
  const CssValueId id = stream.Peek().Id();
  if (id >= CssValueId::kBaseline && id <= CssValueId::kWebkitBaselineMiddle) {
    return ConsumeIdent(stream);
  }
  return ConsumeLengthOrPercent(stream, context, local_context,
                                CssValueRange::kAll, UnitlessQuirk::kAllow);
}

scoped_refptr<const CssValue> ParseWebkitLineClamp(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  if (stream.Peek().Id() == CssValueId::kNone) {
    return ConsumeIdent(stream);
  }
  return css_parsing_utils::ConsumePositiveInteger(stream, context,
                                                   local_context);
}

// normal | <'text-box-trim'> || <'text-box-edge'>
bool ParseTextBox(bool important,
                  CssTokenStream& stream,
                  const CssParserContext& context,
                  CssParserLocalContext& local_context,
                  std::vector<CssPropertyValue>& properties) {
  scoped_refptr<const CssValue> trim;
  scoped_refptr<const CssValue> edge;
  if (ConsumeIdent<CssValueId::kNormal>(stream)) {
    trim = Keyword(CssValueId::kNone);
    edge = Keyword(CssValueId::kAuto);
  } else {
    const auto consume_trim = [&stream] {
      return ConsumeIdent<CssValueId::kNone, CssValueId::kTrimStart,
                          CssValueId::kTrimEnd, CssValueId::kTrimBoth>(stream);
    };
    trim = consume_trim();
    edge = css_parsing_utils::ConsumeTextBoxEdge(stream);
    if (!trim) {
      trim = consume_trim();
    }
    if (!trim && !edge) {
      return false;
    }
    if (!trim) {
      trim = Keyword(CssValueId::kTrimBoth);
    }
    if (!edge) {
      edge = Keyword(CssValueId::kAuto);
    }
  }
  AddProperty(CssPropertyId::kTextBoxTrim, CssPropertyId::kTextBox,
              std::move(trim), important, IsImplicitProperty::kNotImplicit,
              properties);
  AddProperty(CssPropertyId::kTextBoxEdge, CssPropertyId::kTextBox,
              std::move(edge), important, IsImplicitProperty::kNotImplicit,
              properties);
  return true;
}

bool ParseWhiteSpace(bool important,
                     CssTokenStream& stream,
                     const CssParserContext& context,
                     CssParserLocalContext& local_context,
                     std::vector<CssPropertyValue>& properties) {
  const std::optional<WhiteSpaceLonghands> longhands =
      WhiteSpaceLonghandsOf(stream.Peek().Id());
  if (longhands) {
    const CssTokenStream::State savepoint = stream.Save();
    ConsumeIdent(stream);
    // Some of the keywords are a longhand's too, next to another one's.
    if (IsAtEndOfValue(stream)) {
      AddProperty(CssPropertyId::kWhiteSpaceCollapse,
                  CssPropertyId::kWhiteSpace, Keyword(longhands->collapse),
                  important, IsImplicitProperty::kNotImplicit, properties);
      AddProperty(CssPropertyId::kTextWrapMode, CssPropertyId::kWhiteSpace,
                  Keyword(longhands->text_wrap_mode), important,
                  IsImplicitProperty::kNotImplicit, properties);
      return true;
    }
    stream.Restore(savepoint);
  }
  return css_parsing_utils::ConsumeShorthandGreedilyViaLonghands(
      CssPropertyId::kWhiteSpace, important, context, stream, properties);
}

}  // namespace mitto::css_property_parsers
