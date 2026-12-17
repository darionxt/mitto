// Copyright 2014 The Chromium Authors
// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/css/css_parser_impl.h"

#include <stddef.h>

#include <algorithm>
#include <bitset>
#include <iterator>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <utility>

#include "base/check.h"
#include "base/check_op.h"
#include "mitto/bindings/runtime_feature_set.h"
#include "mitto/css/css_at_rule_descriptor_parser.h"
#include "mitto/css/css_at_rule_prelude.h"
#include "mitto/css/css_identifier_value.h"
#include "mitto/css/css_parser_local_context.h"
#include "mitto/css/css_parsing_utils.h"
#include "mitto/css/css_property.h"
#include "mitto/css/css_property_id.h"
#include "mitto/css/css_property_parsing.h"
#include "mitto/css/css_string_value.h"
#include "mitto/css/css_supports_parser.h"
#include "mitto/css/css_syntax_definition.h"
#include "mitto/css/css_token.h"
#include "mitto/css/css_unparsed_declaration_value.h"
#include "mitto/css/css_url_data.h"
#include "mitto/css/css_value_id.h"
#include "mitto/css/css_variable_data.h"
#include "mitto/css/css_variable_parser.h"
#include "mitto/css/media_query.h"
#include "mitto/css/media_query_parser.h"
#include "third_party/icu/source/common/unicode/uchar.h"

