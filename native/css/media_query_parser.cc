// Copyright 2014 The Chromium Authors
// Copyright 2025 The Chromium Authors
// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// CSS Media Query
//
// Copyright (C) 2006 Kimmo Kinnunen <kimmo.t.kinnunen@nokia.com>.
// Copyright (C) 2010 Nokia Corporation and/or its subsidiary(-ies).
// Copyright (C) 2013 Apple Inc. All rights reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions
// are met:
// 1. Redistributions of source code must retain the above copyright
//    notice, this list of conditions and the following disclaimer.
// 2. Redistributions in binary form must reproduce the above copyright
//    notice, this list of conditions and the following disclaimer in the
//    documentation and/or other materials provided with the distribution.
//
// THIS SOFTWARE IS PROVIDED BY THE AUTHOR ``AS IS'' AND ANY
// EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
// IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
// PURPOSE ARE DISCLAIMED.  IN NO EVENT SHALL APPLE COMPUTER, INC. OR
// CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL,
// EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO,
// PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR
// PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY
// OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.

#include "mitto/css/media_query_parser.h"

#include <cstdlib>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "base/check.h"
#include "base/compiler_specific.h"
#include "base/memory/raw_ref.h"
#include "base/memory/ref_counted.h"
#include "base/strings/string_util.h"
#include "base/strings/utf_string_conversions.h"
#include "mitto/css/conditional_parser.h"
#include "mitto/css/css_anchor_parsing.h"
#include "mitto/css/css_parser_context.h"
#include "mitto/css/css_parser_local_context.h"
#include "mitto/css/css_parsing_utils.h"
#include "mitto/css/css_token_stream.h"
#include "mitto/css/css_unparsed_declaration_value.h"
#include "mitto/css/css_variable_parser.h"

