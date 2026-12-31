// Copyright 2015 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Copyright (C) 2017 Google Inc. All rights reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions are
// met:
//
//     * Redistributions of source code must retain the above copyright
// notice, this list of conditions and the following disclaimer.
//     * Redistributions in binary form must reproduce the above
// copyright notice, this list of conditions and the following disclaimer
// in the documentation and/or other materials provided with the
// distribution.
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
//
// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
//           (C) 2000 Dirk Mueller (mueller@kde.org)
//           (C) 2004 Allan Sandfeld Jensen (kde@carewolf.com)
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2011 Apple Inc.
//               All rights reserved.
// Copyright (C) 2009 Google Inc. All rights reserved.
// Copyright (C) 2009 Torch Mobile Inc. All rights reserved.
//               (http://www.torchmobile.com/)
//           (C) 2005 Allan Sandfeld Jensen (kde@carewolf.com)
//           (C) 2005, 2006 Samuel Weinig (sam.weinig@gmail.com)
// Copyright (C) 2005, 2006, 2007, 2008, 2009, 2010 Apple Inc.
//               All rights reserved.
// Copyright (C) 2013 Adobe Systems Incorporated. All rights reserved.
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

#include "mitto/layout/scroll_anchor.h"

#include <algorithm>
#include <optional>
#include <set>
#include <string_view>
#include <utility>
#include <vector>

#include "base/check_op.h"
#include "base/containers/adapters.h"
#include "base/notreached.h"
#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/string_split.h"
#include "base/strings/string_util.h"
#include "mitto/css/computed_style_base_constants.h"
#include "mitto/css/css_serialization.h"
#include "mitto/dom/display_lock_context.h"
#include "mitto/dom/document.h"
#include "mitto/dom/editing_utilities.h"
#include "mitto/dom/element.h"
#include "mitto/dom/frame_scrolling.h"
#include "mitto/dom/heap_value_vector.h"
#include "mitto/dom/node.h"
#include "mitto/dom/selector_query.h"
#include "mitto/geometry/layout_unit.h"
#include "mitto/geometry/physical_offset.h"
#include "mitto/geometry/physical_size.h"
#include "mitto/layout/casting.h"
#include "mitto/layout/geometry/physical_rect.h"
#include "mitto/layout/geometry/writing_mode_converter.h"
#include "mitto/layout/layout_box.h"
#include "mitto/layout/layout_inline.h"
#include "mitto/layout/layout_object.h"
#include "mitto/layout/layout_text.h"
#include "mitto/layout/map_coordinates.h"
#include "mitto/layout/physical_box_fragment.h"
#include "mitto/layout/physical_fragment.h"
#include "mitto/layout/physical_fragment_link.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/computed_style_constants.h"
#include "mitto/style/length_functions.h"
#include "mitto/style/writing_direction_mode.h"
#include "ui/gfx/geometry/point_f.h"
#include "ui/gfx/geometry/quad_f.h"
#include "ui/gfx/geometry/rect_f.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/persistent.h"

