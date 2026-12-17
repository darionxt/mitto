// Copyright 2015 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/css/css_supports_parser.h"

#include <string>

#include "base/memory/scoped_refptr.h"
#include "base/strings/utf_string_conversions.h"
#include "mitto/bindings/runtime_feature_set.h"
#include "mitto/css/css_at_rule_id.h"
#include "mitto/css/css_identifier_value.h"
#include "mitto/css/css_parser_context.h"
#include "mitto/css/css_parsing_utils.h"
#include "mitto/css/css_selector_parser.h"
#include "mitto/css/css_token.h"
#include "mitto/css/css_value_id.h"

namespace mitto {

using bindings::RuntimeFeature;
using css_parsing_utils::AtIdent;
using css_parsing_utils::ConsumeAnyValue;
using css_parsing_utils::ConsumeIfIdent;
using Result = CssSupportsParser::Result;

namespace {

Result Not(Result result) {
  switch (result) {
    case Result::kUnsupported:
      return Result::kSupported;
    case Result::kSupported:
      return Result::kUnsupported;
    case Result::kParseFailure:
      return result;
  }
}

Result And(Result a, Result b) {
  if (a == Result::kParseFailure || b == Result::kParseFailure) {
    return Result::kParseFailure;
  }
  return a == Result::kSupported && b == Result::kSupported
             ? Result::kSupported
             : Result::kUnsupported;
}

Result Or(Result a, Result b) {
  if (a == Result::kParseFailure || b == Result::kParseFailure) {
    return Result::kParseFailure;
  }
  return a == Result::kSupported || b == Result::kSupported
             ? Result::kSupported
             : Result::kUnsupported;
}

bool IsSupportedNamedFeature(CssValueId id,
                             const bindings::RuntimeFeatureSet& features) {
  switch (id) {
    case CssValueId::kAnchorPositionFollowsTransforms:
      return true;
    case CssValueId::kSingleAxisScrollContainer:
      return features.IsEnabled(RuntimeFeature::kSingleAxisScrollContainers);
    default:
      return false;
  }
}

// Leaves the block of `guard` if all of it is consumed, with the whitespace
// after it.
bool Release(CssTokenStream& stream,
             CssTokenStream::RestoringBlockGuard& guard) {
  if (!guard.Release()) {
    return false;
  }
  stream.ConsumeWhitespace();
  return true;
}

}  // namespace

// static
Result CssSupportsParser::ConsumeSupportsCondition(CssTokenStream& stream,
                                                   CssParserImpl& parser) {
  stream.ConsumeWhitespace();
  return CssSupportsParser(parser).ConsumeSupportsCondition(stream);
}

Result CssSupportsParser::ConsumeSupportsCondition(CssTokenStream& stream) {
  if (ConsumeIfIdent(stream, "not")) {
    return Not(ConsumeSupportsInParens(stream));
  }
  Result result = ConsumeSupportsInParens(stream);
  if (AtIdent(stream.Peek(), "and")) {
    while (ConsumeIfIdent(stream, "and")) {
      result = And(result, ConsumeSupportsInParens(stream));
    }
  } else if (AtIdent(stream.Peek(), "or")) {
    while (ConsumeIfIdent(stream, "or")) {
      result = Or(result, ConsumeSupportsInParens(stream));
    }
  }
  return result;
}

Result CssSupportsParser::ConsumeSupportsInParens(CssTokenStream& stream) {
  if (stream.Peek().type == CssTokenType::kLeftParenthesis) {
    CssTokenStream::RestoringBlockGuard guard(stream);
    stream.ConsumeWhitespace();
    if (ConsumeSupportsCondition(stream) == Result::kSupported &&
        Release(stream, guard)) {
      return Result::kSupported;
    }
    // Even what is no condition may be a <general-enclosed>, below, and if it
    // is none, that gives the failure.
  }
  if (ConsumeSupportsFeature(stream)) {
    return Result::kSupported;
  }
  return ConsumeGeneralEnclosed(stream) ? Result::kUnsupported
                                        : Result::kParseFailure;
}

bool CssSupportsParser::ConsumeSupportsFeature(CssTokenStream& stream) {
  return ConsumeSupportsSelectorFn(stream) || ConsumeFontTechFn(stream) ||
         ConsumeFontFormatFn(stream) || ConsumeAtRuleFn(stream) ||
         ConsumeNamedFeatureFn(stream) || ConsumeBlinkFeatureFn(stream) ||
         ConsumeSupportsDecl(stream);
}

bool CssSupportsParser::ConsumeSupportsSelectorFn(CssTokenStream& stream) {
  if (stream.Peek().FunctionId() != CssValueId::kSelector) {
    return false;
  }
  CssTokenStream::RestoringBlockGuard guard(stream);
  stream.ConsumeWhitespace();
  return SupportsComplexSelector(stream, parser_->SelectorContext()) &&
         Release(stream, guard);
}

bool CssSupportsParser::ConsumeFontFormatFn(CssTokenStream& stream) {
  if (stream.Peek().FunctionId() != CssValueId::kFontFormat) {
    return false;
  }
  CssTokenStream::RestoringBlockGuard guard(stream);
  stream.ConsumeWhitespace();
  const scoped_refptr<const CssIdentifierValue> value =
      css_parsing_utils::ConsumeFontFormatIdent(stream);
  return value &&
         css_parsing_utils::IsSupportedKeywordFormat(value->value_id()) &&
         Release(stream, guard);
}

bool CssSupportsParser::ConsumeFontTechFn(CssTokenStream& stream) {
  if (stream.Peek().FunctionId() != CssValueId::kFontTech) {
    return false;
  }
  CssTokenStream::RestoringBlockGuard guard(stream);
  stream.ConsumeWhitespace();
  const scoped_refptr<const CssIdentifierValue> value =
      css_parsing_utils::ConsumeFontTechIdent(stream);
  return value &&
         css_parsing_utils::IsSupportedKeywordTech(
             value->value_id(), parser_->context().features()) &&
         Release(stream, guard);
}

bool CssSupportsParser::ConsumeAtRuleFn(CssTokenStream& stream) {
  const bindings::RuntimeFeatureSet& features = parser_->context().features();
  if (!features.IsEnabled(RuntimeFeature::kCSSSupportsAtRuleFunction) ||
      stream.Peek().FunctionId() != CssValueId::kAtRule) {
    return false;
  }
  CssTokenStream::RestoringBlockGuard guard(stream);
  stream.ConsumeWhitespace();
  if (stream.Peek().type != CssTokenType::kAtKeyword) {
    return false;
  }
  const CssToken name = stream.ConsumeIncludingWhitespace();
  const CssAtRuleId id = CssAtRuleIdFromName(name.value, features);
  // @charset parses, but is no at-rule: https://drafts.csswg.org/css-syntax/
  // As in Blink, its function is consumed all the same, so nothing is left for
  // ConsumeGeneralEnclosed() and the condition fails even within a not.
  if (id == CssAtRuleId::kInvalid || !guard.Release() ||
      id == CssAtRuleId::kCharset) {
    return false;
  }
  stream.ConsumeWhitespace();
  return true;
}

bool CssSupportsParser::ConsumeNamedFeatureFn(CssTokenStream& stream) {
  const bindings::RuntimeFeatureSet& features = parser_->context().features();
  if (!features.IsEnabled(RuntimeFeature::kCSSSupportsNamedFeatureFunction) ||
      stream.Peek().FunctionId() != CssValueId::kNamedFeature) {
    return false;
  }
  CssTokenStream::RestoringBlockGuard guard(stream);
  stream.ConsumeWhitespace();
  const scoped_refptr<const CssIdentifierValue> value =
      css_parsing_utils::ConsumeIdent(stream);
  return value && IsSupportedNamedFeature(value->value_id(), features) &&
         Release(stream, guard);
}

bool CssSupportsParser::ConsumeBlinkFeatureFn(CssTokenStream& stream) {
  if (!IsUaSheetBehavior(parser_->context().mode()) ||
      stream.Peek().FunctionId() != CssValueId::kBlinkFeature) {
    return false;
  }
  CssTokenStream::RestoringBlockGuard guard(stream);
  stream.ConsumeWhitespace();
  if (stream.Peek().type != CssTokenType::kIdent) {
    return false;
  }
  const std::string name =
      base::UTF16ToUTF8(stream.ConsumeIncludingWhitespace().value);
  return parser_->context().features().IsEnabled(name) &&
         Release(stream, guard);
}

bool CssSupportsParser::ConsumeSupportsDecl(CssTokenStream& stream) {
  if (stream.Peek().type != CssTokenType::kLeftParenthesis) {
    return false;
  }
  CssTokenStream::RestoringBlockGuard guard(stream);
  stream.ConsumeWhitespace();
  return stream.Peek().type == CssTokenType::kIdent &&
         parser_->ConsumeSupportsDeclaration(stream) && Release(stream, guard);
}

bool CssSupportsParser::ConsumeGeneralEnclosed(CssTokenStream& stream) {
  if (stream.Peek().type != CssTokenType::kLeftParenthesis &&
      stream.Peek().type != CssTokenType::kFunction) {
    return false;
  }
  CssTokenStream::RestoringBlockGuard guard(stream);
  ConsumeAnyValue(stream);
  return Release(stream, guard);
}

}  // namespace mitto
