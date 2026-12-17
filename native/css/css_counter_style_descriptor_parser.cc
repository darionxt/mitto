// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/css/css_counter_style_descriptor_parser.h"

#include <optional>
#include <utility>

#include "base/numerics/safe_conversions.h"
#include "mitto/css/css_custom_ident_value.h"
#include "mitto/css/css_identifier_value.h"
#include "mitto/css/css_parser_local_context.h"
#include "mitto/css/css_parser_mode.h"
#include "mitto/css/css_parsing_utils.h"
#include "mitto/css/css_primitive_value.h"
#include "mitto/css/css_string_value.h"
#include "mitto/css/css_text_parsing.h"
#include "mitto/css/css_value_id.h"
#include "mitto/css/css_value_list.h"
#include "mitto/css/css_value_pair.h"

namespace mitto {

using css_parsing_utils::ConsumeCommaIncludingWhitespace;
using css_parsing_utils::ConsumeCounterStyleName;
using css_parsing_utils::ConsumeIdent;

namespace {

scoped_refptr<const CssValue> Pair(scoped_refptr<const CssValue> first,
                                   scoped_refptr<const CssValue> second) {
  return base::MakeRefCounted<CssValuePair>(
      std::move(first), std::move(second),
      CssValuePair::IdenticalValuesPolicy::kKeepIdenticalValues);
}

// Whether the integer `a` is greater than `b`, as far as the parser can tell.
bool IsKnownToBeGreater(const CssPrimitiveValue& a,
                        const CssPrimitiveValue& b) {
  const std::optional<double> a_value = a.GetValueIfKnown();
  const std::optional<double> b_value = b.GetValueIfKnown();
  return a_value && b_value &&
         base::saturated_cast<int>(*a_value) >
             base::saturated_cast<int>(*b_value);
}

// An integer that no element decides, which has no part in the rule.
scoped_refptr<const CssPrimitiveValue> ConsumeIndependentInteger(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context,
    CssValueRange range) {
  scoped_refptr<const CssPrimitiveValue> integer =
      css_parsing_utils::ConsumeInteger(stream, context, local_context, range);
  return integer && !integer->IsElementDependent() ? integer : nullptr;
}

// <string> | <custom-ident>, as Chrome takes no <image> there.
scoped_refptr<const CssValue> ConsumeSymbol(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  if (scoped_refptr<const CssValue> string =
          css_parsing_utils::ConsumeString(stream)) {
    return string;
  }
  return css_parsing_utils::ConsumeCustomIdent(stream, context, local_context);
}

// cyclic | numeric | alphabetic | symbolic | additive | [ fixed <integer>? ] |
// [ extends <counter-style-name> ]
scoped_refptr<const CssValue> ConsumeSystem(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  if (scoped_refptr<const CssValue> keyword =
          ConsumeIdent<CssValueId::kCyclic, CssValueId::kSymbolic,
                       CssValueId::kAlphabetic, CssValueId::kNumeric,
                       CssValueId::kAdditive>(stream)) {
    return keyword;
  }
  if (scoped_refptr<const CssValue> fixed =
          ConsumeIdent<CssValueId::kFixed>(stream)) {
    scoped_refptr<const CssPrimitiveValue> first_value =
        css_parsing_utils::ConsumeInteger(stream, context, local_context);
    if (!first_value) {
      first_value = CssNumericLiteralValue::Create(1, CssUnit::kInteger);
    }
    return first_value->IsElementDependent()
               ? nullptr
               : Pair(std::move(fixed), std::move(first_value));
  }
  if (scoped_refptr<const CssValue> extends =
          ConsumeIdent<CssValueId::kExtends>(stream)) {
    scoped_refptr<const CssValue> extended =
        ConsumeCounterStyleName(stream, context);
    return extended ? Pair(std::move(extends), std::move(extended)) : nullptr;
  }
  // The algorithms of Chrome's own styles, such as simp-chinese-informal.
  if (context.mode() == CssParserMode::kUaSheetMode) {
    return ConsumeIdent<
        CssValueId::kInternalHebrew, CssValueId::kInternalSimpChineseInformal,
        CssValueId::kInternalSimpChineseFormal,
        CssValueId::kInternalTradChineseInformal,
        CssValueId::kInternalTradChineseFormal,
        CssValueId::kInternalKoreanHangulFormal,
        CssValueId::kInternalKoreanHanjaInformal,
        CssValueId::kInternalKoreanHanjaFormal,
        CssValueId::kInternalLowerArmenian, CssValueId::kInternalUpperArmenian,
        CssValueId::kInternalEthiopicNumeric>(stream);
  }
  return nullptr;
}

// <symbol> <symbol>?
scoped_refptr<const CssValue> ConsumeNegative(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  scoped_refptr<const CssValue> prefix =
      ConsumeSymbol(stream, context, local_context);
  if (!prefix || stream.AtEnd()) {
    return prefix;
  }
  scoped_refptr<const CssValue> suffix =
      ConsumeSymbol(stream, context, local_context);
  return suffix ? Pair(std::move(prefix), std::move(suffix)) : nullptr;
}

// <integer> | infinite
scoped_refptr<const CssValue> ConsumeRangeBound(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  if (scoped_refptr<const CssValue> infinite =
          ConsumeIdent<CssValueId::kInfinite>(stream)) {
    return infinite;
  }
  return ConsumeIndependentInteger(stream, context, local_context,
                                   CssValueRange::kInteger);
}

// [ [ <integer> | infinite ]{2} ]# | auto
scoped_refptr<const CssValue> ConsumeRange(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  if (scoped_refptr<const CssValue> keyword =
          ConsumeIdent<CssValueId::kAuto>(stream)) {
    return keyword;
  }
  CssValueList::Values ranges;
  do {
    scoped_refptr<const CssValue> lower =
        ConsumeRangeBound(stream, context, local_context);
    scoped_refptr<const CssValue> upper =
        lower ? ConsumeRangeBound(stream, context, local_context) : nullptr;
    if (!upper) {
      return nullptr;
    }
    const auto* lower_integer = DynamicTo<CssPrimitiveValue>(lower.get());
    const auto* upper_integer = DynamicTo<CssPrimitiveValue>(upper.get());
    if (lower_integer && upper_integer &&
        IsKnownToBeGreater(*lower_integer, *upper_integer)) {
      return nullptr;
    }
    ranges.push_back(Pair(std::move(lower), std::move(upper)));
  } while (ConsumeCommaIncludingWhitespace(stream));
  return base::MakeRefCounted<CssValueList>(CssValueList::Separator::kComma,
                                            std::move(ranges));
}

struct WeightedSymbol {
  scoped_refptr<const CssPrimitiveValue> weight;
  scoped_refptr<const CssValue> symbol;
};

// <integer [0,∞]> && <symbol>
std::optional<WeightedSymbol> ConsumeWeightedSymbol(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  WeightedSymbol result;
  result.symbol = ConsumeSymbol(stream, context, local_context);
  result.weight = ConsumeIndependentInteger(stream, context, local_context,
                                            CssValueRange::kNonNegativeInteger);
  if (!result.symbol) {
    result.symbol = ConsumeSymbol(stream, context, local_context);
  }
  return result.weight && result.symbol ? std::optional(std::move(result))
                                        : std::nullopt;
}

scoped_refptr<const CssValue> ConsumePad(CssTokenStream& stream,
                                         const CssParserContext& context,
                                         CssParserLocalContext& local_context) {
  std::optional<WeightedSymbol> pad =
      ConsumeWeightedSymbol(stream, context, local_context);
  return pad ? Pair(std::move(pad->weight), std::move(pad->symbol)) : nullptr;
}

// <symbol>+
scoped_refptr<const CssValue> ConsumeSymbols(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  CssValueList::Values symbols;
  while (!stream.AtEnd()) {
    scoped_refptr<const CssValue> symbol =
        ConsumeSymbol(stream, context, local_context);
    if (!symbol) {
      return nullptr;
    }
    symbols.push_back(std::move(symbol));
  }
  return symbols.empty()
             ? nullptr
             : base::MakeRefCounted<CssValueList>(
                   CssValueList::Separator::kSpace, std::move(symbols));
}

// [ <integer [0,∞]> && <symbol> ]#, where each weight is less than the one
// before it.
scoped_refptr<const CssValue> ConsumeAdditiveSymbols(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  CssValueList::Values symbols;
  scoped_refptr<const CssPrimitiveValue> last_weight;
  do {
    std::optional<WeightedSymbol> symbol =
        ConsumeWeightedSymbol(stream, context, local_context);
    if (!symbol || (last_weight && last_weight->GetValueIfKnown() &&
                    symbol->weight->GetValueIfKnown() &&
                    !IsKnownToBeGreater(*last_weight, *symbol->weight))) {
      return nullptr;
    }
    last_weight = symbol->weight;
    symbols.push_back(
        Pair(std::move(symbol->weight), std::move(symbol->symbol)));
  } while (ConsumeCommaIncludingWhitespace(stream));
  return base::MakeRefCounted<CssValueList>(CssValueList::Separator::kComma,
                                            std::move(symbols));
}

// auto | bullets | numbers | words | <counter-style-name>, without the
// spell-out of the specification.
scoped_refptr<const CssValue> ConsumeSpeakAs(CssTokenStream& stream,
                                             const CssParserContext& context) {
  if (scoped_refptr<const CssValue> keyword =
          ConsumeIdent<CssValueId::kAuto, CssValueId::kBullets,
                       CssValueId::kNumbers, CssValueId::kWords>(stream)) {
    return keyword;
  }
  return ConsumeCounterStyleName(stream, context);
}

}  // namespace

scoped_refptr<const CssValue> ParseCounterStyleDescriptor(
    CssPropertyId id,
    CssTokenStream& stream,
    const CssParserContext& context) {
  CssParserLocalContext local_context =
      CssParserLocalContext::WithoutProperty();
  scoped_refptr<const CssValue> value;
  stream.ConsumeWhitespace();
  switch (id) {
    case CssPropertyId::kSystem:
      value = ConsumeSystem(stream, context, local_context);
      break;
    case CssPropertyId::kNegative:
      value = ConsumeNegative(stream, context, local_context);
      break;
    case CssPropertyId::kPrefix:
    case CssPropertyId::kSuffix:
      value = ConsumeSymbol(stream, context, local_context);
      break;
    case CssPropertyId::kRange:
      value = ConsumeRange(stream, context, local_context);
      break;
    case CssPropertyId::kPad:
      value = ConsumePad(stream, context, local_context);
      break;
    case CssPropertyId::kFallback:
      value = ConsumeCounterStyleName(stream, context);
      break;
    case CssPropertyId::kSymbols:
      value = ConsumeSymbols(stream, context, local_context);
      break;
    case CssPropertyId::kAdditiveSymbols:
      value = ConsumeAdditiveSymbols(stream, context, local_context);
      break;
    case CssPropertyId::kSpeakAs:
      value = ConsumeSpeakAs(stream, context);
      break;
    default:
      break;
  }
  return value && stream.AtEnd() ? value : nullptr;
}

}  // namespace mitto