namespace mitto {

namespace {

constexpr size_t kMaxSerializedSelectorLength = 500;

// Bounds of the LayoutObject relative to the scroller's visible content rect.
PhysicalRect RelativeBounds(const LayoutObject& object,
                            const LayoutBox& scroller) {
  gfx::RectF local_bounds;
  if (object.IsSVGChild() && !object.IsSVGInlineText()) {
    local_bounds = object.DecoratedBoundingBox();
  } else if (const auto* const box = DynamicTo<LayoutBox>(object)) {
    PhysicalRect physical_rect = PhysicalBorderBoxRect(*box);
    // If we clip overflow then we can use the border box as our bounds. If not,
    // we expand the bounds by the scrollable overflow.
    if (box->GetOverflowClipAxes() == kNoOverflowClip) {
      // The border box doesn't include overflow content and floats.
      physical_rect.ShiftBottomEdgeTo(std::max(
          physical_rect.Bottom(), box->ScrollableOverflowRect().Bottom()));
    }
    local_bounds = gfx::RectF(physical_rect);
  } else if (const auto* const text = DynamicTo<LayoutText>(object)) {
    local_bounds = gfx::RectF(text->PhysicalLinesBoundingBox());
  } else {
    local_bounds =
        gfx::RectF(To<LayoutInline>(object).PhysicalLinesBoundingBox());
  }
  return PhysicalRect::FastAndLossyFromRectF(
      LocalToAncestorQuad(object, gfx::QuadF(local_bounds), &scroller)
          .BoundingBox());
}

bool CandidateMayMoveWithScroller(const LayoutObject& candidate,
                                  const LayoutBox& scroller) {
  if (candidate.IsFixedPositioned() ||
      candidate.Style().HasStickyConstrainedPosition()) {
    return false;
  }
  LayoutObject::AncestorSkipInfo skip_info(&scroller);
  candidate.Container(&skip_info);
  return !skip_info.AncestorSkipped();
}

PhysicalRect GetVisibleRect(const LayoutBox& scroller) {
  PhysicalRect visible_rect = OverflowClipRect(scroller);
  const ComputedStyle& style = scroller.Style();
  visible_rect.ContractEdges(
      MinimumValueForLength(style.ScrollPaddingTop(), visible_rect.Height()),
      MinimumValueForLength(style.ScrollPaddingRight(), visible_rect.Width()),
      MinimumValueForLength(style.ScrollPaddingBottom(), visible_rect.Height()),
      MinimumValueForLength(style.ScrollPaddingLeft(), visible_rect.Width()));
  return visible_rect;
}

// The closest one that no anonymous box stands for, which a text's selector
// names.
const LayoutObject* NearestAncestorForElement(const LayoutObject& object) {
  const LayoutObject* ancestor = object.Parent();
  while (ancestor && ancestor->IsAnonymous()) {
    ancestor = ancestor->Parent();
  }
  return ancestor;
}

// The element children of `element`'s parent but itself, or none without one.
HeapValueVector<cppgc::Member<const Element>> OtherSiblings(
    const Element& element) {
  HeapValueVector<cppgc::Member<const Element>> siblings;
  const Element* const parent = element.ParentElement();
  for (const Element* sibling = parent ? parent->FirstElementChild() : nullptr;
       sibling; sibling = sibling->NextElementSibling()) {
    if (sibling != &element) {
      siblings.push_back(sibling);
    }
  }
  return siblings;
}

std::vector<std::u16string> ClassNames(const Element& element) {
  const std::u16string* const classes = element.FindAttribute(u"class");
  if (!classes) {
    return {};
  }
  // As a selector compares them.
  return base::SplitString(element.GetDocument().InQuirksMode()
                               ? base::ToLowerASCII(*classes)
                               : *classes,
                           u"\t\n\f\r ", base::KEEP_WHITESPACE,
                           base::SPLIT_WANT_NONEMPTY);
}

bool HasUniqueId(const Element& element) {
  const std::u16string* const id = element.FindAttribute(u"id");
  return id && !element.GetDocument().ContainsMultipleElementsWithId(*id);
}

// Calculate a simple selector for |element| that uniquely identifies it among
// its siblings. If present, the element's id will be used; otherwise, less
// specific selectors are preferred to more specific ones. The ordering of
// selector preference is:
// 1. ID
// 2. Tag name
// 3. Class name
// 4. nth-child
std::u16string UniqueSimpleSelectorAmongSiblings(const Element& element) {
  if (HasUniqueId(element)) {
    std::u16string selector = u"#";
    SerializeIdentifier(*element.FindAttribute(u"id"), selector);
    return selector;
  }

  const HeapValueVector<cppgc::Member<const Element>> siblings =
      OtherSiblings(element);
  if (std::ranges::none_of(siblings, [&element](const Element* sibling) {
        return sibling->LocalName() == element.LocalName() &&
               sibling->NamespaceURI() == element.NamespaceURI();
      })) {
    std::u16string selector;
    SerializeIdentifier(
        element.Prefix()
            ? base::StrCat({*element.Prefix(), u":", element.LocalName()})
            : element.LocalName(),
        selector);
    return selector;
  }

  std::set<std::u16string> names_of_siblings;
  for (const Element* const sibling : siblings) {
    const std::vector<std::u16string> names = ClassNames(*sibling);
    names_of_siblings.insert(names.begin(), names.end());
  }
  for (const std::u16string& name : ClassNames(element)) {
    if (!names_of_siblings.contains(name)) {
      // Blink does not escape it, so one that has to be is not found again.
      return base::StrCat({u".", name});
    }
  }

  unsigned index = 1;
  for (const Element* sibling = element.PreviousElementSibling(); sibling;
       sibling = sibling->PreviousElementSibling()) {
    ++index;
  }
  return base::StrCat({u":nth-child(", base::NumberToString16(index), u")"});
}

// Computes a selector that uniquely identifies |anchor_node|. This is done
// by computing a selector that uniquely identifies each ancestor among its
// sibling elements, terminating at a definitively unique ancestor. The
// definitively unique ancestor is either the first ancestor with an id or
// the root of the document. The computed selectors are chained together with
// the child combinator(>) to produce a compound selector that is
// effectively a path through the DOM tree to the node of |anchor_node|.
std::u16string ComputeUniqueSelector(const Node& anchor_node) {
  // The scroll anchor can be a pseudo-element, but pseudo-elements aren't part
  // of the DOM and can't be used as part of a selector. We fail in this case;
  // success isn't possible.
  if (anchor_node.GetPseudoId() != kPseudoIdNone) {
    return std::u16string();
  }
  // When the scroll anchor is a shadow DOM element, the selector may be applied
  // to the top document. We fail in this case. A node that has left the
  // document keeps its box until the styles are next brought up to date, where
  // Blink's loses it at once.
  if (anchor_node.IsInShadowTree() || !anchor_node.IsConnected()) {
    return std::u16string();
  }

  std::vector<std::u16string> selector_list;
  for (const Element* element = anchor_node.IsElementNode()
                                    ? static_cast<const Element*>(&anchor_node)
                                    : anchor_node.ParentElement();
       element; element = element->ParentElement()) {
    selector_list.push_back(UniqueSimpleSelectorAmongSiblings(*element));
    if (HasUniqueId(*element)) {
      break;
    }
  }
  std::u16string selector;
  // We added the selectors tree-upward order from left to right, but css
  // selectors are written tree-downward from left to right. We reverse the
  // order of iteration to get a properly ordered compound selector.
  for (const std::u16string& simple_selector : base::Reversed(selector_list)) {
    base::StrAppend(&selector,
                    {selector.empty() ? u"" : u">", simple_selector});
  }
  return selector.size() > kMaxSerializedSelectorLength ? std::u16string()
                                                        : selector;
}

}  // namespace

SerializedAnchor::SerializedAnchor() = default;
SerializedAnchor::SerializedAnchor(std::u16string selector,
                                   const ScrollOffset& offset)
    : selector(std::move(selector)), offset(offset) {}
SerializedAnchor::SerializedAnchor(const SerializedAnchor&) = default;
SerializedAnchor& SerializedAnchor::operator=(const SerializedAnchor&) =
    default;
SerializedAnchor::~SerializedAnchor() = default;

ScrollAnchor::ScrollAnchor(ScrollableArea& scroller) : scroller_(&scroller) {}

ScrollAnchor::~ScrollAnchor() = default;

void ScrollAnchor::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(scroller_);
  visitor->Trace(anchor_object_);
}

