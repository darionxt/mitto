// Copyright 2016 The Chromium Authors
// Copyright 2022 The Chromium Authors
// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/css/parser/font_variant_alternates_parser.cc
// Upstream: third_party/blink/renderer/core/css/parser/font_variant_east_asian_parser.h
// Upstream: third_party/blink/renderer/core/css/parser/font_variant_ligatures_parser.h
// Upstream: third_party/blink/renderer/core/css/parser/font_variant_numeric_parser.h

#include "mitto/css/css_font_variant_parsing.h"

#include <utility>

#include "base/containers/span.h"
#include "mitto/css/css_custom_ident_value.h"
#include "mitto/css/css_font_values.h"
#include "mitto/css/css_identifier_value.h"
#include "mitto/css/css_parsing_utils.h"

namespace mitto {

namespace {

// The values that are there, or `normal` without any.
scoped_refptr<const CssValue> ListOrNormal(
    base::span<scoped_refptr<const CssValue>> values) {
  CssValueList::Values list;
  for (scoped_refptr<const CssValue>& value : values) {
    if (value) {
      list.push_back(std::move(value));
    }
  }
  if (list.empty()) {
    return base::MakeRefCounted<CssIdentifierValue>(CssValueId::kNormal);
  }
  return base::MakeRefCounted<CssValueList>(CssValueList::Separator::kSpace,
                                            std::move(list));
}

// https://drafts.csswg.org/css-fonts/#propdef-font-variant-ligatures
std::optional<size_t> LigatureGroupOf(CssValueId id) {
  switch (id) {
    case CssValueId::kCommonLigatures:
    case CssValueId::kNoCommonLigatures:
      return 0;
    case CssValueId::kDiscretionaryLigatures:
    case CssValueId::kNoDiscretionaryLigatures:
      return 1;
    case CssValueId::kHistoricalLigatures:
    case CssValueId::kNoHistoricalLigatures:
      return 2;
    case CssValueId::kContextual:
    case CssValueId::kNoContextual:
      return 3;
    default:
      return std::nullopt;
  }
}

// https://drafts.csswg.org/css-fonts/#propdef-font-variant-numeric
std::optional<size_t> NumericGroupOf(CssValueId id) {
  switch (id) {
    case CssValueId::kLiningNums:
    case CssValueId::kOldstyleNums:
      return 0;
    case CssValueId::kProportionalNums:
    case CssValueId::kTabularNums:
      return 1;
    case CssValueId::kDiagonalFractions:
    case CssValueId::kStackedFractions:
      return 2;
    case CssValueId::kOrdinal:
      return 3;
    case CssValueId::kSlashedZero:
      return 4;
    default:
      return std::nullopt;
  }
}

// https://drafts.csswg.org/css-fonts/#propdef-font-variant-east-asian
std::optional<size_t> EastAsianGroupOf(CssValueId id) {
  switch (id) {
    case CssValueId::kJis78:
    case CssValueId::kJis83:
    case CssValueId::kJis90:
    case CssValueId::kJis04:
    case CssValueId::kSimplified:
    case CssValueId::kTraditional:
      return 0;
    case CssValueId::kFullWidth:
    case CssValueId::kProportionalWidth:
      return 1;
    case CssValueId::kRuby:
      return 2;
    default:
      return std::nullopt;
  }
}

}  // namespace

// static
FontVariantKeywordParser FontVariantKeywordParser::ForLigatures() {
  return FontVariantKeywordParser(&LigatureGroupOf, Order::kAsWritten);
}

// static
FontVariantKeywordParser FontVariantKeywordParser::ForNumeric() {
  return FontVariantKeywordParser(&NumericGroupOf, Order::kAsWritten);
}

// static
FontVariantKeywordParser FontVariantKeywordParser::ForEastAsian() {
  return FontVariantKeywordParser(&EastAsianGroupOf, Order::kByGroup);
}

FontVariantKeywordParser::FontVariantKeywordParser(GroupOf group_of,
                                                   Order order)
    : group_of_(group_of), order_(order) {}

FontVariantKeywordParser::~FontVariantKeywordParser() = default;

FontVariantResult FontVariantKeywordParser::Consume(CssTokenStream& stream) {
  const std::optional<size_t> group = group_of_(stream.Peek().Id());
  if (!group) {
    return FontVariantResult::kUnknownValue;
  }
  if (by_group_[*group]) {
    return FontVariantResult::kDisallowedValue;
  }
  by_group_[*group] = css_parsing_utils::ConsumeIdent(stream);
  as_written_.push_back(by_group_[*group]);
  return FontVariantResult::kConsumedValue;
}

scoped_refptr<const CssValue> FontVariantKeywordParser::TakeValue() {
  return order_ == Order::kAsWritten ? ListOrNormal(as_written_)
                                     : ListOrNormal(by_group_);
}

FontVariantAlternatesParser::FontVariantAlternatesParser() = default;

FontVariantAlternatesParser::~FontVariantAlternatesParser() = default;

// static
std::optional<FontVariantAlternatesParser::Kind>
FontVariantAlternatesParser::KindOf(CssValueId function) {
  switch (function) {
    case CssValueId::kStylistic:
      return kStylistic;
    case CssValueId::kStyleset:
      return kStyleset;
    case CssValueId::kCharacterVariant:
      return kCharacterVariant;
    case CssValueId::kSwash:
      return kSwash;
    case CssValueId::kOrnaments:
      return kOrnaments;
    case CssValueId::kAnnotation:
      return kAnnotation;
    default:
      return std::nullopt;
  }
}

FontVariantResult FontVariantAlternatesParser::Consume(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  // As in Blink, which takes this keyword more than once.
  if (scoped_refptr<const CssValue> historical_forms =
          css_parsing_utils::ConsumeIdent<CssValueId::kHistoricalForms>(
              stream)) {
    values_[kHistoricalForms] = std::move(historical_forms);
    return FontVariantResult::kConsumedValue;
  }
  const CssValueId function = stream.Peek().FunctionId();
  const std::optional<Kind> kind = KindOf(function);
  if (!kind || values_[*kind]) {
    return FontVariantResult::kUnknownValue;
  }
  CssValueList::Values aliases;
  {
    CssTokenStream::RestoringBlockGuard guard(stream);
    stream.ConsumeWhitespace();
    do {
      scoped_refptr<const CssCustomIdentValue> alias =
          css_parsing_utils::ConsumeCustomIdent(stream, context, local_context);
      if (!alias) {
        return FontVariantResult::kUnknownValue;
      }
      aliases.push_back(std::move(alias));
    } while (css_parsing_utils::ConsumeCommaIncludingWhitespace(stream));
    const bool takes_many = *kind == kStyleset || *kind == kCharacterVariant;
    if ((aliases.size() > 1 && !takes_many) || !guard.Release()) {
      return FontVariantResult::kUnknownValue;
    }
  }
  stream.ConsumeWhitespace();
  values_[*kind] = base::MakeRefCounted<CssAlternateValue>(
      function, base::MakeRefCounted<CssValueList>(
                    CssValueList::Separator::kComma, std::move(aliases)));
  return FontVariantResult::kConsumedValue;
}

scoped_refptr<const CssValue> FontVariantAlternatesParser::TakeValue() {
  return ListOrNormal(values_);
}

}  // namespace mitto
