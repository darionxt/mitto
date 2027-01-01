// Copyright 2022 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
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
//
// Upstream: third_party/blink/renderer/core/layout/anchor_position_scroll_data.h
// Upstream: third_party/blink/renderer/core/layout/anchor_position_scroll_data.cc
// Upstream: third_party/blink/renderer/core/layout/layout_box.cc

#include "mitto/layout/anchor_position_scroll_data.h"

#include <algorithm>
#include <utility>

#include "base/check.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/dom/box_tree.h"
#include "mitto/dom/element.h"
#include "mitto/dom/out_of_flow_data.h"
#include "mitto/layout/anchor_map.h"
#include "mitto/layout/casting.h"
#include "mitto/layout/inline/inline_cursor.h"
#include "mitto/layout/layout_box.h"
#include "mitto/layout/layout_box_model_object.h"
#include "mitto/layout/layout_object.h"
#include "mitto/layout/map_coordinates.h"
#include "mitto/layout/map_coordinates_flags.h"
#include "mitto/layout/physical_box_fragment.h"
#include "mitto/layout/sticky_position.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/style_anchor_types.h"

namespace mitto {

namespace {

// LayoutBox::FindDefaultAnchor(): goes through the maps that the last layout
// built, to avoid tree traversal.
const LayoutObject* FindDefaultAnchor(const LayoutBox& box) {
  const DefaultAnchorData default_anchor = box.Style().GetDefaultAnchorData();
  AnchorKey key;
  switch (default_anchor.GetType()) {
    case DefaultAnchorData::Type::kNone:
      return nullptr;
    case DefaultAnchorData::Type::kAuto: {
      const Element* const element = box.GetElement();
      const Element* const anchor =
          element ? element->ImplicitAnchorElement() : nullptr;
      if (!anchor) {
        return nullptr;
      }
      key = AnchorKey::ForImplicitAnchor(*anchor);
      break;
    }
    case DefaultAnchorData::Type::kName:
      key = AnchorKey::ForName(default_anchor.Name(), box);
      break;
  }

  const LayoutObject* const container = box.Container();
  if (!container) {
    return nullptr;
  }
  const LayoutObject* anchor = nullptr;
  const auto look_in = [&](const PhysicalBoxFragment& fragment) {
    const AnchorMap* const anchors = fragment.GetAnchorMap();
    const AnchorReference* const reference =
        anchors ? anchors->Find(box, /*actual_containing_block=*/nullptr, key)
                : nullptr;
    const LayoutObject* const found =
        reference ? reference->GetLayoutObject() : nullptr;
    if (found &&
        (!anchor || (anchor != found && anchor->IsBeforeInPreOrder(*found)))) {
      anchor = found;
    }
  };
  if (const auto* const block = DynamicTo<LayoutBox>(*container)) {
    for (size_t i = 0; i < block->PhysicalFragmentCount(); ++i) {
      look_in(*block->GetPhysicalFragment(i));
    }
  } else if (container->HasInlineFragments()) {
    // The container is an inline that's also an abspos containing block.
    InlineCursor cursor;
    cursor.MoveTo(*container);
    for (; cursor; cursor.MoveToNextForSameLayoutObject()) {
      if (const PhysicalBoxFragment* const fragment =
              cursor.Current().BoxFragment()) {
        look_in(*fragment);
      }
    }
  }
  return anchor;
}

const LayoutObject* LayoutObjectOf(const Element* element) {
  return element ? element->GetLayoutObject() : nullptr;
}

AnchorPositionScrollData* ScrollDataOf(const LayoutObject& object) {
  const Element* const element = object.IsBox() ? object.GetElement() : nullptr;
  return element ? element->GetAnchorPositionScrollData() : nullptr;
}

}  // namespace

bool ScrollAdjustmentContainer::operator==(
    const ScrollAdjustmentContainer& other) const {
  return type == other.type &&
         (box.Get() == other.box.Get() ||
          ((is_in_hidden_content || other.is_in_hidden_content) &&
           element.Get() == other.element.Get()));
}

void ScrollAdjustmentContainer::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(box);
  visitor->Trace(element);
}

AnchorPositionScrollData::AdjustmentData::AdjustmentData() = default;