namespace mitto {

using css_parsing_utils::AtIdent;
using css_parsing_utils::ConsumeAnyValue;
using css_parsing_utils::ConsumeIfDelimiter;
using css_parsing_utils::ConsumeIfIdent;

namespace {

using NodePtr = std::unique_ptr<ConditionalExpNode>;

std::u16string ToAsciiLower(std::u16string_view text) {
  std::u16string lower(text);
  for (char16_t& c : lower) {
    c = base::ToLowerASCII(c);
  }
  return lower;
}

bool EqualsIgnoringAsciiCase(std::u16string_view a, std::string_view b) {
  return base::EqualsCaseInsensitiveASCII(a, base::ASCIIToUTF16(b));
}

bool IsOneOf(std::u16string_view name,
             std::initializer_list<std::string_view> names) {
  for (std::string_view candidate : names) {
    if (name == base::ASCIIToUTF16(candidate)) {
      return true;
    }
  }
  return false;
}

// The keywords that each media feature and each feature of a container query
// takes, as Blink's FeatureWithValidIdent().
bool FeatureWithValidIdent(std::u16string_view feature,
                           std::u16string_view ident,
                           const MediaQueryFeatures& features) {
  if (feature == u"display-mode") {
    return IsOneOf(ident, {"fullscreen", "unframed", "standalone", "minimal-ui",
                           "window-controls-overlay", "browser", "tabbed",
                           "picture-in-picture"});
  }
  if (features.additional_windowing_controls && feature == u"display-state") {
    return IsOneOf(ident, {"fullscreen", "normal", "minimized", "maximized"});
  }
  if (features.additional_windowing_controls && feature == u"resizable") {
    return IsOneOf(ident, {"true", "false"});
  }
  if (feature == u"orientation") {
    return IsOneOf(ident, {"portrait", "landscape"});
  }
  if (feature == u"pointer" || feature == u"any-pointer") {
    return IsOneOf(ident, {"none", "coarse", "fine"});
  }
  if (feature == u"hover" || feature == u"any-hover") {
    return IsOneOf(ident, {"none", "hover"});
  }
  if (feature == u"scan") {
    return IsOneOf(ident, {"interlace", "progressive"});
  }
  if (feature == u"color-gamut") {
    return IsOneOf(ident, {"srgb", "p3", "rec2020"});
  }
  if (features.inverted_colors && feature == u"inverted-colors") {
    return IsOneOf(ident, {"inverted", "none"});
  }
  if (feature == u"prefers-color-scheme") {
    return IsOneOf(ident, {"dark", "light"});
  }
  if (feature == u"prefers-contrast") {
    return IsOneOf(ident, {"no-preference", "more", "less", "custom"});
  }
  if (feature == u"prefers-reduced-motion") {
    return IsOneOf(ident, {"no-preference", "reduce"});
  }
  if (feature == u"dynamic-range") {
    return IsOneOf(ident, {"standard", "high"});
  }
  if (features.video_dynamic_range && feature == u"video-dynamic-range") {
    return IsOneOf(ident, {"standard", "high"});
  }
  if (features.prefers_reduced_data && feature == u"prefers-reduced-data") {
    return IsOneOf(ident, {"no-preference", "reduce"});
  }
  if (feature == u"prefers-reduced-transparency") {
    return IsOneOf(ident, {"no-preference", "reduce"});
  }
  if (features.forced_colors && feature == u"forced-colors") {
    return IsOneOf(ident, {"none", "active"});
  }
  if (features.navigation_controls && feature == u"navigation-controls") {
    return IsOneOf(ident, {"none", "back-button"});
  }
  if (features.device_posture && feature == u"device-posture") {
    return IsOneOf(ident, {"continuous", "folded"});
  }
  if (feature == u"overflow-inline") {
    return IsOneOf(ident, {"none", "scroll"});
  }
  if (feature == u"overflow-block") {
    return IsOneOf(ident, {"none", "scroll", "paged"});
  }
  if (feature == u"update") {
    return IsOneOf(ident, {"none", "fast", "slow"});
  }
  if (feature == u"scripting") {
    return IsOneOf(ident, {"enabled", "initial-only", "none"});
  }
  if (feature == u"stuck") {
    return IsOneOf(ident,
                   {"none", "top", "left", "bottom", "right", "block-start",
                    "block-end", "inline-start", "inline-end"});
  }
  if (feature == u"snapped") {
    return IsOneOf(ident, {"none", "block", "inline", "x", "y", "both"});
  }
  if (feature == u"scrollable" ||
      (features.scrolled_container_queries && feature == u"scrolled")) {
    return IsOneOf(ident, {"none", "top", "left", "bottom", "right",
                           "block-start", "block-end", "inline-start",
                           "inline-end", "block", "inline", "x", "y"});
  }
  return feature == u"fallback" && ident == u"none";
}

bool FeatureExpectingInteger(std::u16string_view feature,
                             const MediaQueryFeatures& features) {
  if (IsOneOf(feature, {"color", "max-color", "min-color", "color-index",
                        "max-color-index", "min-color-index", "monochrome",
                        "max-monochrome", "min-monochrome"})) {
    return true;
  }
  return features.viewport_segments &&
         IsOneOf(feature, {"horizontal-viewport-segments",
                           "vertical-viewport-segments"});
}

bool FeatureWithAspectRatio(std::u16string_view feature) {
  return IsOneOf(feature,
                 {"aspect-ratio", "device-aspect-ratio", "min-aspect-ratio",
                  "max-aspect-ratio", "min-device-aspect-ratio",
                  "max-device-aspect-ratio"});
}

bool FeatureWithValidLength(std::u16string_view feature,
                            const CssPrimitiveValue& value) {
  const std::optional<double> known = value.GetValueIfKnown();
  if (!(value.IsLength() || (value.IsNumber() && known == 0.0))) {
    return false;
  }
  return IsOneOf(feature,
                 {"height", "max-height", "min-height", "width", "max-width",
                  "min-width", "block-size", "max-block-size", "min-block-size",
                  "inline-size", "max-inline-size", "min-inline-size",
                  "device-height", "max-device-height", "min-device-height",
                  "device-width", "min-device-width", "max-device-width"});
}

bool FeatureWithValidDensity(std::u16string_view feature,
                             const CssPrimitiveValue& value) {
  // A resolution is never negative.
  const std::optional<double> known = value.GetValueIfKnown();
  if (!value.IsResolution() || (known && *known < 0.0)) {
    return false;
  }
  return IsOneOf(feature, {"resolution", "min-resolution", "max-resolution"});
}

bool FeatureWithNumber(std::u16string_view feature,
                       const CssPrimitiveValue& value) {
  return value.IsNumber() &&
         IsOneOf(feature, {"-webkit-transform-3d", "-webkit-device-pixel-ratio",
                           "-webkit-max-device-pixel-ratio",
                           "-webkit-min-device-pixel-ratio"});
}

bool FeatureWithZeroOrOne(std::u16string_view feature,
                          const CssPrimitiveValue& value) {
  const std::optional<double> known = value.GetValueIfKnown();
  if (!value.IsInteger() || (known && *known != 1.0 && *known != 0.0)) {
    return false;
  }
  return feature == u"grid";
}

// Blink parses these values in standards mode, whatever the document's.
scoped_refptr<const CssParserContext> CreateContext(
    const MediaQueryFeatures& features) {
  return base::MakeRefCounted<CssParserContext>(
      CssParserContext::Options(features.runtime_features));
}

// As Blink's MediaQueryExpValue::Consume().
std::optional<MediaQueryExpValue> ConsumeExpValue(
    std::u16string_view feature,
    CssTokenStream& stream,
    const MediaQueryFeatures& features,
    bool supports_element_dependent) {
  const scoped_refptr<const CssParserContext> parser_context =
      CreateContext(features);
  const CssParserContext& context = *parser_context;
  if (CssVariableParser::IsValidVariableName(feature)) {
    // It looks like a declaration, and may have an `!important` that means
    // nothing.
    scoped_refptr<const CssValue> value =
        CssVariableParser::ParseDeclarationIncludingCssWide(stream, context);
    if (!value) {
      return std::nullopt;
    }
    while (!stream.AtEnd()) {
      stream.Consume();
    }
    return MediaQueryExpValue::FromCssValue(std::move(value));
  }

  CssParserLocalContext local_context =
      CssParserLocalContext::WithoutProperty();
  if (feature == u"fallback") {
    if (scoped_refptr<const CssValue> value =
            css_parsing_utils::ConsumeAnchoredFallbackQueryValue(
                stream, context, local_context)) {
      return MediaQueryExpValue::FromCssValue(std::move(value));
    }
  }
  // Every feature tries an integer first, as Blink does, and an integer takes
  // a math function of a number too, which then rounds: Chrome 157 matches
  // (-webkit-device-pixel-ratio: calc(1.4)) at a ratio of 1, and not
  // (-webkit-device-pixel-ratio: 1.4).
  scoped_refptr<const CssPrimitiveValue> value =
      css_parsing_utils::ConsumeInteger(stream, context, local_context);
  if (!value && !FeatureExpectingInteger(feature, features)) {
    value = css_parsing_utils::ConsumeNumber(stream, context, local_context,
                                             CssValueRange::kAll);
  }
  if (!value) {
    value = css_parsing_utils::ConsumeLength(stream, context, local_context,
                                             CssValueRange::kAll);
  }
  if (!value) {
    value =
        css_parsing_utils::ConsumeResolution(stream, context, local_context);
  }

  if (!value) {
    const CssToken& token = stream.Peek();
    if (token.type != CssTokenType::kIdent) {
      return std::nullopt;
    }
    std::u16string ident = ToAsciiLower(token.value);
    if (!FeatureWithValidIdent(feature, ident, features)) {
      return std::nullopt;
    }
    stream.ConsumeIncludingWhitespace();
    return MediaQueryExpValue(std::move(ident));
  }

  // Only a container query has an element to count the siblings of, and
  // random() works in none of them but style().
  if (value->HasRandomFunctions() ||
      (!supports_element_dependent && value->IsElementDependent())) {
    return std::nullopt;
  }

  // Blink checks no unit for a ratio's first term, so Chrome 157 writes
  // (aspect-ratio: 1px) back as (aspect-ratio: 1px / 1) and compares 1 with
  // the viewport's ratio.
  if (FeatureWithAspectRatio(feature)) {
    const std::optional<double> known = value->GetValueIfKnown();
    if (known && *known < 0.0) {
      return std::nullopt;
    }
    if (!css_parsing_utils::ConsumeSlashIncludingWhitespace(stream)) {
      return MediaQueryExpValue(
          std::move(value),
          CssNumericLiteralValue::Create(1, CssUnit::kNumber));
    }
    scoped_refptr<const CssPrimitiveValue> denominator =
        css_parsing_utils::ConsumeNumber(stream, context, local_context,
                                         CssValueRange::kNonNegative);
    // Blink lets one through in a media query that has siblings to count, and
    // Chrome 157 ends the page's process as it compares them.
    if (!denominator ||
        (!supports_element_dependent && denominator->IsElementDependent())) {
      return std::nullopt;
    }
    if (value->GetValueIfKnown() == 0.0 &&
        denominator->GetValueIfKnown() == 0.0) {
      return MediaQueryExpValue(
          CssNumericLiteralValue::Create(1, CssUnit::kNumber),
          CssNumericLiteralValue::Create(0, CssUnit::kNumber));
    }
    return MediaQueryExpValue(std::move(value), std::move(denominator));
  }

  if ((value->IsInteger() && FeatureExpectingInteger(feature, features)) ||
      FeatureWithNumber(feature, *value) ||
      FeatureWithZeroOrOne(feature, *value) ||
      FeatureWithValidLength(feature, *value) ||
      FeatureWithValidDensity(feature, *value)) {
    return MediaQueryExpValue(std::move(value));
  }
  return std::nullopt;
}

bool IsComparisonDelimiter(char32_t c) {
  return c == '<' || c == '>' || c == '=';
}

bool IsLtLe(MediaQueryOperator op) {
  return op == MediaQueryOperator::kLt || op == MediaQueryOperator::kLe;
}

bool IsGtGe(MediaQueryOperator op) {
  return op == MediaQueryOperator::kGt || op == MediaQueryOperator::kGe;
}

void SkipUntilComparisonOrColon(CssTokenStream& stream) {
  while (!stream.AtEnd()) {
    stream.SkipUntilPeekedTypeIs<CssTokenType::kDelimiter,
                                 CssTokenType::kColon>();
    if (stream.AtEnd()) {
      return;
    }
    const CssToken& token = stream.Peek();
    if (token.type == CssTokenType::kDelimiter) {
      if (IsComparisonDelimiter(token.delimiter)) {
        return;
      }
      stream.Consume();
    } else {
      return;
    }
  }
}

bool IsRestrictorOrLogicalOperator(const CssToken& token) {
  return EqualsIgnoringAsciiCase(token.value, "not") ||
         EqualsIgnoringAsciiCase(token.value, "and") ||
         EqualsIgnoringAsciiCase(token.value, "or") ||
         EqualsIgnoringAsciiCase(token.value, "only") ||
         EqualsIgnoringAsciiCase(token.value, "layer");
}

// https://drafts.csswg.org/mediaqueries-4/#typedef-mf-comparison
MediaQueryOperator ConsumeComparison(CssTokenStream& stream) {
  const CssToken& first = stream.Peek();
  if (first.type != CssTokenType::kDelimiter ||
      !IsComparisonDelimiter(first.delimiter)) {
    return MediaQueryOperator::kNone;
  }
  switch (first.delimiter) {
    case '=':
      stream.ConsumeIncludingWhitespace();
      return MediaQueryOperator::kEq;
    case '<':
      stream.Consume();
      if (ConsumeIfDelimiter(stream, '=')) {
        return MediaQueryOperator::kLe;
      }
      stream.ConsumeWhitespace();
      return MediaQueryOperator::kLt;
    case '>':
      stream.Consume();
      if (ConsumeIfDelimiter(stream, '=')) {
        return MediaQueryOperator::kGe;
      }
      stream.ConsumeWhitespace();
      return MediaQueryOperator::kGt;
  }
  return MediaQueryOperator::kNone;
}

// The media features, as Blink's MediaQueryParser::MediaQueryFeatureSet.
class MediaQueryFeatureSet final : public MediaFeatureSet {
 public:
  explicit MediaQueryFeatureSet(const MediaQueryFeatures& features)
      : features_(features) {}

