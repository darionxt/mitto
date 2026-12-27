// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
// Copyright (C) 2003, 2004, 2005, 2006, 2007, 2008, 2009, 2010, 2011 Apple Inc.
// All rights reserved.
// Copyright (C) 2012 Google Inc. All rights reserved.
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
// THIS SOFTWARE IS PROVIDED BY APPLE INC. AND ITS CONTRIBUTORS ``AS IS''
// AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO,
// THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
// PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL APPLE INC. OR ITS CONTRIBUTORS
// BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR
// CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF
// SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS
// INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN
// CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE)
// ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF
// THE POSSIBILITY OF SUCH DAMAGE.
//
// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
//           (C) 2001 Dirk Mueller (mueller@kde.org)
//           (C) 2006 Alexey Proskuryakov (ap@webkit.org)
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009, 2010, 2012 Apple Inc. All
// rights reserved.
// Copyright (C) 2008, 2009 Torch Mobile Inc. All rights reserved.
// (http://www.torchmobile.com/)
// Copyright (C) 2010 Nokia Corporation and/or its subsidiary(-ies)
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
// Upstream: third_party/blink/renderer/core/css/resolver/scoped_style_resolver.cc
// Upstream: third_party/blink/renderer/core/css/style_sheet_collection.cc

#include "mitto/dom/scoped_style_resolver.h"

#include <algorithm>
#include <utility>

#include "base/memory/raw_ptr.h"
#include "base/memory/scoped_refptr.h"
#include "mitto/css/media_query_evaluator.h"
#include "mitto/dom/css_style_sheet.h"
#include "mitto/dom/element.h"
#include "mitto/dom/node.h"
#include "mitto/dom/style_sheet_contents.h"
#include "mitto/dom/style_sheet_list.h"
#include "mitto/style/counter_style.h"
#include "mitto/style/counter_style_map.h"
#include "third_party/abseil-cpp/absl/container/flat_hash_set.h"

namespace mitto {

namespace {

StyleTreeId NextTreeId() {
  static StyleTreeId::Generator generator;
  return generator.GenerateNextId();
}

}  // namespace

ScopedStyleResolver::ScopedStyleResolver(Node& tree_root,
                                         StyleSheetList& sheets)
    : tree_id_(NextTreeId()), tree_root_(&tree_root), sheets_(&sheets) {}

ScopedStyleResolver::~ScopedStyleResolver() = default;

void ScopedStyleResolver::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(tree_root_);
  visitor->Trace(sheets_);
  visitor->Trace(implicit_scope_roots_);
}

MatchRequest ScopedStyleResolver::Request(const MediaQueryEvaluator& evaluator,
                                          uint64_t rules_version) {
  if (!IsCurrent(rules_version)) {
    is_current_ = true;
    rules_version_ = rules_version;
    // It points into the rule sets.
    layers_.reset();
    rule_sets_.clear();
    implicit_scope_roots_.clear();
    std::vector<const RuleSet*> rule_sets;
    absl::flat_hash_set<const StyleSheetContents*> seen_contents;
    for (const CSSStyleSheet* const sheet : sheets_->ActiveStyleSheets()) {
      if (evaluator.Eval(sheet->MediaQueries())) {
        StyleSheetContents& contents = sheet->Contents();
        scoped_refptr<const RuleSet> rules = contents.EnsureRuleSet(evaluator);
        // CreateRuleSets(): the anonymous layers of a sheet that the tree has
        // adopted twice are other layers each time.
        if (!seen_contents.insert(&contents).second && rules->CascadeLayers()) {
          rules = contents.CreateUnconnectedRuleSet(evaluator);
        }
        rule_sets_.push_back(std::move(rules));
        rule_sets.push_back(rule_sets_.back().get());
        // The parent of the element that has the sheet, and the host for a
        // sheet that the tree has adopted.
        const Node* const owner = sheet->OwnerNode();
        implicit_scope_roots_.push_back(owner
                                            ? owner->ParentOrShadowHostElement()
                                            : tree_root_->OwnerShadowHost());
      }
    }
    layers_.emplace(rule_sets);
    functions_.clear();
    counter_style_rules_.clear();
    counter_styles_ = nullptr;
    keyframes_rules_.clear();
    const RulesByName<StyleRulePositionTry> old_position_try_rules =
        std::exchange(position_try_rules_, {});
    for (const RuleSet* const rule_set : rule_sets) {
      AddRulesByName(rule_set->FunctionRules(), functions_);
      AddRulesByName(rule_set->PositionTryRules(), position_try_rules_);
      std::vector<RuleSet::Layered<StyleRuleCounterStyle>> counter_style_rules =
          rule_set->CounterStyleRules();
      std::erase_if(counter_style_rules, [](const auto& rule) {
        return !CounterStyle::HasValidSymbols(*rule.rule);
      });
      AddRulesByName(counter_style_rules, counter_style_rules_);
      AddRulesByName(rule_set->KeyframesRules(), keyframes_rules_);
    }
    has_new_position_try_rules_ =
        has_new_position_try_rules_ ||
        position_try_rules_.size() != old_position_try_rules.size() ||
        std::ranges::any_of(position_try_rules_, [&](const auto& named) {
          const auto old = old_position_try_rules.find(named.first);
          return old == old_position_try_rules.end() ||
                 old->second.rule != named.second.rule;
        });
  }
  return {.rule_sets = rule_sets_,
          .implicit_scope_roots = implicit_scope_roots_.AsSpan(),
          .tree_root = tree_root_.Get(),
          .layers = &*layers_};
}

const StyleRuleFunction* ScopedStyleResolver::FindFunction(
    std::u16string_view name) const {
  const auto found = functions_.find(name);
  return found == functions_.end() ? nullptr : found->second.rule.get();
}

const StyleRulePositionTry* ScopedStyleResolver::FindPositionTryRule(
    std::u16string_view name) const {
  const auto found = position_try_rules_.find(name);
  return found == position_try_rules_.end() ? nullptr
                                            : found->second.rule.get();
}

bool ScopedStyleResolver::TakeHasNewPositionTryRules() {
  return std::exchange(has_new_position_try_rules_, false);
}

scoped_refptr<const CounterStyleMap> ScopedStyleResolver::CounterStyles(
    scoped_refptr<const CounterStyleMap> outer) {
  if (counter_style_rules_.empty()) {
    return outer;
  }
  if (!counter_styles_ || counter_styles_->Outer() != outer.get()) {
    CounterStyleMap::Rules rules;
    for (const auto& [name, rule] : counter_style_rules_) {
      rules.push_back(rule.rule);
    }
    counter_styles_ =
        base::MakeRefCounted<CounterStyleMap>(rules, std::move(outer));
  }
  return counter_styles_;
}

const StyleRuleKeyframes* ScopedStyleResolver::FindKeyframesRule(
    std::u16string_view name) const {
  const auto found = keyframes_rules_.find(name);
  return found == keyframes_rules_.end() ? nullptr : found->second.rule.get();
}

}  // namespace mitto
