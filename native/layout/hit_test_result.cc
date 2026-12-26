// Copyright (C) 2006 Apple Computer, Inc.
// Copyright (C) 2012 Nokia Corporation and/or its subsidiary(-ies)
// Copyright (C) 2006, 2008, 2011 Apple Inc. All rights reserved.
// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
//           (C) 2007 David Smith (catfish.man@gmail.com)
// Copyright (C) 2003, 2004, 2005, 2006, 2007, 2008, 2009, 2010, 2011 Apple Inc.
// All rights reserved.
// Copyright (C) Research In Motion Limited 2010. All rights reserved.
// Copyright (C) 2006, 2007 Apple Inc. All rights reserved.
//           (C) 2008 Torch Mobile Inc. All rights reserved.
//               (http://www.torchmobile.com/)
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
#include <vector>

#include "base/check.h"
#include "mitto/dom/element.h"
#include "mitto/dom/first_letter_pseudo_element.h"
#include "mitto/dom/html_area_element.h"
#include "mitto/dom/html_elements.h"
#include "mitto/dom/html_image_element.h"
#include "mitto/dom/node.h"
#include "mitto/dom/position.h"
#include "mitto/dom/pseudo_element.h"
#include "mitto/dom/text_control_element.h"
#include "mitto/dom/text_control_inner_elements.h"
#include "mitto/layout/casting.h"
#include "mitto/layout/geometry/physical_rect.h"
#include "mitto/layout/layout_box.h"
#include "mitto/layout/layout_object.h"
#include "mitto/layout/layout_text_fragment.h"
#include "mitto/layout/map_coordinates.h"
#include "mitto/layout/physical_box_fragment.h"
#include "mitto/layout/position_for_point.h"
#include "mitto/style/computed_style_constants.h"
#include "ui/gfx/geometry/rect.h"

