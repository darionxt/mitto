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
// Upstream: third_party/blink/renderer/core/css/selector_checker.cc

#include "mitto/dom/style_scope_activations.h"

#include <algorithm>
#include <ranges>

#include "base/numerics/safe_conversions.h"
#include "mitto/css/css_nesting_type.h"
#include "mitto/css/css_selector.h"
#include "mitto/css/style_rule.h"
#include "mitto/dom/element.h"
#include "mitto/dom/node.h"
#include "mitto/style/rule_set.h"
#include "v8/include/cppgc/macros.h"

namespace mitto {

namespace {

// ActivationCeiling(): the highest element that can match in the scope, which
// is the host for the root of a shadow tree.
const Element* ActivationCeiling(const StyleScopeActivation& activation) {
  if (!activation.root) {
    return nullptr;
  }
  return activation.root->IsElementNode()
             ? static_cast<const Element*>(activation.root.get())
             : activation.root->OwnerShadowHost();
}

// Whether an element may match with one root and not with another.
bool RefersToScope(const CssSelectorList& list) {
  return std::ranges::any_of(
      list.complexes, [](const CssComplexSelector& complex) {
        return std::ranges::any_of(
            complex.compounds, [](const CssCompoundSelector& compound) {
              return std::ranges::any_of(
                  compound.simples, [](const CssSimpleSelector& simple) {
                    return simple.NestingType() != CssNestingType::kNone ||
                           (simple.selector_list &&
                            RefersToScope(*simple.selector_list));
                  });
            });
      });
}

}  // namespace

StyleScopeActivations::StyleScopeActivations(const SelectorChecker& checker,
                                             const Node* tree_root,
                                             const StyleTarget& target)
    : checker_(checker), tree_root_(tree_root), target_(target) {}

StyleScopeActivations::~StyleScopeActivations() = default;

base::span<const StyleScopeActivation> StyleScopeActivations::Of(
    const StyleScope& scope,
    const Element* implicit_root) {
  const std::pair key(&scope, implicit_root);
  auto found = cache_.find(key);
  if (found == cache_.end()) {
    found = cache_.emplace(key, Calculate(scope, implicit_root)).first;
  }
  return found->second;
}

// CalculateActivations().
StyleScopeActivations::Activations StyleScopeActivations::Calculate(
    const StyleScope& scope,
    const Element* implicit_root) {
  const StyleScopeActivation tree{.root = tree_root_, .proximity = 0};
  const base::span<const StyleScopeActivation> outer =
      scope.parent ? Of(*scope.parent, implicit_root)
                   : base::span_from_ref(tree);
  if (outer.empty()) {
    return {};
  }

  // The target and what is around it, up to the top of the outer scope.
  CPPGC_PLUGIN_IGNORE("The target's tree holds them.")
  std::vector<const Element*> chain;
  const Element* const ceiling = ActivationCeiling(outer.front());
  for (const Element* element = target_.element; element;
       element = element == target_.element && target_.shadow_host
                     ? target_.shadow_host
                     : element->ParentOrShadowHostElement()) {
    chain.push_back(element);
    if (element == ceiling) {
      break;
    }
  }

  const CssSelectorList* const start = scope.rule->Start();
  const CssSelectorList* const limit = scope.rule->Limit();
  const bool limit_has_scope = limit && RefersToScope(*limit);
  const bool start_has_scope = start && RefersToScope(*start);
  const auto is_limit = [&](const Element& element, const Node* root) {
    return limit && checker_.WithScope(root).MatchesList(*limit, element);
  };
  Activations activations;
  int distance = base::checked_cast<int>(chain.size());
  for (const Element* const element : std::views::reverse(chain)) {
    --distance;
    // Those of the parent are there still, unless this element ends them.
    if (limit_has_scope) {
      std::erase_if(activations, [&](const StyleScopeActivation& activation) {
        return is_limit(*element, activation.root);
      });
    } else if (is_limit(*element, /*root=*/nullptr)) {
      activations.clear();
      continue;
    }
    const bool is_root =
        start ? std::ranges::any_of(start_has_scope ? outer : outer.first(1u),
                                    [&](const StyleScopeActivation& around) {
                                      return checker_.WithScope(around.root)
                                          .MatchesList(*start, *element);
                                    })
              : element == implicit_root;
    // A root can end its own scope, as in @scope (.a) to (.a).
    if (is_root && !is_limit(*element, element)) {
      activations.push_back({.root = element, .proximity = distance});
    }
  }
  return activations;
}

}  // namespace mitto