AnchorPositionScrollData::AdjustmentData::AdjustmentData(
    const AdjustmentData&) = default;

AnchorPositionScrollData::AdjustmentData&
AnchorPositionScrollData::AdjustmentData::operator=(const AdjustmentData&) =
    default;

AnchorPositionScrollData::AdjustmentData::~AdjustmentData() = default;

void AnchorPositionScrollData::AdjustmentData::Trace(
    cppgc::Visitor* visitor) const {
  visitor->Trace(anchor_element);
  visitor->Trace(containers);
}

PhysicalOffset
AnchorPositionScrollData::AdjustmentData::TotalOffsetIncludingChained() const {
  return containers_include_viewport
             ? accumulated_range_adjustment_offset +
                   anchored_element_container_scroll_offset
             : accumulated_range_adjustment_offset;
}

AnchorPositionScrollData::AnchorPositionScrollData(Element& anchored_element)
    : anchored_element_(&anchored_element) {}

AnchorPositionScrollData::~AnchorPositionScrollData() = default;

void AnchorPositionScrollData::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(anchored_element_);
  visitor->Trace(snapshot_);
  visitor->Trace(non_overflowing_scroll_ranges_);
  visitor->Trace(dependent_anchors_);
  PostLayoutSnapshotClient::Trace(visitor);
}

bool AnchorPositionScrollData::IsActive() const {
  return anchored_element_->GetAnchorPositionScrollData() == this &&
         anchored_element_->GetLayoutObject();
}

void AnchorPositionScrollData::DidLayout(
    bool needs_scroll_adjustment_in_x,
    bool needs_scroll_adjustment_in_y,
    const HeapValueVector<NonOverflowingScrollRange>& ranges) {
  layout_needs_scroll_adjustment_in_x_ = needs_scroll_adjustment_in_x;
  layout_needs_scroll_adjustment_in_y_ = needs_scroll_adjustment_in_y;
  non_overflowing_scroll_ranges_ = ranges;
}

PhysicalOffset AnchorPositionScrollData::Translation() const {
  if (!NeedsScrollAdjustment()) {
    return PhysicalOffset();
  }
  // SpeculativeDefaultAnchorRememberedOffsetIncludingChained().
  const OutOfFlowData* const data = anchored_element_->GetOutOfFlowData();
  const OutOfFlowData::RememberedScrollOffsets* const remembered =
      data ? data->GetSpeculativeRememberedScrollOffsets() : nullptr;
  const PhysicalOffset remembered_offset =
      remembered
          ? remembered->GetOffset(snapshot_.anchor_element.Get(),
                                  RememberedScrollOffsetType::kRangeAdjustment,
                                  snapshot_.needs_scroll_adjustment_in_x,
                                  snapshot_.needs_scroll_adjustment_in_y)
          : PhysicalOffset();
  return remembered_offset - snapshot_.accumulated_range_adjustment_offset;
}

