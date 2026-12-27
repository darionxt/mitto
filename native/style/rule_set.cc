// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 2004-2005 Allan Sandfeld Jensen (kde@carewolf.com)
// Copyright (C) 2006, 2007 Nicholas Shanks (webkit@nickshanks.com)
// Copyright (C) 2005, 2006, 2007, 2008, 2009, 2010, 2011, 2012 Apple Inc. All
// rights reserved.
// Copyright (C) 2007 Alexey Proskuryakov <ap@webkit.org>
// Copyright (C) 2007, 2008 Eric Seidel <eric@webkit.org>
// Copyright (C) 2008, 2009 Torch Mobile Inc. All rights reserved.
// (http://www.torchmobile.com/)
// Copyright (c) 2011, Code Aurora Forum. All rights reserved.
// Copyright (C) Research In Motion Limited 2011. All rights reserved.
// Copyright (C) 2012 Google Inc. All rights reserved.
// Copyright (C) 2003, 2004, 2005, 2006, 2007, 2008, 2009, 2010, 2011 Apple Inc.
// All rights reserved.
//
// This library is free software; you can redistribute it and/or
// modify it under the terms of the GNU Library General Public
// License as published by the Free Software Foundation; either
// version 2 of the License, or (at your option) any later version.
//
// This library is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
// Library General Public License for more details.
//
// You should have received a copy of the GNU Library General Public License
// along with this library; see the file COPYING.LIB.  If not, write to
// the Free Software Foundation, Inc., 51 Franklin Street, Fifth Floor,
// Boston, MA 02110-1301, USA.
//
// Copyright 2025 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/style/rule_set.h"

#include <algorithm>
#include <optional>
#include <utility>

#include "base/check_op.h"
#include "base/strings/string_util.h"
#include "mitto/css/media_query_evaluator.h"
#include "mitto/css/style_sheet_rules.h"
#include "mitto/style/css_pseudo_id.h"