// static
void ScrollAnchor::ClearAnchorsAround(const LayoutObject& object) {
  for (const LayoutObject* ancestor = object.Parent(); ancestor;
       ancestor = ancestor->Parent()) {
    const auto* const box = DynamicTo<LayoutBox>(ancestor);
    const ScrollableArea* const area = box ? box->GetScrollableArea() : nullptr;
    if (area && area->GetScrollAnchor()) {
      area->GetScrollAnchor()->ClearSelf();
    }
  }
}

void ScrollAnchor::Clear() {
  const LayoutObject* const anchor_object = AnchorObject();
  ClearAnchorsAround(anchor_object ? *anchor_object : ScrollerBox());
}

LayoutObject* ScrollAnchor::AnchorObject() const {
  // LayoutObject::GetWeak().
  return anchor_object_ && !anchor_object_->BeingDestroyed()
             ? anchor_object_.Get()
             : nullptr;
}

void ScrollAnchor::ClearSelf() {
  anchor_object_ = nullptr;
  saved_selector_.clear();
}

LayoutBox& ScrollAnchor::ScrollerBox() const {
  return *scroller_->GetLayoutBox();
}

ScrollAnchor::Corner ScrollAnchor::CornerToAnchor() const {
  const WritingMode writing_mode = ScrollerBox().Style().GetWritingMode();
  if (IsFlippedBlocksWritingMode(writing_mode)) {
    return Corner::kTopRight;
  }
  if (writing_mode == WritingMode::kSidewaysLr) {
    return Corner::kBottomLeft;
  }
  return Corner::kTopLeft;
}

