// Copyright 2017 The Chromium Authors
// Copyright 2022 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/css/css_at_rule_descriptor_parser.h"

#include <algorithm>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "base/strings/string_util.h"
#include "mitto/css/css_color_parsing.h"
#include "mitto/css/css_custom_ident_value.h"
#include "mitto/css/css_font_face_src_value.h"
#include "mitto/css/css_font_family_value.h"
#include "mitto/css/css_font_parsing.h"
#include "mitto/css/css_identifier_value.h"
#include "mitto/css/css_parser_local_context.h"
#include "mitto/css/css_parser_mode.h"
#include "mitto/css/css_parsing_utils.h"
#include "mitto/css/css_primitive_value.h"
#include "mitto/css/css_string_value.h"
#include "mitto/css/css_syntax_definition.h"
#include "mitto/css/css_token.h"
#include "mitto/css/css_unicode_range_value.h"
#include "mitto/css/css_unparsed_declaration_value.h"
#include "mitto/css/css_uri_value.h"
#include "mitto/css/css_value_id.h"
#include "mitto/css/css_value_list.h"
#include "mitto/css/css_value_pair.h"
#include "mitto/css/css_variable_data.h"
#include "mitto/css/css_variable_parser.h"

namespace mitto {

using css_parsing_utils::AllowedColors;
using css_parsing_utils::ConsumeCommaIncludingWhitespace;
using css_parsing_utils::ConsumeIdent;

namespace {

scoped_refptr<const CssValue> CommaSeparated(CssValueList::Values values) {
  return values.empty()
             ? nullptr
             : base::MakeRefCounted<CssValueList>(
                   CssValueList::Separator::kComma, std::move(values));
}

scoped_refptr<const CssValue> ConsumeFontVariantList(CssTokenStream& stream) {
  CssValueList::Values values;
  do {
    if (stream.Peek().Id() == CssValueId::kAll) {
      // Only alone.
      return values.empty() ? ConsumeIdent(stream) : nullptr;
    }
    // Blink lets a part that is neither keyword stay empty, so that a comma may
    // follow a comma.
    if (scoped_refptr<const CssIdentifierValue> font_variant =
            ConsumeIdent<CssValueId::kNormal, CssValueId::kSmallCaps>(stream)) {
      values.push_back(std::move(font_variant));
    }
  } while (ConsumeCommaIncludingWhitespace(stream));
  return CommaSeparated(std::move(values));
}

scoped_refptr<const CssValue> ConsumeUnicodeRanges(CssTokenStream& stream) {
  CssValueList::Values values;
  do {
    if (stream.Peek().type != CssTokenType::kUnicodeRange) {
      return nullptr;
    }
    const CssToken token = stream.ConsumeIncludingWhitespace();
    if (token.unicode_range_start > token.unicode_range_end ||
        token.unicode_range_end > 0x10FFFF) {
      return nullptr;
    }
    values.push_back(base::MakeRefCounted<CssUnicodeRangeValue>(
        token.unicode_range_start, token.unicode_range_end));
  } while (ConsumeCommaIncludingWhitespace(stream));
  return CommaSeparated(std::move(values));
}

bool IsSupportedFontFormat(std::u16string_view format) {
  return css_parsing_utils::IsSupportedKeywordFormat(
             CssValueIdFromName(format)) ||
         base::EqualsCaseInsensitiveASCII(format, "woff-variations") ||
         base::EqualsCaseInsensitiveASCII(format, "truetype-variations") ||
         base::EqualsCaseInsensitiveASCII(format, "opentype-variations") ||
         base::EqualsCaseInsensitiveASCII(format, "woff2-variations");
}

// The rest of a format(), or nullopt for a format that Chrome does not load.
std::optional<std::u16string> ConsumeFontFormat(CssTokenStream& stream) {
  std::u16string format;
  {
    const CssTokenStream::BlockGuard guard(stream);
    stream.ConsumeWhitespace();
    if (const scoped_refptr<const CssStringValue> string =
            css_parsing_utils::ConsumeString(stream)) {
      format = string->Value();
    } else if (const scoped_refptr<const CssIdentifierValue> ident =
                   css_parsing_utils::ConsumeFontFormatIdent(stream)) {
      format = ident->CssText();
    }
    if (!stream.AtEnd() || !IsSupportedFontFormat(format)) {
      return std::nullopt;
    }
  }
  stream.ConsumeWhitespace();
  return format;
}

// The rest of a tech(), or nullopt for a technology that Chrome does not have.
std::optional<std::vector<CssValueId>> ConsumeFontTechnologies(
    CssTokenStream& stream,
    const CssParserContext& context) {
  std::vector<CssValueId> technologies;
  {
    const CssTokenStream::BlockGuard guard(stream);
    stream.ConsumeWhitespace();
    do {
      const scoped_refptr<const CssIdentifierValue> technology =
          css_parsing_utils::ConsumeFontTechIdent(stream);
      if (!technology ||
          (!stream.AtEnd() && stream.Peek().type != CssTokenType::kComma) ||
          !css_parsing_utils::IsSupportedKeywordTech(technology->value_id(),
                                                     context.features())) {
        return std::nullopt;
      }
      if (!std::ranges::contains(technologies, technology->value_id())) {
        technologies.push_back(technology->value_id());
      }
    } while (ConsumeCommaIncludingWhitespace(stream));
  }
  stream.ConsumeWhitespace();
  return technologies;
}

scoped_refptr<const CssValue> ConsumeFontFaceSrcUrl(
    CssTokenStream& stream,
    const CssParserContext& context) {
  scoped_refptr<const CssUriValue> url =
      css_parsing_utils::ConsumeUrl(stream, context);
  if (!url) {
    return nullptr;
  }
  std::u16string format;
  if (stream.Peek().FunctionId() == CssValueId::kFormat) {
    std::optional<std::u16string> consumed = ConsumeFontFormat(stream);
    if (!consumed) {
      return nullptr;
    }
    format = *std::move(consumed);
  }
  std::vector<CssValueId> technologies;
  if (stream.Peek().FunctionId() == CssValueId::kTech) {
    std::optional<std::vector<CssValueId>> consumed =
        ConsumeFontTechnologies(stream, context);
    if (!consumed) {
      return nullptr;
    }
    technologies = *std::move(consumed);
  }
  context.DidNameFontSource();
  return CssFontFaceSrcValue::Create(std::move(url), std::move(format),
                                     std::move(technologies));
}

scoped_refptr<const CssValue> ConsumeFontFaceSrcLocal(
    CssTokenStream& stream,
    const CssParserContext& context) {
  context.DidNameFontSource();
  const CssTokenStream::BlockGuard guard(stream);
  stream.ConsumeWhitespace();
  if (const scoped_refptr<const CssStringValue> string =
          css_parsing_utils::ConsumeString(stream)) {
    return stream.AtEnd() ? CssFontFaceSrcValue::CreateLocal(string->Value())
                          : nullptr;
  }
  std::optional<std::u16string> name =
      css_parsing_utils::ConcatenateFamilyName(stream, context.features());
  if (!stream.AtEnd() || !name || name->empty()) {
    return nullptr;
  }
  return CssFontFaceSrcValue::CreateLocal(*std::move(name));
}

// Takes the sources that parse, and leaves out the others:
// https://drafts.csswg.org/css-fonts/#font-face-src-parsing
scoped_refptr<const CssValue> ConsumeFontFaceSrc(
    CssTokenStream& stream,
    const CssParserContext& context) {
  CssValueList::Values values;
  do {
    scoped_refptr<const CssValue> value =
        stream.Peek().FunctionId() == CssValueId::kLocal
            ? ConsumeFontFaceSrcLocal(stream, context)
            : ConsumeFontFaceSrcUrl(stream, context);
    stream.ConsumeWhitespace();
    if (value &&
        (stream.AtEnd() || stream.Peek().type == CssTokenType::kComma)) {
      values.push_back(std::move(value));
    } else {
      stream.SkipUntilPeekedTypeIs<CssTokenType::kComma>();
    }
  } while (ConsumeCommaIncludingWhitespace(stream));
  return CommaSeparated(std::move(values));
}

// https://drafts.csswg.org/css-fonts/#font-metrics-override-desc
scoped_refptr<const CssValue> ConsumeFontMetricOverride(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  if (scoped_refptr<const CssValue> normal =
          ConsumeIdent<CssValueId::kNormal>(stream)) {
    return normal;
  }
  return css_parsing_utils::ConsumePercent(stream, context, local_context,
                                           CssValueRange::kNonNegative);
}

// The index of a font's palette or of a color in one. An element has no part in
// the rule, so no function that needs one does.
scoped_refptr<const CssValue> ConsumePaletteIndex(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  scoped_refptr<const CssPrimitiveValue> index =
      css_parsing_utils::ConsumeInteger(stream, context, local_context,
                                        CssValueRange::kNonNegativeInteger);
  return index && !index->IsElementDependent() ? index : nullptr;
}

// light | dark | <integer [0,∞]>
scoped_refptr<const CssValue> ConsumeBasePalette(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  if (scoped_refptr<const CssValue> keyword =
          ConsumeIdent<CssValueId::kLight, CssValueId::kDark>(stream)) {
    return keyword;
  }
  return ConsumePaletteIndex(stream, context, local_context);
}

// [ <integer [0,∞]> <color> ]#
scoped_refptr<const CssValue> ConsumeOverrideColors(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  CssValueList::Values colors;
  do {
    scoped_refptr<const CssValue> index =
        ConsumePaletteIndex(stream, context, local_context);
    if (!index) {
      return nullptr;
    }
    scoped_refptr<const CssValue> color = css_parsing_utils::ConsumeColor(
        stream, context, local_context, AllowedColors::kAbsolute);
    if (!color) {
      return nullptr;
    }
    colors.push_back(base::MakeRefCounted<CssValuePair>(
        std::move(index), std::move(color),
        CssValuePair::IdenticalValuesPolicy::kKeepIdenticalValues));
  } while (ConsumeCommaIncludingWhitespace(stream));
  return CommaSeparated(std::move(colors));
}

// none | <custom-ident>+
scoped_refptr<const CssValue> ConsumeViewTransitionTypes(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  if (scoped_refptr<const CssValue> none =
          ConsumeIdent<CssValueId::kNone>(stream)) {
    return none;
  }
  CssValueList::Values types;
  while (!stream.AtEnd()) {
    if (stream.Peek().type != CssTokenType::kIdent ||
        stream.Peek().Id() == CssValueId::kNone) {
      return nullptr;
    }
    scoped_refptr<const CssCustomIdentValue> type =
        css_parsing_utils::ConsumeCustomIdent(stream, context, local_context);
    if (!type || type->Value().starts_with(u"-ua-")) {
      return nullptr;
    }
    types.push_back(std::move(type));
  }
  return types.empty() ? nullptr
                       : base::MakeRefCounted<CssValueList>(
                             CssValueList::Separator::kSpace, std::move(types));
}

}  // namespace

scoped_refptr<const CssValue> ParseFontFaceDescriptor(
    CssPropertyId id,
    CssTokenStream& stream,
    const CssParserContext& rule_context) {
  const scoped_refptr<const CssParserContext> font_face_context =
      rule_context.WithMode(CssParserMode::kCssFontFaceRuleMode);
  const CssParserContext& context = *font_face_context;
  CssParserLocalContext local_context =
      CssParserLocalContext::WithoutProperty();
  scoped_refptr<const CssValue> value;
  stream.ConsumeWhitespace();
  switch (id) {
    case CssPropertyId::kFontFamily:
      // A name in no quotes may be no generic family, and no CSS-wide keyword:
      // https://drafts.csswg.org/css-fonts/#family-name-syntax
      if (css_parsing_utils::ConsumeGenericFamily(stream)) {
        return nullptr;
      }
      value = css_parsing_utils::ConsumeFamilyName(stream, context.features());
      break;
    case CssPropertyId::kSrc:
      value = ConsumeFontFaceSrc(stream, context);
      break;
    case CssPropertyId::kUnicodeRange: {
      const CssTokenStream::EnableUnicodeRanges enable(stream, true);
      value = ConsumeUnicodeRanges(stream);
      break;
    }
    case CssPropertyId::kFontDisplay:
      value =
          ConsumeIdent<CssValueId::kAuto, CssValueId::kBlock, CssValueId::kSwap,
                       CssValueId::kFallback, CssValueId::kOptional>(stream);
      break;
    case CssPropertyId::kFontStretch:
      value =
          css_parsing_utils::ConsumeFontStretch(stream, context, local_context);
      break;
    case CssPropertyId::kFontStyle:
      value =
          css_parsing_utils::ConsumeFontStyle(stream, context, local_context);
      break;
    case CssPropertyId::kFontVariant:
      value = ConsumeFontVariantList(stream);
      break;
    case CssPropertyId::kFontWeight:
      value =
          css_parsing_utils::ConsumeFontWeight(stream, context, local_context);
      break;
    case CssPropertyId::kFontFeatureSettings:
      value = css_parsing_utils::ConsumeFontFeatureSettings(stream, context,
                                                            local_context);
      break;
    case CssPropertyId::kFontVariationSettings:
      if (context.features().IsEnabled(
              bindings::RuntimeFeature::kFontVariationSettingsDescriptor)) {
        value = css_parsing_utils::ConsumeFontVariationSettings(stream, context,
                                                                local_context);
      }
      break;
    case CssPropertyId::kAscentOverride:
    case CssPropertyId::kDescentOverride:
    case CssPropertyId::kLineGapOverride:
      value = ConsumeFontMetricOverride(stream, context, local_context);
      break;
    case CssPropertyId::kSizeAdjust:
      value = css_parsing_utils::ConsumePercent(stream, context, local_context,
                                                CssValueRange::kNonNegative);
      break;
    default:
      break;
  }
  return value && stream.AtEnd() ? value : nullptr;
}

scoped_refptr<const CssValue> ParsePropertyDescriptor(
    CssPropertyId id,
    CssTokenStream& stream,
    const CssParserContext& context) {
  scoped_refptr<const CssValue> value;
  switch (id) {
    case CssPropertyId::kSyntax: {
      stream.ConsumeWhitespace();
      scoped_refptr<const CssStringValue> string =
          css_parsing_utils::ConsumeString(stream);
      if (string && CssSyntaxDefinition::FromString(string->Value(),
                                                    context.features())) {
        value = std::move(string);
      }
      break;
    }
    case CssPropertyId::kInherits:
      stream.ConsumeWhitespace();
      value = ConsumeIdent<CssValueId::kTrue, CssValueId::kFalse>(stream);
      break;
    case CssPropertyId::kInitialValue: {
      bool important_ignored = false;
      scoped_refptr<const CssVariableData> data =
          CssVariableParser::ConsumeUnparsedDeclaration(
              stream, {}, important_ignored, context);
      return data ? base::MakeRefCounted<CssUnparsedDeclarationValue>(
                        std::move(data), &context)
                  : nullptr;
    }
    default:
      break;
  }
  return value && stream.AtEnd() ? value : nullptr;
}

scoped_refptr<const CssValue> ParseFontPaletteValuesDescriptor(
    CssPropertyId id,
    CssTokenStream& stream,
    const CssParserContext& rule_context) {
  const scoped_refptr<const CssParserContext> palette_context =
      rule_context.WithMode(CssParserMode::kCssFontPaletteValuesRuleMode);
  const CssParserContext& context = *palette_context;
  CssParserLocalContext local_context =
      CssParserLocalContext::WithoutProperty();
  scoped_refptr<const CssValue> value;
  stream.ConsumeWhitespace();
  switch (id) {
    case CssPropertyId::kFontFamily:
      value = css_parsing_utils::ConsumeNonGenericFamilyNames(stream, context);
      break;
    case CssPropertyId::kBasePalette:
      value = ConsumeBasePalette(stream, context, local_context);
      break;
    case CssPropertyId::kOverrideColors:
      value = ConsumeOverrideColors(stream, context, local_context);
      break;
    default:
      break;
  }
  return value && stream.AtEnd() ? value : nullptr;
}

scoped_refptr<const CssValue> ParseViewTransitionDescriptor(
    CssPropertyId id,
    CssTokenStream& stream,
    const CssParserContext& context) {
  CssParserLocalContext local_context =
      CssParserLocalContext::WithoutProperty();
  scoped_refptr<const CssValue> value;
  stream.ConsumeWhitespace();
  switch (id) {
    case CssPropertyId::kNavigation:
      value = ConsumeIdent<CssValueId::kAuto, CssValueId::kNone>(stream);
      break;
    case CssPropertyId::kTypes:
      value = ConsumeViewTransitionTypes(stream, context, local_context);
      break;
    default:
      break;
  }
  return value && stream.AtEnd() ? value : nullptr;
}

scoped_refptr<const CssValue> ParseFunctionDescriptor(
    CssPropertyId id,
    CssTokenStream& stream,
    const CssParserContext& context) {
  if (id != CssPropertyId::kResult && id != CssPropertyId::kVariable) {
    return nullptr;
  }
  bool important_ignored = false;
  scoped_refptr<const CssVariableData> data =
      CssVariableParser::ConsumeUnparsedDeclaration(stream, {},
                                                    important_ignored, context);
  return data ? base::MakeRefCounted<CssUnparsedDeclarationValue>(
                    std::move(data), &context)
              : nullptr;
}

}  // namespace mitto