// static
AnchorPositionScrollData::AdjustmentData
AnchorPositionScrollData::ComputeAdjustmentContainersData(
    Element& anchored_element,
    const LayoutObject& anchor) {
  AdjustmentData result;
  result.anchor_element = anchor.GetElement();
  CHECK(result.anchor_element);

  // That of a positioned box, which nothing of SVG's is.
  const auto* const bounding_container =
      To<LayoutBoxModelObject>(ContainerIgnoreLayoutViewForFixedPos(
          *anchored_element.GetLayoutObject()));
  if (bounding_container && bounding_container->IsScrollContainer()) {
    result.anchored_element_container_scroll_offset =
        ScrolledContentOffset(*To<LayoutBox>(bounding_container));
  }

  const auto transformed_offset = [bounding_container](
                                      const PhysicalOffset& offset,
                                      const LayoutObject& container) {
    if (offset.IsZero()) {
      return PhysicalOffset();
    }
    const auto in_bounding_container = [&](const PhysicalOffset& point) {
      return LocalToAncestorPoint(container, point, bounding_container,
                                  {MapCoordinatesMode::kIgnoreScrollOffset});
    };
    return in_bounding_container(offset) -
           in_bounding_container(PhysicalOffset());
  };
  const auto add_container = [&result](const LayoutObject& box,
                                       ScrollAdjustmentContainer::Type type) {
    const Element* const element = box.GetElement();
    result.containers.push_back(
        {.box = &box,
         .type = type,
         .element = element,
         .is_in_hidden_content = element && IsInOpenHiddenContent(*element)});
  };

  for (const LayoutObject* container = &anchor;
       container && container != bounding_container;
       container = ContainerIgnoreLayoutViewForFixedPos(*container)) {
    // Blink also takes a view that a user can pull beyond its end.
    if (container != &anchor && container->IsScrollContainer() &&
        To<LayoutBox>(container)->HasScrollableOverflow()) {
      add_container(*container, ScrollAdjustmentContainer::Type::kScroller);
      result.accumulated_adjustment += transformed_offset(
          ScrolledContentOffset(*To<LayoutBox>(container)), *container);
      if (container->IsLayoutView()) {
        result.containers_include_viewport = true;
      }
    }
    if (const auto* const box = DynamicTo<LayoutBoxModelObject>(*container);
        box && box->GetStickyPosition()) {
      add_container(*container, ScrollAdjustmentContainer::Type::kSticky);
      result.accumulated_adjustment -=
          transformed_offset(StickyPositionOffset(*container), *container);
    }
    if (AnchorPositionScrollData* const data = ScrollDataOf(*container)) {
      data->AddDependentAnchor(anchored_element);
      if (data->NeedsScrollAdjustment()) {
        // If the data of that element is not up-to-date, when it's updated,
        // we'll schedule needed update according to the type of the change.
        add_container(*container, ScrollAdjustmentContainer::Type::kAnchored);
        // The layout position of the anchor already accounts for this offset.
        // However, we still need it to compute the correct non overflowing
        // range.
        result.accumulated_range_adjustment_offset +=
            transformed_offset(data->ComputeDefaultAnchorAdjustmentData()
                                   .accumulated_range_adjustment_offset,
                               *container);
      }
    }
  }
  result.accumulated_range_adjustment_offset += result.accumulated_adjustment;
  return result;
}

AnchorPositionScrollData::AdjustmentData
AnchorPositionScrollData::ComputeDefaultAnchorAdjustmentData() const {
  const LayoutObject* const object = anchored_element_->GetLayoutObject();
  if (!NeedsScrollAdjustmentSinceLayout() || !object ||
      !object->IsOutOfFlowPositioned()) {
    return AdjustmentData();
  }
  const LayoutObject* const anchor = FindDefaultAnchor(*To<LayoutBox>(object));
  if (!anchor) {
    return AdjustmentData();
  }

  AdjustmentData result =
      ComputeAdjustmentContainersData(*anchored_element_, *anchor);
  const bool has_containers = !result.containers.empty();
  result.needs_scroll_adjustment_in_x =
      has_containers && layout_needs_scroll_adjustment_in_x_;
  result.needs_scroll_adjustment_in_y =
      has_containers && layout_needs_scroll_adjustment_in_y_;
  // These don't reset anchored_element_container_scroll_offset because the
  // scroll container always scrolls the anchored element.
  if (!result.needs_scroll_adjustment_in_x) {
    result.accumulated_adjustment.left = LayoutUnit();
    result.accumulated_range_adjustment_offset.left = LayoutUnit();
  }
  if (!result.needs_scroll_adjustment_in_y) {
    result.accumulated_adjustment.top = LayoutUnit();
    result.accumulated_range_adjustment_offset.top = LayoutUnit();
  }
  return result;
}

AnchorPositionScrollData::SnapshotDiff
AnchorPositionScrollData::CompareSnapshot(const AdjustmentData& data) const {
  if (snapshot_.anchor_element.Get() != data.anchor_element.Get() ||
      !std::ranges::equal(snapshot_.containers, data.containers) ||
      !IsFallbackPositionValid(data)) {
    return SnapshotDiff::kScrollersOrFallbackPosition;
  }
  if (snapshot_.needs_scroll_adjustment_in_x !=
          data.needs_scroll_adjustment_in_x ||
      snapshot_.needs_scroll_adjustment_in_y !=
          data.needs_scroll_adjustment_in_y ||
      snapshot_.TotalOffsetIncludingChained() !=
          data.TotalOffsetIncludingChained()) {
    return SnapshotDiff::kOffsetOnly;
  }
  return SnapshotDiff::kNone;
}

