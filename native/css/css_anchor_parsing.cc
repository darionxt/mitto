// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/css/css_anchor_parsing.h"

#include <array>
#include <optional>
#include <string_view>
#include <utility>
#include <vector>

#include "base/check.h"
#include "mitto/css/css_identifier_value.h"
#include "mitto/css/css_parser_mode.h"
#include "mitto/css/css_parsing_utils.h"
#include "mitto/css/css_token.h"
#include "mitto/css/css_value_list.h"
#include "mitto/css/css_value_pair.h"

namespace mitto::css_parsing_utils {

namespace {

// A keyword of a <position-area>, with what it goes with.
struct PositionAreaKeyword {
  enum class Type {
    // span-all, center and any
    kGeneral,
    // left, x-start, self-x-start and the like
    kHorizontal,
    // top, y-start, self-y-start and the like
    kVertical,
    // inline-start and the like
    kInline,
    // block-start and the like
    kBlock,
    // self-inline-start and the like
    kSelfInline,
    // self-block-start and the like
    kSelfBlock,
    // start and the like
    kStartEnd,
    // self-start and the like
    kSelfStartEnd,
  };

  // Whether the two may follow each other, in the order of the grammar.
  static bool IsCompatiblePair(const PositionAreaKeyword& first,
                               const PositionAreaKeyword& second);