  bool IsAllowed(std::u16string_view feature) const override {
    if (IsOneOf(feature, {"inline-size", "min-inline-size", "max-inline-size",
                          "block-size", "min-block-size", "max-block-size",
                          "stuck", "snapped", "scrollable"}) ||
        (feature == u"scrolled" && features_->scrolled_container_queries) ||
        CssVariableParser::IsValidVariableName(feature)) {
      return false;
    }
    // Blink parses (fallback: none) for a media query, and its evaluator
    // then reaches a NOTREACHED(). Here it is unknown, as no other feature
    // of a container query is in a media query.
    return feature != u"fallback";
  }

  bool IsAllowedWithoutValue(std::u16string_view feature) const override {
    return IsOneOf(feature, {"monochrome",
                             "color",
                             "color-index",
                             "grid",
                             "height",
                             "width",
                             "device-height",
                             "device-width",
                             "orientation",
                             "aspect-ratio",
                             "device-aspect-ratio",
                             "hover",
                             "any-hover",
                             "-webkit-transform-3d",
                             "pointer",
                             "any-pointer",
                             "-webkit-device-pixel-ratio",
                             "resolution",
                             "display-mode",
                             "scan",
                             "color-gamut",
                             "dynamic-range",
                             "prefers-color-scheme",
                             "prefers-contrast",
                             "prefers-reduced-motion",
                             "overflow-inline",
                             "overflow-block",
                             "update",
                             "prefers-reduced-transparency",
                             "scripting"}) ||
           (feature == u"video-dynamic-range" &&
            features_->video_dynamic_range) ||
           (feature == u"prefers-reduced-data" &&
            features_->prefers_reduced_data) ||
           (feature == u"forced-colors" && features_->forced_colors) ||
           (feature == u"navigation-controls" &&
            features_->navigation_controls) ||
           ((feature == u"horizontal-viewport-segments" ||
             feature == u"vertical-viewport-segments") &&
            features_->viewport_segments) ||
           (feature == u"device-posture" && features_->device_posture) ||
           (feature == u"inverted-colors" && features_->inverted_colors) ||
           ((feature == u"display-state" || feature == u"resizable") &&
            features_->additional_windowing_controls);
  }