LogicalOffset ScrollAnchor::ComputeRelativeOffset(
    const LayoutObject& object) const {
  const LayoutBox& scroller = ScrollerBox();
  const PhysicalRect bounds = RelativeBounds(object, scroller);
  const auto corner = [&] {
    switch (CornerToAnchor()) {
      case Corner::kTopLeft:
        return bounds.MinXMinYCorner();
      case Corner::kBottomLeft:
        return bounds.MinXMaxYCorner();
      case Corner::kTopRight:
        return bounds.MaxXMinYCorner();
    }
    NOTREACHED();
  };
  // LayoutBox::CreateWritingModeConverter().
  return WritingModeConverter(
             {scroller.Style().GetWritingMode(), TextDirection::kLtr},
             scroller.StitchedSize())
      .ToLogical(corner(), PhysicalSize());
}

ScrollAnchor::WalkStatus ScrollAnchor::Examine(
    const LayoutObject& candidate) const {
  const LayoutBox& scroller = ScrollerBox();
  if (&candidate == &scroller) {
    return WalkStatus::kContinue;
  }
  if (candidate.Style().OverflowAnchor() == EOverflowAnchor::kNone) {
    return WalkStatus::kSkip;
  }
  if (candidate.IsLayoutInline()) {
    return WalkStatus::kContinue;
  }
  // Anonymous blocks are not in the DOM tree and it may be hard for
  // developers to reason about the anchor node.
  if (candidate.IsAnonymous()) {
    return WalkStatus::kContinue;
  }
  if (!candidate.IsText() && !candidate.IsBox()) {
    return WalkStatus::kSkip;
  }
  if (!CandidateMayMoveWithScroller(candidate, scroller)) {
    return WalkStatus::kSkip;
  }

  const PhysicalRect candidate_rect = RelativeBounds(candidate, scroller);
  const PhysicalRect visible_rect = GetVisibleRect(scroller);
  const bool occupies_space =
      candidate_rect.Width() > 0 && candidate_rect.Height() > 0;
  if (!occupies_space || !visible_rect.Intersects(candidate_rect)) {
    return WalkStatus::kSkip;
  }
  return visible_rect.Contains(candidate_rect) ? WalkStatus::kReturn
                                               : WalkStatus::kConstrain;
}

void ScrollAnchor::FindAnchor() {
  saved_selector_.clear();
  if (!FindAnchorInPriorityCandidates()) {
    FindAnchorRecursive(ScrollerBox());
  }
  if (const LayoutObject* const anchor_object = AnchorObject()) {
    saved_relative_offset_ = ComputeRelativeOffset(*anchor_object);
    const Element* const element = anchor_object->GetElement();
    const DisplayLockContext* const context =
        element ? element->GetDisplayLockContext() : nullptr;
    anchor_is_cv_auto_without_layout_ =
        context && context->IsAutoWithoutLayout();
  }
}

bool ScrollAnchor::FindAnchorInPriorityCandidates() {
  const Element* const focused_element =
      ScrollerBox().GetDocument().FocusedElement();
  if (!focused_element || !IsEditable(*focused_element)) {
    return false;
  }
  // PriorityCandidateFromNode(): a closest ancestor layout object from the
  // given node which isn't a non-atomic inline and is not anonymous.
  LayoutObject* candidate = nullptr;
  for (const Node* node = focused_element; node && !candidate;
       node = node->FlatTreeParent()) {
    LayoutObject* const object = node->GetLayoutObject();
    if (object && !object->IsAnonymous() && !object->IsLayoutInline()) {
      candidate = object;
    }
  }
  if (!candidate || !IsViable(ExaminePriorityCandidate(*candidate))) {
    return false;
  }
  // Start with the candidate object.
  anchor_object_ = candidate;
  // Run the selection algorithm with the priority candidate as the root. This
  // would override the anchor if there is a better alternative.
  FindAnchorRecursive(*candidate);
  return true;
}

