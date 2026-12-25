// Copyright (C) 2006 Apple Computer, Inc.
// Copyright (C) 2012 Nokia Corporation and/or its subsidiary(-ies)
// Copyright (C) 2006, 2008, 2011 Apple Inc. All rights reserved.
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
// Copyright (C) 2012 Google Inc. All rights reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions are
// met:
//
//     * Redistributions of source code must retain the above copyright
// notice, this list of conditions and the following disclaimer.
//     * Neither the name of Google Inc. nor the names of its
// contributors may be used to endorse or promote products derived from
// this software without specific prior written permission.
//
// THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS
// "AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT
// LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR
// A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT
// OWNER OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL,
// SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT
// LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE,
// DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
// THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.

#include "mitto/layout/hit_test_result.h"

#include <algorithm>

#include "base/check.h"
#include "mitto/dom/element.h"
#include "mitto/dom/node.h"
#include "mitto/dom/pseudo_element.h"
#include "mitto/style/computed_style_constants.h"

namespace mitto {

namespace {

PseudoElement* AsPseudoElement(Node* node) {
  return node && node->IsElementNode() && node->GetPseudoId() != kPseudoIdNone
             ? static_cast<PseudoElement*>(node)
             : nullptr;
}

// PseudoElement::InnerNodeForHitTesting(): the element that a pseudo-element
// is of, through the pseudo-elements of pseudo-elements, by the parent that
// the box tree gave it.
Node* InnerNodeForHitTesting(PseudoElement& pseudo_element) {
  Node* const parent = pseudo_element.BoxState().parent.Get();
  if (PseudoElement* const pseudo_parent = AsPseudoElement(parent)) {
    return InnerNodeForHitTesting(*pseudo_parent);
  }
  return parent;
}

// PseudoElement::SupportsHitTesting(), with the features of Chrome 157 that
// it reads on.
bool SupportsHitTesting(PseudoId pseudo_id) {
  switch (pseudo_id) {
    case kPseudoIdBackdrop:
    case kPseudoIdBefore:
    case kPseudoIdAfter:
    case kPseudoIdMarker:
      return true;
    default:
      return false;
  }
}

}  // namespace

HitTestResult::HitTestResult(const HitTestRequest& other_request,
                             const HitTestLocation& location)
    : hit_test_request_(other_request),
      point_in_inner_node_frame_(location.Point()) {}

HitTestResult::HitTestResult(const HitTestResult& other) = default;

HitTestResult::~HitTestResult() = default;

HitTestResult& HitTestResult::operator=(const HitTestResult& other) = default;

Element* HitTestResult::InnerPossiblyPseudoElement() const {
  if (PseudoElement* const pseudo =
          AsPseudoElement(inner_possibly_pseudo_node_);
      pseudo && SupportsHitTesting(pseudo->GetPseudoId())) {
    return pseudo;
  }
  return inner_element_;
}

void HitTestResult::SetNodeAndPosition(Node* node,
                                       const PhysicalBoxFragment* box_fragment,
                                       const PhysicalOffset& position) {
  local_point_ = position;
  SetInnerNode(node);
}

void HitTestResult::SetInnerNode(Node* n) {
  if (!n) {
    inner_possibly_pseudo_node_ = nullptr;
    inner_node_ = nullptr;
    inner_element_ = nullptr;
    return;
  }

  inner_possibly_pseudo_node_ = n;
  // InnerNodeForHitTesting() always resolves to the originating DOM element for
  // any pseudo-element. inner_node_ is therefore always a non-pseudo Element.
  // The raw pseudo is kept in inner_possibly_pseudo_node_ and exposed via
  // InnerPossiblyPseudoElement() for hover/active state and event dispatch.
  if (PseudoElement* const pseudo_element = AsPseudoElement(n)) {
    n = InnerNodeForHitTesting(*pseudo_element);
  }
  inner_node_ = n;
  // An image map's area would take the place of the image here, but images
  // have no map of areas that a hit finds.
  if (inner_node_ && inner_node_->IsElementNode()) {
    inner_element_ = static_cast<Element*>(inner_node_);
  } else {
    inner_element_ =
        inner_node_ ? inner_node_->FlatTreeParentElement() : nullptr;
  }
}

HitTestResult::ListBasedBehavior
HitTestResult::AddNodeToListBasedTestResultInternal(Node* node) {
  // If not a list-based test, stop testing because the hit has been found.
  if (!GetHitTestRequest().ListBased()) {
    return {false, kStopHitTesting};
  }

  if (!node) {
    return {false, kContinueHitTesting};
  }

  AddToList(node);
  if (GetHitTestRequest().PenetratingList()) {
    return {false, kContinueHitTesting};
  }

  // The second argument will be ignored.
  return {true, kContinueHitTesting};
}

ListBasedHitTestBehavior HitTestResult::AddNodeToListBasedTestResult(
    Node* node,
    const HitTestLocation& location,
    const PhysicalRect& rect) {
  const ListBasedBehavior behavior = AddNodeToListBasedTestResultInternal(node);
  if (!behavior.should_check_containment) {
    return behavior.behavior;
  }
  return rect.Contains(location.BoundingBox()) ? kStopHitTesting
                                               : kContinueHitTesting;
}

ListBasedHitTestBehavior HitTestResult::AddNodeToListBasedTestResult(
    Node* node,
    const HitTestLocation& location,
    const gfx::QuadF& quad) {
  const ListBasedBehavior behavior = AddNodeToListBasedTestResultInternal(node);
  if (!behavior.should_check_containment) {
    return behavior.behavior;
  }
  return quad.ContainsQuad(gfx::QuadF(gfx::RectF(location.BoundingBox())))
             ? kStopHitTesting
             : kContinueHitTesting;
}

void HitTestResult::Append(const HitTestResult& other) {
  DCHECK(GetHitTestRequest().ListBased());

  if (!inner_node_ && other.InnerNode()) {
    inner_node_ = other.InnerNode();
    inner_element_ = other.InnerElement();
    inner_possibly_pseudo_node_ = other.InnerPossiblyPseudoNode();
    local_point_ = other.LocalPoint();
    point_in_inner_node_frame_ = other.point_in_inner_node_frame_;
  }

  for (Node* const node : other.list_based_test_result_) {
    AddToList(node);
  }
}

void HitTestResult::AddToList(Node* node) {
  if (listed_nodes_.insert(node).second) {
    list_based_test_result_.push_back(node);
  }
}

}  // namespace mitto