  bool IsRangeTypeFeature(std::u16string_view feature) const override {
    return IsOneOf(
        feature,
        {"height", "width", "device-height", "device-width", "aspect-ratio",
         "device-aspect-ratio", "resolution", "color", "color-index",
         "monochrome", "-webkit-device-pixel-ratio",
         "horizontal-viewport-segments", "vertical-viewport-segments"});
  }

  bool IsCaseSensitive(std::u16string_view feature) const override {
    return false;
  }
  bool SupportsStyleRange() const override { return false; }
  bool SupportsElementDependent() const override { return false; }

 private:
  const raw_ref<const MediaQueryFeatures> features_;
};

// https://drafts.csswg.org/mediaqueries-4/#typedef-mf-name, consumed only if
// `feature_set` has it.
std::optional<std::u16string> ConsumeAllowedName(
    CssTokenStream& stream,
    const MediaFeatureSet& feature_set) {
  if (stream.Peek().type != CssTokenType::kIdent) {
    return std::nullopt;
  }
  const std::u16string_view written = stream.Peek().value;
  std::u16string name = feature_set.IsCaseSensitive(written)
                            ? std::u16string(written)
                            : ToAsciiLower(written);
  if (!feature_set.IsAllowed(name)) {
    return std::nullopt;
  }
  stream.ConsumeIncludingWhitespace();
  return name;
}

std::optional<std::u16string> ConsumeRangeContextFeatureName(
    CssTokenStream& stream,
    const MediaFeatureSet& feature_set) {
  std::optional<std::u16string> name = ConsumeAllowedName(stream, feature_set);
  return name && feature_set.IsRangeTypeFeature(*name) ? std::move(name)
                                                       : std::nullopt;
}

// A value of a range in style(), up to a comparison or the end.
scoped_refptr<const CssUnparsedDeclarationValue> ConsumeUnparsed(
    CssTokenStream& stream,
    const CssParserContext& context) {
  const size_t start = stream.Offset();
  while (!stream.AtEnd()) {
    stream.SkipUntilPeekedTypeIs<CssTokenType::kDelimiter>();
    if (stream.AtEnd() || IsComparisonDelimiter(stream.Peek().delimiter)) {
      break;
    }
    stream.Consume();
  }
  const std::u16string_view text =
      stream.StringRangeAt(start, stream.Offset() - start);
  return text.empty() ? nullptr
                      : CssVariableParser::ParseDeclarationValue(
                            text, /*is_animation_tainted=*/false, context);
}

// https://drafts.csswg.org/css-conditional-5/#typedef-style-range, which is
//   <unparsed> <mf-comparison> <unparsed>
// | <unparsed> <mf-lt> <unparsed> <mf-lt> <unparsed>
// | <unparsed> <mf-gt> <unparsed> <mf-gt> <unparsed>
// where <unparsed> is a <declaration-value> without a "<", ">" or "=" outside
// any block.
NodePtr ConsumeStyleFeatureRange(CssTokenStream& stream,
                                 const MediaQueryFeatures& features) {
  const scoped_refptr<const CssParserContext> context = CreateContext(features);
  scoped_refptr<const CssUnparsedDeclarationValue> value1 =
      ConsumeUnparsed(stream, *context);
  if (!value1 || stream.AtEnd()) {
    return nullptr;
  }
  const MediaQueryOperator op1 = ConsumeComparison(stream);
  if (op1 == MediaQueryOperator::kNone) {
    return nullptr;
  }
  scoped_refptr<const CssUnparsedDeclarationValue> reference =
      ConsumeUnparsed(stream, *context);
  if (!reference) {
    return nullptr;
  }
  MediaQueryExpComparison left(
      MediaQueryExpValue::FromCssValue(std::move(value1)), op1);
  if (stream.AtEnd()) {
    return ConditionalExpNode::Feature(MediaQueryExp(
        std::move(reference),
        MediaQueryExpBounds(std::move(left), MediaQueryExpComparison())));
  }
  const MediaQueryOperator op2 = ConsumeComparison(stream);
  // Blink compares the two as numbers, so that Chrome 157 also takes
  // style(1px = --a < 2px) and style(1px <= --a > 2px).
  if (op2 == MediaQueryOperator::kNone ||
      std::abs(static_cast<int>(op2) - static_cast<int>(op1)) > 1) {
    return nullptr;
  }
  scoped_refptr<const CssUnparsedDeclarationValue> value2 =
      ConsumeUnparsed(stream, *context);
  if (!value2 || !stream.AtEnd()) {
    return nullptr;
  }
  return ConditionalExpNode::Feature(MediaQueryExp(
      std::move(reference),
      MediaQueryExpBounds(
          std::move(left),
          MediaQueryExpComparison(
              MediaQueryExpValue::FromCssValue(std::move(value2)), op2))));
}

class MediaQueryParser final : public ConditionalParser {
 public:
  explicit MediaQueryParser(const MediaQueryFeatures& features)
      : features_(features) {}

