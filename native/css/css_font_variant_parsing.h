// Copyright 2016 The Chromium Authors
// Copyright 2022 The Chromium Authors
// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The keywords and functions that font-variant shares with its longhands.
// font-variant offers each token to a parser of every longhand, so each says
// whether the token was one of its own.
//
// Upstream: third_party/blink/renderer/core/css/parser/font_variant_alternates_parser.h
// Upstream: third_party/blink/renderer/core/css/parser/font_variant_east_asian_parser.h
// Upstream: third_party/blink/renderer/core/css/parser/font_variant_ligatures_parser.h
// Upstream: third_party/blink/renderer/core/css/parser/font_variant_numeric_parser.h

#ifndef MITTO_CSS_CSS_FONT_VARIANT_PARSING_H_
#define MITTO_CSS_CSS_FONT_VARIANT_PARSING_H_

#include <stddef.h>

#include <array>
#include <optional>

#include "base/memory/scoped_refptr.h"
#include "base/memory/stack_allocated.h"
#include "mitto/css/css_parser_context.h"
#include "mitto/css/css_parser_local_context.h"
#include "mitto/css/css_token_stream.h"
#include "mitto/css/css_value.h"
#include "mitto/css/css_value_id.h"
#include "mitto/css/css_value_list.h"

namespace mitto {

enum class FontVariantResult {
  kConsumedValue,
  // A second keyword of a group, which makes the whole value invalid.
  kDisallowedValue,
  // None of the longhand's own.
  kUnknownValue,
};

// Takes at most one keyword of each of a longhand's groups.
class FontVariantKeywordParser {
  STACK_ALLOCATED();

 public:
  static constexpr size_t kMaxGroups = 5;

  static FontVariantKeywordParser ForLigatures();
  static FontVariantKeywordParser ForNumeric();
  static FontVariantKeywordParser ForEastAsian();

  FontVariantKeywordParser(const FontVariantKeywordParser&) = delete;
  FontVariantKeywordParser& operator=(const FontVariantKeywordParser&) = delete;
  ~FontVariantKeywordParser();

  FontVariantResult Consume(CssTokenStream& stream);

  // The keywords, or `normal` without any.
  scoped_refptr<const CssValue> TakeValue();

 private:
  // The group of a keyword, below kMaxGroups.
  using GroupOf = std::optional<size_t> (*)(CssValueId id);
  // Whether the value keeps the order of the text, or goes by group.
  enum class Order { kAsWritten, kByGroup };

  FontVariantKeywordParser(GroupOf group_of, Order order);

  const GroupOf group_of_;
  const Order order_;
  std::array<scoped_refptr<const CssValue>, kMaxGroups> by_group_;
  CssValueList::Values as_written_;
};

class FontVariantAlternatesParser {
  STACK_ALLOCATED();

 public:
  FontVariantAlternatesParser();
  FontVariantAlternatesParser(const FontVariantAlternatesParser&) = delete;
  FontVariantAlternatesParser& operator=(const FontVariantAlternatesParser&) =
      delete;
  ~FontVariantAlternatesParser();

  // Never kDisallowedValue: a second function of a kind stays in the stream,
  // and so does one that does not parse.
  FontVariantResult Consume(CssTokenStream& stream,
                            const CssParserContext& context,
                            CssParserLocalContext& local_context);

  // What was consumed, in the order of the specification, or `normal`.
  scoped_refptr<const CssValue> TakeValue();

 private:
  // In the order that they are written in.
  enum Kind : size_t {
    kStylistic,
    kHistoricalForms,
    kStyleset,
    kCharacterVariant,
    kSwash,
    kOrnaments,
    kAnnotation,
    kKinds,
  };

  static std::optional<Kind> KindOf(CssValueId function);

  std::array<scoped_refptr<const CssValue>, kKinds> values_;
};

}  // namespace mitto

#endif  // MITTO_CSS_CSS_FONT_VARIANT_PARSING_H_
