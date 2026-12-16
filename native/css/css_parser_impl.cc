// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/css/css_parser_impl.h"

#include <stddef.h>

#include <algorithm>
#include <bitset>
#include <set>
#include <string>
#include <utility>

#include "base/check.h"
#include "base/check_op.h"
#include "mitto/css/css_property.h"
#include "mitto/css/css_unparsed_declaration_value.h"
#include "mitto/css/css_variable_data.h"
#include "mitto/css/css_variable_parser.h"

namespace mitto {

namespace {

// Consumes the rest of an at-rule whose keyword is consumed, with its block or
// its semicolon.
void ConsumeErroneousAtRule(CssTokenStream& stream) {
  stream.SkipUntilPeekedTypeIs<CssTokenType::kLeftBrace,
                               CssTokenType::kSemicolon>();
  if (stream.AtEnd()) {
    return;
  }
  if (stream.Peek().type == CssTokenType::kLeftBrace) {
    CssTokenStream::BlockGuard guard(stream);
  } else {
    stream.Consume();  // The semicolon.
  }
}

// Moves the important declarations to the end, and leaves the last declaration
// of each property.
std::vector<CssPropertyValue> FilterProperties(
    std::vector<CssPropertyValue> values) {
  std::ranges::stable_partition(values, [](const CssPropertyValue& value) {
    return !value.IsImportant();
  });
  std::bitset<kLastCssPropertyId + 1> seen;
  std::set<std::u16string> seen_custom_properties;
  std::vector<CssPropertyValue> kept;
  kept.reserve(values.size());
  // From the end, so that the first of a property here is the one that wins.
  for (auto value = values.rbegin(); value != values.rend(); ++value) {
    if (value->name().IsCustomProperty()) {
      if (!seen_custom_properties.insert(value->name().ToString()).second) {
        continue;
      }
    } else {
      const size_t index = static_cast<size_t>(value->PropertyId());
      if (seen.test(index)) {
        continue;
      }
      seen.set(index);
    }
    kept.push_back(std::move(*value));
  }
  std::ranges::reverse(kept);
  return kept;
}

}  // namespace

CssParserImpl::CssParserImpl(scoped_refptr<const CssParserContext> context)
    : context_(std::move(context)) {
  CHECK(context_);
}

CssParserImpl::~CssParserImpl() = default;

void CssParserImpl::ConsumeBlockContents(CssTokenStream& stream,
                                         CssDeclarationHolder holder) {
  CHECK(parsed_properties_.empty());
  while (!stream.AtEnd()) {
    switch (stream.Peek().type) {
      case CssTokenType::kWhitespace:
      case CssTokenType::kSemicolon:
        stream.Consume();
        break;
      case CssTokenType::kAtKeyword:
        stream.ConsumeIncludingWhitespace();
        ConsumeErroneousAtRule(stream);
        break;
      case CssTokenType::kIdent: {
        const CssTokenStream::State state = stream.Save();
        bool consumed_declaration = false;
        {
          CssTokenStream::Boundary boundary(stream, CssTokenType::kSemicolon);
          consumed_declaration = ConsumeDeclaration(stream, holder);
        }
        if (consumed_declaration) {
          if (!stream.AtEnd()) {
            CHECK(stream.Peek().type == CssTokenType::kSemicolon);
            stream.Consume();
          }
          break;
        }
        if (stream.Peek().type == CssTokenType::kSemicolon) {
          stream.Consume();
          break;
        }
        // A declaration that failed may have left the stream in a block of its
        // value, whose end is not the end of the declarations. Where rules
        // nest, this would also start again as one.
        stream.Restore(state);
        [[fallthrough]];
      }
      default:
        stream.SkipUntilPeekedTypeIs<CssTokenType::kSemicolon>();
        if (!stream.AtEnd()) {
          stream.Consume();  // The semicolon.
        }
        break;
    }
  }
}

bool CssParserImpl::ConsumeDeclaration(CssTokenStream& stream,
                                       CssDeclarationHolder holder) {
  CHECK(stream.Peek().type == CssTokenType::kIdent);
  const CssToken name = stream.ConsumeIncludingWhitespace();
  if (stream.Peek().type != CssTokenType::kColon) {
    return false;
  }
  stream.Consume();  // The colon.
  stream.EnsureLookAhead();

  const size_t properties_count = parsed_properties_.size();
  const CssPropertyId unresolved_property = UnresolvedCssPropertyId(
      name.value, context_->features(), context_->mode());
  stream.ConsumeWhitespace();
  if (unresolved_property == CssPropertyId::kVariable) {
    if (holder == CssDeclarationHolder::kPositionTry) {
      return false;
    }
    const bool in_keyframe = holder == CssDeclarationHolder::kKeyframe;
    return ConsumeVariableValue(stream, name.value,
                                /*allow_important_annotation=*/!in_keyframe,
                                /*is_animation_tainted=*/in_keyframe);
  }
  if (unresolved_property != CssPropertyId::kInvalid) {
    ConsumeDeclarationValue(stream, unresolved_property,
                            /*is_in_declaration_list=*/true, holder);
  }
  return parsed_properties_.size() != properties_count;
}

void CssParserImpl::ConsumeDeclarationValue(CssTokenStream& stream,
                                            CssPropertyId unresolved_property,
                                            bool is_in_declaration_list,
                                            CssDeclarationHolder holder) {
  CssPropertyParser::ParseValue(
      unresolved_property,
      /*allow_important_annotation=*/is_in_declaration_list &&
          holder == CssDeclarationHolder::kStyle,
      stream, *context_, parsed_properties_, holder);
}

bool CssParserImpl::ConsumeVariableValue(CssTokenStream& stream,
                                         std::u16string_view variable_name,
                                         bool allow_important_annotation,
                                         bool is_animation_tainted) {
  stream.EnsureLookAhead();
  // A CSS-wide keyword first, and else whatever a declaration may hold.
  bool important = false;
  scoped_refptr<const CssValue> value =
      CssPropertyParser::ConsumeCssWideKeyword(
          stream, *context_, allow_important_annotation, important);
  if (!value) {
    scoped_refptr<const CssVariableData> data =
        CssVariableParser::ConsumeUnparsedDeclaration(
            stream,
            {.allow_important_annotation = allow_important_annotation,
             .is_animation_tainted = is_animation_tainted},
            important, *context_);
    if (!data) {
      return false;
    }
    value = base::MakeRefCounted<CssUnparsedDeclarationValue>(std::move(data),
                                                              context_);
  }
  parsed_properties_.emplace_back(
      CssPropertyName(std::u16string(variable_name)), std::move(value),
      important);
  return true;
}

bool CssParserImpl::ConsumeSupportsDeclaration(CssTokenStream& stream) {
  CHECK(parsed_properties_.empty());
  const bool result = ConsumeDeclaration(stream, CssDeclarationHolder::kStyle);
  parsed_properties_.clear();
  return result;
}

scoped_refptr<const CssPropertyValueSet> CssParserImpl::TakePropertyValueSet() {
  std::vector<CssPropertyValue> properties =
      std::exchange(parsed_properties_, {});
  // Blink takes two declarations of two properties as they come, so that an
  // important one stays first, where three would move it to the end.
  const bool as_they_come =
      context_->mode() != CssParserMode::kHtmlQuirksMode &&
      (properties.size() < 2 ||
       (properties.size() == 2 &&
        properties[0].PropertyId() != properties[1].PropertyId()));
  if (!as_they_come) {
    properties = FilterProperties(std::move(properties));
  }
  return base::MakeRefCounted<CssPropertyValueSet>(std::move(properties),
                                                   context_->mode());
}

CssDeclarationHolder CssDeclarationHolderForMode(CssParserMode mode) {
  switch (mode) {
    case CssParserMode::kCssKeyframeRuleMode:
      return CssDeclarationHolder::kKeyframe;
    case CssParserMode::kCssPositionTryRuleMode:
      return CssDeclarationHolder::kPositionTry;
    default:
      return CssDeclarationHolder::kStyle;
  }
}

}  // namespace mitto