ScrollAnchor::WalkStatus ScrollAnchor::ExaminePriorityCandidate(
    const LayoutObject& candidate) const {
  const LayoutBox& scroller = ScrollerBox();
  const LayoutObject* ancestor = &candidate;
  for (; ancestor && ancestor != &scroller; ancestor = ancestor->Parent()) {
    if (ancestor->Style().OverflowAnchor() == EOverflowAnchor::kNone ||
        !CandidateMayMoveWithScroller(*ancestor, scroller)) {
      return WalkStatus::kSkip;
    }
  }
  return ancestor ? Examine(candidate) : WalkStatus::kSkip;
}

ScrollAnchor::WalkStatus ScrollAnchor::FindAnchorRecursive(
    LayoutObject& candidate) {
  if (!candidate.EverHadLayout()) {
    return WalkStatus::kSkip;
  }
  WalkStatus status = Examine(candidate);
  if (IsViable(status)) {
    anchor_object_ = &candidate;
  }
  if (status == WalkStatus::kReturn || status == WalkStatus::kSkip) {
    return status;
  }

  for (LayoutObject* child = candidate.SlowFirstChild(); child;
       child = child->NextSibling()) {
    const WalkStatus child_status = FindAnchorRecursive(*child);
    if (child_status == WalkStatus::kReturn) {
      return child_status;
    }
    if (child_status == WalkStatus::kConstrain) {
      // We have found an anchor, but it's not fully contained within the
      // viewport. If this is a block fragmentation context root, break now to
      // search for OOFs inside the fragmentainers, which may provide a better
      // anchor.
      if (candidate.IsMulticolContainer()) {
        status = child_status;
        break;
      }
      return child_status;
    }
  }

  // Make a separate pass to catch positioned descendants with a static DOM
  // parent that we skipped over (crbug.com/692701).
  const WalkStatus oof_status = FindAnchorInOOFs(candidate);
  return IsViable(oof_status) ? oof_status : status;
}

ScrollAnchor::WalkStatus ScrollAnchor::FindAnchorInOOFs(
    LayoutObject& candidate) {
  if (!candidate.IsLayoutBlock()) {
    return WalkStatus::kSkip;
  }
  const auto& block = To<LayoutBox>(candidate);
  // Look for OOF child fragments. If we're at a fragmentation context root,
  // this means that we need to look for them inside the fragmentainers (which
  // are children of fragmentation context root fragments), because then an OOF
  // is normally a direct child of a fragmentainer, not its actual containing
  // block.
  //
  // Be aware that the scroll anchor machinery often operates on a dirty layout
  // tree, which means that the LayoutObject that once generated the fragment
  // may have been deleted (but the fragment may still be around). In such cases
  // the LayoutObject associated with the fragment will be set to nullptr, so we
  // need to check for that.
  const bool is_block_fragmentation_context_root = block.IsMulticolContainer();
  for (size_t i = 0; i < block.PhysicalFragmentCount(); ++i) {
    const PhysicalBoxFragment& fragment = *block.GetPhysicalFragment(i);
    if (!fragment.HasOutOfFlowFragmentChild() &&
        !is_block_fragmentation_context_root) {
      continue;
    }
    for (const PhysicalFragmentLink& child : fragment.Children()) {
      if (child->IsOutOfFlowPositioned()) {
        LayoutObject* const object = child->GetMutableLayoutObject();
        if (object && object->Parent() != &candidate) {
          const WalkStatus status = FindAnchorRecursive(*object);
          if (IsViable(status)) {
            return status;
          }
        }
        continue;
      }
      if (!is_block_fragmentation_context_root ||
          !child->IsFragmentainerBox() || !child->HasOutOfFlowFragmentChild()) {
        continue;
      }
      // Look for OOFs inside a fragmentainer.
      for (const PhysicalFragmentLink& grandchild :
           To<PhysicalBoxFragment>(*child).Children()) {
        LayoutObject* const object = grandchild->IsOutOfFlowPositioned()
                                         ? grandchild->GetMutableLayoutObject()
                                         : nullptr;
        if (object) {
          const WalkStatus status = FindAnchorRecursive(*object);
          if (IsViable(status)) {
            return status;
          }
        }
      }
    }
  }
  return WalkStatus::kSkip;
}

