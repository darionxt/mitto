// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// What the parsers of CSS values share, by Blink's names.
//
// Upstream: third_party/blink/renderer/core/css/properties/css_parsing_utils.h
// Upstream: third_party/blink/renderer/core/css/properties/css_parsing_utils.cc

#ifndef MITTO_CSS_CSS_PARSING_UTILS_H_
#define MITTO_CSS_CSS_PARSING_UTILS_H_

#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "base/memory/scoped_refptr.h"
#include "base/strings/string_util.h"
#include "mitto/bindings/runtime_feature_set.h"
#include "mitto/css/css_custom_ident_value.h"
#include "mitto/css/css_font_family_value.h"
#include "mitto/css/css_identifier_value.h"
#include "mitto/css/css_math_expression.h"
#include "mitto/css/css_parser_context.h"
#include "mitto/css/css_parser_local_context.h"
#include "mitto/css/css_primitive_value.h"
#include "mitto/css/css_property_id.h"
#include "mitto/css/css_property_value.h"
#include "mitto/css/css_string_value.h"
#include "mitto/css/css_token.h"
#include "mitto/css/css_token_stream.h"
#include "mitto/css/css_uri_value.h"
#include "mitto/css/css_url_data.h"
#include "mitto/css/css_value.h"
#include "mitto/css/css_value_id.h"
#include "mitto/css/css_value_list.h"

