// Copyright 2025 The Chromium Authors
// Copyright 2017 The Chromium Authors
// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The parsers of gap decorations, the rules between rows and columns:
// https://drafts.csswg.org/css-gaps-1/
//
// Upstream: third_party/blink/renderer/core/css/css_gap_decoration_property_utils.cc
// Upstream: third_party/blink/renderer/core/css/properties/css_parsing_utils.cc
// Upstream: third_party/blink/renderer/core/css/properties/longhands/longhands_custom.cc
// Upstream: third_party/blink/renderer/core/css/properties/shorthands/shorthands_custom.cc

#include <stddef.h>

#include <algorithm>
#include <array>
#include <optional>
#include <utility>
#include <vector>

#include "base/containers/span.h"
#include "mitto/css/css_box_parsing.h"
#include "mitto/css/css_color_parsing.h"
#include "mitto/css/css_identifier_value.h"
#include "mitto/css/css_parser_fast_paths.h"
#include "mitto/css/css_parser_local_context.h"
#include "mitto/css/css_parsing_utils.h"
#include "mitto/css/css_primitive_value.h"
#include "mitto/css/css_property_parsers.h"
#include "mitto/css/css_repeat_value.h"
#include "mitto/css/css_value_list.h"
#include "mitto/css/style_property_shorthand.h"

