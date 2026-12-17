// Copyright 2021 The Chromium Authors
// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/css/container_query_parser.h"

#include <algorithm>
#include <array>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "base/memory/raw_ref.h"
#include "base/memory/scoped_refptr.h"
#include "mitto/css/conditional_parser.h"
#include "mitto/css/css_custom_ident_value.h"
#include "mitto/css/css_parser_local_context.h"
#include "mitto/css/css_parsing_utils.h"
#include "mitto/css/css_token.h"
#include "mitto/css/css_value_id.h"
#include "mitto/css/css_variable_parser.h"
#include "mitto/css/media_query_parser.h"

namespace mitto {

namespace {

// What the features of a container query have in common, as opposed to the
// media features.
class ContainerFeatureSet : public MediaFeatureSet {
 public:
  bool IsAllowedWithoutValue(std::u16string_view feature) const override {
    return true;
  }
  bool IsCaseSensitive(std::u16string_view feature) const override {
    return false;
  }
  bool IsRangeTypeFeature(std::u16string_view feature) const override {
    return false;
  }
  bool SupportsStyleRange() const override { return false; }
  bool SupportsElementDependent() const override { return true; }

 protected:
  ~ContainerFeatureSet() = default;
};

// https://drafts.csswg.org/css-conditional-5/#size-container
class SizeFeatureSet final : public ContainerFeatureSet {
 public:
  bool IsAllowed(std::u16string_view feature) const override {
    constexpr auto kWithMinOrMax = std::to_array<std::u16string_view>(
        {u"min-width", u"max-width", u"min-height", u"max-height",
         u"min-inline-size", u"max-inline-size", u"min-block-size",
         u"max-block-size", u"min-aspect-ratio", u"max-aspect-ratio"});
    return IsRangeTypeFeature(feature) ||
           std::ranges::contains(kWithMinOrMax, feature);
  }
  bool IsAllowedWithoutValue(std::u16string_view feature) const override {
    return IsRangeTypeFeature(feature);
  }
  // `orientation` is in a range for Blink too, as in (landscape = orientation).
  bool IsRangeTypeFeature(std::u16string_view feature) const override {
    constexpr auto kFeatures = std::to_array<std::u16string_view>(
        {u"width", u"height", u"inline-size", u"block-size", u"aspect-ratio",
         u"orientation"});
    return std::ranges::contains(kFeatures, feature);
  }
};

// https://drafts.csswg.org/css-conditional-5/#scroll-state-container
class StateFeatureSet final : public ContainerFeatureSet {
 public:
  explicit StateFeatureSet(bool has_scrolled) : has_scrolled_(has_scrolled) {}

  bool IsAllowed(std::u16string_view feature) const override {
    return feature == u"stuck" || feature == u"snapped" ||
           feature == u"scrollable" ||
           (has_scrolled_ && feature == u"scrolled");
  }

 private:
  const bool has_scrolled_;
};

// https://drafts.csswg.org/css-anchor-position-2/#anchored-container-queries
class AnchoredFeatureSet final : public ContainerFeatureSet {
 public:
  bool IsAllowed(std::u16string_view feature) const override {
    return feature == u"fallback";
  }
};

// Blink queries only custom properties, as Chrome 157 does.
class StyleFeatureSet final : public ContainerFeatureSet {
 public:
  bool IsAllowed(std::u16string_view feature) const override {
    return CssVariableParser::IsValidVariableName(feature);
  }
  bool IsCaseSensitive(std::u16string_view feature) const override {
    return true;
  }
  bool SupportsStyleRange() const override { return true; }
};

// The conditions inside a function, such as the one in
// style((--a: 1) and (--b: 2)), whose parentheses test `feature_set`.
class FeatureConditionParser final : public ConditionalParser {
 public:
  FeatureConditionParser(const MediaFeatureSet& feature_set,
                         const MediaQueryFeatures& features)
      : feature_set_(feature_set), features_(features) {}

 private:
  std::unique_ptr<ConditionalExpNode> ConsumeLeaf(
      CssTokenStream& stream) override {
    return ConsumeMediaFeature(stream, *feature_set_, *features_);
  }
  std::unique_ptr<ConditionalExpNode> ConsumeFunction(
      CssTokenStream& stream) override {
    return nullptr;
  }