  scoped_refptr<const CssIdentifierValue> value;
  Type type;
};

// static
bool PositionAreaKeyword::IsCompatiblePair(const PositionAreaKeyword& first,
                                           const PositionAreaKeyword& second) {
  if (first.type == Type::kGeneral || second.type == Type::kGeneral) {
    return true;
  }
  return (first.type == Type::kHorizontal && second.type == Type::kVertical) ||
         (first.type == Type::kBlock && second.type == Type::kInline) ||
         (first.type == Type::kSelfBlock && second.type == Type::kSelfInline) ||
         (first.type == second.type &&
          (first.type == Type::kStartEnd || first.type == Type::kSelfStartEnd));
}

std::optional<PositionAreaKeyword::Type> PositionAreaKeywordType(
    CssValueId id,
    bool allow_any_keyword) {
  switch (id) {
    case CssValueId::kAny:
      return allow_any_keyword
                 ? std::optional(PositionAreaKeyword::Type::kGeneral)
                 : std::nullopt;
    case CssValueId::kSpanAll:
    case CssValueId::kCenter:
      return PositionAreaKeyword::Type::kGeneral;
    case CssValueId::kLeft:
    case CssValueId::kRight:
    case CssValueId::kSpanLeft:
    case CssValueId::kSpanRight:
    case CssValueId::kXStart:
    case CssValueId::kXEnd:
    case CssValueId::kSpanXStart:
    case CssValueId::kSpanXEnd:
    case CssValueId::kSelfXStart:
    case CssValueId::kSelfXEnd:
    case CssValueId::kSpanSelfXStart:
    case CssValueId::kSpanSelfXEnd:
      return PositionAreaKeyword::Type::kHorizontal;
    case CssValueId::kTop:
    case CssValueId::kBottom:
    case CssValueId::kSpanTop:
    case CssValueId::kSpanBottom:
    case CssValueId::kYStart:
    case CssValueId::kYEnd:
    case CssValueId::kSpanYStart:
    case CssValueId::kSpanYEnd:
    case CssValueId::kSelfYStart:
    case CssValueId::kSelfYEnd:
    case CssValueId::kSpanSelfYStart:
    case CssValueId::kSpanSelfYEnd:
      return PositionAreaKeyword::Type::kVertical;
    case CssValueId::kBlockStart:
    case CssValueId::kBlockEnd:
    case CssValueId::kSpanBlockStart:
    case CssValueId::kSpanBlockEnd:
      return PositionAreaKeyword::Type::kBlock;
    case CssValueId::kInlineStart:
    case CssValueId::kInlineEnd:
    case CssValueId::kSpanInlineStart:
    case CssValueId::kSpanInlineEnd:
      return PositionAreaKeyword::Type::kInline;
    case CssValueId::kSelfBlockStart:
    case CssValueId::kSelfBlockEnd:
    case CssValueId::kSpanSelfBlockStart:
    case CssValueId::kSpanSelfBlockEnd:
      return PositionAreaKeyword::Type::kSelfBlock;
    case CssValueId::kSelfInlineStart:
    case CssValueId::kSelfInlineEnd:
    case CssValueId::kSpanSelfInlineStart:
    case CssValueId::kSpanSelfInlineEnd:
      return PositionAreaKeyword::Type::kSelfInline;
    case CssValueId::kStart:
    case CssValueId::kEnd:
    case CssValueId::kSpanStart:
    case CssValueId::kSpanEnd:
      return PositionAreaKeyword::Type::kStartEnd;
    case CssValueId::kSelfStart:
    case CssValueId::kSelfEnd:
    case CssValueId::kSpanSelfStart:
    case CssValueId::kSpanSelfEnd:
      return PositionAreaKeyword::Type::kSelfStartEnd;
    default:
      return std::nullopt;
  }
}

std::optional<PositionAreaKeyword> ConsumePositionAreaKeyword(
    CssTokenStream& stream,
    bool allow_any_keyword) {
  const std::optional<PositionAreaKeyword::Type> type =
      PositionAreaKeywordType(stream.Peek().Id(), allow_any_keyword);
  if (!type) {
    return std::nullopt;
  }
  return PositionAreaKeyword{ConsumeIdent(stream), *type};
}

// flip-block || flip-inline || flip-start || flip-x || flip-y, in the order
// that they come in.
std::vector<scoped_refptr<const CssValue>> ConsumeFlips(
    CssTokenStream& stream) {
  std::vector<scoped_refptr<const CssValue>> flips;
  std::array remaining = {CssValueId::kFlipBlock, CssValueId::kFlipInline,
                          CssValueId::kFlipStart, CssValueId::kFlipX,
                          CssValueId::kFlipY};
  for (bool found = true; found;) {
    found = false;
    for (CssValueId& flip : remaining) {
      if (flip != CssValueId::kInvalid && stream.Peek().Id() == flip) {
        flips.push_back(ConsumeIdent(stream));
        flip = CssValueId::kInvalid;
        found = true;
      }
    }
  }
  return flips;
}

}  // namespace

scoped_refptr<const CssValue> ConsumePositionArea(CssTokenStream& stream,
                                                  bool allow_any_keyword) {
  using Type = PositionAreaKeyword::Type;
  std::optional<PositionAreaKeyword> first =
      ConsumePositionAreaKeyword(stream, allow_any_keyword);
  if (!first) {
    return nullptr;
  }
  std::optional<PositionAreaKeyword> second =
      ConsumePositionAreaKeyword(stream, allow_any_keyword);
  if (!second) {
    return first->value;
  }
  if (first->type == Type::kVertical || first->type == Type::kInline ||
      first->type == Type::kSelfInline || second->type == Type::kHorizontal ||
      second->type == Type::kBlock || second->type == Type::kSelfBlock) {
    // The order of the grammar.
    std::swap(first, second);
  }
  if (!PositionAreaKeyword::IsCompatiblePair(*first, *second)) {
    return nullptr;
  }
  const CssValueId first_id = first->value->value_id();
  const CssValueId second_id = second->value->value_id();
  if (first_id == second_id) {
    return first->value;
  }
  // What a keyword that is alone and not repeated has for the other one.
  const CssValueId other =
      allow_any_keyword ? CssValueId::kAny : CssValueId::kSpanAll;
  if (first_id == other && !IsRepeatedPositionAreaValue(second_id)) {
    return second->value;
  }
  if (second_id == other && !IsRepeatedPositionAreaValue(first_id)) {
    return first->value;
  }
  return base::MakeRefCounted<CssValuePair>(
      std::move(first->value), std::move(second->value),
      CssValuePair::IdenticalValuesPolicy::kDropIdenticalValues);
}

bool IsRepeatedPositionAreaValue(CssValueId id) {
  switch (id) {
    case CssValueId::kSpanAll:
    case CssValueId::kCenter:
    case CssValueId::kStart:
    case CssValueId::kEnd:
    case CssValueId::kSpanStart:
    case CssValueId::kSpanEnd:
    case CssValueId::kSelfStart:
    case CssValueId::kSelfEnd:
    case CssValueId::kSpanSelfStart:
    case CssValueId::kSpanSelfEnd:
    case CssValueId::kAny:
      return true;
    default:
      return false;
  }
}

scoped_refptr<const CssValue> ConsumeDashedIdentOrTactic(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  scoped_refptr<const CssValue> dashed_ident;
  std::vector<scoped_refptr<const CssValue>> flips;
  while (!stream.AtEnd()) {
    if (!dashed_ident) {
      dashed_ident = ConsumeDashedIdent(stream, context, local_context);
      if (!dashed_ident && context.mode() == CssParserMode::kUaSheetMode &&
          stream.Peek().type == CssTokenType::kIdent &&
          std::u16string_view(stream.Peek().value).starts_with(u"-internal-")) {
        dashed_ident = ConsumeCustomIdent(stream, context, local_context);
      }
      if (dashed_ident) {
        continue;
      }
    }
    if (flips.empty()) {
      flips = ConsumeFlips(stream);
      if (!flips.empty()) {
        continue;
      }
    }
    break;
  }
  CssValueList::Values values;
  if (dashed_ident) {
    values.push_back(std::move(dashed_ident));
  }
  for (scoped_refptr<const CssValue>& flip : flips) {
    values.push_back(std::move(flip));
  }
  return values.empty()
             ? nullptr
             : base::MakeRefCounted<CssValueList>(
                   CssValueList::Separator::kSpace, std::move(values));
}

scoped_refptr<const CssValue> ConsumeAnchoredFallbackQueryValue(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  // <dashed-ident> || <try-tactic>
  if (scoped_refptr<const CssValue> value =
          ConsumeDashedIdentOrTactic(stream, context, local_context)) {
    return value;
  }
  return ConsumePositionArea(stream, /*allow_any_keyword=*/true);
}

}  // namespace mitto::css_parsing_utils
