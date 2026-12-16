// Copyright 2017 The Chromium Authors
// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/css/properties/css_parsing_utils.cc
// Upstream: third_party/blink/renderer/core/css/ua_counter_style_map.cc

#include "mitto/css/css_text_parsing.h"

#include <stddef.h>

#include <array>
#include <string>
#include <string_view>
#include <utility>

#include "base/containers/fixed_flat_set.h"
#include "base/strings/string_util.h"
#include "mitto/css/css_color_parsing.h"
#include "mitto/css/css_identifier_value.h"
#include "mitto/css/css_math_expression.h"
#include "mitto/css/css_parser_mode.h"
#include "mitto/css/css_parsing_utils.h"
#include "mitto/css/css_primitive_value.h"
#include "mitto/css/css_string_value.h"
#include "mitto/css/css_text_values.h"
#include "mitto/css/css_token.h"
#include "mitto/css/css_value_id.h"
#include "mitto/css/css_value_list.h"

namespace mitto::css_parsing_utils {

namespace {

scoped_refptr<const CssValue> SpaceSeparated(CssValueList::Values values) {
  return base::MakeRefCounted<CssValueList>(CssValueList::Separator::kSpace,
                                            std::move(values));
}

// A number of lines of an initial letter. What calc() gives is clamped later.
scoped_refptr<const CssPrimitiveValue> ConsumeInitialLetterSize(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  scoped_refptr<const CssPrimitiveValue> size = ConsumeNumber(
      stream, context, local_context, CssValueRange::kNonNegative);
  const auto* literal = DynamicTo<CssNumericLiteralValue>(size.get());
  return literal && literal->DoubleValue() < 1 ? nullptr : size;
}

// A counter's name, with a number if one follows.
scoped_refptr<const CssValue> ConsumeCounter(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context,
    int default_value) {
  if (stream.Peek().Id() == CssValueId::kNone) {
    return nullptr;
  }
  scoped_refptr<const CssCustomIdentValue> name =
      ConsumeCustomIdent(stream, context, local_context);
  if (!name) {
    return nullptr;
  }
  scoped_refptr<const CssPrimitiveValue> value =
      ConsumeInteger(stream, context, local_context);
  if (!value) {
    value = CssNumericLiteralValue::Create(default_value, CssUnit::kInteger);
  }
  return base::MakeRefCounted<CssCounterValue>(std::move(name),
                                               std::move(value));
}

// The counter styles that Chrome has itself:
// https://drafts.csswg.org/css-counter-styles-3/#predefined-counters
bool IsPredefinedCounterStyle(std::u16string_view name) {
  static constexpr auto kNames = base::MakeFixedFlatSet<std::u16string_view>({
      u"arabic-indic",
      u"armenian",
      u"bengali",
      u"cambodian",
      u"circle",
      u"cjk-decimal",
      u"cjk-earthly-branch",
      u"cjk-heavenly-stem",
      u"cjk-ideographic",
      u"decimal",
      u"decimal-leading-zero",
      u"devanagari",
      u"disc",
      u"disclosure-closed",
      u"disclosure-open",
      u"ethiopic-halehame",
      u"ethiopic-halehame-am",
      u"ethiopic-halehame-ti-er",
      u"ethiopic-halehame-ti-et",
      u"ethiopic-numeric",
      u"georgian",
      u"gujarati",
      u"gurmukhi",
      u"hangul",
      u"hangul-consonant",
      u"hebrew",
      u"hiragana",
      u"hiragana-iroha",
      u"japanese-formal",
      u"japanese-informal",
      u"kannada",
      u"katakana",
      u"katakana-iroha",
      u"khmer",
      u"korean-hangul-formal",
      u"korean-hanja-formal",
      u"korean-hanja-informal",
      u"lao",
      u"lower-alpha",
      u"lower-armenian",
      u"lower-greek",
      u"lower-latin",
      u"lower-roman",
      u"malayalam",
      u"mongolian",
      u"myanmar",
      u"oriya",
      u"persian",
      u"simp-chinese-formal",
      u"simp-chinese-informal",
      u"square",
      u"tamil",
      u"telugu",
      u"thai",
      u"tibetan",
      u"trad-chinese-formal",
      u"trad-chinese-informal",
      u"upper-alpha",
      u"upper-armenian",
      u"upper-latin",
      u"upper-roman",
      u"urdu",
  });
  return kNames.contains(name);
}

}  // namespace

scoped_refptr<const CssValue> ParseSpacing(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  if (stream.Peek().Id() == CssValueId::kNormal) {
    return ConsumeIdent(stream);
  }
  return ConsumeLengthOrPercent(stream, context, local_context,
                                CssValueRange::kAll, UnitlessQuirk::kAllow);
}

// [ none | grow | shrink ] [ consistent | per-line | per-line-all ]?
// <percentage>?
scoped_refptr<const CssValue> ConsumeTextFit(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  scoped_refptr<const CssValue> type =
      ConsumeIdent<CssValueId::kNone, CssValueId::kGrow, CssValueId::kShrink>(
          stream);
  if (!type) {
    return nullptr;
  }
  CssValueList::Values values = {std::move(type)};
  if (scoped_refptr<const CssValue> target =
          ConsumeIdent<CssValueId::kConsistent, CssValueId::kPerLine,
                       CssValueId::kPerLineAll>(stream)) {
    values.push_back(std::move(target));
  }
  if (scoped_refptr<const CssValue> percentage = ConsumePercent(
          stream, context, local_context, CssValueRange::kNonNegative)) {
    values.push_back(std::move(percentage));
  }
  return SpaceSeparated(std::move(values));
}

// [ auto | <integer> ]{1,3}
scoped_refptr<const CssValue> ConsumeHyphenateLimitChars(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  static constexpr size_t kMaxValues = 3;
  CssValueList::Values values;
  while (!stream.AtEnd() && values.size() < kMaxValues) {
    scoped_refptr<const CssValue> value =
        ConsumePositiveInteger(stream, context, local_context);
    if (!value) {
      value = ConsumeIdent<CssValueId::kAuto>(stream);
    }
    if (!value) {
      break;
    }
    values.push_back(std::move(value));
  }
  return values.empty() ? nullptr : SpaceSeparated(std::move(values));
}

// normal | <number [1,∞]> <integer [1,∞]> | <number [1,∞]> && [ drop | raise ]?
scoped_refptr<const CssValue> ConsumeInitialLetter(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  if (stream.Peek().Id() == CssValueId::kNormal) {
    return ConsumeIdent(stream);
  }
  const auto consume_sink_type = [&stream] {
    return ConsumeIdent<CssValueId::kDrop, CssValueId::kRaise>(stream);
  };
  scoped_refptr<const CssValue> sink = consume_sink_type();
  scoped_refptr<const CssValue> size =
      ConsumeInitialLetterSize(stream, context, local_context);
  if (!size) {
    return nullptr;
  }
  if (!sink) {
    sink = consume_sink_type();
  }
  if (!sink) {
    sink = ConsumePositiveInteger(stream, context, local_context);
  }
  CssValueList::Values values = {std::move(size)};
  if (sink) {
    values.push_back(std::move(sink));
  }
  return SpaceSeparated(std::move(values));
}

scoped_refptr<const CssValue> ConsumeTextDecorationLine(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  if (stream.Peek().Id() == CssValueId::kNone) {
    return ConsumeIdent(stream);
  }
  if (scoped_refptr<const CssValue> error =
          ConsumeIdent<CssValueId::kSpellingError, CssValueId::kGrammarError>(
              stream)) {
    return SpaceSeparated({std::move(error)});
  }
  std::array<scoped_refptr<const CssValue>, 4> lines;
  const auto line_of =
      [&lines](CssValueId id) -> scoped_refptr<const CssValue>* {
    switch (id) {
      case CssValueId::kUnderline:
        return &lines[0];
      case CssValueId::kOverline:
        return &lines[1];
      case CssValueId::kLineThrough:
        return &lines[2];
      case CssValueId::kBlink:
        return &lines[3];
      default:
        return nullptr;
    }
  };
  while (scoped_refptr<const CssValue>* line = line_of(stream.Peek().Id())) {
    if (*line) {
      break;
    }
    *line = ConsumeIdent(stream);
  }
  CssValueList::Values values;
  for (scoped_refptr<const CssValue>& line : lines) {
    if (line) {
      values.push_back(std::move(line));
    }
  }
  return values.empty() ? nullptr : SpaceSeparated(std::move(values));
}

// auto | [ text | cap | ex ] [ text | alphabetic ]
//
// The second edge may be left out where it is `text` like the first one, and
// then is: https://github.com/w3c/csswg-drafts/issues/10703
scoped_refptr<const CssValue> ConsumeTextBoxEdge(CssTokenStream& stream) {
  if (stream.Peek().Id() == CssValueId::kAuto) {
    return ConsumeIdent(stream);
  }
  const CssTokenStream::State savepoint = stream.Save();
  scoped_refptr<const CssIdentifierValue> over =
      ConsumeIdent<CssValueId::kText, CssValueId::kCap, CssValueId::kEx>(
          stream);
  if (!over) {
    return nullptr;
  }
  scoped_refptr<const CssIdentifierValue> under =
      ConsumeIdent<CssValueId::kText, CssValueId::kAlphabetic>(stream);
  if (over->value_id() == CssValueId::kText &&
      (!under || under->value_id() == CssValueId::kText)) {
    return over;
  }
  if (!under) {
    stream.Restore(savepoint);
    return nullptr;
  }
  return SpaceSeparated({std::move(over), std::move(under)});
}

scoped_refptr<const CssValue> ConsumeSingleShadow(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context,
    AllowInsetAndSpread inset_and_spread) {
  const bool allows_inset = inset_and_spread == AllowInsetAndSpread::kAllow;
  CssShadowValue::Parts parts;
  // `inset` and the color come before the lengths or after them, in any order.
  // Returns false for an `inset` that may not be there.
  const auto consume_color_and_style = [&] {
    if (!parts.color) {
      parts.color = ConsumeColor(stream, context, local_context);
    }
    if (stream.Peek().Id() != CssValueId::kInset) {
      return true;
    }
    if (!allows_inset || parts.style) {
      return false;
    }
    parts.style = ConsumeIdent(stream);
    if (!parts.color) {
      parts.color = ConsumeColor(stream, context, local_context);
    }
    return true;
  };
  if (stream.AtEnd() || !consume_color_and_style()) {
    return nullptr;
  }
  parts.x = ConsumeLength(stream, context, local_context, CssValueRange::kAll);
  if (!parts.x) {
    return nullptr;
  }
  parts.y = ConsumeLength(stream, context, local_context, CssValueRange::kAll);
  if (!parts.y) {
    return nullptr;
  }
  parts.blur = ConsumeLength(stream, context, local_context,
                             CssValueRange::kNonNegative);
  if (parts.blur && allows_inset) {
    parts.spread =
        ConsumeLength(stream, context, local_context, CssValueRange::kAll);
  }
  if (!stream.AtEnd() && !consume_color_and_style()) {
    return nullptr;
  }
  return base::MakeRefCounted<CssShadowValue>(std::move(parts));
}

scoped_refptr<const CssValue> ConsumeShadow(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context,
    AllowInsetAndSpread inset_and_spread) {
  if (stream.Peek().Id() == CssValueId::kNone) {
    return ConsumeIdent(stream);
  }
  CssValueList::Values shadows;
  do {
    scoped_refptr<const CssValue> shadow =
        ConsumeSingleShadow(stream, context, local_context, inset_and_spread);
    if (!shadow) {
      return nullptr;
    }
    shadows.push_back(std::move(shadow));
  } while (ConsumeCommaIncludingWhitespace(stream));
  return base::MakeRefCounted<CssValueList>(CssValueList::Separator::kComma,
                                            std::move(shadows));
}

scoped_refptr<const CssValue> ConsumeCounters(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context,
    int default_value) {
  if (stream.Peek().Id() == CssValueId::kNone) {
    return ConsumeIdent(stream);
  }
  CssValueList::Values counters;
  do {
    scoped_refptr<const CssValue> counter =
        ConsumeCounter(stream, context, local_context, default_value);
    if (!counter) {
      break;
    }
    counters.push_back(std::move(counter));
  } while (!stream.AtEnd());
  return counters.empty() ? nullptr : SpaceSeparated(std::move(counters));
}

scoped_refptr<const CssCustomIdentValue> ConsumeCounterStyleName(
    CssTokenStream& stream,
    const CssParserContext& context) {
  if (!IsCustomIdentNotNone(stream.Peek(), context.features())) {
    return nullptr;
  }
  std::u16string name = stream.ConsumeIncludingWhitespace().value;
  if (context.mode() != CssParserMode::kUaSheetMode) {
    std::u16string lower = base::ToLowerASCII(name);
    if (IsPredefinedCounterStyle(lower)) {
      name = std::move(lower);
    }
  }
  return base::MakeRefCounted<CssCustomIdentValue>(std::move(name));
}

scoped_refptr<const CssValue> ConsumeCounterStyleSymbolsFunction(
    CssTokenStream& stream,
    const CssParserContext& context) {
  if (stream.Peek().FunctionId() != CssValueId::kSymbols ||
      !context.features().IsEnabled(
          bindings::RuntimeFeature::kCSSCounterStyleSymbolsFunction)) {
    return nullptr;
  }
  CssValueId system = CssValueId::kSymbolic;
  CssValueList::Values symbols;
  {
    CssTokenStream::RestoringBlockGuard guard(stream);
    stream.ConsumeWhitespace();
    if (const scoped_refptr<const CssIdentifierValue> type =
            ConsumeIdent<CssValueId::kCyclic, CssValueId::kNumeric,
                         CssValueId::kAlphabetic, CssValueId::kSymbolic,
                         CssValueId::kFixed>(stream)) {
      system = type->value_id();
    }
    // Blink takes no images here yet.
    while (!stream.AtEnd()) {
      scoped_refptr<const CssValue> symbol = ConsumeString(stream);
      if (!symbol) {
        return nullptr;
      }
      symbols.push_back(std::move(symbol));
    }
    const bool needs_two =
        system == CssValueId::kAlphabetic || system == CssValueId::kNumeric;
    if (symbols.size() < (needs_two ? 2u : 1u) || !guard.Release()) {
      return nullptr;
    }
  }
  stream.ConsumeWhitespace();
  return base::MakeRefCounted<CssSymbolsValue>(
      system, base::MakeRefCounted<CssValueList>(
                  CssValueList::Separator::kSpace, std::move(symbols)));
}

}  // namespace mitto::css_parsing_utils
