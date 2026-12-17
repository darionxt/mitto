// Copyright 2017 The Chromium Authors
// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The values of the properties of fonts that have a grammar of their own, and
// of `font`, `font-synthesis` and `font-variant`.
//
// Upstream: third_party/blink/renderer/core/css/properties/css_parsing_utils.cc
// Upstream: third_party/blink/renderer/core/css/properties/longhands/longhands_custom.cc
// Upstream: third_party/blink/renderer/core/css/properties/shorthands/shorthands_custom.cc

#include <stddef.h>

#include <array>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "base/memory/scoped_refptr.h"
#include "base/strings/string_util.h"
#include "mitto/css/css_font_parsing.h"
#include "mitto/css/css_font_values.h"
#include "mitto/css/css_font_variant_parsing.h"
#include "mitto/css/css_identifier_value.h"
#include "mitto/css/css_math_expression.h"
#include "mitto/css/css_parser_context.h"
#include "mitto/css/css_parser_fast_paths.h"
#include "mitto/css/css_parser_idioms.h"
#include "mitto/css/css_parser_local_context.h"
#include "mitto/css/css_parsing_utils.h"
#include "mitto/css/css_primitive_value.h"
#include "mitto/css/css_property_id.h"
#include "mitto/css/css_property_parsers.h"
#include "mitto/css/css_property_value.h"
#include "mitto/css/css_string_value.h"
#include "mitto/css/css_token.h"
#include "mitto/css/css_token_stream.h"
#include "mitto/css/css_value.h"
#include "mitto/css/css_value_id.h"
#include "mitto/css/css_value_list.h"
#include "mitto/css/css_value_pair.h"

namespace mitto::css_property_parsers {

namespace {

using css_parsing_utils::ConsumeCommaIncludingWhitespace;
using css_parsing_utils::ConsumeIdent;
using css_parsing_utils::IsImplicitProperty;
using css_parsing_utils::UnitlessQuirk;

scoped_refptr<const CssValue> Keyword(CssValueId id) {
  return base::MakeRefCounted<CssIdentifierValue>(id);
}

// Adds the longhands of one shorthand.
class LonghandAdder {
  STACK_ALLOCATED();

 public:
  LonghandAdder(CssPropertyId shorthand,
                bool important,
                std::vector<CssPropertyValue>& properties)
      : shorthand_(shorthand), important_(important), properties_(properties) {}

  // `value`, or `otherwise` if it is null.
  void Add(CssPropertyId longhand,
           scoped_refptr<const CssValue> value,
           CssValueId otherwise = CssValueId::kNormal) {
    css_parsing_utils::AddProperty(
        longhand, shorthand_, value ? std::move(value) : Keyword(otherwise),
        important_, IsImplicitProperty::kNotImplicit, *properties_);
  }
  void Add(CssPropertyId longhand, CssValueId keyword) {
    Add(longhand, nullptr, keyword);
  }