  std::unique_ptr<MediaQuerySet> ParseImpl(CssTokenStream& stream) {
    stream.ConsumeWhitespace();
    // An empty input gives an empty set rather than "not all".
    if (stream.AtEnd()) {
      return std::make_unique<MediaQuerySet>();
    }
    std::vector<scoped_refptr<const MediaQuery>> queries;
    do {
      scoped_refptr<const MediaQuery> query = ConsumeQuery(stream);
      const bool ok = query && (stream.AtEnd() ||
                                stream.Peek().type == CssTokenType::kComma);
      queries.push_back(ok ? std::move(query) : MediaQuery::CreateNotAll());
    } while (!stream.AtEnd() && ConsumeUntilCommaInclusive(stream));
    return std::make_unique<MediaQuerySet>(std::move(queries));
  }

  // MediaQueryParser::ConsumeSingleCondition(): one <media-condition>, as a
  // query of type all, or "not all" if none parses. It leaves the stream
  // where the condition ends.
  std::unique_ptr<MediaQuerySet> ParseConditionImpl(CssTokenStream& stream) {
    stream.ConsumeWhitespace();
    if (stream.AtEnd()) {
      return std::make_unique<MediaQuerySet>();
    }
    std::vector<scoped_refptr<const MediaQuery>> queries;
    if (NodePtr node = ConsumeCondition(stream)) {
      queries.push_back(base::MakeRefCounted<MediaQuery>(
          MediaQuery::RestrictorType::kNone, u"all", std::move(node)));
    } else {
      queries.push_back(MediaQuery::CreateNotAll());
    }
    return std::make_unique<MediaQuerySet>(std::move(queries));
  }

