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
// The rules that the style sheets of one tree, a document's or a shadow
// root's, have for the elements of the tree.
//
// Upstream: third_party/blink/renderer/core/css/resolver/scoped_style_resolver.h

#ifndef MITTO_DOM_SCOPED_STYLE_RESOLVER_H_
#define MITTO_DOM_SCOPED_STYLE_RESOLVER_H_

#include <stdint.h>

#include <concepts>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "base/memory/scoped_refptr.h"
#include "mitto/css/style_rule.h"
#include "mitto/dom/element_rule_collector.h"
#include "mitto/dom/heap_value_vector.h"
#include "mitto/style/cascade_layer.h"
#include "mitto/style/counter_style_map.h"
#include "mitto/style/rule_set.h"
#include "mitto/style/style_tree_id.h"
#include "third_party/abseil-cpp/absl/container/flat_hash_map.h"
#include "v8/include/cppgc/garbage-collected.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

class MediaQueryEvaluator;
class Node;
class StyleSheetList;

class ScopedStyleResolver final
    : public cppgc::GarbageCollected<ScopedStyleResolver> {
 public:
  // Of the tree of `tree_root`, whose sheets are `sheets`.
  ScopedStyleResolver(Node& tree_root, StyleSheetList& sheets);
  ScopedStyleResolver(const ScopedStyleResolver&) = delete;
  ScopedStyleResolver& operator=(const ScopedStyleResolver&) = delete;
  ~ScopedStyleResolver();

  void Trace(cppgc::Visitor* visitor) const;

  // Of no other tree, also once this one is gone.
  StyleTreeId TreeId() const { return tree_id_; }

  // The sheets are others, or one of them changed.
  void DidChangeStyleSheets() {
    is_current_ = false;
    // Not to keep what has gone from the document.
    implicit_scope_roots_.clear();
  }

  // Whether the next request finds the rules of the last one.
  bool IsCurrent(uint64_t rules_version) const {
    return is_current_ && rules_version_ == rules_version;
  }
  // What to look for rules in, where the media are those of `evaluator`, which
  // may have changed if `rules_version` is another than in the last call. It
  // holds until the next call.
  MatchRequest Request(const MediaQueryEvaluator& evaluator,
                       uint64_t rules_version);
  // The @function of the name that counts in the tree as of the last request,
  // or null.
  const StyleRuleFunction* FindFunction(std::u16string_view name) const;
  // PositionTryForName(): the same for an @position-try.
  const StyleRulePositionTry* FindPositionTryRule(
      std::u16string_view name) const;
  // Whether a request found other @position-try rules since the last call.
  bool TakeHasNewPositionTryRules();
  // CounterStyleMap::GetAuthorCounterStyleMap(): what the tree's @counter-style
  // rules define as of the last request, and `outer` beyond that.
  scoped_refptr<const CounterStyleMap> CounterStyles(
      scoped_refptr<const CounterStyleMap> outer);
  // KeyframeStylesForAnimation(): the same as those two for an @keyframes, but
  // that one without a prefix counts before any @-webkit-keyframes.
  const StyleRuleKeyframes* FindKeyframesRule(std::u16string_view name) const;

 private:
  // The rules of a kind that go by a name, each with the one that counts.
  template <typename Rule>
  using RulesByName =
      absl::flat_hash_map<std::u16string, RuleSet::Layered<Rule>>;

  // AddNameDefiningRules(): the last in the highest layer counts.
  template <typename Rule>
  void AddRulesByName(const std::vector<RuleSet::Layered<Rule>>& rules,
                      RulesByName<Rule>& by_name) const {
    for (const RuleSet::Layered<Rule>& rule : rules) {
      const auto [found, is_new] = by_name.try_emplace(rule.rule->Name(), rule);
      if (is_new) {
        continue;
      }
      if constexpr (std::same_as<Rule, StyleRuleKeyframes>) {
        // KeyframeStyleShouldOverride()
        const bool was_prefixed = found->second.rule->IsVendorPrefixed();
        if (was_prefixed != rule.rule->IsVendorPrefixed()) {
          if (was_prefixed) {
            found->second = rule;
          }
          continue;
        }
      }
      if (layers_->LayerOrder(found->second.layer) <=
          layers_->LayerOrder(rule.layer)) {
        found->second = rule;
      }
    }
  }

  const StyleTreeId tree_id_;
  const cppgc::Member<Node> tree_root_;
  const cppgc::Member<StyleSheetList> sheets_;
  std::vector<scoped_refptr<const RuleSet>> rule_sets_;
  // For each of them, ImplicitScopeTrigger() of its sheet.
  HeapValueVector<cppgc::Member<const Element>> implicit_scope_roots_;
  // None until the first request.
  std::optional<CascadeLayerMap> layers_;
  RulesByName<StyleRuleFunction> functions_;
  RulesByName<StyleRulePositionTry> position_try_rules_;
  RulesByName<StyleRuleKeyframes> keyframes_rules_;
  bool has_new_position_try_rules_ = false;
  // Those with valid symbols, as the others define nothing.
  RulesByName<StyleRuleCounterStyle> counter_style_rules_;
  // What they define, once it was asked for.
  scoped_refptr<const CounterStyleMap> counter_styles_;
  bool is_current_ = false;
  uint64_t rules_version_ = 0;
};

}  // namespace mitto

#endif  // MITTO_DOM_SCOPED_STYLE_RESOLVER_H_