 private:
  const CssPropertyId shorthand_;
  const bool important_;
  const raw_ref<std::vector<CssPropertyValue>> properties_;
};

// The values of a longhand of font-variant: whatever the parser takes of them.
template <typename Consume, typename Parser>
scoped_refptr<const CssValue> ConsumeFontVariantValues(CssTokenStream& stream,
                                                       Parser& parser,
                                                       Consume consume) {
  bool found_any = false;
  while (!stream.AtEnd() && consume() == FontVariantResult::kConsumedValue) {
    found_any = true;
  }
  return found_any ? parser.TakeValue() : nullptr;
}

scoped_refptr<const CssValue> ConsumeFontVariantKeywords(
    CssTokenStream& stream,
    FontVariantKeywordParser parser) {
  return ConsumeFontVariantValues(stream, parser,
                                  [&] { return parser.Consume(stream); });
}

// What `font` has before the size, in any order.
struct FontPrefix {
  scoped_refptr<const CssValue> style;
  scoped_refptr<const CssValue> variant_caps;
  scoped_refptr<const CssValue> weight;
  scoped_refptr<const CssValue> stretch;
};

// Returns false for a style that does not parse.
bool ConsumeFontPrefix(CssTokenStream& stream,
                       const CssParserContext& context,
                       CssParserLocalContext& local_context,
                       FontPrefix& prefix) {
  constexpr int kMaxValues = 4;
  for (int i = 0; i < kMaxValues && !stream.AtEnd(); ++i) {
    const CssValueId id = stream.Peek().Id();
    if (id == CssValueId::kNormal) {
      ConsumeIdent(stream);
      continue;
    }
    if (!prefix.style &&
        (id == CssValueId::kItalic || id == CssValueId::kOblique)) {
      prefix.style =
          css_parsing_utils::ConsumeFontStyle(stream, context, local_context);
      if (!prefix.style) {
        return false;
      }
      continue;
    }
    // Only what CSS 2.1 has: https://drafts.csswg.org/css-fonts/#propdef-font
    if (!prefix.variant_caps && id == CssValueId::kSmallCaps) {
      prefix.variant_caps = ConsumeIdent(stream);
      continue;
    }
    if (!prefix.weight) {
      prefix.weight =
          css_parsing_utils::ConsumeFontWeight(stream, context, local_context);
      if (prefix.weight) {
        continue;
      }
    }
    if (prefix.stretch) {
      break;
    }
    prefix.stretch =
        css_parsing_utils::ConsumeFontStretchKeywordOnly(stream, context);
    if (!prefix.stretch) {
      break;
    }
  }
  return true;
}

// A part of font-synthesis, or null.
scoped_refptr<const CssValue>* SynthesisOf(
    CssValueId id,
    std::array<scoped_refptr<const CssValue>, 3>& parts) {
  switch (id) {
    case CssValueId::kWeight:
      return &parts[0];
    case CssValueId::kStyle:
      return &parts[1];
    case CssValueId::kSmallCaps:
      return &parts[2];
    default:
      return nullptr;
  }
}

}  // namespace

scoped_refptr<const CssValue> ParseFontFamily(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  return css_parsing_utils::ConsumeFontFamily(stream, context);
}

// normal | <string>
scoped_refptr<const CssValue> ParseFontLanguageOverride(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  static constexpr size_t kMaxTagLength = 4;
  if (stream.Peek().Id() == CssValueId::kNormal) {
    return ConsumeIdent(stream);
  }
  const scoped_refptr<const CssStringValue> string =
      css_parsing_utils::ConsumeString(stream);
  if (!string || string->Value().length() > kMaxTagLength) {
    return nullptr;
  }
  std::u16string_view tag = string->Value();
  while (!tag.empty() && IsCssSpace(tag.back())) {
    tag.remove_suffix(1);
  }
  if (tag.empty() || !base::IsStringASCII(tag)) {
    return nullptr;
  }
  return base::MakeRefCounted<CssStringValue>(std::u16string(tag));
}

scoped_refptr<const CssValue> ParseFontSize(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  return css_parsing_utils::ConsumeFontSize(stream, context, local_context,
                                            UnitlessQuirk::kAllow);
}

// What html.css makes text of <big> and <small> larger or smaller by.
scoped_refptr<const CssValue> ParseInternalFontSizeDelta(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  return css_parsing_utils::ConsumeLength(stream, context, local_context,
                                          CssValueRange::kAll,
                                          UnitlessQuirk::kAllow);
}

scoped_refptr<const CssValue> ParseFontSizeAdjust(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  if (stream.Peek().Id() == CssValueId::kNone) {
    return ConsumeIdent(stream);
  }
  scoped_refptr<const CssIdentifierValue> font_metric =
      ConsumeIdent<CssValueId::kExHeight, CssValueId::kCapHeight,
                   CssValueId::kChWidth, CssValueId::kIcWidth,
                   CssValueId::kIcHeight>(stream);
  scoped_refptr<const CssValue> value = css_parsing_utils::ConsumeNumber(
      stream, context, local_context, CssValueRange::kNonNegative);
  if (!value) {
    value = ConsumeIdent<CssValueId::kFromFont>(stream);
  }
  if (!value || !font_metric ||
      font_metric->value_id() == CssValueId::kExHeight) {
    return value;
  }
  return base::MakeRefCounted<CssValuePair>(
      std::move(font_metric), std::move(value),
      CssValuePair::IdenticalValuesPolicy::kKeepIdenticalValues);
}

scoped_refptr<const CssValue> ParseFontVariantAlternates(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  if (stream.Peek().Id() == CssValueId::kNormal) {
    return ConsumeIdent(stream);
  }
  FontVariantAlternatesParser parser;
  return ConsumeFontVariantValues(stream, parser, [&] {
    return parser.Consume(stream, context, local_context);
  });
}

scoped_refptr<const CssValue> ParseFontVariantCaps(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  return ConsumeIdent<CssValueId::kNormal, CssValueId::kSmallCaps,
                      CssValueId::kAllSmallCaps, CssValueId::kPetiteCaps,
                      CssValueId::kAllPetiteCaps, CssValueId::kUnicase,
                      CssValueId::kTitlingCaps>(stream);
}

scoped_refptr<const CssValue> ParseFontVariantEastAsian(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  if (stream.Peek().Id() == CssValueId::kNormal) {
    return ConsumeIdent(stream);
  }
  return ConsumeFontVariantKeywords(stream,
                                    FontVariantKeywordParser::ForEastAsian());
}

scoped_refptr<const CssValue> ParseFontVariantLigatures(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  if (scoped_refptr<const CssValue> keyword =
          ConsumeIdent<CssValueId::kNormal, CssValueId::kNone>(stream)) {
    return keyword;
  }
  return ConsumeFontVariantKeywords(stream,
                                    FontVariantKeywordParser::ForLigatures());
}

scoped_refptr<const CssValue> ParseFontVariantNumeric(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  if (stream.Peek().Id() == CssValueId::kNormal) {
    return ConsumeIdent(stream);
  }
  return ConsumeFontVariantKeywords(stream,
                                    FontVariantKeywordParser::ForNumeric());
}

scoped_refptr<const CssValue> ParseFontVariationSettings(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  if (stream.Peek().Id() == CssValueId::kNormal) {
    return ConsumeIdent(stream);
  }
  CssValueList::Values settings;
  do {
    std::u16string tag = css_parsing_utils::ConsumeFontTag(stream);
    if (tag.empty()) {
      return nullptr;
    }
    scoped_refptr<const CssPrimitiveValue> value =
        css_parsing_utils::ConsumeNumber(stream, context, local_context,
                                         CssValueRange::kAll);
    if (!value) {
      return nullptr;
    }
    settings.push_back(base::MakeRefCounted<CssFontVariationValue>(
        std::move(tag), std::move(value)));
  } while (ConsumeCommaIncludingWhitespace(stream));
  return base::MakeRefCounted<CssValueList>(CssValueList::Separator::kComma,
                                            std::move(settings));
}

scoped_refptr<const CssValue> ParseTextSizeAdjust(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  if (scoped_refptr<const CssValue> keyword =
          ConsumeIdent<CssValueId::kAuto, CssValueId::kNone>(stream)) {
    return keyword;
  }
  return css_parsing_utils::ConsumePercent(stream, context, local_context,
                                           CssValueRange::kNonNegative);
}

scoped_refptr<const CssValue> ParseWebkitLocale(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  if (stream.Peek().Id() == CssValueId::kAuto) {
    return ConsumeIdent(stream);
  }
  return css_parsing_utils::ConsumeString(stream);
}

bool ParseFont(bool important,
               CssTokenStream& stream,
               const CssParserContext& context,
               CssParserLocalContext& local_context,
               std::vector<CssPropertyValue>& properties) {
  if (IsValidSystemFont(stream.Peek().Id())) {
    css_parsing_utils::AddExpandedPropertyForValue(
        CssPropertyId::kFont,
        base::MakeRefCounted<CssPendingSystemFontValue>(
            stream.ConsumeIncludingWhitespace().Id()),
        important, context.features(), properties);
    return true;
  }
  FontPrefix prefix;
  if (!ConsumeFontPrefix(stream, context, local_context, prefix)) {
    return false;
  }
  scoped_refptr<const CssValue> size =
      css_parsing_utils::ConsumeFontSize(stream, context, local_context);
  if (!size || stream.AtEnd()) {
    return false;
  }
  scoped_refptr<const CssValue> line_height;
  if (css_parsing_utils::ConsumeSlashIncludingWhitespace(stream)) {
    line_height =
        css_parsing_utils::ConsumeLineHeight(stream, context, local_context);
    if (!line_height) {
      return false;
    }
  }
  scoped_refptr<const CssValue> family =
      css_parsing_utils::ConsumeFontFamily(stream, context);
  if (!family) {
    return false;
  }

  // Those that no part stands for get their initial values, and all come in
  // Blink's order, as script may see it:
  // https://drafts.csswg.org/css-fonts/#font-prop
  LonghandAdder longhands(CssPropertyId::kFont, important, properties);
  longhands.Add(CssPropertyId::kFontStyle, std::move(prefix.style));
  longhands.Add(CssPropertyId::kFontVariantCaps,
                std::move(prefix.variant_caps));
  longhands.Add(CssPropertyId::kFontVariantLigatures, CssValueId::kNormal);
  longhands.Add(CssPropertyId::kFontVariantNumeric, CssValueId::kNormal);
  longhands.Add(CssPropertyId::kFontVariantEastAsian, CssValueId::kNormal);
  longhands.Add(CssPropertyId::kFontVariantAlternates, CssValueId::kNormal);
  if (context.features().IsEnabled(
          bindings::RuntimeFeature::kCSSFontSizeAdjust)) {
    longhands.Add(CssPropertyId::kFontSizeAdjust, CssValueId::kNone);
  }
  if (context.features().IsEnabled(
          bindings::RuntimeFeature::kFontLanguageOverride)) {
    longhands.Add(CssPropertyId::kFontLanguageOverride, CssValueId::kNormal);
  }
  longhands.Add(CssPropertyId::kFontKerning, CssValueId::kAuto);
  longhands.Add(CssPropertyId::kFontOpticalSizing, CssValueId::kAuto);
  longhands.Add(CssPropertyId::kFontFeatureSettings, CssValueId::kNormal);
  longhands.Add(CssPropertyId::kFontVariationSettings, CssValueId::kNormal);
  longhands.Add(CssPropertyId::kFontVariantPosition, CssValueId::kNormal);
  longhands.Add(CssPropertyId::kFontVariantEmoji, CssValueId::kNormal);
  longhands.Add(CssPropertyId::kFontWeight, std::move(prefix.weight));
  longhands.Add(CssPropertyId::kFontStretch, std::move(prefix.stretch));
  longhands.Add(CssPropertyId::kFontSize, std::move(size));
  longhands.Add(CssPropertyId::kLineHeight, std::move(line_height));
  longhands.Add(CssPropertyId::kFontFamily, std::move(family));
  return true;
}

// none | [ weight || style || small-caps ]
bool ParseFontSynthesis(bool important,
                        CssTokenStream& stream,
                        const CssParserContext& context,
                        CssParserLocalContext& local_context,
                        std::vector<CssPropertyValue>& properties) {
  std::array<scoped_refptr<const CssValue>, 3> parts;
  if (!ConsumeIdent<CssValueId::kNone>(stream)) {
    bool found_any = false;
    while (scoped_refptr<const CssValue>* part =
               SynthesisOf(stream.Peek().Id(), parts)) {
      if (*part) {
        return false;
      }
      *part = Keyword(CssValueId::kAuto);
      stream.ConsumeIncludingWhitespace();
      found_any = true;
    }
    if (!found_any) {
      return false;
    }
  }
  LonghandAdder longhands(CssPropertyId::kFontSynthesis, important, properties);
  longhands.Add(CssPropertyId::kFontSynthesisWeight, std::move(parts[0]),
                CssValueId::kNone);
  longhands.Add(CssPropertyId::kFontSynthesisStyle, std::move(parts[1]),
                CssValueId::kNone);
  longhands.Add(CssPropertyId::kFontSynthesisSmallCaps, std::move(parts[2]),
                CssValueId::kNone);
  return true;
}

bool ParseFontVariant(bool important,
                      CssTokenStream& stream,
                      const CssParserContext& context,
                      CssParserLocalContext& local_context,
                      std::vector<CssPropertyValue>& properties) {
  LonghandAdder longhands(CssPropertyId::kFontVariant, important, properties);
  if (scoped_refptr<const CssValue> keyword =
          ConsumeIdent<CssValueId::kNormal, CssValueId::kNone>(stream)) {
    longhands.Add(CssPropertyId::kFontVariantLigatures, std::move(keyword));
    for (const CssPropertyId longhand :
         {CssPropertyId::kFontVariantCaps, CssPropertyId::kFontVariantNumeric,
          CssPropertyId::kFontVariantEastAsian,
          CssPropertyId::kFontVariantAlternates,
          CssPropertyId::kFontVariantPosition,
          CssPropertyId::kFontVariantEmoji}) {
      longhands.Add(longhand, CssValueId::kNormal);
    }
    return true;
  }

  FontVariantKeywordParser ligatures = FontVariantKeywordParser::ForLigatures();
  FontVariantKeywordParser numeric = FontVariantKeywordParser::ForNumeric();
  FontVariantKeywordParser east_asian =
      FontVariantKeywordParser::ForEastAsian();
  FontVariantAlternatesParser alternates;
  scoped_refptr<const CssValue> caps;
  scoped_refptr<const CssValue> position;
  scoped_refptr<const CssValue> emoji;
  // Takes a keyword of a longhand that has only one.
  const auto consume_single = [&](scoped_refptr<const CssValue>& value) {
    if (value) {
      return FontVariantResult::kDisallowedValue;
    }
    value = ConsumeIdent(stream);
    return FontVariantResult::kConsumedValue;
  };
  const auto consume = [&] {
    switch (stream.Peek().Id()) {
      case CssValueId::kSmallCaps:
      case CssValueId::kAllSmallCaps:
      case CssValueId::kPetiteCaps:
      case CssValueId::kAllPetiteCaps:
      case CssValueId::kUnicase:
      case CssValueId::kTitlingCaps:
        return consume_single(caps);
      case CssValueId::kSub:
      case CssValueId::kSuper:
        return consume_single(position);
      case CssValueId::kText:
      case CssValueId::kEmoji:
      case CssValueId::kUnicode:
        return consume_single(emoji);
      default:
        break;
    }
    for (FontVariantKeywordParser* parser :
         {&ligatures, &numeric, &east_asian}) {
      const FontVariantResult result = parser->Consume(stream);
      if (result != FontVariantResult::kUnknownValue) {
        return result;
      }
    }
    return alternates.Consume(stream, context, local_context);
  };
  bool found_any = false;
  FontVariantResult result = FontVariantResult::kConsumedValue;
  while (!stream.AtEnd()) {
    result = consume();
    if (result != FontVariantResult::kConsumedValue) {
      break;
    }
    found_any = true;
  }
  if (!found_any || result == FontVariantResult::kDisallowedValue) {
    return false;
  }
  longhands.Add(CssPropertyId::kFontVariantLigatures, ligatures.TakeValue());
  longhands.Add(CssPropertyId::kFontVariantNumeric, numeric.TakeValue());
  longhands.Add(CssPropertyId::kFontVariantEastAsian, east_asian.TakeValue());
  longhands.Add(CssPropertyId::kFontVariantCaps, std::move(caps));
  longhands.Add(CssPropertyId::kFontVariantAlternates, alternates.TakeValue());
  longhands.Add(CssPropertyId::kFontVariantPosition, std::move(position));
  longhands.Add(CssPropertyId::kFontVariantEmoji, std::move(emoji));
  return true;
}

}  // namespace mitto::css_property_parsers
