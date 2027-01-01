// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
// Copyright (C) 2003, 2004, 2005, 2006, 2007, 2008, 2009, 2010, 2011 Apple Inc.
// All rights reserved.
// Copyright (C) 2013 Google Inc. All rights reserved.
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
// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The declarations that apply to an element or to a pseudo-element of it, in
// the order in which the cascade takes them.
//
// Upstream: third_party/blink/renderer/core/css/resolver/match_result.h
// Upstream: third_party/blink/renderer/core/css/resolver/match_result.cc
// Upstream: third_party/blink/renderer/core/css/resolver/cascade_origin.h

#ifndef MITTO_STYLE_MATCH_RESULT_H_
#define MITTO_STYLE_MATCH_RESULT_H_

#include <stddef.h>
#include <stdint.h>

#include <vector>

#include "base/memory/scoped_refptr.h"
#include "base/memory/stack_allocated.h"
#include "mitto/css/css_property_value_set.h"
#include "mitto/style/cascade_layer.h"
#include "mitto/style/computed_style_constants.h"
#include "mitto/style/rule_set.h"
#include "v8/include/cppgc/macros.h"

namespace mitto {

class Node;

// Who a declaration comes from, in the order of the cascade:
// https://drafts.csswg.org/css-cascade-5/#cascading-origins
enum class CascadeOrigin : uint8_t {
  kNone = 0,
  kUserAgent = 1,
  kUser = 2,
  kAuthorPresentationalHint = 3,
  kAuthor = 4,
  kAnimation = 5,
  // Above important declarations too, which count with the low four bits of
  // their origin inverted: those of the user agent win over the user's, and
  // they over the author's, which win over an animation.
  kTransition = 0b10000,
};

struct MatchedProperties {
  scoped_refptr<const CssPropertyValueSet> properties;
  CascadeOrigin origin = CascadeOrigin::kNone;
  // Which of the trees the declarations come from, from that of the host
  // inwards. A normal one of a later tree wins.
  uint16_t tree_order = 0;
  uint16_t layer_order = CascadeLayerMap::kImplicitOuterLayerOrder;
  ValidPropertyFilter property_filter = ValidPropertyFilter::kNoFilter;
  // From a style attribute.
  bool is_inline_style = false;
  // From @position-try, and from position-try-fallbacks' tactics.
  bool is_try_style = false;
  bool is_try_tactics_style = false;
  bool is_svg_presentation_hint = false;
};

class MatchResult {
  STACK_ALLOCATED();

 public:
  MatchResult();
  MatchResult(const MatchResult&) = delete;
  MatchResult& operator=(const MatchResult&) = delete;
  ~MatchResult();

  // `matched` goes after those that are there, whose origin must not be a later
  // one. Its tree is the last that was begun.
  void AddMatchedProperties(MatchedProperties matched);
  // `declarations` are those of a rule, which matched after those before, or
  // what an attribute that names an image stands for.
  void DidMatchRule(const CssPropertyValueSet& declarations);
  // From here on, rules are of the sheets in the tree of `tree_root`, a
  // document or a shadow root. Nothing but the author's rules has a tree.
  void BeginAddingAuthorRulesForTreeScope(const Node& tree_root);
  void SetHasPseudoElementStyle(PseudoId pseudo) {
    pseudo_element_styles_.Set(pseudo);
  }

  // A rule in @starting-style is among them.
  void SetAffectedByStartingStyle() { affected_by_starting_style_ = true; }
  bool AffectedByStartingStyle() const { return affected_by_starting_style_; }

  const std::vector<MatchedProperties>& GetMatchedProperties() const {
    return matched_properties_;
  }
  // Which rules matched, and in what order, so that two results of an element
  // have the same number if nothing but its attributes and what is around it
  // can make a difference. Each write of an attribute that names an image gives
  // another number.
  size_t RulesHash() const { return rules_hash_; }
  // Which pseudo-elements of the element rules give a style to.
  PseudoIdFlags PseudoElementStyles() const { return pseudo_element_styles_; }
  // The tree of a `tree_order`, as tree-scoped names are looked up in it.
  // Null where no tree has the rules, as in a test.
  const Node* TreeRootFromTreeOrder(uint16_t tree_order) const {
    return tree_order < tree_roots_.size() ? tree_roots_[tree_order] : nullptr;
  }

 private:
  std::vector<MatchedProperties> matched_properties_;
  // A HeapValueVector would allocate for each style.
  CPPGC_PLUGIN_IGNORE("The element that this is for holds the trees around it.")
  std::vector<const Node*> tree_roots_;
  size_t rules_hash_ = 0;
  uint16_t current_tree_order_ = 0;
  PseudoIdFlags pseudo_element_styles_;
  bool affected_by_starting_style_ = false;
};

}  // namespace mitto

#endif  // MITTO_STYLE_MATCH_RESULT_H_
