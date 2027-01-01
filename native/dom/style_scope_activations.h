// Copyright 2023 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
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
#include "v8/include/cppgc/macros.h"

namespace mitto {

class Element;
class Node;
struct StyleScope;

// A scope that an element is in.
struct StyleScopeActivation {
  // What :scope is.
  CPPGC_PLUGIN_IGNORE("The target holds it, or the trees around it do.")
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
  CPPGC_PLUGIN_IGNORE("The tree's ScopedStyleResolver holds the roots.")
  std::map<std::pair<const StyleScope*, const Element*>, Activations> cache_;
};

}  // namespace mitto

#endif  // MITTO_DOM_STYLE_SCOPE_ACTIVATIONS_H_
