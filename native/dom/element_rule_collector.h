// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
// Copyright (C) 2003, 2004, 2005, 2006, 2007, 2008, 2009, 2010, 2011 Apple Inc.
// All rights reserved.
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
//
// Finds the rules of style sheets that apply to an element or to a
// pseudo-element of it, and gives their declarations to the cascade in order:
// https://drafts.csswg.org/css-cascade-5/#cascade-sort
//
// Upstream: third_party/blink/renderer/core/css/element_rule_collector.h
// Upstream: third_party/blink/renderer/core/css/element_rule_collector.cc
// Upstream: third_party/blink/renderer/core/css/resolver/match_request.h

#ifndef MITTO_DOM_ELEMENT_RULE_COLLECTOR_H_
#define MITTO_DOM_ELEMENT_RULE_COLLECTOR_H_

#include <stdint.h>

#include <vector>

#include "base/containers/span.h"
#include "base/memory/scoped_refptr.h"
#include "base/memory/stack_allocated.h"
#include "mitto/css/css_property_value_set.h"
#include "mitto/dom/selector_checker.h"
#include "mitto/style/cascade_layer.h"
#include "mitto/style/match_result.h"
#include "mitto/style/rule_set.h"
#include "v8/include/cppgc/member.h"

namespace mitto {

class ContainerQueryEvaluator;
class Node;
class PartNames;

// The sheets to look for rules in.
struct MatchRequest {
  STACK_ALLOCATED();

 public:
  // In the order of the sheets.
  base::span<const scoped_refptr<const RuleSet>> rule_sets;
  // The root of the @scope rules without a selector for it in each of the rule
  // sets, or null for none. Empty for the user agent's.
  base::span<const cppgc::Member<const Element>> implicit_scope_roots;
  // The document or the shadow root that has the sheets, or null for those of
  // the user agent.
  const Node* tree_root = nullptr;
  // The order of their layers, or null if they are the user agent's.
  const CascadeLayerMap* layers = nullptr;
};

class ElementRuleCollector {
  STACK_ALLOCATED();

 public:
  // Whether rules in @starting-style count, as they do for an element that had
  // no style before.
  enum class StartingStyle { kIgnored, kApplied };

  // Adds what it finds to `result`. `containers` answers @container for the
  // target, whose rules do not apply without it.
  ElementRuleCollector(const StyleTarget& target,
                       StartingStyle starting_style,
                       MatchResult& result,
                       ContainerQueryEvaluator* containers = nullptr);
  ElementRuleCollector(const ElementRuleCollector&) = delete;
  ElementRuleCollector& operator=(const ElementRuleCollector&) = delete;
  ~ElementRuleCollector();

  // The rules of the element's own tree, or of the user agent. `part_names`
  // are the names of the ::part() that the target is, if any.
  void CollectMatchingRules(const MatchRequest& request,
                            const PartNames* part_names = nullptr);
  // The rules with :host in the shadow tree of the element.
  void CollectMatchingShadowHostRules(const MatchRequest& request);
  // The rules with ::slotted() in a shadow tree where the element is slotted.
  void CollectMatchingSlottedRules(const MatchRequest& request);
  // The rules with ::part() in a tree where the element is a part of a host by
  // `part_names`.
  void CollectMatchingPartPseudoRules(const MatchRequest& request,
                                      const PartNames& part_names);

  // Gives the declarations of the rules that were collected since the last call
  // to the result, in the order of the cascade in their origin and tree.
  void SortAndTransferMatchedRules(CascadeOrigin origin);

  // Gives declarations to the result that are in no rule, as those of a style
  // attribute are. `properties` may be null.
  void AddElementStyleProperties(
      scoped_refptr<const CssPropertyValueSet> properties,
      CascadeOrigin origin,
      bool is_inline_style = false);

 private:
  // A rule that applies, with what orders it.
  struct MatchedRule;
  // The matching against the sheets of one request.
  class Matcher;

  void CollectMatchingRulesForList(base::span<const RuleData> rules,
                                   size_t sheet_index,
                                   Matcher& matcher);
  void DidMatchRule(const RuleData& rule,
                    size_t sheet_index,
                    const Matcher& matcher,
                    const SelectorChecker::StyleMatch& match,
                    int proximity);

  const StyleTarget& target_;
  const StartingStyle starting_style_;
  MatchResult& result_;
  ContainerQueryEvaluator* const containers_;
  std::vector<MatchedRule> matched_rules_;
};

}  // namespace mitto

#endif  // MITTO_DOM_ELEMENT_RULE_COLLECTOR_H_
