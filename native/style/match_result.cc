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
// Copyright (C) 2013 Google Inc. All rights reserved.
// Copyright (C) 2003, 2004, 2005, 2006, 2007, 2008, 2009, 2010, 2011 Apple Inc.
// All rights reserved.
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

#include "mitto/style/match_result.h"

#include <utility>

#include "base/check_op.h"
#include "base/hash/hash.h"
#include "base/numerics/safe_conversions.h"

namespace mitto {

MatchResult::MatchResult() = default;
MatchResult::~MatchResult() = default;

void MatchResult::AddMatchedProperties(MatchedProperties matched) {
  DCHECK(matched.origin != CascadeOrigin::kNone);
  DCHECK(matched_properties_.empty() ||
         matched_properties_.back().origin <= matched.origin);
  DCHECK(tree_roots_.empty() || matched.origin == CascadeOrigin::kAuthor);
  matched.tree_order = current_tree_order_;
  matched_properties_.push_back(std::move(matched));
}

void MatchResult::DidMatchRule(const CssPropertyValueSet& declarations) {
  rules_hash_ = base::HashCombine(rules_hash_, declarations.id());
}

void MatchResult::BeginAddingAuthorRulesForTreeScope(const Node& tree_root) {
  current_tree_order_ = base::saturated_cast<uint16_t>(tree_roots_.size());
  tree_roots_.push_back(&tree_root);
}

}  // namespace mitto