bool AnchorPositionScrollData::IsFallbackPositionValid(
    const AdjustmentData& data) const {
  if (!snapshot_.anchor_element && !data.anchor_element) {
    // No scroll moves the box. Blink lays it out in every frame nonetheless,
    // which gives the same each time, and asks for each.
    return true;
  }
  const LayoutObject* const anchor = LayoutObjectOf(data.anchor_element.Get());
  return std::ranges::all_of(
      non_overflowing_scroll_ranges_,
      [&](const NonOverflowingScrollRange& range) {
        // If the range was calculated with a different anchor object,
        // pessimistically assume that we need a new try fallback position.
        // Otherwise check if the overflow status of the anchored element will
        // change with the new total offset.
        return LayoutObjectOf(range.anchor_element.Get()) == anchor &&
               range.containing_block_range.Contains(
                   snapshot_.TotalOffsetIncludingChained()) ==
                   range.containing_block_range.Contains(
                       data.TotalOffsetIncludingChained());
      });
}

bool AnchorPositionScrollData::UpdateSnapshot() {
  if (!IsActive()) {
    return false;
  }
  AdjustmentData data = ComputeDefaultAnchorAdjustmentData();
  const SnapshotDiff diff = CompareSnapshot(data);
  if (diff == SnapshotDiff::kNone) {
    // Those of hidden content may have new boxes.
    snapshot_.containers = std::move(data.containers);
    return false;
  }
  snapshot_ = data;
  if (diff == SnapshotDiff::kOffsetOnly) {
    return false;
  }
  InvalidateLayoutOfDependentsAndAncestors();
  return true;
}

bool AnchorPositionScrollData::ShouldScheduleNextService() const {
  return IsActive() && CompareSnapshot(ComputeDefaultAnchorAdjustmentData()) !=
                           SnapshotDiff::kNone;
}

void AnchorPositionScrollData::AddDependentAnchor(Element& element) {
  for (size_t i = 0; i < dependent_anchors_.size(); ++i) {
    if (dependent_anchors_[i] == &element) {
      return;
    }
  }
  dependent_anchors_.PushBackInPlaceOfGone(&element);
}

void AnchorPositionScrollData::InvalidateLayoutOfDependentsAndAncestors() {
  if (!IsActive()) {
    return;
  }
  InvalidateLayoutOfDependents();

  const LayoutObject* const object = anchored_element_->GetLayoutObject();
  const LayoutObject* const positioned_container =
      ContainerIgnoreLayoutViewForFixedPos(*object);
  for (const LayoutObject* container =
           FindDefaultAnchor(*To<LayoutBox>(object));
       container && container != positioned_container;
       container = ContainerIgnoreLayoutViewForFixedPos(*container)) {
    if (AnchorPositionScrollData* const data = ScrollDataOf(*container)) {
      data->InvalidateLayoutOfDependentsAndAncestors();
    }
  }
}

void AnchorPositionScrollData::InvalidateLayoutOfDependents() {
  if (!IsActive()) {
    return;
  }
  if (OutOfFlowData* const data = anchored_element_->GetOutOfFlowData()) {
    data->ClearRememberedScrollOffsets();
  }
  anchored_element_->GetLayoutObject()->SetNeedsLayout();

  const HeapValueVector<cppgc::Member<Element>> dependents =
      dependent_anchors_.ToVector();
  dependent_anchors_.clear();
  for (const cppgc::Member<Element>& dependent : dependents) {
    const LayoutObject* const box = LayoutObjectOf(dependent.Get());
    if (AnchorPositionScrollData* const data =
            box ? ScrollDataOf(*box) : nullptr) {
      data->InvalidateLayoutOfDependents();
    }
  }
}

const LayoutObject* ContainerIgnoreLayoutViewForFixedPos(
    const LayoutObject& object) {
  const LayoutObject* const container = object.Container();
  return container && !(object.IsFixedPositioned() && container->IsLayoutView())
             ? container
             : nullptr;
}

}  // namespace mitto