namespace mitto {

using css_parsing_utils::AtDelimiter;
using css_parsing_utils::AtIdent;
using css_parsing_utils::ConsumeCommaIncludingWhitespace;
using css_parsing_utils::ConsumeIfIdent;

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

// Consumes what is after the prelude of an at-rule up to its block, and returns
// whether that is nothing and the block is next. If not, the whole rule is
// consumed.
bool ConsumeEndOfPreludeWithBlock(CssTokenStream& stream) {
  stream.ConsumeWhitespace();
  if (stream.Peek().type == CssTokenType::kLeftBrace) {
    return true;
  }
  ConsumeErroneousAtRule(stream);
  return false;
}

// The same for an at-rule that ends at a semicolon, which it consumes.
bool ConsumeEndOfPreludeWithoutBlock(CssTokenStream& stream) {
  stream.ConsumeWhitespace();
  if (stream.AtEnd()) {
    return true;
  }
  if (stream.Peek().type == CssTokenType::kSemicolon) {
    stream.Consume();
    return true;
  }
  ConsumeErroneousAtRule(stream);
  return false;
}

// The rules that may follow `rule` at the top level, where these come in order:
// @layer statements, @import, and @namespace. After one of the last two, an
// @layer statement is a rule like any other:
// https://drafts.csswg.org/css-cascade-5/#layer-empty
AllowedRules AllowedRulesAfter(AllowedRules allowed_rules,
                               const StyleRuleBase& rule,
                               bool& seen_import_or_namespace_rule) {
  if (StyleRuleImport::Is(rule)) {
    seen_import_or_namespace_rule = true;
  } else if (StyleRuleNamespace::Is(rule)) {
    seen_import_or_namespace_rule = true;
    allowed_rules.Remove(CssAtRuleId::kImport);
  } else if (!StyleRuleLayerStatement::Is(rule) ||
             seen_import_or_namespace_rule) {
    allowed_rules.Remove(CssAtRuleId::kImport);
    allowed_rules.Remove(CssAtRuleId::kNamespace);
  }
  return allowed_rules;
}

// The at-rules in a block of declarations.
AllowedRules AllowedRulesIn(CssDeclarationHolder holder) {
  switch (holder) {
    case CssDeclarationHolder::kStyle:
      return CssParserImpl::kNestedGroupRules;
    case CssDeclarationHolder::kPage:
      return CssParserImpl::kPageMarginRules;
    default:
      return AllowedRules();
  }
}

bool HoldsDescriptors(CssDeclarationHolder holder) {
  return holder == CssDeclarationHolder::kFontFace ||
         holder == CssDeclarationHolder::kProperty;
}

// The URL that is next, as a string or a url(), or nullopt, which may consume
// some of it. `modifiers` gets those of the url(), which are an error if it is
// null.
std::optional<std::u16string> ConsumeStringOrUrl(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssUrlRequestModifiers* modifiers) {
  if (stream.Peek().type == CssTokenType::kString ||
      stream.Peek().type == CssTokenType::kUrl) {
    return stream.ConsumeIncludingWhitespace().value;
  }
  if (stream.Peek().FunctionId() != CssValueId::kUrl) {
    return std::nullopt;
  }
  std::u16string url;
  {
    const CssTokenStream::BlockGuard guard(stream);
    stream.ConsumeWhitespace();
    if (stream.Peek().type != CssTokenType::kString) {
      return std::nullopt;
    }
    url = stream.ConsumeIncludingWhitespace().value;
    if (modifiers) {
      std::optional<CssUrlRequestModifiers> consumed =
          css_parsing_utils::ConsumeUrlRequestModifiers(stream,
                                                        context.features());
      if (!consumed) {
        return std::nullopt;
      }
      *modifiers = *std::move(consumed);
    }
    if (!stream.AtEnd()) {
      return std::nullopt;
    }
  }
  stream.ConsumeWhitespace();
  return url;
}

CssLayerName AnonymousLayerName() {
  return {std::u16string()};
}

// The longest <layer-name> that is next, or an empty one with nothing consumed.
CssLayerName ConsumeLayerName(CssTokenStream& stream) {
  CssLayerName name;
  while (stream.Peek().type == CssTokenType::kIdent) {
    name.push_back(stream.Consume().value);
    if (!AtDelimiter(stream.Peek(), '.')) {
      break;
    }
    const CssTokenStream::State state = stream.Save();
    stream.Consume();
    if (stream.Peek().type != CssTokenType::kIdent) {
      stream.Restore(state);
      break;
    }
  }
  if (!name.empty()) {
    stream.ConsumeWhitespace();
  }
  return name;
}

// The media queries up to the end of a prelude.
std::unique_ptr<const MediaQuerySet> ConsumeMediaQueries(
    CssTokenStream& stream,
    const CssParserContext& context) {
  const size_t start = stream.Offset();
  stream.SkipUntilPeekedTypeIs<CssTokenType::kLeftBrace,
                               CssTokenType::kSemicolon>();
  return ParseMediaQuerySet(
      stream.StringRangeAt(start, stream.LookAheadOffset() - start),
      MediaQueryFeatures::From(context.features()));
}

// WTF's IsSpaceOrNewline().
bool IsSpaceOrNewline(char16_t c) {
  return c <= 0x7F ? c == ' ' || (c >= '\t' && c <= '\r')
                   : u_charDirection(c) == U_WHITE_SPACE_NEUTRAL;
}

// String::SimplifyWhiteSpace(): each run of white space as one space, and none
// at the ends.
std::u16string SimplifyWhiteSpace(std::u16string_view text) {
  std::u16string result;
  for (const char16_t c : text) {
    if (!IsSpaceOrNewline(c)) {
      result += c;
    } else if (!result.empty() && result.back() != ' ') {
      result += u' ';
    }
  }
  if (result.ends_with(u' ')) {
    result.pop_back();
  }
  return result;
}

// https://drafts.csswg.org/css-page-3/#typedef-page-selector-list, of which
// Blink takes one selector with one pseudo-class.
std::optional<CssPageSelector> ConsumePageSelector(CssTokenStream& stream) {
  CssPageSelector selector;
  stream.ConsumeWhitespace();
  if (stream.Peek().type == CssTokenType::kIdent) {
    selector.page_type = stream.Consume().value;
  }
  if (stream.Peek().type == CssTokenType::kColon) {
    stream.Consume();
    if (AtIdent(stream.Peek(), "first")) {
      selector.pseudo_type = CssPseudoType::kFirstPage;
    } else if (AtIdent(stream.Peek(), "left")) {
      selector.pseudo_type = CssPseudoType::kLeftPage;
    } else if (AtIdent(stream.Peek(), "right")) {
      selector.pseudo_type = CssPseudoType::kRightPage;
    } else {
      return std::nullopt;
    }
    stream.Consume();
  }
  stream.ConsumeWhitespace();
  return selector;
}

// The range of a view timeline that is next, or kInvalid.
CssValueId ConsumeTimelineRangeName(
    CssTokenStream& stream,
    const bindings::RuntimeFeatureSet& features) {
  if (stream.Peek().Id() == CssValueId::kScroll &&
      !features.IsEnabled(
          bindings::RuntimeFeature::kScrollTimelineNamedRangeScroll)) {
    return CssValueId::kInvalid;
  }
  const scoped_refptr<const CssIdentifierValue> name =
      css_parsing_utils::ConsumeIdent<
          CssValueId::kContain, CssValueId::kCover, CssValueId::kEntry,
          CssValueId::kEntryCrossing, CssValueId::kExit,
          CssValueId::kExitCrossing, CssValueId::kScroll>(stream);
  return name ? name->value_id() : CssValueId::kInvalid;
}

// The selectors of a keyframe, or an empty list for an error. What follows them
// may be one too.
std::vector<CssKeyframeOffset> ConsumeKeyframeKeyList(
    CssTokenStream& stream,
    const bindings::RuntimeFeatureSet& features) {
  std::vector<CssKeyframeOffset> keys;
  do {
    stream.ConsumeWhitespace();
    CssKeyframeOffset key;
    if (ConsumeIfIdent(stream, "from")) {
      key.fraction = 0;
    } else if (ConsumeIfIdent(stream, "to")) {
      key.fraction = 1;
    } else {
      const bool has_range = stream.Peek().type == CssTokenType::kIdent;
      if (has_range) {
        key.range = ConsumeTimelineRangeName(stream, features);
        if (key.range == CssValueId::kInvalid) {
          return {};
        }
      }
      const CssToken& token = stream.Peek();
      if (token.type != CssTokenType::kPercentage ||
          (!has_range &&
           (token.numeric_value < 0 || token.numeric_value > 100))) {
        return {};
      }
      key.fraction = token.numeric_value / 100;
      stream.ConsumeIncludingWhitespace();
    }
    keys.push_back(key);
  } while (ConsumeCommaIncludingWhitespace(stream));
  return keys;
}

// Whether `initial_value`, or none if it is null, makes an @property rule of
// this name and syntax a valid one:
// https://drafts.css-houdini.org/css-properties-values-api-1/#initial-value-descriptor
bool IsInitialValueOf(const std::u16string& name,
                      const CssSyntaxDefinition& syntax,
                      const CssValue* initial_value,
                      const CssParserContext& context) {
  if (!initial_value) {
    return syntax.IsUniversal();
  }
  CssParserLocalContext local_context(CssPropertyName(name),
                                      CssPropertyId::kInvalid);
  const scoped_refptr<const CssValue> value =
      syntax.Parse(To<CssUnparsedDeclarationValue>(*initial_value)
                       .VariableData()
                       .OriginalText(),
                   context, local_context);
  return value && value->IsComputationallyIndependent();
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

CssParserImpl::CssParserImpl(scoped_refptr<const CssParserContext> context,
                             const CssNamespaces* namespaces)
    : context_(std::move(context)), namespaces_(namespaces) {
  CHECK(context_);
}

CssParserImpl::~CssParserImpl() = default;

const CssSelectorParserContext& CssParserImpl::SelectorContext() {
  if (!selector_context_) {
    selector_context_ = CssSelectorParserContext::From(*context_);
    selector_context_->namespaces = namespaces_;
  }
  return *selector_context_;
}

bool CssParserImpl::ConsumeRuleList(
    CssTokenStream& stream,
    AllowedRules allowed_rules,
    base::FunctionRef<void(scoped_refptr<const StyleRuleBase>)> callback) {
  const bool at_top_level = allowed_rules.Has(CssAtRuleId::kImport);
  bool seen_import_or_namespace_rule = false;
  std::optional<bool> first_rule_parsed;
  while (!stream.AtEnd()) {
    scoped_refptr<const StyleRuleBase> rule;
    switch (stream.Peek().type) {
      case CssTokenType::kWhitespace:
        stream.Consume();
        continue;
      case CssTokenType::kAtKeyword: {
        const CssAtRuleId id = CssAtRuleIdFromName(
            stream.ConsumeIncludingWhitespace().value, context_->features());
        rule = ConsumeAtRule(stream, id, allowed_rules, Nesting());
        break;
      }
      case CssTokenType::kCdo:
      case CssTokenType::kCdc:
        if (at_top_level) {
          stream.Consume();
          continue;
        }
        [[fallthrough]];
      default:
        rule = ConsumeQualifiedRule(stream, allowed_rules);
        break;
    }
    if (!first_rule_parsed) {
      first_rule_parsed = rule != nullptr;
    }
    if (rule) {
      allowed_rules = AllowedRulesAfter(allowed_rules, *rule,
                                        seen_import_or_namespace_rule);
      callback(std::move(rule));
    }
  }
  return first_rule_parsed.value_or(false);
}

// As Blink's CSSParserImpl::ParseRule().
scoped_refptr<const StyleRuleBase> CssParserImpl::ConsumeOnlyRule(
    CssTokenStream& stream,
    AllowedRules allowed_rules,
    const Nesting& nesting) {
  stream.ConsumeWhitespace();
  if (stream.AtEnd()) {
    return nullptr;
  }
  scoped_refptr<const StyleRuleBase> rule;
  if (stream.Peek().type == CssTokenType::kAtKeyword) {
    const CssAtRuleId id = CssAtRuleIdFromName(
        stream.ConsumeIncludingWhitespace().value, context_->features());
    rule = ConsumeAtRule(stream, id, allowed_rules, nesting);
  } else if (allowed_rules.Has(CssQualifiedRuleType::kStyle)) {
    bool invalid_rule_error_ignored = false;
    rule = ConsumeStyleRule(stream, nesting, /*nested=*/false,
                            invalid_rule_error_ignored);
  } else if (allowed_rules.Has(CssQualifiedRuleType::kKeyframe)) {
    rule = ConsumeKeyframeRule(stream);
  }
  stream.ConsumeWhitespace();
  return stream.AtEnd() ? rule : nullptr;
}

scoped_refptr<const StyleRuleBase> CssParserImpl::ConsumeOnlyNestedDeclarations(
    CssTokenStream& stream,
    const Nesting& nesting) {
  StyleRuleList rules;
  ConsumeBlockContents(stream, CssDeclarationHolder::kStyle, nesting,
                       /*wraps_leading_declarations=*/true, &rules);
  return rules.size() == 1 ? std::move(rules.front()) : nullptr;
}

std::vector<CssKeyframeOffset> CssParserImpl::ConsumeOnlyKeyframeKeyList(
    CssTokenStream& stream) {
  std::vector<CssKeyframeOffset> keys =
      ConsumeKeyframeKeyList(stream, context_->features());
  if (!stream.AtEnd()) {
    keys.clear();
  }
  return keys;
}

// static
std::optional<CssPageSelector> CssParserImpl::ConsumeOnlyPageSelector(
    CssTokenStream& stream) {
  std::optional<CssPageSelector> selector = ConsumePageSelector(stream);
  return stream.AtEnd() ? selector : std::nullopt;
}

void CssParserImpl::ConsumeDeclarationList(CssTokenStream& stream,
                                           CssDeclarationHolder holder) {
  ConsumeBlockContents(stream, holder, Nesting(),
                       /*wraps_leading_declarations=*/false,
                       /*child_rules=*/nullptr);
}

void CssParserImpl::ConsumeBlockContents(CssTokenStream& stream,
                                         CssDeclarationHolder holder,
                                         const Nesting& nesting,
                                         bool wraps_leading_declarations,
                                         StyleRuleList* child_rules) {
  CHECK(parsed_properties_.empty());
  // The first declaration of those that go in a rule of their own, if any do.
  std::optional<size_t> nested_declarations_start;
  if (wraps_leading_declarations) {
    nested_declarations_start = 0;
  }
  const auto emit_nested_declarations = [&] {
    // @page moves the declarations after a rule to the others instead.
    if (nested_declarations_start && holder != CssDeclarationHolder::kPage) {
      EmitNestedDeclarations(*nested_declarations_start, nesting, *child_rules);
    }
  };
  const auto add_child_rule = [&](scoped_refptr<const StyleRuleBase> rule) {
    if (child_rules) {
      emit_nested_declarations();
      nested_declarations_start = parsed_properties_.size();
      child_rules->push_back(std::move(rule));
    }
  };

  while (!stream.AtEnd()) {
    switch (stream.Peek().type) {
      case CssTokenType::kWhitespace:
      case CssTokenType::kSemicolon:
        stream.Consume();
        break;
      case CssTokenType::kAtKeyword: {
        const CssAtRuleId id = CssAtRuleIdFromName(
            stream.ConsumeIncludingWhitespace().value, context_->features());
        bool invalid_rule_error_ignored = false;
        if (scoped_refptr<const StyleRuleBase> rule = ConsumeNestedRule(
                stream, id, holder, nesting, invalid_rule_error_ignored)) {
          add_child_rule(std::move(rule));
        }
        break;
      }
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
        // What ends at a semicolon is no rule either.
        if (stream.Peek().type == CssTokenType::kSemicolon) {
          stream.Consume();
          break;
        }
        // It may be a rule, such as `a:hover {}`. A declaration that failed may
        // also have left the stream in a block of its value.
        stream.Restore(state);
        [[fallthrough]];
      }
      default: {
        // No selector starts with a function.
        if (nesting.type != CssNestingType::kNone &&
            stream.Peek().type != CssTokenType::kFunction) {
          bool invalid_rule_error = false;
          if (scoped_refptr<const StyleRuleBase> rule =
                  ConsumeNestedRule(stream, /*id=*/std::nullopt, holder,
                                    nesting, invalid_rule_error)) {
            add_child_rule(std::move(rule));
            break;
          }
          if (invalid_rule_error) {
            break;
          }
        }
        stream.SkipUntilPeekedTypeIs<CssTokenType::kSemicolon>();
        if (!stream.AtEnd()) {
          stream.Consume();  // The semicolon.
        }
        break;
      }
    }
  }

  if (child_rules) {
    emit_nested_declarations();
  }
}

StyleRuleList CssParserImpl::ConsumeGroupRuleContents(CssTokenStream& stream,
                                                      const Nesting& nesting) {
  StyleRuleList rules;
  if (nesting.type == CssNestingType::kNesting) {
    ConsumeBlockContents(stream, CssDeclarationHolder::kStyle, nesting,
                         /*wraps_leading_declarations=*/true, &rules);
  } else {
    ConsumeRuleList(stream, kRegularRules,
                    [&rules](scoped_refptr<const StyleRuleBase> rule) {
                      rules.push_back(std::move(rule));
                    });
  }
  return rules;
}

void CssParserImpl::EmitNestedDeclarations(size_t start,
                                           const Nesting& nesting,
                                           StyleRuleList& child_rules) {
  if (start >= parsed_properties_.size()) {
    return;
  }
  CHECK(nesting.parent);
  std::vector<CssPropertyValue> before = std::exchange(parsed_properties_, {});
  parsed_properties_.assign(std::make_move_iterator(before.begin() + start),
                            std::make_move_iterator(before.end()));
  before.erase(before.begin() + start, before.end());
  child_rules.push_back(base::MakeRefCounted<StyleRuleNestedDeclarations>(
      nesting.type,
      base::MakeRefCounted<StyleRule>(nesting.parent, TakePropertyValueSet())));
  parsed_properties_ = std::move(before);
}

scoped_refptr<const StyleRuleBase> CssParserImpl::ConsumeNestedRule(
    CssTokenStream& stream,
    std::optional<CssAtRuleId> id,
    CssDeclarationHolder holder,
    const Nesting& nesting,
    bool& invalid_rule_error) {
  std::vector<CssPropertyValue> outer_properties =
      std::exchange(parsed_properties_, {});
  scoped_refptr<const StyleRuleBase> rule =
      id ? ConsumeAtRule(stream, *id, AllowedRulesIn(holder), nesting)
         : ConsumeStyleRule(stream, nesting, /*nested=*/true,
                            invalid_rule_error);
  parsed_properties_ = std::move(outer_properties);
  return rule;
}

scoped_refptr<const StyleRuleBase> CssParserImpl::ConsumeQualifiedRule(
    CssTokenStream& stream,
    AllowedRules allowed_rules) {
  if (allowed_rules.Has(CssQualifiedRuleType::kStyle)) {
    bool invalid_rule_error_ignored = false;
    return ConsumeStyleRule(stream, Nesting(), /*nested=*/false,
                            invalid_rule_error_ignored);
  }
  CHECK(allowed_rules.Has(CssQualifiedRuleType::kKeyframe));
  return ConsumeKeyframeRule(stream);
}

scoped_refptr<const StyleRuleBase> CssParserImpl::ConsumeStyleRule(
    CssTokenStream& stream,
    const Nesting& nesting,
    bool nested,
    bool& invalid_rule_error) {
  // A style rule that looks like the declaration of a custom property is none:
  // https://drafts.csswg.org/css-syntax/#consume-qualified-rule
  const bool is_custom_property =
      CssVariableParser::StartsCustomPropertyDeclaration(stream);
  scoped_refptr<const CssSelectorList> selectors =
      ConsumeCssSelectorList(stream, SelectorContext(), nesting.type,
                             nesting.parent, /*semicolon_aborts=*/nested);
  if (!selectors) {
    if (nested) {
      stream.SkipUntilPeekedTypeIs<CssTokenType::kLeftBrace,
                                   CssTokenType::kSemicolon>();
    } else {
      stream.SkipUntilPeekedTypeIs<CssTokenType::kLeftBrace>();
    }
  }
  if (stream.Peek().type != CssTokenType::kLeftBrace ||
      (is_custom_property && nested)) {
    // The caller consumes what is left of it.
    return nullptr;
  }
  const CssTokenStream::BlockGuard guard(stream);
  if (is_custom_property) {
    return nullptr;
  }
  if (!selectors) {
    invalid_rule_error = true;
    return nullptr;
  }
  StyleRuleList child_rules;
  ConsumeBlockContents(stream, CssDeclarationHolder::kStyle,
                       {CssNestingType::kNesting, selectors},
                       /*wraps_leading_declarations=*/false, &child_rules);
  return base::MakeRefCounted<StyleRule>(
      std::move(selectors), TakePropertyValueSet(), std::move(child_rules));
}

scoped_refptr<const StyleRuleBase> CssParserImpl::ConsumeKeyframeRule(
    CssTokenStream& stream) {
  std::vector<CssKeyframeOffset> keys =
      ConsumeKeyframeKeyList(stream, context_->features());
  stream.ConsumeWhitespace();
  if (stream.Peek().type != CssTokenType::kLeftBrace) {
    keys.clear();
    stream.SkipUntilPeekedTypeIs<CssTokenType::kLeftBrace>();
  }
  if (stream.AtEnd()) {
    return nullptr;
  }
  const CssTokenStream::BlockGuard guard(stream);
  if (keys.empty()) {
    return nullptr;
  }
  ConsumeDeclarationList(stream, CssDeclarationHolder::kKeyframe);
  return base::MakeRefCounted<StyleRuleKeyframe>(
      std::move(keys),
      TakePropertyValueSet(CssParserMode::kCssKeyframeRuleMode));
}

scoped_refptr<const StyleRuleBase> CssParserImpl::ConsumeAtRule(
    CssTokenStream& stream,
    CssAtRuleId id,
    AllowedRules allowed_rules,
    const Nesting& nesting) {
  if (!allowed_rules.Has(id)) {
    ConsumeErroneousAtRule(stream);
    return nullptr;
  }
  switch (id) {
    case CssAtRuleId::kImport:
      return ConsumeImportRule(stream);
    case CssAtRuleId::kNamespace:
      return ConsumeNamespaceRule(stream);
    case CssAtRuleId::kMedia:
      return ConsumeMediaRule(stream, nesting);
    case CssAtRuleId::kSupports:
      return ConsumeSupportsRule(stream, nesting);
    case CssAtRuleId::kStartingStyle:
      return ConsumeStartingStyleRule(stream, nesting);
    case CssAtRuleId::kLayer:
      return ConsumeLayerRule(stream, nesting);
    case CssAtRuleId::kFontFace:
      return ConsumeFontFaceRule(stream);
    case CssAtRuleId::kKeyframes:
      return ConsumeKeyframesRule(stream, /*is_vendor_prefixed=*/false);
    case CssAtRuleId::kWebkitKeyframes:
      return ConsumeKeyframesRule(stream, /*is_vendor_prefixed=*/true);
    case CssAtRuleId::kPage:
      return ConsumePageRule(stream);
    case CssAtRuleId::kProperty:
      return ConsumePropertyRule(stream);
    case CssAtRuleId::kTopLeftCorner:
    case CssAtRuleId::kTopLeft:
    case CssAtRuleId::kTopCenter:
    case CssAtRuleId::kTopRight:
    case CssAtRuleId::kTopRightCorner:
    case CssAtRuleId::kBottomLeftCorner:
    case CssAtRuleId::kBottomLeft:
    case CssAtRuleId::kBottomCenter:
    case CssAtRuleId::kBottomRight:
    case CssAtRuleId::kBottomRightCorner:
    case CssAtRuleId::kLeftTop:
    case CssAtRuleId::kLeftMiddle:
    case CssAtRuleId::kLeftBottom:
    case CssAtRuleId::kRightTop:
    case CssAtRuleId::kRightMiddle:
    case CssAtRuleId::kRightBottom:
      return ConsumePageMarginRule(stream, id);
    case CssAtRuleId::kContainer:
    case CssAtRuleId::kCounterStyle:
    case CssAtRuleId::kFontFeatureValues:
    case CssAtRuleId::kFontPaletteValues:
    case CssAtRuleId::kFunction:
    case CssAtRuleId::kPositionTry:
    case CssAtRuleId::kScope:
    case CssAtRuleId::kViewTransition:
      return ConsumeUnparsedRule(stream, id, nesting);
    default:
      // @charset, which is never a rule here as the decoder of the sheet takes
      // it, and the at-rules that Chrome's stable features leave out.
      ConsumeErroneousAtRule(stream);
      return nullptr;
  }
}

scoped_refptr<const StyleRuleBase> CssParserImpl::ConsumeImportRule(
    CssTokenStream& stream) {
  StyleRuleImport::Prelude prelude;
  std::optional<std::u16string> href =
      ConsumeStringOrUrl(stream, *context_, &prelude.modifiers);
  if (!href) {
    ConsumeErroneousAtRule(stream);
    return nullptr;
  }
  prelude.href = *std::move(href);

  if (AtIdent(stream.Peek(), "layer")) {
    stream.ConsumeIncludingWhitespace();
    prelude.layer = AnonymousLayerName();
  } else if (stream.Peek().FunctionId() == CssValueId::kLayer) {
    // A layer() that is no layer's name is a media query that matches nothing.
    CssTokenStream::RestoringBlockGuard guard(stream);
    stream.ConsumeWhitespace();
    CssLayerName name = ConsumeLayerName(stream);
    if (!name.empty() && guard.Release()) {
      prelude.layer = std::move(name);
    }
  }
  stream.ConsumeWhitespace();

  if (context_->features().IsEnabled(
          bindings::RuntimeFeature::kCSSSupportsForImportRules) &&
      stream.Peek().FunctionId() == CssValueId::kSupports) {
    CssSupportsParser::Result result = CssSupportsParser::Result::kSupported;
    {
      const CssTokenStream::BlockGuard guard(stream);
      stream.ConsumeWhitespace();
      const size_t start = stream.Offset();
      stream.EnsureLookAhead();
      const CssTokenStream::State state = stream.Save();
      if (stream.Peek().type != CssTokenType::kIdent ||
          !ConsumeSupportsDeclaration(stream)) {
        stream.Restore(state);
        if (!ConsumeDeclarationOfUnparsedProperty(stream)) {
          stream.Restore(state);
          result = CssSupportsParser::ConsumeSupportsCondition(stream, *this);
        }
      }
      prelude.supports_text =
          stream.StringRangeAt(start, stream.Offset() - start);
    }
    if (result == CssSupportsParser::Result::kParseFailure) {
      ConsumeErroneousAtRule(stream);
      return nullptr;
    }
    prelude.is_supported = result == CssSupportsParser::Result::kSupported;
  }
  stream.ConsumeWhitespace();

  prelude.media_queries = ConsumeMediaQueries(stream, *context_);
  if (!ConsumeEndOfPreludeWithoutBlock(stream)) {
    return nullptr;
  }
  return base::MakeRefCounted<StyleRuleImport>(std::move(prelude));
}

scoped_refptr<const StyleRuleBase> CssParserImpl::ConsumeNamespaceRule(
    CssTokenStream& stream) {
  std::optional<std::u16string> prefix;
  if (stream.Peek().type == CssTokenType::kIdent) {
    prefix = stream.ConsumeIncludingWhitespace().value;
  }
  std::optional<std::u16string> uri =
      ConsumeStringOrUrl(stream, *context_, /*modifiers=*/nullptr);
  if (!uri) {
    ConsumeErroneousAtRule(stream);
    return nullptr;
  }
  if (!ConsumeEndOfPreludeWithoutBlock(stream)) {
    return nullptr;
  }
  return base::MakeRefCounted<StyleRuleNamespace>(std::move(prefix),
                                                  *std::move(uri));
}

scoped_refptr<const StyleRuleBase> CssParserImpl::ConsumeMediaRule(
    CssTokenStream& stream,
    const Nesting& nesting) {
  std::unique_ptr<const MediaQuerySet> media_queries =
      ConsumeMediaQueries(stream, *context_);
  if (!ConsumeEndOfPreludeWithBlock(stream)) {
    return nullptr;
  }
  const CssTokenStream::BlockGuard guard(stream);
  return base::MakeRefCounted<StyleRuleMedia>(
      std::move(media_queries), ConsumeGroupRuleContents(stream, nesting));
}

scoped_refptr<const StyleRuleBase> CssParserImpl::ConsumeSupportsRule(
    CssTokenStream& stream,
    const Nesting& nesting) {
  stream.EnsureLookAhead();
  const size_t start = stream.LookAheadOffset();
  const CssSupportsParser::Result result =
      CssSupportsParser::ConsumeSupportsCondition(stream, *this);
  if (result == CssSupportsParser::Result::kParseFailure) {
    ConsumeErroneousAtRule(stream);
    return nullptr;
  }
  stream.EnsureLookAhead();
  const std::u16string_view condition =
      stream.StringRangeAt(start, stream.LookAheadOffset() - start);
  if (!ConsumeEndOfPreludeWithBlock(stream)) {
    return nullptr;
  }
  const CssTokenStream::BlockGuard guard(stream);
  return base::MakeRefCounted<StyleRuleSupports>(
      SimplifyWhiteSpace(condition),
      result == CssSupportsParser::Result::kSupported,
      ConsumeGroupRuleContents(stream, nesting));
}

scoped_refptr<const StyleRuleBase> CssParserImpl::ConsumeStartingStyleRule(
    CssTokenStream& stream,
    const Nesting& nesting) {
  if (!ConsumeEndOfPreludeWithBlock(stream)) {
    return nullptr;
  }
  const CssTokenStream::BlockGuard guard(stream);
  return base::MakeRefCounted<StyleRuleStartingStyle>(
      ConsumeGroupRuleContents(stream, nesting));
}

scoped_refptr<const StyleRuleBase> CssParserImpl::ConsumeLayerRule(
    CssTokenStream& stream,
    const Nesting& nesting) {
  std::vector<CssLayerName> names;
  while (!stream.AtEnd() && stream.Peek().type != CssTokenType::kLeftBrace &&
         stream.Peek().type != CssTokenType::kSemicolon) {
    if (!names.empty() && !ConsumeCommaIncludingWhitespace(stream)) {
      ConsumeErroneousAtRule(stream);
      return nullptr;
    }
    CssLayerName name = ConsumeLayerName(stream);
    if (name.empty()) {
      ConsumeErroneousAtRule(stream);
      return nullptr;
    }
    names.push_back(std::move(name));
  }

  if (stream.AtEnd() || stream.Peek().type == CssTokenType::kSemicolon) {
    // The statement is no group rule, so it does not nest:
    // https://drafts.csswg.org/css-nesting-1/#nested-group-rules
    if (names.empty() || nesting.type == CssNestingType::kNesting) {
      ConsumeErroneousAtRule(stream);
      return nullptr;
    }
    return ConsumeEndOfPreludeWithoutBlock(stream)
               ? base::MakeRefCounted<StyleRuleLayerStatement>(std::move(names))
               : nullptr;
  }

  if (names.size() > 1) {
    ConsumeErroneousAtRule(stream);
    return nullptr;
  }
  if (!ConsumeEndOfPreludeWithBlock(stream)) {
    return nullptr;
  }
  const CssTokenStream::BlockGuard guard(stream);
  return base::MakeRefCounted<StyleRuleLayerBlock>(
      names.empty() ? AnonymousLayerName() : std::move(names.front()),
      ConsumeGroupRuleContents(stream, nesting));
}

scoped_refptr<const StyleRuleBase> CssParserImpl::ConsumeFontFaceRule(
    CssTokenStream& stream) {
  if (!ConsumeEndOfPreludeWithBlock(stream)) {
    return nullptr;
  }
  const CssTokenStream::BlockGuard guard(stream);
  ConsumeDeclarationList(stream, CssDeclarationHolder::kFontFace);
  return base::MakeRefCounted<StyleRuleFontFace>(
      TakePropertyValueSet(CssParserMode::kCssFontFaceRuleMode));
}

scoped_refptr<const StyleRuleBase> CssParserImpl::ConsumeKeyframesRule(
    CssTokenStream& stream,
    bool is_vendor_prefixed) {
  const CssToken name = stream.Peek();
  const bool is_name =
      name.type == CssTokenType::kIdent
          ? css_parsing_utils::IsValidIdentAnimationName(name.value,
                                                         context_->features())
          : name.type == CssTokenType::kString && !name.value.empty();
  if (!is_name) {
    ConsumeErroneousAtRule(stream);
    return nullptr;
  }
  stream.ConsumeIncludingWhitespace();
  if (!ConsumeEndOfPreludeWithBlock(stream)) {
    return nullptr;
  }
  const CssTokenStream::BlockGuard guard(stream);
  std::vector<scoped_refptr<const StyleRuleKeyframe>> keyframes;
  ConsumeRuleList(stream, kKeyframeRules,
                  [&keyframes](scoped_refptr<const StyleRuleBase> rule) {
                    keyframes.push_back(base::WrapRefCounted(
                        DynamicTo<StyleRuleKeyframe>(rule)));
                  });
  return base::MakeRefCounted<StyleRuleKeyframes>(
      name.value, is_vendor_prefixed, std::move(keyframes));
}

scoped_refptr<const StyleRuleBase> CssParserImpl::ConsumePageRule(
    CssTokenStream& stream) {
  std::optional<CssPageSelector> selector = ConsumePageSelector(stream);
  if (!selector) {
    ConsumeErroneousAtRule(stream);
    return nullptr;
  }
  if (!ConsumeEndOfPreludeWithBlock(stream)) {
    return nullptr;
  }
  const CssTokenStream::BlockGuard guard(stream);
  StyleRuleList margin_rules;
  ConsumeBlockContents(stream, CssDeclarationHolder::kPage, Nesting(),
                       /*wraps_leading_declarations=*/false, &margin_rules);
  return base::MakeRefCounted<StyleRulePage>(
      *std::move(selector), TakePropertyValueSet(), std::move(margin_rules));
}

scoped_refptr<const StyleRuleBase> CssParserImpl::ConsumePageMarginRule(
    CssTokenStream& stream,
    CssAtRuleId id) {
  if (!ConsumeEndOfPreludeWithBlock(stream)) {
    return nullptr;
  }
  const CssTokenStream::BlockGuard guard(stream);
  ConsumeDeclarationList(stream, CssDeclarationHolder::kPageMargin);
  return base::MakeRefCounted<StyleRulePageMargin>(id, TakePropertyValueSet());
}

scoped_refptr<const StyleRuleBase> CssParserImpl::ConsumePropertyRule(
    CssTokenStream& stream) {
  if (!CssVariableParser::IsValidVariableName(stream.Peek())) {
    ConsumeErroneousAtRule(stream);
    return nullptr;
  }
  std::u16string name = stream.ConsumeIncludingWhitespace().value;
  if (!ConsumeEndOfPreludeWithBlock(stream)) {
    return nullptr;
  }
  const CssTokenStream::BlockGuard guard(stream);
  ConsumeDeclarationList(stream, CssDeclarationHolder::kProperty);
  scoped_refptr<const CssPropertyValueSet> descriptors =
      TakePropertyValueSet(CssParserMode::kCssPropertyRuleMode);

  const CssValue* const syntax_value =
      descriptors->GetPropertyCssValue(CssPropertyName(CssPropertyId::kSyntax));
  const CssValue* const inherits = descriptors->GetPropertyCssValue(
      CssPropertyName(CssPropertyId::kInherits));
  if (!syntax_value || !inherits) {
    return nullptr;
  }
  std::optional<CssSyntaxDefinition> syntax = CssSyntaxDefinition::FromString(
      To<CssStringValue>(*syntax_value).Value(), context_->features());
  CHECK(syntax);
  const CssValue* const initial_value = descriptors->GetPropertyCssValue(
      CssPropertyName(CssPropertyId::kInitialValue));
  if (!IsInitialValueOf(name, *syntax, initial_value, *context_)) {
    return nullptr;
  }
  return base::MakeRefCounted<StyleRuleProperty>(
      std::move(name), std::move(descriptors), *std::move(syntax),
      To<CssIdentifierValue>(*inherits).value_id() == CssValueId::kTrue);
}

scoped_refptr<const StyleRuleBase> CssParserImpl::ConsumeUnparsedRule(
    CssTokenStream& stream,
    CssAtRuleId id,
    const Nesting& nesting) {
  if (!ConsumeUnparsedAtRulePrelude(id, stream, *context_, SelectorContext(),
                                    nesting.type, nesting.parent)) {
    ConsumeErroneousAtRule(stream);
    return nullptr;
  }
  if (!ConsumeEndOfPreludeWithBlock(stream)) {
    return nullptr;
  }
  const CssTokenStream::BlockGuard guard(stream);
  return base::MakeRefCounted<StyleRuleUnparsed>(id);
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

  if (HoldsDescriptors(holder)) {
    const CssPropertyId descriptor = CssDescriptorIdFromName(name.value);
    stream.ConsumeWhitespace();
    scoped_refptr<const CssValue> value =
        holder == CssDeclarationHolder::kFontFace
            ? ParseFontFaceDescriptor(descriptor, stream, *context_)
            : ParsePropertyDescriptor(descriptor, stream, *context_);
    if (!value) {
      return false;
    }
    parsed_properties_.emplace_back(CssPropertyName(descriptor),
                                    std::move(value), /*important=*/false);
    return true;
  }

  const size_t properties_count = parsed_properties_.size();
  const CssPropertyId unresolved_property = UnresolvedCssPropertyId(
      name.value, context_->features(), context_->mode());
  stream.ConsumeWhitespace();
  if (unresolved_property == CssPropertyId::kVariable) {
    if (holder != CssDeclarationHolder::kStyle &&
        holder != CssDeclarationHolder::kKeyframe) {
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
          holder != CssDeclarationHolder::kKeyframe &&
          holder != CssDeclarationHolder::kPositionTry,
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

bool CssParserImpl::ConsumeDeclarationOfUnparsedProperty(
    CssTokenStream& stream) const {
  if (stream.Peek().type != CssTokenType::kIdent) {
    return false;
  }
  const CssPropertyId property =
      UnresolvedCssPropertyId(stream.ConsumeIncludingWhitespace().value,
                              context_->features(), context_->mode());
  if (property == CssPropertyId::kInvalid ||
      !IsPropertyUnparsed(ResolveCssPropertyId(property)) ||
      stream.Peek().type != CssTokenType::kColon) {
    return false;
  }
  stream.ConsumeIncludingWhitespace();
  bool important_ignored = false;
  const scoped_refptr<const CssVariableData> value =
      CssVariableParser::ConsumeUnparsedDeclaration(
          stream,
          {.allow_important_annotation = true, .restricted_value = true},
          important_ignored, *context_);
  return value && !value->OriginalText().empty() && stream.AtEnd();
}

scoped_refptr<const CssPropertyValueSet> CssParserImpl::TakePropertyValueSet(
    CssParserMode mode) {
  std::vector<CssPropertyValue> properties =
      std::exchange(parsed_properties_, {});
  // Blink takes two declarations of two properties as they come, so that an
  // important one stays first, where three would move it to the end.
  const bool as_they_come =
      mode != CssParserMode::kHtmlQuirksMode &&
      (properties.size() < 2 ||
       (properties.size() == 2 &&
        properties[0].PropertyId() != properties[1].PropertyId()));
  if (!as_they_come) {
    properties = FilterProperties(std::move(properties));
  }
  return base::MakeRefCounted<CssPropertyValueSet>(std::move(properties), mode);
}

std::vector<CssPropertyValue> CssParserImpl::TakeFilteredProperties() {
  return FilterProperties(std::exchange(parsed_properties_, {}));
}

CssDeclarationHolder CssDeclarationHolderForMode(CssParserMode mode) {
  switch (mode) {
    case CssParserMode::kCssKeyframeRuleMode:
      return CssDeclarationHolder::kKeyframe;
    case CssParserMode::kCssPositionTryRuleMode:
      return CssDeclarationHolder::kPositionTry;
    case CssParserMode::kCssFontFaceRuleMode:
      return CssDeclarationHolder::kFontFace;
    case CssParserMode::kCssPropertyRuleMode:
      return CssDeclarationHolder::kProperty;
    default:
      return CssDeclarationHolder::kStyle;
  }
}

}  // namespace mitto
