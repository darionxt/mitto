// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 2004-2005 Allan Sandfeld Jensen (kde@carewolf.com)
// Copyright (C) 2006, 2007 Nicholas Shanks (webkit@nickshanks.com)
// Copyright (C) 2005, 2006, 2007, 2008, 2009, 2010, 2011, 2012, 2013 Apple Inc.
// All rights reserved.
// Copyright (C) 2007 Alexey Proskuryakov <ap@webkit.org>
// Copyright (C) 2007, 2008 Eric Seidel <eric@webkit.org>
// Copyright (C) 2008, 2009 Torch Mobile Inc. All rights reserved.
// (http://www.torchmobile.com/)
// Copyright (c) 2011, Code Aurora Forum. All rights reserved.
// Copyright (C) Research In Motion Limited 2011. All rights reserved.
// Copyright (C) 2012 Google Inc. All rights reserved.
// Copyright (C) 2003, 2004, 2005, 2006, 2007, 2008, 2009, 2010, 2011 Apple Inc.
// All rights reserved.
// Copyright (C) 2013 Google Inc. All rights reserved.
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

#include "mitto/dom/element_rule_collector.h"

#include <algorithm>
#include <functional>
#include <limits>
#include <ranges>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>

#include "base/check.h"
#include "base/strings/string_split.h"
#include "base/strings/string_util.h"
#include "mitto/css/css_property_id.h"
#include "mitto/dom/container_query_evaluator.h"
#include "mitto/dom/document.h"
#include "mitto/dom/element.h"
#include "mitto/dom/html_names.h"
#include "mitto/dom/node.h"
#include "mitto/dom/pseudo_class_state.h"
#include "mitto/dom/style_scope_activations.h"

namespace mitto {

namespace {

// Of a rule in no @scope, and the most that counts.
constexpr int kNoProximity = std::numeric_limits<uint16_t>::max();

}  // namespace

struct ElementRuleCollector::MatchedRule {
  // What comes later wins.
  auto Order() const {
    return std::tuple(layer_order, specificity, -proximity, sheet_index,
                      position);
  }

  scoped_refptr<const CssPropertyValueSet> properties;
  uint16_t layer_order;
  uint32_t specificity;
  // How far the root of the rule's @scope is, or kNoProximity.
  int proximity;
  size_t sheet_index;
  uint32_t position;
  ValidPropertyFilter property_filter;
};

class ElementRuleCollector::Matcher {
  STACK_ALLOCATED();

 public:
  Matcher(const MatchRequest& request,
          const PartNames* part_names,
          const StyleTarget& target)
      : request_(request),
        target_(target),
        checker_(SelectorChecker::ForStyle(request.tree_root, part_names)),
        activations_(checker_, request.tree_root, target) {}

  bool is_user_agent() const { return !request_.tree_root; }
  uint16_t LayerOrder(const RuleData& rule) const {
    return request_.layers ? request_.layers->LayerOrder(rule.Layer())
                           : CascadeLayerMap::kImplicitOuterLayerOrder;
  }

  // Whether the rule applies to the target, or to a pseudo-element of it, which
  // `match` says, and how far the root of its scope is.
  bool Matches(const RuleData& rule,
               size_t sheet_index,
               SelectorChecker::StyleMatch& match,
               int& proximity) {
    proximity = kNoProximity;
    if (!rule.Scope()) {
      return checker_.MatchesForStyle(rule.Selector(), target_, match);
    }
    // MatchForScopeActivation(): the nearest root that it matches with counts.
    const Element* const implicit_root =
        request_.implicit_scope_roots.empty()
            ? nullptr
            : request_.implicit_scope_roots[sheet_index].Get();
    for (const StyleScopeActivation& activation :
         std::views::reverse(activations_.Of(*rule.Scope(), implicit_root))) {
      if (checker_.WithScope(activation.root)
              .MatchesForStyle(rule.Selector(), target_, match)) {
        proximity = std::min(activation.proximity, kNoProximity);
        return true;
      }
    }
    return false;
  }

