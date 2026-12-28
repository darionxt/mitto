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
// Copyright 2021 The Chromium Authors
// Copyright 2015 The Chromium Authors
// Copyright 2024 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Matches an element against the selectors that the selector parser makes, as
// Blink's SelectorChecker does: in its mode for queries, for querySelector(),
// matches() and closest(), and in its mode for style, for the rules that apply
// to an element or to one of its pseudo-elements.
//
// It matches each complex selector from right to left, with Blink's statuses
// that stop a search early: a compound that fails for an element fails for
// its siblings too past a child combinator, and everything fails once no
// ancestor matches past a descendant combinator. The pseudo-classes that
// read an element's state, such as :checked or :dir(), are answered by
// pseudo_class_state.h, and those that need style, layout, focus or input,
// such as :hover, give what Chrome gives a page that has none of them.
//
// A pseudo-element matches no element in a query. For style it either stands
// for an element in another tree, which the selectors before it reach with a
// combinator of its own (CssImplicitCombinator), or is at the end of the
// selector and says which pseudo-element the rule is for.
//
// Upstream: third_party/blink/renderer/core/css/selector_checker.cc
// Upstream: third_party/blink/renderer/core/css/check_pseudo_has_argument_context.cc
// Upstream: third_party/blink/renderer/core/dom/nth_index_cache.cc
// Upstream: third_party/blink/renderer/core/dom/scroll_button_pseudo_element.cc

#ifndef MITTO_DOM_SELECTOR_CHECKER_H_
#define MITTO_DOM_SELECTOR_CHECKER_H_

#include <stddef.h>

#include <string>
#include <string_view>

#include "base/containers/span.h"
#include "base/memory/raw_ptr.h"
#include "base/memory/stack_allocated.h"
#include "mitto/css/css_selector.h"
#include "mitto/style/computed_style_constants.h"

namespace mitto {

class ComputedStyle;
class Element;
class Node;
class PartNames;

// What a selector can ask of a scrollbar after ::-webkit-scrollbar. No pointer
// is over one or presses one here.
struct ScrollbarState {
  bool is_horizontal = false;
  // Whether there is something to scroll to along it.
  bool is_enabled = true;
  // Whether the other scrollbar, or a resizer, keeps it from the corner.
  bool is_corner_visible = false;
};

// What style is worked out for: an element, or a pseudo-element of it.
struct StyleTarget {
  STACK_ALLOCATED();

 public:
  const Element* element;
  // Null, unless `element` stands for one in the user agent's shadow tree of
  // this host, as ::placeholder is. A Page makes no such trees, so that it is
  // in none, and selectors find it by Blink's ShadowPseudoId(), such as
  // "-webkit-input-placeholder".
  const Element* shadow_host = nullptr;
  std::u16string_view shadow_pseudo_id;
  // The pseudo-elements that lead from there to the one whose style it is:
  // both of ::before::marker, and none for the element itself.
  base::span<const PseudoId> pseudo_elements;
  // The name in the parentheses of ::highlight() or of a view transition's
  // pseudo-element, and the latter's classes.
  std::u16string_view pseudo_argument;
  base::span<const std::u16string> view_transition_classes;
  // The style of what a ::scroll-button() is one of, by which left and its kin
  // are the start or the end of an axis.
  const ComputedStyle* scroll_container_style = nullptr;
  // The scrollbar that ::-webkit-scrollbar stands for, or null where a script
  // asks for its style alone.
  const ScrollbarState* scrollbar = nullptr;
};

// What the direction in ::scroll-button(), or its "*", stands for in the
// writing mode of `style`, the scroll container's, or in that of the initial
// style for null:
// ScrollButtonPseudoElement::PseudoIdFromScrollButtonArgument().
PseudoId PseudoIdOfScrollButton(std::u16string_view direction,
                                const ComputedStyle* style);

class SelectorChecker {
 public:
  // What a selector that matches says of the pseudo-element that it is for.
  struct StyleMatch {
    STACK_ALLOCATED();

   public:
    // kPseudoIdNone if the rule is for the target, or else the pseudo-element
    // of the target that it is for.
    PseudoId dynamic_pseudo = kPseudoIdNone;
    // The name in ::highlight(), or "" for its "*", if that is the one.
    const std::u16string* highlight_name = nullptr;
  };

  // `scope` is what :scope and & match: the element, or for a document the
  // document element. It is the node that querySelector() was called on, or
  // the element of matches() and closest(). If it is in a shadow tree, or is
  // its root, selectors match in the context of that shadow tree, as Blink's
  // SelectorQuery gives the checker its tree scope: the host is the top of
  // the tree, and only :host and :host-context() match it.
  explicit SelectorChecker(const Node* scope);
  // For the rules of a style sheet in the tree of which `tree_root` is the
  // root, a document or a shadow root, or of the user agent or user for null.
  // `part_names` are the names that ::part() finds the element by in that tree,
  // or null for none.
  static SelectorChecker ForStyle(const Node* tree_root,
                                  const PartNames* part_names);
  // The same, but for what :scope and & match, which is `scope` if it is an
  // element: the root of an @scope.
  SelectorChecker WithScope(const Node* scope) const;