  const raw_ref<const MediaFeatureSet> feature_set_;
  const raw_ref<const MediaQueryFeatures> features_;
};

// What a function of a query holds: one feature without parentheses, or a
// condition of them.
std::unique_ptr<ConditionalExpNode> ConsumeFeatureQuery(
    CssTokenStream& stream,
    const MediaFeatureSet& feature_set,
    const MediaQueryFeatures& features) {
  stream.EnsureLookAhead();
  const CssTokenStream::State state = stream.Save();
  if (std::unique_ptr<ConditionalExpNode> feature =
          ConsumeMediaFeature(stream, feature_set, features)) {
    return feature;
  }
  stream.Restore(state);
  return FeatureConditionParser(feature_set, features).ConsumeCondition(stream);
}

// https://drafts.csswg.org/css-conditional-5/#typedef-container-condition
class ContainerConditionParser final : public ConditionalParser {
 public:
  explicit ContainerConditionParser(const CssParserContext& context)
      : features_(MediaQueryFeatures::From(context.features())) {}

 private:
  // ( <size-feature> )
  std::unique_ptr<ConditionalExpNode> ConsumeLeaf(
      CssTokenStream& stream) override {
    stream.ConsumeWhitespace();
    std::unique_ptr<ConditionalExpNode> feature =
        ConsumeMediaFeature(stream, SizeFeatureSet(), features_);
    return feature && stream.AtEnd() ? std::move(feature) : nullptr;
  }

  // style( <style-query> ) | scroll-state( <scroll-state-query> )
  // | anchored( <anchored-query> )
  std::unique_ptr<ConditionalExpNode> ConsumeFunction(
      CssTokenStream& stream) override {
    switch (stream.Peek().FunctionId()) {
      case CssValueId::kStyle:
        return ConsumeFeatureFunction(stream, StyleFeatureSet(), u"style");
      case CssValueId::kScrollState:
        return ConsumeFeatureFunction(
            stream, StateFeatureSet(features_.scrolled_container_queries),
            u"scroll-state");
      case CssValueId::kAnchored:
        return ConsumeFeatureFunction(stream, AnchoredFeatureSet(),
                                      u"anchored");
      default:
        return nullptr;
    }
  }

  std::unique_ptr<ConditionalExpNode> ConsumeFeatureFunction(
      CssTokenStream& stream,
      const MediaFeatureSet& feature_set,
      std::u16string name) const {
    CssTokenStream::RestoringBlockGuard guard(stream);
    stream.ConsumeWhitespace();
    std::unique_ptr<ConditionalExpNode> query =
        ConsumeFeatureQuery(stream, feature_set, features_);
    // Blink takes the query even if more follows it in the block, and then
    // leaves the stream in front of the function, which ends the whole prelude:
    // Chrome 157 drops `@container style((--a) b) {}`.
    if (query) {
      guard.Release();
    }
    return ConditionalExpNode::Function(std::move(query), std::move(name));
  }

  const MediaQueryFeatures features_;
};

// A container's name, which no word of a condition is.
std::u16string ConsumeContainerName(CssTokenStream& stream,
                                    const CssParserContext& context) {
  const CssToken& token = stream.Peek();
  if (token.type != CssTokenType::kIdent || token.Id() == CssValueId::kNone ||
      css_parsing_utils::AtIdent(token, "not") ||
      css_parsing_utils::AtIdent(token, "and") ||
      css_parsing_utils::AtIdent(token, "or")) {
    return std::u16string();
  }
  CssParserLocalContext local_context =
      CssParserLocalContext::WithoutProperty();
  const scoped_refptr<const CssCustomIdentValue> name =
      css_parsing_utils::ConsumeCustomIdent(stream, context, local_context);
  return name ? name->Value() : std::u16string();
}

std::unique_ptr<ContainerQuery> ConsumeContainerQuery(
    CssTokenStream& stream,
    const CssParserContext& context) {
  std::u16string name = ConsumeContainerName(stream, context);
  stream.ConsumeWhitespace();
  std::unique_ptr<ConditionalExpNode> condition =
      ContainerConditionParser(context).ConsumeCondition(stream);
  return condition || !name.empty() ? std::make_unique<ContainerQuery>(
                                          std::move(name), std::move(condition))
                                    : nullptr;
}

}  // namespace

scoped_refptr<const ContainerQuerySet> ConsumeContainerQuerySet(
    CssTokenStream& stream,
    const CssParserContext& context) {
  std::vector<std::unique_ptr<ContainerQuery>> queries;
  do {
    std::unique_ptr<ContainerQuery> query =
        ConsumeContainerQuery(stream, context);
    if (!query) {
      return nullptr;
    }
    queries.push_back(std::move(query));
    stream.ConsumeWhitespace();
  } while (!stream.AtEnd() &&
           css_parsing_utils::ConsumeCommaIncludingWhitespace(stream));
  return base::MakeRefCounted<ContainerQuerySet>(std::move(queries));
}

std::unique_ptr<ConditionalExpNode> ConsumeStyleQuery(
    CssTokenStream& stream,
    const CssParserContext& context) {
  return ConsumeFeatureQuery(stream, StyleFeatureSet(),
                             MediaQueryFeatures::From(context.features()));
}

}  // namespace mitto