namespace mitto {

namespace {

using Match = CssSimpleSelector::Match;
using Pseudo = CssPseudoType;

ValidPropertyFilter DeterminePropertyFilter(
    const CssComplexSelector& selector) {
  for (const CssSimpleSelector& simple : selector.compounds.back().simples) {
    // ::cue without parentheses is of no type of its own.
    if (simple.match == Match::kPseudoElement &&
        ShadowPseudoIdOfSelector(simple) == u"cue") {
      return ValidPropertyFilter::kCue;
    }
    switch (simple.pseudo_type) {
      case Pseudo::kCue:
        return ValidPropertyFilter::kCue;
      case Pseudo::kFirstLetter:
        return ValidPropertyFilter::kFirstLetter;
      case Pseudo::kFirstLine:
        return ValidPropertyFilter::kFirstLine;
      case Pseudo::kMarker:
        return ValidPropertyFilter::kMarker;
      case Pseudo::kSelection:
      case Pseudo::kTargetText:
      case Pseudo::kGrammarError:
      case Pseudo::kSpellingError:
      case Pseudo::kHighlight:
      case Pseudo::kSearchText:
        return ValidPropertyFilter::kHighlight;
      default:
        break;
    }
  }
  return ValidPropertyFilter::kNoFilter;
}

// What the end of a selector asks of an element, as far as rules are kept by
// it.
struct BucketingValues {
  std::u16string_view id;
  std::u16string_view class_name;
  std::u16string_view attribute_name;
  // Null unless the whole value is asked for.
  std::optional<std::u16string_view> attribute_value;
  std::u16string_view tag_name;
  std::u16string_view shadow_pseudo_id;
  bool has_part = false;
  // The last pseudo-class or pseudo-element that has a list of its own.
  Pseudo pseudo_type = Pseudo::kUnknown;
};

// Returns false at a pseudo-element after which nothing is about the element.
bool ExtractBucketingValues(const CssSimpleSelector& selector,
                            BucketingValues& values) {
  switch (selector.match) {
    case Match::kId:
      values.id = selector.name;
      return true;
    case Match::kClass:
      values.class_name = selector.name;
      return true;
    case Match::kTag:
      if (!selector.name.empty()) {
        values.tag_name = selector.name;
      }
      return true;
    case Match::kAttributeExact:
    case Match::kAttributeSet:
    case Match::kAttributeList:
    case Match::kAttributeHyphen:
    case Match::kAttributeBegin:
    case Match::kAttributeEnd:
    case Match::kAttributeContain:
      values.attribute_name = selector.name;
      values.attribute_value.reset();
      if (selector.match == Match::kAttributeExact) {
        values.attribute_value = selector.value;
      }
      return true;
    case Match::kPseudoClass:
    case Match::kPseudoElement:
      break;
  }
  switch (selector.pseudo_type) {
    case Pseudo::kFocus:
    case Pseudo::kCue:
    case Pseudo::kLink:
    case Pseudo::kVisited:
    case Pseudo::kWebkitAnyLink:
    case Pseudo::kAnyLink:
    case Pseudo::kFocusVisible:
    case Pseudo::kHost:
    case Pseudo::kHostContext:
    case Pseudo::kSlotted:
    case Pseudo::kRoot:
      values.pseudo_type = selector.pseudo_type;
      return true;
    case Pseudo::kPart:
      values.has_part = true;
      return true;
    case Pseudo::kScrollbarButton:
    case Pseudo::kScrollbarCorner:
    case Pseudo::kScrollbarThumb:
    case Pseudo::kScrollbarTrack:
    case Pseudo::kScrollbarTrackPiece:
      if (values.pseudo_type == Pseudo::kUnknown) {
        values.pseudo_type = selector.pseudo_type;
      }
      return true;
    case Pseudo::kIs:
    case Pseudo::kWhere:
    case Pseudo::kParent:
      if (selector.selector_list &&
          selector.selector_list->complexes.size() == 1) {
        ExtractBucketingValues(
            selector.selector_list->complexes.front().Subject().front(),
            values);
      }
      return true;
    default:
      break;
  }
  if (selector.match == Match::kPseudoClass) {
    return true;
  }
  const std::u16string_view shadow_pseudo_id =
      ShadowPseudoIdOfSelector(selector);
  if (!shadow_pseudo_id.empty()) {
    values.shadow_pseudo_id = shadow_pseudo_id;
    return true;
  }
  // Blink's ShouldStopExtractingAtPseudoElement(). The others are drawn in the
  // element's own box, and what follows them may be about it.
  switch (selector.pseudo_type) {
    case Pseudo::kFirstLine:
    case Pseudo::kSelection:
    case Pseudo::kScrollbar:
    case Pseudo::kResizer:
    case Pseudo::kSearchText:
    case Pseudo::kTargetText:
    case Pseudo::kHighlight:
    case Pseudo::kSpellingError:
    case Pseudo::kGrammarError:
    case Pseudo::kPicker:
      return true;
    default:
      return false;
  }
}

// Whether a slot's element is what the user agent's shadow tree of the subject
// is in, as in ::slotted(input)::placeholder.
bool IsInShadowTreeOfSlotted(const CssCompoundSelector& compound) {
  size_t end = compound.simples.size();
  while (end > 0) {
    const size_t start = compound.StartOfElement(end);
    const CssSimpleSelector& first = compound.simples[start];
    if (first.pseudo_type == Pseudo::kSlotted) {
      return true;
    }
    if (first.ImplicitCombinator() != CssImplicitCombinator::kUaShadow) {
      return false;
    }
    end = start;
  }
  return false;
}

}  // namespace

StyleScope::StyleScope(scoped_refptr<const StyleRuleScope> rule,
                       const StyleScope* parent)
    : rule(std::move(rule)), parent(parent) {}
StyleScope::~StyleScope() = default;

StyleContainer::StyleContainer(scoped_refptr<const StyleRuleContainer> rule,
                               const StyleContainer* parent)
    : rule(std::move(rule)), parent(parent) {}
StyleContainer::~StyleContainer() = default;

RuleData::RuleData(scoped_refptr<const StyleRule> rule,
                   size_t selector_index,
                   uint32_t position,
                   const RulePlace& place)
    : rule_(std::move(rule)),
      place_(place),
      selector_index_(static_cast<uint32_t>(selector_index)),
      position_(position),
      // Blink's RuleData keeps 24 bits of it.
      specificity_(Selector().Specificity() & 0xffffff),
      property_filter_(DeterminePropertyFilter(Selector())) {}
RuleData::RuleData(const RuleData&) = default;
RuleData& RuleData::operator=(const RuleData&) = default;
RuleData::RuleData(RuleData&&) = default;
RuleData& RuleData::operator=(RuleData&&) = default;
RuleData::~RuleData() = default;

namespace {

constinit uint64_t g_last_id = 0;

}  // namespace

StyleSheetWithImports::StyleSheetWithImports() = default;
StyleSheetWithImports::StyleSheetWithImports(const StyleSheetRules* rules)
    : rules(rules) {}
StyleSheetWithImports::StyleSheetWithImports(StyleSheetWithImports&&) = default;
StyleSheetWithImports& StyleSheetWithImports::operator=(
    StyleSheetWithImports&&) = default;
StyleSheetWithImports::~StyleSheetWithImports() = default;

RuleSet::RuleSet(const StyleSheetWithImports& sheet,
                 const MediaQueryEvaluator& evaluator)
    : id_(++g_last_id) {
  AddRulesFromSheet(sheet, evaluator, nullptr);
  features_.DoneAdding();
}

RuleSet::~RuleSet() = default;

void RuleSet::AddRulesFromSheet(const StyleSheetWithImports& sheet,
                                const MediaQueryEvaluator& evaluator,
                                CascadeLayer* layer) {
  const StyleSheetRules& rules = *sheet.rules;
  for (const auto& statement : rules.pre_import_layer_statements) {
    for (const CssLayerName& name : statement->Names()) {
      GetOrAddSubLayer(layer, name);
    }
  }
  for (size_t i = 0; i < rules.import_rules.size(); ++i) {
    const scoped_refptr<const StyleRuleImport>& rule = rules.import_rules[i];
    if (!rule->IsSupported() ||
        !MatchesMedia(rule, rule->MediaQueries(), evaluator)) {
      continue;
    }
    // It makes its layer even while its sheet has not come.
    CascadeLayer* const import_layer =
        rule->LayerName().empty() ? layer
                                  : &GetOrAddSubLayer(layer, rule->LayerName());
    if (i < sheet.imports.size() && sheet.imports[i].rules) {
      AddRulesFromSheet(sheet.imports[i], evaluator, import_layer);
    }
  }
  AddChildRules(rules.child_rules, evaluator, {.layer = layer});
}

void RuleSet::AddChildRules(const StyleRuleList& rules,
                            const MediaQueryEvaluator& evaluator,
                            const RulePlace& place) {
  for (const scoped_refptr<const StyleRuleBase>& rule : rules) {
    switch (rule->type()) {
      case StyleRuleBase::Type::kStyle:
        AddStyleRule(base::WrapRefCounted(&To<StyleRule>(*rule)), evaluator,
                     place);
        break;
      case StyleRuleBase::Type::kNestedDeclarations:
        AddStyleRule(
            base::WrapRefCounted(
                &To<StyleRuleNestedDeclarations>(*rule).InnerStyleRule()),
            evaluator, place);
        break;
      case StyleRuleBase::Type::kMedia: {
        const auto& media = To<StyleRuleMedia>(*rule);
        if (MatchesMedia(rule, media.MediaQueries(), evaluator)) {
          AddChildRules(media.ChildRules(), evaluator, place);
        }
        break;
      }
      case StyleRuleBase::Type::kSupports: {
        const auto& supports = To<StyleRuleSupports>(*rule);
        if (supports.ConditionIsSupported()) {
          AddChildRules(supports.ChildRules(), evaluator, place);
        }
        break;
      }
      case StyleRuleBase::Type::kStartingStyle: {
        RulePlace in_starting_style = place;
        in_starting_style.is_starting_style = true;
        AddChildRules(To<StyleRuleStartingStyle>(*rule).ChildRules(), evaluator,
                      in_starting_style);
        break;
      }
      case StyleRuleBase::Type::kLayerBlock: {
        const auto& block = To<StyleRuleLayerBlock>(*rule);
        RulePlace in_layer = place;
        in_layer.layer = &GetOrAddSubLayer(place.layer, block.Name());
        AddChildRules(block.ChildRules(), evaluator, in_layer);
        break;
      }
      case StyleRuleBase::Type::kLayerStatement:
        for (const CssLayerName& name :
             To<StyleRuleLayerStatement>(*rule).Names()) {
          GetOrAddSubLayer(place.layer, name);
        }
        break;
      case StyleRuleBase::Type::kPage:
        page_rules_.push_back(
            {base::WrapRefCounted(&To<StyleRulePage>(*rule)), place.layer});
        break;
      case StyleRuleBase::Type::kFontFace:
        font_face_rules_.push_back(
            {base::WrapRefCounted(&To<StyleRuleFontFace>(*rule)), place.layer});
        break;
      case StyleRuleBase::Type::kKeyframes:
        keyframes_rules_.push_back(
            {base::WrapRefCounted(&To<StyleRuleKeyframes>(*rule)),
             place.layer});
        break;
      case StyleRuleBase::Type::kProperty:
        property_rules_.push_back(
            {base::WrapRefCounted(&To<StyleRuleProperty>(*rule)), place.layer});
        break;
      case StyleRuleBase::Type::kFunction:
        function_rules_.push_back(
            {base::WrapRefCounted(&To<StyleRuleFunction>(*rule)), place.layer});
        break;
      case StyleRuleBase::Type::kCounterStyle:
        counter_style_rules_.push_back(
            {base::WrapRefCounted(&To<StyleRuleCounterStyle>(*rule)),
             place.layer});
        break;
      case StyleRuleBase::Type::kPositionTry:
        position_try_rules_.push_back(
            {base::WrapRefCounted(&To<StyleRulePositionTry>(*rule)),
             place.layer});
        break;
      case StyleRuleBase::Type::kScope: {
        const auto& scope_rule = To<StyleRuleScope>(*rule);
        scopes_.push_back(std::make_unique<const StyleScope>(
            base::WrapRefCounted(&scope_rule), place.scope));
        features_.AddScope(scope_rule);
        RulePlace in_scope = place;
        in_scope.scope = scopes_.back().get();
        AddChildRules(scope_rule.ChildRules(), evaluator, in_scope);
        break;
      }
      case StyleRuleBase::Type::kContainer: {
        const auto& container = To<StyleRuleContainer>(*rule);
        containers_.push_back(std::make_unique<const StyleContainer>(
            base::WrapRefCounted(&container), place.container));
        features_.AddContainer();
        RulePlace in_container = place;
        in_container.container = containers_.back().get();
        AddChildRules(container.ChildRules(), evaluator, in_container);
        break;
      }
      // These are for what asks for them by name, which is not here yet.
      case StyleRuleBase::Type::kFontFeatureValues:
      case StyleRuleBase::Type::kFontPaletteValues:
      case StyleRuleBase::Type::kViewTransition:
        break;
      // These are for no element by themselves.
      case StyleRuleBase::Type::kFontFeature:
      case StyleRuleBase::Type::kFunctionDeclarations:
      case StyleRuleBase::Type::kImport:
      case StyleRuleBase::Type::kKeyframe:
      case StyleRuleBase::Type::kNamespace:
      case StyleRuleBase::Type::kPageMargin:
        break;
    }
  }
}

void RuleSet::AddStyleRule(scoped_refptr<const StyleRule> rule,
                           const MediaQueryEvaluator& evaluator,
                           const RulePlace& place) {
  const std::vector<CssComplexSelector>& selectors =
      rule->Selectors()->complexes;
  size_t start = 0;
  for (size_t i = 0; i < selectors.size(); ++i) {
    if (start > RuleData::kMaxSelectorStart ||
        rule_count_ >= RuleData::kMaxRules) {
      break;
    }
    features_.AddSelector(selectors[i]);
    AddToBestBucket(RuleData(rule, i, rule_count_++, place));
    for (const CssCompoundSelector& compound : selectors[i].compounds) {
      start += compound.simples.size();
    }
  }
  AddChildRules(rule->ChildRules(), evaluator, place);
}

// FindBestBucketAndAdd().
void RuleSet::AddToBestBucket(RuleData data) {
  const CssComplexSelector& selector = data.Selector();
  if (IsInShadowTreeOfSlotted(selector.compounds.back())) {
    slotted_pseudo_element_rules_.push_back(std::move(data));
    return;
  }
  BucketingValues values;
  for (const CssSimpleSelector& simple : selector.Subject()) {
    if (!ExtractBucketingValues(simple, values)) {
      break;
    }
  }
  const auto add = [&data](RuleMap& map, std::u16string_view key) {
    map[std::u16string(key)].push_back(std::move(data));
  };

  if (!values.shadow_pseudo_id.empty()) {
    add(ua_shadow_pseudo_element_rules_, values.shadow_pseudo_id);
    return;
  }
  if (values.has_part) {
    part_pseudo_rules_.push_back(std::move(data));
    return;
  }
  switch (values.pseudo_type) {
    case Pseudo::kFocus:
      focus_pseudo_class_rules_.push_back(std::move(data));
      return;
    case Pseudo::kFocusVisible:
      focus_visible_pseudo_class_rules_.push_back(std::move(data));
      return;
    case Pseudo::kScrollbarButton:
    case Pseudo::kScrollbarCorner:
    case Pseudo::kScrollbarThumb:
    case Pseudo::kScrollbarTrack:
    case Pseudo::kScrollbarTrackPiece:
      scrollbar_rules_.push_back(std::move(data));
      return;
    default:
      break;
  }
  if (!values.id.empty()) {
    add(id_rules_, values.id);
    return;
  }
  if (!values.class_name.empty()) {
    add(class_rules_, values.class_name);
    return;
  }
  if (!values.attribute_name.empty()) {
    if (values.tag_name == u"input" && values.attribute_name == u"type" &&
        values.attribute_value) {
      add(input_rules_, base::ToLowerASCII(*values.attribute_value));
    } else {
      add(attribute_rules_, values.attribute_name);
    }
    return;
  }
  switch (values.pseudo_type) {
    case Pseudo::kCue:
      cue_pseudo_rules_.push_back(std::move(data));
      return;
    case Pseudo::kLink:
    case Pseudo::kVisited:
    case Pseudo::kAnyLink:
    case Pseudo::kWebkitAnyLink:
      link_pseudo_class_rules_.push_back(std::move(data));
      return;
    case Pseudo::kHost:
    case Pseudo::kHostContext:
      shadow_host_rules_.push_back(std::move(data));
      return;
    case Pseudo::kRoot:
      root_element_rules_.push_back(std::move(data));
      return;
    default:
      break;
  }
  if (!values.tag_name.empty()) {
    add(tag_rules_, values.tag_name);
    return;
  }
  if (std::ranges::any_of(
          selector.Subject(), [](const CssSimpleSelector& simple) {
            return simple.NestingType() != CssNestingType::kNone ||
                   simple.ContainsHostPseudoClass() ||
                   (simple.selector_list &&
                    simple.selector_list->NestingType() !=
                        CssNestingType::kNone);
          })) {
    must_check_universal_rules_for_shadow_host_ = true;
  }
  universal_rules_.push_back(std::move(data));
}

CascadeLayer& RuleSet::GetOrAddSubLayer(CascadeLayer* layer,
                                        const CssLayerName& name) {
  if (!layer) {
    if (!layers_) {
      layers_ = std::make_unique<CascadeLayer>();
    }
    layer = layers_.get();
  }
  return layer->GetOrAddSubLayer(name);
}

bool RuleSet::MatchesMedia(scoped_refptr<const StyleRuleBase> rule,
                           const MediaQuerySet& queries,
                           const MediaQueryEvaluator& evaluator) {
  const bool matches = evaluator.Eval(queries);
  media_query_results_.push_back({std::move(rule), &queries, matches});
  return matches;
}

bool RuleSet::DidMediaQueryResultsChange(
    const MediaQueryEvaluator& evaluator) const {
  return std::ranges::any_of(
      media_query_results_, [&evaluator](const MediaQueryResult& result) {
        return evaluator.Eval(*result.queries) != result.matches;
      });
}

namespace {

template <typename Map>
base::span<const RuleData> RulesOf(const Map& map, std::u16string_view key) {
  const auto it = map.find(key);
  if (it == map.end()) {
    return {};
  }
  return it->second;
}

}  // namespace

base::span<const RuleData> RuleSet::IdRules(std::u16string_view id) const {
  return RulesOf(id_rules_, id);
}

base::span<const RuleData> RuleSet::ClassRules(
    std::u16string_view class_name) const {
  return RulesOf(class_rules_, class_name);
}

base::span<const RuleData> RuleSet::AttributeRules(
    std::u16string_view name) const {
  return RulesOf(attribute_rules_, name);
}

base::span<const RuleData> RuleSet::TagRules(
    std::u16string_view local_name) const {
  return RulesOf(tag_rules_, local_name);
}

base::span<const RuleData> RuleSet::InputRules(std::u16string_view type) const {
  return RulesOf(input_rules_, type);
}

base::span<const RuleData> RuleSet::UaShadowPseudoElementRules(
    std::u16string_view shadow_pseudo_id) const {
  return RulesOf(ua_shadow_pseudo_element_rules_, shadow_pseudo_id);
}

}  // namespace mitto