bool ScrollAnchor::ComputeScrollAnchorDisablingStyleChanged() const {
  const LayoutObject* const scroller = &ScrollerBox();
  for (const LayoutObject* current = AnchorObject(); current;
       current = current->Parent()) {
    if (current->ScrollAnchorDisablingStyleChanged()) {
      return true;
    }
    if (current == scroller) {
      break;
    }
  }
  return false;
}

void ScrollAnchor::NotifyBeforeLayout() {
  if (queued_) {
    scroll_anchor_disabling_style_changed_ |=
        ComputeScrollAnchorDisablingStyleChanged();
    return;
  }
  if (!scroller_->IsScrolledAlongBlockAxis()) {
    ClearSelf();
    return;
  }
  if (!AnchorObject()) {
    FindAnchor();
    if (!AnchorObject()) {
      return;
    }
  }
  scroll_anchor_disabling_style_changed_ =
      ComputeScrollAnchorDisablingStyleChanged();
  ScrollerBox()
      .GetDocument()
      .EnsureFrameScrolling()
      .EnqueueScrollAnchoringAdjustment(*scroller_);
  queued_ = true;
}

gfx::Vector2d ScrollAnchor::ComputeAdjustment() const {
  // The anchor node can report fractional positions, but it is DIP-snapped when
  // painting (crbug.com/610805), so we must round the offsets to determine the
  // visual delta. If we scroll by the delta in LayoutUnits, the snapping of the
  // anchor node may round differently from the snapping of the scroll position.
  // (For example, anchor moving from 2.4px -> 2.6px is really 2px -> 3px, so we
  // should scroll by 1px instead of 0.2px.) This is true regardless of whether
  // the ScrollableArea actually uses fractional scroll positions.
  //
  // Only adjust on the block layout axis.
  int delta = ComputeRelativeOffset(*AnchorObject()).block_offset.Round() -
              saved_relative_offset_.block_offset.Round();
  const ComputedStyle& style = ScrollerBox().Style();
  if (anchor_is_cv_auto_without_layout_) {
    // See the effect delta would have on the anchor rect.
    // If the anchor is now off-screen (in block direction) then make sure it's
    // just at the edge.
    PhysicalRect anchor_rect = RelativeBounds(*AnchorObject(), ScrollerBox());
    if (style.IsHorizontalWritingMode()) {
      anchor_rect.Move(PhysicalOffset(LayoutUnit(), LayoutUnit(-delta)));
      if (anchor_rect.Bottom() < 0) {
        delta += anchor_rect.Bottom().ToInt();
      }
    } else {
      anchor_rect.Move(PhysicalOffset(LayoutUnit(-delta), LayoutUnit()));
      // For the flipped blocks writing mode, we need to adjust the offset to
      // align the opposite edge of the block (MaxX edge instead of X edge).
      if (IsFlippedBlocksWritingMode(style.GetWritingMode())) {
        const PhysicalRect visible_rect = GetVisibleRect(ScrollerBox());
        if (anchor_rect.X() > visible_rect.Right()) {
          delta -= anchor_rect.X().ToInt() - visible_rect.Right().ToInt();
        }
      } else if (anchor_rect.Right() < 0) {
        delta += anchor_rect.Right().ToInt();
      }
    }
  }
  if (style.IsHorizontalWritingMode()) {
    return gfx::Vector2d(0, delta);
  }
  // If block direction is flipped, delta is a logical value, so flip it to
  // make it physical.
  return gfx::Vector2d(
      IsFlippedBlocksWritingMode(style.GetWritingMode()) ? -delta : delta, 0);
}

void ScrollAnchor::Adjust() {
  if (!std::exchange(queued_, false) || suppress_adjustment_count_ > 0 ||
      !AnchorObject()) {
    return;
  }
  const gfx::Vector2d adjustment = ComputeAdjustment();
  // We should pick a new anchor if we had an unlaid-out content-visibility
  // auto. It should have been laid out, so if it is still the best candidate,
  // we will select it without this boolean set.
  if (anchor_is_cv_auto_without_layout_) {
    ClearSelf();
  }
  if (adjustment.IsZero()) {
    return;
  }
  if (scroll_anchor_disabling_style_changed_) {
    // Note that we only clear if the adjustment would have been non-zero.
    // This minimizes redundant calls to findAnchor.
    ClearSelf();
    return;
  }
  scroller_->SetAnchoringScrollOffset(scroller_->GetScrollOffset() +
                                      ScrollOffset(adjustment));
}