namespace mitto::css_parsing_utils {

// Whether a shorthand's value left the longhand out, so that it has its
// initial value.
enum class IsImplicitProperty { kNotImplicit, kImplicit };

// Whether a number without a unit stands for pixels in quirks mode.
enum class UnitlessQuirk { kAllow, kForbid };
// Whether 0 without a unit stands for an angle.
enum class UnitlessZero { kAllow, kForbid };

// https://drafts.csswg.org/css-values-4/#css-wide-keywords
bool IsCssWideKeyword(CssValueId id,
                      const bindings::RuntimeFeatureSet& features);
bool IsCssWideKeyword(std::u16string_view keyword,
                      const bindings::RuntimeFeatureSet& features);
// `default`, which no custom ident may be either.
bool IsDefaultKeyword(std::u16string_view keyword);
// Whether the token may be a <custom-ident> where `none` may not be one, such
// as the name of a counter style.
bool IsCustomIdentNotNone(const CssToken& token,
                          const bindings::RuntimeFeatureSet& features);

// Whether the token starts a call of an author's function, such as `--f(`.
bool IsDashedFunctionName(const CssToken& token);

// Whether the token is the identifier `ident`, in any case, or the delimiter
// `c`. The ConsumeIf... ones consume it with the whitespace after it if so.
inline bool AtIdent(const CssToken& token, std::string_view ident) {
  return token.type == CssTokenType::kIdent &&
         base::EqualsCaseInsensitiveASCII(token.value, ident);
}
inline bool ConsumeIfIdent(CssTokenStream& stream, std::string_view ident) {
  if (!AtIdent(stream.Peek(), ident)) {
    return false;
  }
  stream.ConsumeIncludingWhitespace();
  return true;
}
inline bool AtDelimiter(const CssToken& token, char32_t c) {
  return token.type == CssTokenType::kDelimiter && token.delimiter == c;
}
inline bool ConsumeIfDelimiter(CssTokenStream& stream, char32_t c) {
  if (!AtDelimiter(stream.Peek(), c)) {
    return false;
  }
  stream.ConsumeIncludingWhitespace();
  return true;
}

// Consumes an <any-value>, up to the first token that cannot be in one:
// https://drafts.csswg.org/css-syntax-3/#typedef-any-value
void ConsumeAnyValue(CssTokenStream& stream);

// Each of these consumes what it returns with the whitespace after it, or
// returns null and leaves the stream where it was.
scoped_refptr<const CssIdentifierValue> ConsumeIdent(CssTokenStream& stream);
// Takes only the keywords `allowed`.
template <CssValueId... allowed>
scoped_refptr<const CssIdentifierValue> ConsumeIdent(CssTokenStream& stream) {
  const CssValueId id = stream.Peek().type == CssTokenType::kIdent
                            ? stream.Peek().Id()
                            : CssValueId::kInvalid;
  return ((id == allowed) || ...) ? ConsumeIdent(stream) : nullptr;
}
scoped_refptr<const CssIdentifierValue> ConsumeFontTechIdent(
    CssTokenStream& stream);
scoped_refptr<const CssIdentifierValue> ConsumeFontFormatIdent(
    CssTokenStream& stream);
scoped_refptr<const CssValue> ConsumeCssWideKeyword(
    CssTokenStream& stream,
    const CssParserContext& context);

// Whether Chrome loads a font that a src descriptor says has this tech() or
// format().
bool IsSupportedKeywordTech(CssValueId keyword,
                            const bindings::RuntimeFeatureSet& features);
bool IsSupportedKeywordFormat(CssValueId keyword);

// Consumes a comma, or a slash, with the whitespace after it, if that is next,
// and returns whether it was.
bool ConsumeCommaIncludingWhitespace(CssTokenStream& stream);
bool ConsumeSlashIncludingWhitespace(CssTokenStream& stream);

// A number, or the math function that gives one. A literal has to be in the
// range, and a math function's result is clamped to it.
// `range` is one of the integer ones.
scoped_refptr<const CssPrimitiveValue> ConsumeInteger(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context,
    CssValueRange range = CssValueRange::kInteger,
    bool is_percentage_allowed = true);
// An integer of 1 or more.
scoped_refptr<const CssPrimitiveValue> ConsumePositiveInteger(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context);
scoped_refptr<const CssPrimitiveValue> ConsumeNumber(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context,
    CssValueRange range);
scoped_refptr<const CssPrimitiveValue> ConsumeLength(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context,
    CssValueRange range,
    UnitlessQuirk unitless = UnitlessQuirk::kForbid);
scoped_refptr<const CssPrimitiveValue> ConsumePercent(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context,
    CssValueRange range);
// A literal percentage becomes the number it stands for.
scoped_refptr<const CssPrimitiveValue> ConsumeNumberOrPercent(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context,
    CssValueRange range);
scoped_refptr<const CssPrimitiveValue> ConsumeAlphaValue(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context);
scoped_refptr<const CssPrimitiveValue> ConsumeLengthOrPercent(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context,
    CssValueRange range,
    UnitlessQuirk unitless = UnitlessQuirk::kForbid,
    CssAnchorQueryTypes anchor_queries = CssAnchorQueryTypes::kNone,
    CssCalcSizeKeywords calc_size = CssCalcSizeKeywords::kNoCalcSize);
scoped_refptr<const CssPrimitiveValue> ConsumeAngle(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context,
    UnitlessZero unitless_zero = UnitlessZero::kForbid);
scoped_refptr<const CssPrimitiveValue> ConsumeTime(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context,
    CssValueRange range);
scoped_refptr<const CssPrimitiveValue> ConsumeResolution(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context);

// https://drafts.csswg.org/css-values-4/#custom-idents
scoped_refptr<const CssCustomIdentValue> ConsumeCustomIdent(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context);
// https://drafts.csswg.org/css-values-4/#dashed-idents
scoped_refptr<const CssCustomIdentValue> ConsumeDashedIdent(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context);

// The sizing keywords that width and height share, min-content to stretch.
bool IsWidthOrHeightKeyword(CssValueId id);
scoped_refptr<const CssStringValue> ConsumeString(CssTokenStream& stream);
// Consumes a url(), with its modifiers.
scoped_refptr<const CssUriValue> ConsumeUrl(CssTokenStream& stream,
                                            const CssParserContext& context);
// A url() of `url`, which is relative to the sheet.
scoped_refptr<const CssUriValue> UriValueOf(std::u16string url,
                                            CssUrlRequestModifiers modifiers,
                                            const CssParserContext& context);
// Consumes the modifiers of a url() up to the end of its block, or returns
// nullopt: https://drafts.csswg.org/css-values-5/#request-url-modifiers
std::optional<CssUrlRequestModifiers> ConsumeUrlRequestModifiers(
    CssTokenStream& stream,
    const bindings::RuntimeFeatureSet& features);

// https://drafts.csswg.org/css-fonts/#generic-family-name-syntax
scoped_refptr<const CssIdentifierValue> ConsumeGenericFamily(
    CssTokenStream& stream);
// https://drafts.csswg.org/css-fonts/#family-name-syntax
scoped_refptr<const CssFontFamilyValue> ConsumeFamilyName(
    CssTokenStream& stream,
    const bindings::RuntimeFeatureSet& features);
// Consumes idents and joins them with spaces. Nullopt for one ident that is no
// family name, which it consumes, and empty for no ident.
std::optional<std::u16string> ConcatenateFamilyName(
    CssTokenStream& stream,
    const bindings::RuntimeFeatureSet& features);
// Whether an ident may name an animation, as a <keyframes-name>.
bool IsValidIdentAnimationName(std::u16string_view name,
                               const bindings::RuntimeFeatureSet& features);

// The name of a range of a timeline, or null:
// https://drafts.csswg.org/scroll-animations-1/#view-timelines-ranges
scoped_refptr<const CssIdentifierValue> ConsumeTimelineRangeName(
    CssTokenStream& stream,
    const bindings::RuntimeFeatureSet& features);

// What `consume` consumes, once or more with commas between, as a list, or
// null if any of them is null.
template <typename Consume>
scoped_refptr<const CssValue> ConsumeCommaSeparatedList(CssTokenStream& stream,
                                                        Consume consume) {
  CssValueList::Values values;
  do {
    scoped_refptr<const CssValue> value = consume();
    if (!value) {
      return nullptr;
    }
    values.push_back(std::move(value));
  } while (ConsumeCommaIncludingWhitespace(stream));
  return base::MakeRefCounted<CssValueList>(CssValueList::Separator::kComma,
                                            std::move(values));
}

// Consumes whitespace and then `!important` with the whitespace after it, if
// that is next and allowed, and returns whether it was.
bool MaybeConsumeImportant(CssTokenStream& stream,
                           bool allow_important_annotation);

// Parses the value of one property that is no shorthand, or returns null and
// leaves the stream anywhere. `unresolved_property` may be an alias.
scoped_refptr<const CssValue> ParseLonghand(
    CssPropertyId unresolved_property,
    const CssParserContext& context,
    CssParserLocalContext& local_context,
    CssTokenStream& stream);

// Adds a declaration of `resolved_property`, which no alias is, that the value
// of `current_shorthand` set, or kInvalid.
void AddProperty(CssPropertyId resolved_property,
                 CssPropertyId current_shorthand,
                 scoped_refptr<const CssValue> value,
                 bool important,
                 IsImplicitProperty implicit,
                 std::vector<CssPropertyValue>& properties);
// Adds one of each longhand of the shorthand `property`, with `value`.
void AddExpandedPropertyForValue(CssPropertyId property,
                                 const scoped_refptr<const CssValue>& value,
                                 bool important,
                                 const bindings::RuntimeFeatureSet& features,
                                 std::vector<CssPropertyValue>& properties);

}  // namespace mitto::css_parsing_utils

#endif  // MITTO_CSS_CSS_PARSING_UTILS_H_