namespace mitto {

namespace {

PseudoElement* AsPseudoElement(Node* node) {
  return node && node->IsElementNode() && node->GetPseudoId() != kPseudoIdNone
             ? static_cast<PseudoElement*>(node)
             : nullptr;
}

// The inner editor of the text control that `node` is, or null.
const TextControlInnerEditorElement* InnerEditorOf(Node& node) {
  const TextControlElement* const control =
      node.IsElementNode() ? AsTextControl(static_cast<Element&>(node))
                           : nullptr;
  return control ? control->InnerEditorElement() : nullptr;
}

// FirstLetterPseudoElement::InnerNodeForHitTesting().
Node* InnerNodeForHitTesting(FirstLetterPseudoElement& first_letter) {
  // When we hit a first letter during hit testing, hover state and events
  // should be triggered on the parent of the real text node where the first
  // letter is taken from. The first letter may not come from a real node - for
  // quotes and generated text in ::before/::after. In that case walk up the
  // layout tree to find the closest ancestor which is not anonymous. Note that
  // display:contents will not be skipped since we generate anonymous
  // LayoutInline boxes for ::before/::after with display:contents.
  const LayoutObject* const remaining_text =
      first_letter.RemainingTextLayoutObject();
  DCHECK(remaining_text);
  const LayoutObject* layout_object = remaining_text;
  while (layout_object->IsAnonymous()) {
    layout_object = layout_object->Parent();
    DCHECK(layout_object);
  }
  Node* const node = layout_object->GetNode();
  DCHECK(node);
  if (layout_object == remaining_text) {
    // The text containing the first-letter is a real node, return its flat tree
    // parent. If we used the layout tree parent, we would have incorrectly
    // skipped display:contents ancestors.
    return node->FlatTreeParent();
  }
  if (AsPseudoElement(node)) {
    // ::first-letter in generated content for ::before/::after. Use pseudo-
    // element parent.
    return node->BoxState().parent.Get();
  }
  return node;
}

// PseudoElement::InnerNodeForHitTesting(): the element that a pseudo-element
// is of, through the pseudo-elements of pseudo-elements, by the parent that
// the box tree gave it.
Node* InnerNodeForHitTesting(PseudoElement& pseudo_element) {
  if (pseudo_element.GetPseudoId() == kPseudoIdFirstLetter) {
    return InnerNodeForHitTesting(
        static_cast<FirstLetterPseudoElement&>(pseudo_element));
  }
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

// cc::Region::Contains() of a region that is the union of `rects`.
bool RegionContains(const std::vector<gfx::Rect>& rects,
                    const gfx::Rect& rect) {
  if (rect.IsEmpty()) {
    return false;
  }
  // Each cell between the edges of the rects is in one of them or in none.
  std::vector<int> xs = {rect.x(), rect.right()};
  std::vector<int> ys = {rect.y(), rect.bottom()};
  for (const gfx::Rect& region_rect : rects) {
    xs.push_back(std::clamp(region_rect.x(), rect.x(), rect.right()));
    xs.push_back(std::clamp(region_rect.right(), rect.x(), rect.right()));
    ys.push_back(std::clamp(region_rect.y(), rect.y(), rect.bottom()));
    ys.push_back(std::clamp(region_rect.bottom(), rect.y(), rect.bottom()));
  }
  std::ranges::sort(xs);
  std::ranges::sort(ys);
  for (size_t i = 0; i + 1 < xs.size(); ++i) {
    if (xs[i] == xs[i + 1]) {
      continue;
    }
    for (size_t j = 0; j + 1 < ys.size(); ++j) {
      if (ys[j] == ys[j + 1]) {
        continue;
      }
      const gfx::Rect cell(xs[i], ys[j], xs[i + 1] - xs[i], ys[j + 1] - ys[j]);
      if (std::ranges::none_of(rects, [&](const gfx::Rect& region_rect) {
            return region_rect.Contains(cell);
          })) {
        return false;
      }
    }
  }
  return true;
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

PositionWithAffinity HitTestResult::GetPosition() const {
  Node* const node = inner_possibly_pseudo_node_;
  if (!node) {
    return PositionWithAffinity();
  }
  const LayoutObject* const layout_object = node->GetLayoutObject();
  if (!layout_object) {
    return PositionWithAffinity();
  }

  // The Runtime has no display locks, which Blink gives the start of the node
  // of a locked layout object here.

  if (PseudoElement* const pseudo = AsPseudoElement(node)) {
    // Pseudo-elements can't serve as caret anchors. Blink moves the position
    // in the originating element to the first or last place where a caret
    // may be, with MostForwardCaretPosition() or MostBackwardCaretPosition(),
    // which this does not call yet: a Known Gap.
    switch (pseudo->GetPseudoId()) {
      case kPseudoIdBefore:
      case kPseudoIdMarker:
        // Map to the beginning of the originating element.
        return PositionWithAffinity(
            Position::FirstPositionInNode(*InnerNodeForHitTesting(*pseudo)));
      case kPseudoIdAfter:
        // Map to the end of the originating element.
        return PositionWithAffinity(
            Position::LastPositionInNode(*InnerNodeForHitTesting(*pseudo)));
      case kPseudoIdCheckMark:
        return PositionWithAffinity(
            Position::FirstPositionInNode(*inner_node_));
      default:
        break;
    }
  }

  if (const TextControlInnerEditorElement* const inner_editor =
          InnerEditorOf(*node)) {
    // HitInnerEditorElement(): a hit of a text control's own box, such as one
    // over its padding or its placeholder, is one of its inner editor.
    const LayoutObject* const editor_object = inner_editor->GetLayoutObject();
    const auto* const box = DynamicTo<LayoutBox>(layout_object);
    if (editor_object && box) {
      return PositionForPoint(
          *editor_object,
          LocalPoint() -
              LocalToAncestorPoint(*editor_object, PhysicalOffset(), box));
    }
  }

  return PositionForPoint(*layout_object, LocalPoint());
}

void HitTestResult::SetNodeAndPosition(Node* node,
                                       const PhysicalBoxFragment* box_fragment,
                                       const PhysicalOffset& position) {
  local_point_ = position;
  if (box_fragment) {
    local_point_ += box_fragment->OffsetFromOwnerLayoutBox();
  }
  SetInnerNode(node);
}

HTMLAreaElement* HitTestResult::ImageAreaForImage() const {
  if (!inner_node_ || !inner_node_->IsElementNode()) {
    return nullptr;
  }
  // Blink takes a node of an image's user agent tree for the image too, which
  // no image has here.
  auto& element = static_cast<Element&>(*inner_node_);
  if (!element.HasHTMLTagName(u"img")) {
    return nullptr;
  }
  const auto* const box = DynamicTo<LayoutBox>(element.GetLayoutObject());
  if (!box) {
    return nullptr;
  }
  const HTMLMapElement* const map =
      static_cast<HTMLImageElement&>(element).GetImageMap();
  return map ? map->AreaForPoint(LocalPoint(), *box) : nullptr;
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
  if (HTMLAreaElement* const area = ImageAreaForImage()) {
    inner_node_ = area;
    inner_possibly_pseudo_node_ = area;
  }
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
    const std::vector<gfx::Rect>& region) {
  const ListBasedBehavior behavior = AddNodeToListBasedTestResultInternal(node);
  if (!behavior.should_check_containment) {
    return behavior.behavior;
  }
  return RegionContains(region, ToEnclosingRect(location.BoundingBox()))
             ? kStopHitTesting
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