void ScrollAnchor::BeginSuppressAdjustment() {
  ++suppress_adjustment_count_;
}

void ScrollAnchor::EndSuppressAdjustment() {
  DCHECK_GT(suppress_adjustment_count_, 0);
  --suppress_adjustment_count_;
}

bool ScrollAnchor::RestoreAnchor(const SerializedAnchor& serialized_anchor) {
  if (!serialized_anchor.IsValid()) {
    return false;
  }
  if (AnchorObject()) {
    return serialized_anchor.selector == saved_selector_;
  }

  const Document& document = ScrollerBox().GetDocument();
  const std::optional<SelectorQuery> query =
      SelectorQuery::TryParse(serialized_anchor.selector, document);
  if (!query) {
    return false;
  }
  for (const cppgc::Persistent<Node>& node : query->QueryAll(document)) {
    const LayoutObject* const anchor_object = node->GetLayoutObject();
    if (!anchor_object) {
      continue;
    }
    // There are scenarios where the layout object we find is non-box and
    // non-text; this can happen, e.g., if the original anchor object was a text
    // element of a non-box element like <code>. The generated selector can't
    // directly locate the text object, resulting in a loss of precision.
    // Instead we scroll the object we do find into the same relative position
    // and attempt to re-find the anchor. The user-visible effect should end up
    // roughly the same.
    const ScrollOffset current_offset = scroller_->GetScrollOffset();
    const gfx::RectF bounding_box = AbsoluteBoundingBoxRectF(*anchor_object);
    const WritingMode writing_mode = anchor_object->Style().GetWritingMode();
    const gfx::PointF location_point =
        IsFlippedBlocksWritingMode(writing_mode)   ? bounding_box.top_right()
        : writing_mode == WritingMode::kSidewaysLr ? bounding_box.bottom_left()
                                                   : bounding_box.origin();
    scroller_->SetAnchoringScrollOffset(location_point.OffsetFromOrigin() +
                                        current_offset -
                                        serialized_anchor.offset);
    FindAnchor();
    if (AnchorObject()) {
      saved_selector_ = serialized_anchor.selector;
      return true;
    }
    // If the above FindAnchor call failed, reset the scroll position and try
    // again with the next found element.
    scroller_->SetAnchoringScrollOffset(current_offset);
  }
  return false;
}

SerializedAnchor ScrollAnchor::GetSerializedAnchor() {
  if (!AnchorObject()) {
    FindAnchor();
  }
  const LayoutObject* const anchor_object = AnchorObject();
  if (!anchor_object) {
    return SerializedAnchor();
  }
  if (saved_selector_.empty()) {
    saved_selector_ = ComputeUniqueSelector(*anchor_object->GetNode());
  }
  // Use parent element for text nodes to ensure consistency with
  // ComputeUniqueSelector().
  const LogicalOffset relative_offset = ComputeRelativeOffset(
      anchor_object->IsText() ? *NearestAncestorForElement(*anchor_object)
                              : *anchor_object);
  gfx::Vector2d offset(relative_offset.inline_offset.Round(),
                       relative_offset.block_offset.Round());
  if (!ScrollerBox().Style().IsHorizontalWritingMode()) {
    offset.Transpose();
  }
  return SerializedAnchor(saved_selector_, ScrollOffset(offset));
}

SuppressScrollAnchorScope::SuppressScrollAnchorScope(ScrollableArea* scroller)
    // One that has not scrolled gets no anchor.
    : anchor_(scroller && !scroller->GetScrollOffset().IsZero()
                  ? &scroller->EnsureScrollAnchor()
                  : nullptr) {
  if (anchor_) {
    anchor_->BeginSuppressAdjustment();
  }
}

SuppressScrollAnchorScope::~SuppressScrollAnchorScope() {
  if (anchor_) {
    anchor_->EndSuppressAdjustment();
  }
}

}  // namespace mitto