  // Whether a rule with `complex` applies to `target`, or to a pseudo-element
  // of it, which `match` says.
  bool MatchesForStyle(const CssComplexSelector& complex,
                       const StyleTarget& target,
                       StyleMatch& match) const;
  // Whether `element` matches a selector of `list`.
  bool MatchesList(const CssSelectorList& list, const Element& element) const;
  // Whether `element` matches `complex`.
  bool Matches(const CssComplexSelector& complex, const Element& element) const;

 private:
  enum class MatchStatus {
    kMatches,
    kFailsLocally,
    kFailsAllSiblings,
    kFailsCompletely,
  };

  enum class Mode { kQuery, kStyle };

  struct Context {
    STACK_ALLOCATED();

   public:
    const CssComplexSelector* complex;
    // The compound to match `element` against, counted from the left, up to
    // this one of its simple selectors. What matches one element begins with
    // the last pseudo-element before there that has a combinator of its own.
    size_t index;
    size_t end;
    const Element* element;
    // The anchor of the :has() whose argument this is, or null.
    const Element* relative_anchor = nullptr;
    // Whether the selector is in the parentheses of another, where no
    // pseudo-element can match.
    bool is_nested = false;
    // The pseudo-element of the target, not of `element`, that a pseudo-class
    // after it is about.
    PseudoId pseudo_id = kPseudoIdNone;
    // What a rule's style is for and what it says, at the end of its selector,
    // and null everywhere else.
    const StyleTarget* target = nullptr;
    StyleMatch* match = nullptr;
  };

  SelectorChecker(Mode mode,
                  const Node* tree_root,
                  const Node* scope,
                  const PartNames* part_names);

  MatchStatus MatchSelector(const Context& context) const;
  MatchStatus MatchForRelation(const Context& context) const;
  MatchStatus MatchForImplicitCombinator(CssImplicitCombinator combinator,
                                         const Context& context) const;
  // At the end of a rule's selector, where pseudo-elements may stand. If
  // `ends_here`, the selectors to the left do not count.
  MatchStatus MatchTarget(base::span<const CssSimpleSelector> simples,
                          const Context& context,
                          bool& ends_here) const;
  bool MatchesSimple(const CssSimpleSelector& simple,
                     const Context& context) const;
  bool CheckOne(const CssSimpleSelector& selector,
                const Context& context) const;
  // A pseudo-element with a combinator of its own.
  bool CheckPseudoElement(const CssSimpleSelector& selector,
                          const Context& context) const;
  bool CheckPseudoClass(const CssSimpleSelector& selector,
                        const Context& context) const;
  // Whether :hover or :active, which `selector` is, counts where the document
  // is in quirks mode.
  static bool ShouldMatchHoverOrActive(const CssSimpleSelector& selector,
                                       const Context& context);
  bool MatchesAnyInList(const CssSelectorList& list,
                        const Context& context) const;
  bool CheckPseudoHas(const CssSimpleSelector& selector,
                      const Element& anchor) const;
  bool CheckPseudoScope(const Element& element) const;
  // Whether the siblings after `element` are known, as they must be for style.
  bool AreLaterSiblingsKnown(const Element& element) const;
  // Blink's FeaturelessMatch: how a selector matches the host in the context
  // of its shadow tree, where it is featureless.
  enum class HostMatch { kMatches, kFails, kUnknown };
  HostMatch MatchHostCompound(const CssCompoundSelector& compound,
                              const Context& context) const;
  HostMatch MatchHostInList(const CssSelectorList& list,
                            const Context& context) const;
  HostMatch MatchHostSimple(const CssSimpleSelector& simple,
                            const Context& context) const;
  // Blink's CheckPseudoHost() and :host-context().
  bool CheckPseudoHost(const CssSimpleSelector& selector,
                       const Element& element) const;
  bool CheckPseudoHostContext(const CssSimpleSelector& selector,
                              const Element& element) const;
  // Blink's ParentElement() and PreviousSiblingElement() for the
  // combinators: they go from a shadow tree's top to its host, and stop at
  // the host, in the context of a shadow tree.
  const Element* ParentForMatching(const Element& element) const;
  const Element* PreviousSiblingForMatching(const Element& element) const;
  // The position of `element` among its element siblings, from the first or
  // the last, counting only those that `filter` matches, if it is given, or
  // those of its type.
  unsigned NthIndex(const Element& element,
                    const CssSelectorList* filter,
                    bool of_type,
                    bool from_end,
                    const Context& context) const;

  const Mode mode_;
  // The root of the tree that a style sheet is of, or `scope_`.
  const raw_ptr<const Node> tree_root_;
  const raw_ptr<const Node> scope_;
  // The host of the shadow tree whose context selectors match in, or null.
  const raw_ptr<const Element> shadow_host_;
  const raw_ptr<const PartNames> part_names_;
};

}  // namespace mitto

#endif  // MITTO_DOM_SELECTOR_CHECKER_H_