 private:
  const MatchRequest& request_;
  const StyleTarget& target_;
  const SelectorChecker checker_;
  StyleScopeActivations activations_;
};

ElementRuleCollector::ElementRuleCollector(const StyleTarget& target,
                                           StartingStyle starting_style,
                                           MatchResult& result,
                                           ContainerQueryEvaluator* containers)
    : target_(target),
      starting_style_(starting_style),
      result_(result),
      containers_(containers) {}
ElementRuleCollector::~ElementRuleCollector() = default;

void ElementRuleCollector::CollectMatchingRules(const MatchRequest& request,
                                                const PartNames* part_names) {
  Matcher matcher(request, part_names, target_);
  // `get` gives the rules of a set that may match.
  const auto collect = [&](auto get) {
    for (size_t i = 0; i < request.rule_sets.size(); ++i) {
      CollectMatchingRulesForList(std::invoke(get, *request.rule_sets[i]), i,
                                  matcher);
    }
  };

  if (target_.shadow_host) {
    collect([this](const RuleSet& rule_set) {
      return rule_set.UaShadowPseudoElementRules(target_.shadow_pseudo_id);
    });
  }
  const Element& element = *target_.element;
  // RulesApplicableInCurrentTreeScope().
  if (request.tree_root &&
      (target_.shadow_host || &element.TreeRoot() != request.tree_root)) {
    return;
  }
  const bool in_quirks_mode = element.GetDocument().InQuirksMode();
  if (const std::u16string* const id = element.FindAttribute(u"id");
      id && !id->empty()) {
    const std::u16string name = in_quirks_mode ? base::ToLowerASCII(*id) : *id;
    collect(
        [&name](const RuleSet& rule_set) { return rule_set.IdRules(name); });
  }
  // IsStyledElement(): no other element's class counts in a sheet.
  const bool is_styled_element =
      element.IsHTMLElement() ||
      element.NamespaceURI() == html_names::kSvgNamespace ||
      element.NamespaceURI() == html_names::kMathMlNamespace;
  if (const std::u16string* const classes = element.FindAttribute(u"class");
      classes && is_styled_element) {
    std::vector<std::u16string> names =
        base::SplitString(*classes, u" \t\n\r\f", base::KEEP_WHITESPACE,
                          base::SPLIT_WANT_NONEMPTY);
    if (in_quirks_mode) {
      for (std::u16string& name : names) {
        name = base::ToLowerASCII(name);
      }
    }
    for (auto it = names.begin(); it != names.end(); ++it) {
      if (std::find(names.begin(), it, *it) == it) {
        collect([&it](const RuleSet& rule_set) {
          return rule_set.ClassRules(*it);
        });
      }
    }
  }
  // The names in a selector are in lower case for an HTML document.
  const bool is_foreign_in_html =
      !element.IsHTMLElement() && element.GetDocument().IsHTMLDocument();
  // MatchRequest::NeedStyleSynchronized(): the style attribute takes the text
  // of the inline style only where a rule may ask for it.
  if (std::ranges::any_of(request.rule_sets,
                          [](const scoped_refptr<const RuleSet>& rule_set) {
                            return !rule_set->AttributeRules(u"style").empty();
                          })) {
    element.SynchronizeAttribute(u"style");
  }
  // By index, as a selector may still write the style attribute.
  for (size_t i = 0; i < element.AttributesWithoutUpdate().size(); ++i) {
    const QualifiedName& name = element.AttributesWithoutUpdate()[i].name;
    const std::u16string lower_name = is_foreign_in_html && !name.namespace_uri
                                          ? base::ToLowerASCII(name.local_name)
                                          : name.local_name;
    collect([&lower_name](const RuleSet& rule_set) {
      return rule_set.AttributeRules(lower_name);
    });
  }
  if (element.LocalName() == u"input") {
    if (const std::u16string* const type = element.FindAttribute(u"type")) {
      const std::u16string lower_type = base::ToLowerASCII(*type);
      collect([&lower_type](const RuleSet& rule_set) {
        return rule_set.InputRules(lower_type);
      });
    }
  }
  if (pseudo_class_state::IsLink(element)) {
    collect(&RuleSet::LinkPseudoClassRules);
  }
  collect(&RuleSet::FocusPseudoClassRules);
  collect(&RuleSet::FocusVisiblePseudoClassRules);
  if (!target_.pseudo_elements.empty() &&
      target_.pseudo_elements.back() >= kPseudoIdScrollbarThumb &&
      target_.pseudo_elements.back() <= kPseudoIdScrollbarCorner) {
    collect(&RuleSet::ScrollbarRules);
  }
  if (&element == element.GetDocument().DocumentElement()) {
    collect(&RuleSet::RootElementRules);
  }
  const std::u16string tag_name = is_foreign_in_html && request.tree_root
                                      ? base::ToLowerASCII(element.LocalName())
                                      : element.LocalName();
  collect([&tag_name](const RuleSet& rule_set) {
    return rule_set.TagRules(tag_name);
  });
  collect(&RuleSet::UniversalRules);
}

void ElementRuleCollector::CollectMatchingShadowHostRules(
    const MatchRequest& request) {
  Matcher matcher(request, nullptr, target_);
  for (size_t i = 0; i < request.rule_sets.size(); ++i) {
    const RuleSet& rule_set = *request.rule_sets[i];
    CollectMatchingRulesForList(rule_set.ShadowHostRules(), i, matcher);
    if (rule_set.MustCheckUniversalRulesForShadowHost()) {
      CollectMatchingRulesForList(rule_set.UniversalRules(), i, matcher);
    }
  }
}

void ElementRuleCollector::CollectMatchingSlottedRules(
    const MatchRequest& request) {
  Matcher matcher(request, nullptr, target_);
  for (size_t i = 0; i < request.rule_sets.size(); ++i) {
    CollectMatchingRulesForList(
        request.rule_sets[i]->SlottedPseudoElementRules(), i, matcher);
  }
}

void ElementRuleCollector::CollectMatchingPartPseudoRules(
    const MatchRequest& request,
    const PartNames& part_names) {
  Matcher matcher(request, &part_names, target_);
  for (size_t i = 0; i < request.rule_sets.size(); ++i) {
    CollectMatchingRulesForList(request.rule_sets[i]->PartPseudoRules(), i,
                                matcher);
  }
}

void ElementRuleCollector::CollectMatchingRulesForList(
    base::span<const RuleData> rules,
    size_t sheet_index,
    Matcher& matcher) {
  for (const RuleData& rule : rules) {
    if (rule.IsStartingStyle() && starting_style_ == StartingStyle::kIgnored) {
      continue;
    }
    SelectorChecker::StyleMatch match;
    int proximity;
    if (matcher.Matches(rule, sheet_index, match, proximity)) {
      DidMatchRule(rule, sheet_index, matcher, match, proximity);
    }
  }
}

void ElementRuleCollector::DidMatchRule(
    const RuleData& rule,
    size_t sheet_index,
    const Matcher& matcher,
    const SelectorChecker::StyleMatch& match,
    int proximity) {
  // Whether a rule for a pseudo-element applies is found with that one's style,
  // since its container can be the target, which has no style yet.
  if (rule.Container() && match.dynamic_pseudo == kPseudoIdNone &&
      !(containers_ && containers_->Matches(*rule.Container()))) {
    return;
  }
  const CssPropertyValueSet& properties = rule.Rule().Properties();
  if (match.dynamic_pseudo == kPseudoIdNone) {
    if (rule.IsStartingStyle()) {
      result_.SetAffectedByStartingStyle();
    }
    matched_rules_.push_back(
        {.properties = &properties,
         .layer_order = matcher.LayerOrder(rule),
         .specificity = rule.Specificity(),
         .proximity = proximity,
         .sheet_index = sheet_index,
         .position = rule.Position(),
         .property_filter = matcher.is_user_agent()
                                ? ValidPropertyFilter::kNoFilter
                                : rule.PropertyFilter()});
    return;
  }

  // For a pseudo-element of the target, whose own style has the rule.
  if (!PseudoIdFlags::Tracks(match.dynamic_pseudo) || properties.empty()) {
    return;
  }
  switch (match.dynamic_pseudo) {
    case kPseudoIdCheckMark:
    case kPseudoIdBefore:
    case kPseudoIdAfter:
    case kPseudoIdExpandIcon:
    case kPseudoIdPickerIcon:
    case kPseudoIdInterestButton:
      // There is none without its content.
      if (!properties.HasProperty(CssPropertyId::kContent)) {
        return;
      }
      break;
    default:
      break;
  }
  result_.SetHasPseudoElementStyle(match.dynamic_pseudo);
}

void ElementRuleCollector::SortAndTransferMatchedRules(CascadeOrigin origin) {
  std::ranges::sort(matched_rules_, {}, &MatchedRule::Order);
  for (MatchedRule& rule : matched_rules_) {
    result_.DidMatchRule(*rule.properties);
    result_.AddMatchedProperties({.properties = std::move(rule.properties),
                                  .origin = origin,
                                  .layer_order = rule.layer_order,
                                  .property_filter = rule.property_filter});
  }
  matched_rules_.clear();
}

void ElementRuleCollector::AddElementStyleProperties(
    scoped_refptr<const CssPropertyValueSet> properties,
    CascadeOrigin origin,
    bool is_inline_style) {
  if (!properties) {
    return;
  }
  result_.AddMatchedProperties(
      {.properties = std::move(properties),
       .origin = origin,
       .is_inline_style = is_inline_style,
       .is_svg_presentation_hint =
           origin == CascadeOrigin::kAuthorPresentationalHint &&
           target_.element->NamespaceURI() == html_names::kSvgNamespace});
}

}  // namespace mitto
