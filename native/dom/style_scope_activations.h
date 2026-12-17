// Copyright 2023 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The scopes of @scope rules that an element is in:
// https://drafts.csswg.org/css-cascade-6/#in-scope
//
// Upstream: third_party/blink/renderer/core/css/style_scope_frame.h
// Upstream: third_party/blink/renderer/core/css/selector_checker.cc

#ifndef MITTO_DOM_STYLE_SCOPE_ACTIVATIONS_H_
#define MITTO_DOM_STYLE_SCOPE_ACTIVATIONS_H_

#include <map>
#include <utility>
#include <vector>

#include "base/containers/span.h"
#include "base/memory/raw_ptr.h"
#include "base/memory/stack_allocated.h"
#include "mitto/dom/selector_checker.h"

namespace mitto {

class Element;
class Node;
struct StyleScope;

// A scope that an element is in.
struct StyleScopeActivation {
  // What :scope is.
  raw_ptr<const Node> root;
  // How many generations the element is from there.
  int proximity;
};

class StyleScopeActivations {
  STACK_ALLOCATED();

 public:
  // For the rules of one tree, whose `checker` this is, and one target.
  // `target` must outlive this.
  StyleScopeActivations(const SelectorChecker& checker,
                        const Node* tree_root,
                        const StyleTarget& target);
  StyleScopeActivations(const StyleScopeActivations&) = delete;
  StyleScopeActivations& operator=(const StyleScopeActivations&) = delete;
  ~StyleScopeActivations();

  // EnsureActivations(): the scopes of the rule that the target is in, with the
  // nearest one last. `implicit_root` is the root of those without a selector
  // for it in the same sheet, or null for none.
  // https://drafts.csswg.org/css-cascade-6/#implicit-scope
  base::span<const StyleScopeActivation> Of(const StyleScope& scope,
                                            const Element* implicit_root);

 private:
  using Activations = std::vector<StyleScopeActivation>;

  Activations Calculate(const StyleScope& scope, const Element* implicit_root);

  const SelectorChecker& checker_;
  const Node* const tree_root_;
  const StyleTarget& target_;
  // Two sheets can have the same scopes, with a root each.
  std::map<std::pair<const StyleScope*, const Element*>, Activations> cache_;
};

}  // namespace mitto

#endif  // MITTO_DOM_STYLE_SCOPE_ACTIVATIONS_H_