 private:
  static bool ConsumeUntilCommaInclusive(CssTokenStream& stream) {
    stream.SkipUntilPeekedTypeIs<CssTokenType::kComma>();
    if (stream.Peek().type == CssTokenType::kComma) {
      stream.ConsumeIncludingWhitespace();
      return true;
    }
    return false;
  }

  // [ not | only ]
  static MediaQuery::RestrictorType ConsumeRestrictor(CssTokenStream& stream) {
    if (ConsumeIfIdent(stream, "not")) {
      return MediaQuery::RestrictorType::kNot;
    }
    if (ConsumeIfIdent(stream, "only")) {
      return MediaQuery::RestrictorType::kOnly;
    }
    return MediaQuery::RestrictorType::kNone;
  }

  // https://drafts.csswg.org/mediaqueries-4/#typedef-media-type
  static std::optional<std::u16string> ConsumeType(CssTokenStream& stream) {
    if (stream.Peek().type != CssTokenType::kIdent) {
      return std::nullopt;
    }
    if (IsRestrictorOrLogicalOperator(stream.Peek())) {
      return std::nullopt;
    }
    return stream.ConsumeIncludingWhitespace().value;
  }

  // ( <media-feature> )
  NodePtr ConsumeLeaf(CssTokenStream& stream) override {
    stream.ConsumeWhitespace();
    NodePtr feature = ConsumeMediaFeature(
        stream, MediaQueryFeatureSet(*features_), *features_);
    if (feature) {
      stream.ConsumeWhitespace();
    }
    return feature;
  }

  // A media query takes no function, so one is <general-enclosed>.
  NodePtr ConsumeFunction(CssTokenStream& stream) override { return nullptr; }

  // https://drafts.csswg.org/mediaqueries-4/#typedef-media-query
  scoped_refptr<const MediaQuery> ConsumeQuery(CssTokenStream& stream) {
    const CssTokenStream::State savepoint = stream.Save();

    // [ not | only ]? <media-type> [ and <media-condition-without-or> ]?
    const MediaQuery::RestrictorType restrictor = ConsumeRestrictor(stream);
    std::optional<std::u16string> type = ConsumeType(stream);
    if (type) {
      if (!ConsumeIfIdent(stream, "and")) {
        return base::MakeRefCounted<MediaQuery>(restrictor, std::move(*type),
                                                nullptr);
      }
      if (NodePtr node = ConsumeCondition(stream, ParseMode::kWithoutOr)) {
        return base::MakeRefCounted<MediaQuery>(restrictor, std::move(*type),
                                                std::move(node));
      }
      return nullptr;
    }
    stream.Restore(savepoint);

    // Otherwise, <media-condition>.
    if (NodePtr node = ConsumeCondition(stream)) {
      return base::MakeRefCounted<MediaQuery>(MediaQuery::RestrictorType::kNone,
                                              u"all", std::move(node));
    }
    return nullptr;
  }

