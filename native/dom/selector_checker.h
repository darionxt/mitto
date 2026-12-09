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
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Matches an element against the selectors that the selector parser makes,
// as Blink's SelectorChecker matches them for querySelector(), matches() and
// closest(), in its mode for queries.
//
// It matches each complex selector from right to left, with Blink's statuses
// that stop a search early: a compound that fails for an element fails for
// its siblings too past a child combinator, and everything fails once no
// ancestor matches past a descendant combinator. The pseudo-classes that
// read an element's state, such as :checked or :dir(), are answered by
// pseudo_class_state.h, and those that need style, layout, focus or input,
// such as :hover, give what Chrome gives a page that has none of them. A
// pseudo-element matches no element.
//
// Upstream: third_party/blink/renderer/core/css/selector_checker.cc
// Upstream: third_party/blink/renderer/core/css/check_pseudo_has_argument_context.cc
// Upstream: third_party/blink/renderer/core/dom/nth_index_cache.cc

#ifndef MITTO_DOM_SELECTOR_CHECKER_H_
#define MITTO_DOM_SELECTOR_CHECKER_H_

#include "base/memory/raw_ptr.h"
#include "mitto/css/css_selector.h"

namespace mitto {

class Element;
class Node;

class SelectorChecker {
 public:
  // `scope` is what :scope and & match: the element, or for a document the
  // document element. It is the node that querySelector() was called on, or
  // the element of matches() and closest(). If it is in a shadow tree, or is
  // its root, selectors match in the context of that shadow tree, as Blink's
  // SelectorQuery gives the checker its tree scope: the host is the top of
  // the tree, and only :host and :host-context() match it.
  explicit SelectorChecker(const Node* scope);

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

  struct Context {
    raw_ptr<const CssComplexSelector> complex;
    // The compound to match `element` against, counted from the left.
    size_t index;
    raw_ptr<const Element> element;
    // The anchor of the :has() whose argument this is, or null.
    raw_ptr<const Element> relative_anchor;
  };

  MatchStatus MatchSelector(const Context& context) const;
  MatchStatus MatchForRelation(const Context& context) const;
  bool MatchesCompound(const CssCompoundSelector& compound,
                       const Context& context) const;
  bool CheckOne(const CssSimpleSelector& selector,
                const Context& context) const;
  bool CheckPseudoClass(const CssSimpleSelector& selector,
                        const Context& context) const;
  bool MatchesAnyInList(const CssSelectorList& list,
                        const Context& context) const;
  bool CheckPseudoHas(const CssSimpleSelector& selector,
                      const Element& anchor) const;
  bool CheckPseudoScope(const Element& element) const;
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

  const raw_ptr<const Node> scope_;
  // The host of the shadow tree whose context selectors match in, or null.
  const raw_ptr<const Element> shadow_host_;
};

}  // namespace mitto

#endif  // MITTO_DOM_SELECTOR_CHECKER_H_