namespace mitto {

namespace {

using css_parsing_utils::AddProperty;
using css_parsing_utils::ConsumeCommaIncludingWhitespace;
using css_parsing_utils::ConsumeIdent;
using css_parsing_utils::IsImplicitProperty;

enum class RulePart { kWidth, kStyle, kColor };
constexpr auto kRuleParts =
    std::to_array({RulePart::kWidth, RulePart::kStyle, RulePart::kColor});

// What a rule is made of, or a list of it for each, in the order of RulePart.
using RuleValues = std::array<scoped_refptr<const CssValue>, kRuleParts.size()>;
using RuleLists = std::array<CssValueList::Values, kRuleParts.size()>;

scoped_refptr<const CssValueList> CommaSeparated(CssValueList::Values values) {
  return base::MakeRefCounted<CssValueList>(CssValueList::Separator::kComma,
                                            std::move(values));
}

scoped_refptr<const CssValue> ConsumeRulePart(
    RulePart part,
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  switch (part) {
    case RulePart::kWidth:
      return css_parsing_utils::ConsumeLineWidth(
          stream, context, local_context,
          css_parsing_utils::UnitlessQuirk::kForbid);
    case RulePart::kStyle:
      return IsBorderStyleValue(stream.Peek().Id()) ? ConsumeIdent(stream)
                                                    : nullptr;
    case RulePart::kColor:
      return css_parsing_utils::ConsumeColor(stream, context, local_context);
  }
}

// The count of repeat() and the comma after it: null for `auto`, or nullopt if
// they are not there.
std::optional<scoped_refptr<const CssPrimitiveValue>> ConsumeRepetitions(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  scoped_refptr<const CssPrimitiveValue> repetitions;
  if (!ConsumeIdent<CssValueId::kAuto>(stream)) {
    repetitions = css_parsing_utils::ConsumePositiveInteger(stream, context,
                                                            local_context);
    if (!repetitions) {
      return std::nullopt;
    }
  }
  if (!ConsumeCommaIncludingWhitespace(stream)) {
    return std::nullopt;
  }
  return repetitions;
}

// repeat() in a list of one part, or null with the stream where it was.
scoped_refptr<const CssRepeatValue> ConsumePartRepeat(
    RulePart part,
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  CssParserLocalContext::FunctionLocalContext function_context(
      CssValueId::kRepeat, local_context);
  scoped_refptr<const CssRepeatValue> value;
  {
    CssTokenStream::RestoringBlockGuard guard(stream);
    stream.ConsumeWhitespace();
    std::optional<scoped_refptr<const CssPrimitiveValue>> repetitions =
        ConsumeRepetitions(stream, context, local_context);
    if (!repetitions) {
      return nullptr;
    }
    scoped_refptr<const CssValue> values =
        css_parsing_utils::ConsumeCommaSeparatedList(stream, [&] {
          return ConsumeRulePart(part, stream, context, local_context);
        });
    if (!values || !guard.Release()) {
      return nullptr;
    }
    value = base::MakeRefCounted<CssRepeatValue>(*std::move(repetitions),
                                                 &To<CssValueList>(*values));
  }
  stream.ConsumeWhitespace();
  return value;
}

// A list of one part, with at most one repeat() that is `auto`. As in Blink, a
// comma may end it.
scoped_refptr<const CssValue> ConsumePartList(
    RulePart part,
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  bool has_auto_repeat = false;
  CssValueList::Values values;
  do {
    if (stream.Peek().FunctionId() == CssValueId::kRepeat) {
      scoped_refptr<const CssRepeatValue> repeat =
          ConsumePartRepeat(part, stream, context, local_context);
      if (!repeat || (repeat->IsAutoRepeat() && has_auto_repeat)) {
        return nullptr;
      }
      has_auto_repeat |= repeat->IsAutoRepeat();
      values.push_back(std::move(repeat));
      continue;
    }
    scoped_refptr<const CssValue> value =
        ConsumeRulePart(part, stream, context, local_context);
    if (!value) {
      break;
    }
    values.push_back(std::move(value));
  } while (ConsumeCommaIncludingWhitespace(stream));
  return values.empty() ? nullptr : CommaSeparated(std::move(values));
}

// <gap-rule>: its parts in any order, where those that are left out have their
// initial value. Returns false if there is none.
bool ConsumeRule(CssTokenStream& stream,
                 const CssParserContext& context,
                 CssParserLocalContext& local_context,
                 RuleValues& rule) {
  bool found_any = false;
  bool found = true;
  while (found && !stream.AtEnd() &&
         stream.Peek().type != CssTokenType::kComma) {
    found = false;
    for (size_t i = 0; i < rule.size(); ++i) {
      if (!rule[i]) {
        rule[i] =
            ConsumeRulePart(kRuleParts[i], stream, context, local_context);
        found |= rule[i] != nullptr;
      }
    }
    found_any |= found;
  }
  if (!found_any) {
    return false;
  }
  constexpr auto kInitialValues = std::to_array(
      {CssValueId::kMedium, CssValueId::kNone, CssValueId::kCurrentcolor});
  for (size_t i = 0; i < rule.size(); ++i) {
    if (!rule[i]) {
      rule[i] = base::MakeRefCounted<CssIdentifierValue>(kInitialValues[i]);
    }
  }
  return true;
}

void Append(RuleValues rule, RuleLists& lists) {
  for (size_t i = 0; i < rule.size(); ++i) {
    lists[i].push_back(std::move(rule[i]));
  }
}

// repeat() in a list of rules: one of the same count for each part.
bool ConsumeRuleRepeat(CssTokenStream& stream,
                       const CssParserContext& context,
                       CssParserLocalContext& local_context,
                       bool& has_auto_repeat,
                       RuleValues& repeats) {
  {
    CssTokenStream::RestoringBlockGuard guard(stream);
    stream.ConsumeWhitespace();
    const std::optional<scoped_refptr<const CssPrimitiveValue>> repetitions =
        ConsumeRepetitions(stream, context, local_context);
    if (!repetitions || (!*repetitions && has_auto_repeat)) {
      return false;
    }
    has_auto_repeat |= !*repetitions;
    RuleLists lists;
    // As in Blink, a comma may end the rules here and in the shorthand.
    while (!stream.AtEnd()) {
      RuleValues rule;
      if (!ConsumeRule(stream, context, local_context, rule)) {
        return false;
      }
      Append(std::move(rule), lists);
      if (!ConsumeCommaIncludingWhitespace(stream)) {
        break;
      }
    }
    if (lists.front().empty() || !guard.Release()) {
      return false;
    }
    for (size_t i = 0; i < repeats.size(); ++i) {
      repeats[i] = base::MakeRefCounted<CssRepeatValue>(
          *repetitions, CommaSeparated(std::move(lists[i])));
    }
  }
  stream.ConsumeWhitespace();
  return true;
}

// The lists of column-rule, row-rule or rule, or false.
bool ConsumeRules(CssTokenStream& stream,
                  const CssParserContext& context,
                  CssParserLocalContext& local_context,
                  RuleValues& values) {
  RuleLists lists;
  bool has_auto_repeat = false;
  while (!stream.AtEnd()) {
    RuleValues rule;
    const bool is_valid =
        stream.Peek().FunctionId() == CssValueId::kRepeat
            ? ConsumeRuleRepeat(stream, context, local_context, has_auto_repeat,
                                rule)
            : ConsumeRule(stream, context, local_context, rule);
    if (!is_valid) {
      return false;
    }
    Append(std::move(rule), lists);
    if (!ConsumeCommaIncludingWhitespace(stream)) {
      break;
    }
  }
  if (lists.front().empty()) {
    return false;
  }
  for (size_t i = 0; i < values.size(); ++i) {
    values[i] = CommaSeparated(std::move(lists[i]));
  }
  return true;
}

// Sets longhands to `values` in order, or each to the value that is alone.
void AddAll(CssPropertyId shorthand,
            base::span<const CssPropertyId> longhands,
            base::span<const scoped_refptr<const CssValue>> values,
            bool important,
            std::vector<CssPropertyValue>& properties) {
  for (size_t i = 0; i < longhands.size(); ++i) {
    AddProperty(longhands[i], shorthand, values[i % values.size()], important,
                IsImplicitProperty::kNotImplicit, properties);
  }
}

// Parses the rules of `shorthands`, of which each has the longhands of a width,
// a style and a color.
bool ParseRules(base::span<const CssPropertyId> shorthands,
                bool important,
                CssTokenStream& stream,
                const CssParserContext& context,
                CssParserLocalContext& local_context,
                std::vector<CssPropertyValue>& properties) {
  RuleValues values;
  if (!ConsumeRules(stream, context, local_context, values)) {
    return false;
  }
  for (CssPropertyId shorthand : shorthands) {
    AddAll(shorthand,
           ShorthandForProperty(shorthand, context.features()).longhands,
           values, important, properties);
  }
  return true;
}

// A shorthand that sets one part of the rules of columns and rows.
bool ParsePartOfBoth(CssPropertyId shorthand,
                     RulePart part,
                     bool important,
                     CssTokenStream& stream,
                     const CssParserContext& context,
                     CssParserLocalContext& local_context,
                     std::vector<CssPropertyValue>& properties) {
  const scoped_refptr<const CssValue> value =
      ConsumePartList(part, stream, context, local_context);
  if (!value) {
    return false;
  }
  AddAll(shorthand,
         ShorthandForProperty(shorthand, context.features()).longhands,
         base::span_from_ref(value), important, properties);
  return true;
}

// overlap-join | <length-percentage>
scoped_refptr<const CssValue> ConsumeRuleInset(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  if (scoped_refptr<const CssValue> keyword =
          ConsumeIdent<CssValueId::kOverlapJoin>(stream)) {
    return keyword;
  }
  return css_parsing_utils::ConsumeLengthOrPercent(
      stream, context, local_context, CssValueRange::kAll);
}

// The insets of a start and an end, of which the end may be left out.
using InsetPair = std::array<scoped_refptr<const CssValue>, 2>;

bool ConsumeInsetPair(CssTokenStream& stream,
                      const CssParserContext& context,
                      CssParserLocalContext& local_context,
                      InsetPair& insets) {
  insets[0] = ConsumeRuleInset(stream, context, local_context);
  if (!insets[0]) {
    return false;
  }
  // A slash or the `!` of `!important` may follow.
  insets[1] = stream.AtEnd() || stream.Peek().type == CssTokenType::kDelimiter
                  ? insets[0]
                  : ConsumeRuleInset(stream, context, local_context);
  return insets[1] != nullptr;
}

// A shorthand of one inset for all of its longhands.
bool ParseOneInset(CssPropertyId shorthand,
                   bool important,
                   CssTokenStream& stream,
                   const CssParserContext& context,
                   CssParserLocalContext& local_context,
                   std::vector<CssPropertyValue>& properties) {
  const scoped_refptr<const CssValue> inset =
      ConsumeRuleInset(stream, context, local_context);
  if (!inset) {
    return false;
  }
  AddAll(shorthand,
         ShorthandForProperty(shorthand, context.features()).longhands,
         base::span_from_ref(inset), important, properties);
  return true;
}

// `shorthands`, each with the longhands of a start and an end.
bool ParseInsetPair(base::span<const CssPropertyId> shorthands,
                    bool important,
                    CssTokenStream& stream,
                    const CssParserContext& context,
                    CssParserLocalContext& local_context,
                    std::vector<CssPropertyValue>& properties) {
  InsetPair insets;
  if (!ConsumeInsetPair(stream, context, local_context, insets)) {
    return false;
  }
  for (CssPropertyId shorthand : shorthands) {
    AddAll(shorthand,
           ShorthandForProperty(shorthand, context.features()).longhands,
           insets, important, properties);
  }
  return true;
}

// [ <inset>{1,2} ] [ / <inset>{1,2} ]?, the insets of caps and of junctions,
// for the longhands of `directions`, which are column-rule-inset,
// row-rule-inset or both.
bool ParseRuleInsets(CssPropertyId shorthand,
                     base::span<const CssPropertyId> directions,
                     bool important,
                     CssTokenStream& stream,
                     const CssParserContext& context,
                     CssParserLocalContext& local_context,
                     std::vector<CssPropertyValue>& properties) {
  InsetPair cap;
  if (!ConsumeInsetPair(stream, context, local_context, cap)) {
    return false;
  }
  InsetPair junction = cap;
  if (css_parsing_utils::ConsumeSlashIncludingWhitespace(stream) &&
      !ConsumeInsetPair(stream, context, local_context, junction)) {
    return false;
  }
  const scoped_refptr<const CssValue> insets[] = {cap[0], cap[1], junction[0],
                                                  junction[1]};
  for (CssPropertyId direction : directions) {
    AddAll(shorthand,
           ShorthandForProperty(direction, context.features()).longhands,
           insets, important, properties);
  }
  return true;
}

// A shorthand that sets one keyword for columns and then for rows.
bool AddToBothRules(CssPropertyId shorthand,
                    CssPropertyId column,
                    CssPropertyId row,
                    scoped_refptr<const CssValue> keyword,
                    bool important,
                    std::vector<CssPropertyValue>& properties) {
  if (!keyword) {
    return false;
  }
  AddAll(shorthand, {{column, row}}, base::span_from_ref(keyword), important,
         properties);
  return true;
}

}  // namespace

namespace css_property_parsers {

bool ParseColumnRule(bool important,
                     CssTokenStream& stream,
                     const CssParserContext& context,
                     CssParserLocalContext& local_context,
                     std::vector<CssPropertyValue>& properties) {
  return ParseRules({CssPropertyId::kColumnRule}, important, stream, context,
                    local_context, properties);
}

scoped_refptr<const CssValue> ParseColumnRuleColor(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  return ConsumePartList(RulePart::kColor, stream, context, local_context);
}

bool ParseColumnRuleInset(bool important,
                          CssTokenStream& stream,
                          const CssParserContext& context,
                          CssParserLocalContext& local_context,
                          std::vector<CssPropertyValue>& properties) {
  return ParseRuleInsets(CssPropertyId::kColumnRuleInset,
                         {CssPropertyId::kColumnRuleInset}, important, stream,
                         context, local_context, properties);
}

bool ParseColumnRuleInsetCap(bool important,
                             CssTokenStream& stream,
                             const CssParserContext& context,
                             CssParserLocalContext& local_context,
                             std::vector<CssPropertyValue>& properties) {
  return ParseInsetPair({CssPropertyId::kColumnRuleInsetCap}, important, stream,
                        context, local_context, properties);
}

scoped_refptr<const CssValue> ParseColumnRuleInsetCapEnd(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  return ConsumeRuleInset(stream, context, local_context);
}

scoped_refptr<const CssValue> ParseColumnRuleInsetCapStart(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  return ConsumeRuleInset(stream, context, local_context);
}

bool ParseColumnRuleInsetEnd(bool important,
                             CssTokenStream& stream,
                             const CssParserContext& context,
                             CssParserLocalContext& local_context,
                             std::vector<CssPropertyValue>& properties) {
  return ParseOneInset(CssPropertyId::kColumnRuleInsetEnd, important, stream,
                       context, local_context, properties);
}

bool ParseColumnRuleInsetJunction(bool important,
                                  CssTokenStream& stream,
                                  const CssParserContext& context,
                                  CssParserLocalContext& local_context,
                                  std::vector<CssPropertyValue>& properties) {
  return ParseInsetPair({CssPropertyId::kColumnRuleInsetJunction}, important,
                        stream, context, local_context, properties);
}

scoped_refptr<const CssValue> ParseColumnRuleInsetJunctionEnd(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  return ConsumeRuleInset(stream, context, local_context);
}

scoped_refptr<const CssValue> ParseColumnRuleInsetJunctionStart(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  return ConsumeRuleInset(stream, context, local_context);
}

bool ParseColumnRuleInsetStart(bool important,
                               CssTokenStream& stream,
                               const CssParserContext& context,
                               CssParserLocalContext& local_context,
                               std::vector<CssPropertyValue>& properties) {
  return ParseOneInset(CssPropertyId::kColumnRuleInsetStart, important, stream,
                       context, local_context, properties);
}

scoped_refptr<const CssValue> ParseColumnRuleStyle(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  return ConsumePartList(RulePart::kStyle, stream, context, local_context);
}

scoped_refptr<const CssValue> ParseColumnRuleWidth(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  return ConsumePartList(RulePart::kWidth, stream, context, local_context);
}

bool ParseRowRule(bool important,
                  CssTokenStream& stream,
                  const CssParserContext& context,
                  CssParserLocalContext& local_context,
                  std::vector<CssPropertyValue>& properties) {
  return ParseRules({CssPropertyId::kRowRule}, important, stream, context,
                    local_context, properties);
}

scoped_refptr<const CssValue> ParseRowRuleColor(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  return ConsumePartList(RulePart::kColor, stream, context, local_context);
}

bool ParseRowRuleInset(bool important,
                       CssTokenStream& stream,
                       const CssParserContext& context,
                       CssParserLocalContext& local_context,
                       std::vector<CssPropertyValue>& properties) {
  return ParseRuleInsets(CssPropertyId::kRowRuleInset,
                         {CssPropertyId::kRowRuleInset}, important, stream,
                         context, local_context, properties);
}

bool ParseRowRuleInsetCap(bool important,
                          CssTokenStream& stream,
                          const CssParserContext& context,
                          CssParserLocalContext& local_context,
                          std::vector<CssPropertyValue>& properties) {
  return ParseInsetPair({CssPropertyId::kRowRuleInsetCap}, important, stream,
                        context, local_context, properties);
}

scoped_refptr<const CssValue> ParseRowRuleInsetCapEnd(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  return ConsumeRuleInset(stream, context, local_context);
}

scoped_refptr<const CssValue> ParseRowRuleInsetCapStart(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  return ConsumeRuleInset(stream, context, local_context);
}

bool ParseRowRuleInsetEnd(bool important,
                          CssTokenStream& stream,
                          const CssParserContext& context,
                          CssParserLocalContext& local_context,
                          std::vector<CssPropertyValue>& properties) {
  return ParseOneInset(CssPropertyId::kRowRuleInsetEnd, important, stream,
                       context, local_context, properties);
}

bool ParseRowRuleInsetJunction(bool important,
                               CssTokenStream& stream,
                               const CssParserContext& context,
                               CssParserLocalContext& local_context,
                               std::vector<CssPropertyValue>& properties) {
  return ParseInsetPair({CssPropertyId::kRowRuleInsetJunction}, important,
                        stream, context, local_context, properties);
}

scoped_refptr<const CssValue> ParseRowRuleInsetJunctionEnd(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  return ConsumeRuleInset(stream, context, local_context);
}

scoped_refptr<const CssValue> ParseRowRuleInsetJunctionStart(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  return ConsumeRuleInset(stream, context, local_context);
}

bool ParseRowRuleInsetStart(bool important,
                            CssTokenStream& stream,
                            const CssParserContext& context,
                            CssParserLocalContext& local_context,
                            std::vector<CssPropertyValue>& properties) {
  return ParseOneInset(CssPropertyId::kRowRuleInsetStart, important, stream,
                       context, local_context, properties);
}

scoped_refptr<const CssValue> ParseRowRuleStyle(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  return ConsumePartList(RulePart::kStyle, stream, context, local_context);
}

scoped_refptr<const CssValue> ParseRowRuleWidth(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  return ConsumePartList(RulePart::kWidth, stream, context, local_context);
}

bool ParseRule(bool important,
               CssTokenStream& stream,
               const CssParserContext& context,
               CssParserLocalContext& local_context,
               std::vector<CssPropertyValue>& properties) {
  return ParseRules({CssPropertyId::kColumnRule, CssPropertyId::kRowRule},
                    important, stream, context, local_context, properties);
}

bool ParseRuleBreak(bool important,
                    CssTokenStream& stream,
                    const CssParserContext&,
                    CssParserLocalContext&,
                    std::vector<CssPropertyValue>& properties) {
  return AddToBothRules(
      CssPropertyId::kRuleBreak, CssPropertyId::kColumnRuleBreak,
      CssPropertyId::kRowRuleBreak,
      ConsumeIdent<CssValueId::kNone, CssValueId::kIntersection,
                   CssValueId::kNormal>(stream),
      important, properties);
}

bool ParseRuleColor(bool important,
                    CssTokenStream& stream,
                    const CssParserContext& context,
                    CssParserLocalContext& local_context,
                    std::vector<CssPropertyValue>& properties) {
  return ParsePartOfBoth(CssPropertyId::kRuleColor, RulePart::kColor, important,
                         stream, context, local_context, properties);
}

bool ParseRuleInset(bool important,
                    CssTokenStream& stream,
                    const CssParserContext& context,
                    CssParserLocalContext& local_context,
                    std::vector<CssPropertyValue>& properties) {
  return ParseRuleInsets(
      CssPropertyId::kRuleInset,
      {CssPropertyId::kColumnRuleInset, CssPropertyId::kRowRuleInset},
      important, stream, context, local_context, properties);
}

// The row's longhands come first here and in rule-inset-junction, each as of
// its own direction's shorthand, as in Blink.
bool ParseRuleInsetCap(bool important,
                       CssTokenStream& stream,
                       const CssParserContext& context,
                       CssParserLocalContext& local_context,
                       std::vector<CssPropertyValue>& properties) {
  return ParseInsetPair(
      {CssPropertyId::kRowRuleInsetCap, CssPropertyId::kColumnRuleInsetCap},
      important, stream, context, local_context, properties);
}

bool ParseRuleInsetEnd(bool important,
                       CssTokenStream& stream,
                       const CssParserContext& context,
                       CssParserLocalContext& local_context,
                       std::vector<CssPropertyValue>& properties) {
  return ParseOneInset(CssPropertyId::kRuleInsetEnd, important, stream, context,
                       local_context, properties);
}

bool ParseRuleInsetJunction(bool important,
                            CssTokenStream& stream,
                            const CssParserContext& context,
                            CssParserLocalContext& local_context,
                            std::vector<CssPropertyValue>& properties) {
  return ParseInsetPair({CssPropertyId::kRowRuleInsetJunction,
                         CssPropertyId::kColumnRuleInsetJunction},
                        important, stream, context, local_context, properties);
}

bool ParseRuleInsetStart(bool important,
                         CssTokenStream& stream,
                         const CssParserContext& context,
                         CssParserLocalContext& local_context,
                         std::vector<CssPropertyValue>& properties) {
  return ParseOneInset(CssPropertyId::kRuleInsetStart, important, stream,
                       context, local_context, properties);
}

bool ParseRuleStyle(bool important,
                    CssTokenStream& stream,
                    const CssParserContext& context,
                    CssParserLocalContext& local_context,
                    std::vector<CssPropertyValue>& properties) {
  return ParsePartOfBoth(CssPropertyId::kRuleStyle, RulePart::kStyle, important,
                         stream, context, local_context, properties);
}

bool ParseRuleVisibilityItems(bool important,
                              CssTokenStream& stream,
                              const CssParserContext&,
                              CssParserLocalContext&,
                              std::vector<CssPropertyValue>& properties) {
  return AddToBothRules(
      CssPropertyId::kRuleVisibilityItems,
      CssPropertyId::kColumnRuleVisibilityItems,
      CssPropertyId::kRowRuleVisibilityItems,
      ConsumeIdent<CssValueId::kNormal, CssValueId::kAll, CssValueId::kAround,
                   CssValueId::kBetween>(stream),
      important, properties);
}

bool ParseRuleWidth(bool important,
                    CssTokenStream& stream,
                    const CssParserContext& context,
                    CssParserLocalContext& local_context,
                    std::vector<CssPropertyValue>& properties) {
  return ParsePartOfBoth(CssPropertyId::kRuleWidth, RulePart::kWidth, important,
                         stream, context, local_context, properties);
}

}  // namespace css_property_parsers

}  // namespace mitto