  const raw_ref<const MediaQueryFeatures> features_;
};

// The test of a feature against a value on either side of it, or on both, such
// as left <= name < right. Both operators are kNone for `name: right`. It is
// kept out of the functions that parse a value, which a value of style() can
// nest deeply, for the sake of their stack frames.
NOINLINE std::unique_ptr<ConditionalExpNode> MakeFeature(
    const std::u16string& name,
    std::optional<MediaQueryExpValue> left,
    MediaQueryOperator left_op,
    std::optional<MediaQueryExpValue> right,
    MediaQueryOperator right_op) {
  const auto compare = [](std::optional<MediaQueryExpValue>& value,
                          MediaQueryOperator op) {
    return value ? MediaQueryExpComparison(std::move(*value), op)
                 : MediaQueryExpComparison();
  };
  return ConditionalExpNode::Feature(MediaQueryExp(
      name,
      MediaQueryExpBounds(compare(left, left_op), compare(right, right_op))));
}

// <mf-boolean> | <mf-plain>, up to the end of the block.
NOINLINE std::unique_ptr<ConditionalExpNode> ConsumeBooleanOrPlainFeature(
    CssTokenStream& stream,
    const MediaFeatureSet& feature_set,
    const MediaQueryFeatures& features) {
  const std::optional<std::u16string> feature_name =
      ConsumeAllowedName(stream, feature_set);
  if (!feature_name) {
    return nullptr;
  }

  // <mf-boolean> = <mf-name>
  if (stream.AtEnd() && feature_set.IsAllowedWithoutValue(*feature_name)) {
    return MakeFeature(*feature_name, std::nullopt, MediaQueryOperator::kNone,
                       std::nullopt, MediaQueryOperator::kNone);
  }

  // <mf-plain> = <mf-name> : <mf-value>
  if (stream.Peek().type != CssTokenType::kColon) {
    return nullptr;
  }
  stream.ConsumeIncludingWhitespace();
  // An empty <mf-value> is legal here; it fails to convert below.
  std::optional<MediaQueryExpValue> value = ConsumeExpValue(
      *feature_name, stream, features, feature_set.SupportsElementDependent());
  return value && stream.AtEnd()
             ? MakeFeature(*feature_name, std::nullopt,
                           MediaQueryOperator::kNone, std::move(value),
                           MediaQueryOperator::kNone)
             : nullptr;
}

// <mf-range>, up to the end of the block.
NOINLINE std::unique_ptr<ConditionalExpNode> ConsumeFeatureRange(
    CssTokenStream& stream,
    const MediaFeatureSet& feature_set,
    const MediaQueryFeatures& features) {
  const CssTokenStream::State start = stream.Save();

  // <mf-range> = <mf-name> <mf-comparison> <mf-value>
  //            | <mf-value> <mf-comparison> <mf-name>
  //            | <mf-value> <mf-lt> <mf-name> <mf-lt> <mf-value>
  //            | <mf-value> <mf-gt> <mf-name> <mf-gt> <mf-value>
  {
    // <mf-name> <mf-comparison> <mf-value>, such as width <= 10px.
    const std::optional<std::u16string> feature_name =
        ConsumeRangeContextFeatureName(stream, feature_set);
    if (feature_name && !stream.AtEnd()) {
      const MediaQueryOperator op = ConsumeComparison(stream);
      if (op != MediaQueryOperator::kNone) {
        std::optional<MediaQueryExpValue> value =
            ConsumeExpValue(*feature_name, stream, features,
                            feature_set.SupportsElementDependent());
        if (value && stream.AtEnd()) {
          return MakeFeature(*feature_name, std::nullopt,
                             MediaQueryOperator::kNone, std::move(value), op);
        }
      }
    }
    stream.Restore(start);
  }

  // The <mf-value> comes first, so skip it to find the <mf-name>, and
  // then go back to read it as that feature's:
  //
  //  <value1> <op1> <feature_name> <op2> <value2>
  SkipUntilComparisonOrColon(stream);
  if (stream.AtEnd()) {
    return nullptr;
  }
  const size_t offset_after_value1 = stream.LookAheadOffset();

  const MediaQueryOperator op1 = ConsumeComparison(stream);
  if (op1 == MediaQueryOperator::kNone) {
    return nullptr;
  }
  const std::optional<std::u16string> feature_name =
      ConsumeRangeContextFeatureName(stream, feature_set);
  if (!feature_name) {
    return nullptr;
  }
  stream.ConsumeWhitespace();
  const CssTokenStream::State after_feature_name = stream.Save();

  stream.Restore(start);
  std::optional<MediaQueryExpValue> value1 = ConsumeExpValue(
      *feature_name, stream, features, feature_set.SupportsElementDependent());
  if (!value1) {
    return nullptr;
  }
  if (stream.LookAheadOffset() != offset_after_value1) {
    // There was junk between <value1> and <op1>.
    return nullptr;
  }
  stream.Restore(after_feature_name);

  if (stream.AtEnd()) {
    // <mf-value> <mf-comparison> <mf-name>
    return MakeFeature(*feature_name, std::move(value1), op1, std::nullopt,
                       MediaQueryOperator::kNone);
  }

  const MediaQueryOperator op2 = ConsumeComparison(stream);
  if (op2 == MediaQueryOperator::kNone) {
    return nullptr;
  }
  // Mixing [lt, le] and [gt, ge] is not allowed by the grammar.
  if (!(IsLtLe(op1) && IsLtLe(op2)) && !(IsGtGe(op1) && IsGtGe(op2))) {
    return nullptr;
  }
  std::optional<MediaQueryExpValue> value2 = ConsumeExpValue(
      *feature_name, stream, features, feature_set.SupportsElementDependent());
  if (!value2) {
    return nullptr;
  }
  return MakeFeature(*feature_name, std::move(value1), op1, std::move(value2),
                     op2);
}

}  // namespace

// static
MediaQueryFeatures MediaQueryFeatures::From(
    const bindings::RuntimeFeatureSet& features) {
  using bindings::RuntimeFeature;
  return {
      .forced_colors = features.IsEnabled(RuntimeFeature::kForcedColors),
      .inverted_colors = features.IsEnabled(RuntimeFeature::kInvertedColors),
      .prefers_reduced_data =
          features.IsEnabled(RuntimeFeature::kPrefersReducedData),
      .video_dynamic_range =
          features.IsEnabled(RuntimeFeature::kCSSVideoDynamicRangeMediaQueries),
      .navigation_controls =
          features.IsEnabled(RuntimeFeature::kMediaQueryNavigationControls),
      .viewport_segments =
          features.IsEnabled(RuntimeFeature::kViewportSegments),
      .device_posture = features.IsEnabled(RuntimeFeature::kDevicePosture),
      .additional_windowing_controls = features.IsEnabled(
          RuntimeFeature::kDesktopPWAsAdditionalWindowingControls),
      .scrolled_container_queries =
          features.IsEnabled(RuntimeFeature::kCSSScrolledContainerQueries),
      .style_range_queries =
          features.IsEnabled(RuntimeFeature::kCSSContainerStyleQueriesRange),
      .runtime_features = features,
  };
}

std::unique_ptr<ConditionalExpNode> ConsumeMediaFeature(
    CssTokenStream& stream,
    const MediaFeatureSet& feature_set,
    const MediaQueryFeatures& features) {
  const CssTokenStream::State start = stream.Save();
  if (std::unique_ptr<ConditionalExpNode> feature =
          ConsumeBooleanOrPlainFeature(stream, feature_set, features)) {
    return feature;
  }
  stream.Restore(start);
  // The other ranges are no part of the features that take these.
  return feature_set.SupportsStyleRange() && features.style_range_queries
             ? ConsumeStyleFeatureRange(stream, features)
             : ConsumeFeatureRange(stream, feature_set, features);
}

std::unique_ptr<ConditionalExpNode> ConsumeMediaConditionOrFeature(
    CssTokenStream& stream,
    const MediaQueryFeatures& features) {
  if (NodePtr condition = MediaQueryParser(features).ConsumeCondition(stream)) {
    return condition;
  }
  return ConsumeMediaFeature(stream, MediaQueryFeatureSet(features), features);
}

std::unique_ptr<MediaQuerySet> ParseMediaQuerySet(
    std::u16string_view input,
    const MediaQueryFeatures& features) {
  CssTokenStream stream(input);
  return MediaQueryParser(features).ParseImpl(stream);
}

std::unique_ptr<MediaQuerySet> ParseMediaCondition(
    CssTokenStream& stream,
    const MediaQueryFeatures& features) {
  return MediaQueryParser(features).ParseConditionImpl(stream);
}

}  // namespace mitto
