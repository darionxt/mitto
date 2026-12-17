// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/css/css_parsing_utils.h"

#include <utility>

#include "base/check.h"
#include "base/memory/scoped_refptr.h"
#include "base/strings/string_util.h"
#include "mitto/css/css_parser_fast_paths.h"
#include "mitto/css/css_property.h"
#include "mitto/css/css_property_parsing.h"
#include "mitto/css/css_wide_keyword_value.h"
#include "mitto/css/style_property_shorthand.h"
#include "url/gurl.h"

namespace mitto::css_parsing_utils {

bool IsCssWideKeyword(CssValueId id,
                      const bindings::RuntimeFeatureSet& features) {
  return CssWideKeywordValue::IsCssWideKeywordId(id) &&
         (id != CssValueId::kRevertRule ||
          features.IsEnabled(bindings::RuntimeFeature::kCSSRevertRule));
}

bool IsCssWideKeyword(std::u16string_view keyword,
                      const bindings::RuntimeFeatureSet& features) {
  return IsCssWideKeyword(CssValueIdFromName(keyword), features);
}

bool IsDefaultKeyword(std::u16string_view keyword) {
  return base::EqualsCaseInsensitiveASCII(keyword, u"default");
}

bool IsDashedFunctionName(const CssToken& token) {
  return token.type == CssTokenType::kFunction && token.value.size() >= 3 &&
         token.value.starts_with(u"--");
}

namespace {

bool IsTokenAllowedForAnyValue(const CssToken& token) {
  switch (token.type) {
    case CssTokenType::kBadString:
    case CssTokenType::kEndOfFile:
    case CssTokenType::kBadUrl:
      return false;
    case CssTokenType::kRightParenthesis:
    case CssTokenType::kRightBracket:
    case CssTokenType::kRightBrace:
      return token.block_type == CssBlockType::kBlockEnd;
    default:
      return true;
  }
}

bool ConsumeAnyComponentValue(CssTokenStream& stream) {
  if (stream.Peek().block_type == CssBlockType::kBlockStart) {
    CssTokenStream::RestoringBlockGuard guard(stream);
    ConsumeAnyValue(stream);
    if (guard.Release()) {
      return true;
    }
  } else if (IsTokenAllowedForAnyValue(stream.Peek())) {
    stream.Consume();
    return true;
  }
  return false;
}

}  // namespace

void ConsumeAnyValue(CssTokenStream& stream) {
  while (!stream.AtEnd()) {
    if (!ConsumeAnyComponentValue(stream)) {
      return;
    }
  }
}

scoped_refptr<const CssIdentifierValue> ConsumeIdent(CssTokenStream& stream) {
  if (stream.Peek().type != CssTokenType::kIdent) {
    return nullptr;
  }
  return base::MakeRefCounted<CssIdentifierValue>(
      stream.ConsumeIncludingWhitespace().Id());
}

scoped_refptr<const CssIdentifierValue> ConsumeFontTechIdent(
    CssTokenStream& stream) {
  return ConsumeIdent<CssValueId::kFeaturesOpentype, CssValueId::kFeaturesAat,
                      CssValueId::kFeaturesGraphite, CssValueId::kColorCOLRv0,
                      CssValueId::kColorCOLRv1, CssValueId::kColorSVG,
                      CssValueId::kColorSbix, CssValueId::kColorCBDT,
                      CssValueId::kVariations, CssValueId::kPalettes,
                      CssValueId::kIncremental>(stream);
}

scoped_refptr<const CssIdentifierValue> ConsumeFontFormatIdent(
    CssTokenStream& stream) {
  return ConsumeIdent<CssValueId::kCollection, CssValueId::kEmbeddedOpentype,
                      CssValueId::kOpentype, CssValueId::kTruetype,
                      CssValueId::kSVG, CssValueId::kWoff, CssValueId::kWoff2>(
      stream);
}

bool IsSupportedKeywordTech(CssValueId keyword,
                            const bindings::RuntimeFeatureSet& features) {
  switch (keyword) {
    case CssValueId::kFeaturesOpentype:
    case CssValueId::kFeaturesAat:
    case CssValueId::kColorCOLRv0:
    case CssValueId::kColorCOLRv1:
    case CssValueId::kColorSbix:
    case CssValueId::kColorCBDT:
    case CssValueId::kVariations:
    case CssValueId::kPalettes:
      return true;
    case CssValueId::kAvar2:
      return features.IsEnabled(bindings::RuntimeFeature::kFontFormatAvar2);
    case CssValueId::kIncremental:
      return features.IsEnabled(
          bindings::RuntimeFeature::kIncrementalFontTransfer);
    default:
      return false;
  }
}

bool IsSupportedKeywordFormat(CssValueId keyword) {
  switch (keyword) {
    case CssValueId::kCollection:
    case CssValueId::kOpentype:
    case CssValueId::kTruetype:
    case CssValueId::kWoff:
    case CssValueId::kWoff2:
      return true;
    default:
      return false;
  }
}

bool ConsumeCommaIncludingWhitespace(CssTokenStream& stream) {
  if (stream.Peek().type != CssTokenType::kComma) {
    return false;
  }
  stream.ConsumeIncludingWhitespace();
  return true;
}

scoped_refptr<const CssStringValue> ConsumeString(CssTokenStream& stream) {
  if (stream.Peek().type != CssTokenType::kString) {
    return nullptr;
  }
  return base::MakeRefCounted<CssStringValue>(
      stream.ConsumeIncludingWhitespace().value);
}

namespace {

using CrossOrigin = CssUrlRequestModifiers::CrossOrigin;

bool IsReferrerPolicyKeyword(CssValueId id) {
  switch (id) {
    case CssValueId::kNoReferrer:
    case CssValueId::kNoReferrerWhenDowngrade:
    case CssValueId::kSameOrigin:
    case CssValueId::kOrigin:
    case CssValueId::kStrictOrigin:
    case CssValueId::kOriginWhenCrossOrigin:
    case CssValueId::kStrictOriginWhenCrossOrigin:
    case CssValueId::kUnsafeUrl:
      return true;
    default:
      return false;
  }
}

// Consumes one modifier into `modifiers`, and returns whether it is one that
// was not there.
bool ConsumeUrlRequestModifier(CssTokenStream& stream,
                               CssUrlRequestModifiers& modifiers) {
  const CssValueId function_id = stream.Peek().FunctionId();
  if (function_id != CssValueId::kCrossOrigin &&
      function_id != CssValueId::kIntegrity &&
      function_id != CssValueId::kReferrerPolicy) {
    return false;
  }
  CssTokenStream::RestoringBlockGuard guard(stream);
  stream.ConsumeWhitespace();
  const CssToken& argument = stream.Peek();
  if (function_id == CssValueId::kCrossOrigin) {
    if (modifiers.cross_origin != CrossOrigin::kNotSet) {
      return false;
    }
    if (argument.Id() == CssValueId::kAnonymous) {
      modifiers.cross_origin = CrossOrigin::kAnonymous;
    } else if (argument.Id() == CssValueId::kUseCredentials) {
      modifiers.cross_origin = CrossOrigin::kUseCredentials;
    } else {
      return false;
    }
  } else if (function_id == CssValueId::kIntegrity) {
    if (modifiers.integrity || argument.type != CssTokenType::kString) {
      return false;
    }
    modifiers.integrity = argument.value;
  } else {
    if (modifiers.referrer_policy || !IsReferrerPolicyKeyword(argument.Id())) {
      return false;
    }
    modifiers.referrer_policy = argument.Id();
  }
  stream.ConsumeIncludingWhitespace();
  return guard.Release();
}

}  // namespace

std::optional<CssUrlRequestModifiers> ConsumeUrlRequestModifiers(
    CssTokenStream& stream,
    const bindings::RuntimeFeatureSet& features) {
  const bool allowed =
      features.IsEnabled(bindings::RuntimeFeature::kCSSURLRequestModifiers);
  CssUrlRequestModifiers modifiers;
  while (!stream.AtEnd()) {
    if (!allowed || !ConsumeUrlRequestModifier(stream, modifiers)) {
      return std::nullopt;
    }
    stream.ConsumeWhitespace();
  }
  return modifiers;
}

scoped_refptr<const CssUriValue> ConsumeUrl(CssTokenStream& stream,
                                            const CssParserContext& context) {
  stream.EnsureLookAhead();
  const size_t start = stream.LookAheadOffset();
  std::u16string url;
  CssUrlRequestModifiers modifiers;
  if (stream.Peek().type == CssTokenType::kUrl) {
    url = stream.ConsumeIncludingWhitespace().value;
  } else if (stream.Peek().FunctionId() == CssValueId::kUrl) {
    CssTokenStream::RestoringBlockGuard guard(stream);
    stream.ConsumeWhitespace();
    // The tokenizer makes a function of url() only for a string.
    if (stream.Peek().type != CssTokenType::kString) {
      return nullptr;
    }
    url = stream.ConsumeIncludingWhitespace().value;
    std::optional<CssUrlRequestModifiers> consumed =
        ConsumeUrlRequestModifiers(stream, context.features());
    if (!consumed || !guard.Release()) {
      return nullptr;
    }
    modifiers = *std::move(consumed);
    stream.ConsumeWhitespace();
  } else {
    return nullptr;
  }
  if (stream.IsAttrTainted(start, stream.LookAheadOffset())) {
    return nullptr;
  }
  GURL resolved_url = url.empty() ? GURL() : context.CompleteUrl(url);
  return base::MakeRefCounted<CssUriValue>(
      CssUrlData(std::move(url), std::move(resolved_url),
                 context.IsOriginClean(), std::move(modifiers)));
}

scoped_refptr<const CssIdentifierValue> ConsumeGenericFamily(
    CssTokenStream& stream) {
  // Blink takes a range of the keywords, with -webkit-body in it.
  return ConsumeIdent<CssValueId::kSerif, CssValueId::kSansSerif,
                      CssValueId::kCursive, CssValueId::kFantasy,
                      CssValueId::kMonospace, CssValueId::kSystemUi,
                      CssValueId::kWebkitBody, CssValueId::kMath>(stream);
}

scoped_refptr<const CssFontFamilyValue> ConsumeFamilyName(
    CssTokenStream& stream,
    const bindings::RuntimeFeatureSet& features) {
  if (stream.Peek().type == CssTokenType::kString) {
    return base::MakeRefCounted<CssFontFamilyValue>(
        stream.ConsumeIncludingWhitespace().value);
  }
  if (stream.Peek().type != CssTokenType::kIdent) {
    return nullptr;
  }
  std::optional<std::u16string> name = ConcatenateFamilyName(stream, features);
  return name ? base::MakeRefCounted<CssFontFamilyValue>(*std::move(name))
              : nullptr;
}

std::optional<std::u16string> ConcatenateFamilyName(
    CssTokenStream& stream,
    const bindings::RuntimeFeatureSet& features) {
  std::u16string name;
  const CssToken first = stream.Peek();
  size_t count = 0;
  while (stream.Peek().type == CssTokenType::kIdent) {
    if (!name.empty()) {
      name += u' ';
    }
    name += stream.ConsumeIncludingWhitespace().value;
    ++count;
  }
  if (count == 1 && (IsCssWideKeyword(first.value, features) ||
                     IsDefaultKeyword(first.value))) {
    return std::nullopt;
  }
  return name;
}

bool IsValidIdentAnimationName(std::u16string_view name,
                               const bindings::RuntimeFeatureSet& features) {
  return !name.empty() && !base::EqualsCaseInsensitiveASCII(name, u"none") &&
         !IsDefaultKeyword(name) && !IsCssWideKeyword(name, features);
}

scoped_refptr<const CssValue> ConsumeCssWideKeyword(
    CssTokenStream& stream,
    const CssParserContext& context) {
  const CssValueId id = stream.Peek().Id();
  // The user agent style sheets may use revert-rule with its feature off.
  if (!IsCssWideKeyword(id, context.features()) &&
      !(id == CssValueId::kRevertRule && IsUaSheetBehavior(context.mode()))) {
    return nullptr;
  }
  stream.ConsumeIncludingWhitespace();
  return base::MakeRefCounted<CssWideKeywordValue>(id);
}

bool MaybeConsumeImportant(CssTokenStream& stream,
                           bool allow_important_annotation) {
  stream.ConsumeWhitespace();
  if (stream.AtEnd() || !allow_important_annotation) {
    return false;
  }
  const CssToken& exclamation_mark = stream.Peek();
  if (exclamation_mark.type != CssTokenType::kDelimiter ||
      exclamation_mark.delimiter != '!') {
    return false;
  }
  const CssTokenStream::State savepoint = stream.Save();
  stream.ConsumeIncludingWhitespace();
  const CssToken& important = stream.Peek();
  if (important.type != CssTokenType::kIdent ||
      !base::EqualsCaseInsensitiveASCII(important.value, u"important")) {
    stream.Restore(savepoint);
    return false;
  }
  stream.ConsumeIncludingWhitespace();
  return true;
}

scoped_refptr<const CssValue> ParseLonghand(
    CssPropertyId unresolved_property,
    const CssParserContext& context,
    CssParserLocalContext& local_context,
    CssTokenStream& stream) {
  const CssPropertyId property_id = ResolveCssPropertyId(unresolved_property);
  DCHECK(!CssProperty::Get(property_id).IsShorthand() ||
         property_id == CssPropertyId::kAll);
  if (IsHandledByKeywordFastPath(property_id)) {
    if (!IsValidKeywordPropertyAndValue(property_id, stream.Peek().Id(),
                                        context)) {
      return nullptr;
    }
    return ConsumeIdent(stream);
  }
  return ParseSingleValue(property_id, stream, context, local_context);
}

void AddProperty(CssPropertyId resolved_property,
                 CssPropertyId current_shorthand,
                 scoped_refptr<const CssValue> value,
                 bool important,
                 IsImplicitProperty implicit,
                 std::vector<CssPropertyValue>& properties) {
  properties.emplace_back(CssPropertyName(resolved_property), std::move(value),
                          important, current_shorthand,
                          implicit == IsImplicitProperty::kImplicit);
}

void AddExpandedPropertyForValue(CssPropertyId property,
                                 const scoped_refptr<const CssValue>& value,
                                 bool important,
                                 const bindings::RuntimeFeatureSet& features,
                                 std::vector<CssPropertyValue>& properties) {
  const StylePropertyShorthand shorthand =
      ShorthandForProperty(property, features);
  DCHECK(!shorthand.longhands.empty());
  for (const CssPropertyId longhand : shorthand.longhands) {
    AddProperty(longhand, property, value, important,
                IsImplicitProperty::kNotImplicit, properties);
  }
}

}  // namespace mitto::css_parsing_utils
