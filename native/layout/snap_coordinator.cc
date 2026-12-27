// Copyright 2016 The Chromium Authors
// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Copyright (C) 1998, 1999 Torben Weis <weis@kde.org>
//                     1999 Lars Knoll <knoll@kde.org>
//                     1999 Antti Koivisto <koivisto@kde.org>
//                     2000 Dirk Mueller <mueller@kde.org>
// Copyright (C) 2004, 2005, 2006, 2007, 2008 Apple Inc. All rights reserved.
//           (C) 2006 Graham Dennis (graham.dennis@gmail.com)
//           (C) 2006 Alexey Proskuryakov (ap@nypop.com)
// Copyright (C) 2009 Google Inc. All rights reserved.
// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
//           (C) 2001 Peter Kelly (pmk@post.com)
//           (C) 2001 Dirk Mueller (mueller@kde.org)
//           (C) 2007 David Smith (catfish.man@gmail.com)
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009, 2010, 2012, 2013 Apple Inc.
// All rights reserved.
//           (C) 2007 Eric Seidel (eric@webkit.org)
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

#include "mitto/layout/snap_coordinator.h"

#include <cstddef>
#include <utility>
#include <vector>

#include "mitto/dom/document.h"
#include "mitto/dom/element.h"
#include "mitto/dom/heap_value_vector.h"
#include "mitto/geometry/layout_unit.h"
#include "mitto/geometry/physical_size.h"
#include "mitto/layout/casting.h"
#include "mitto/layout/geometry/axis.h"
#include "mitto/layout/geometry/box_strut.h"
#include "mitto/layout/geometry/physical_rect.h"
#include "mitto/layout/layout_box.h"
#include "mitto/layout/layout_inline.h"
#include "mitto/layout/layout_view.h"
#include "mitto/layout/map_coordinates.h"
#include "mitto/layout/scroll_snap_data.h"
#include "mitto/layout/scrollable_area.h"
#include "mitto/layout/snap_container.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/length_functions.h"
#include "mitto/style/style_scroll_types.h"
#include "mitto/style/writing_direction_mode.h"
#include "third_party/abseil-cpp/absl/container/flat_hash_map.h"
#include "ui/gfx/geometry/point_f.h"
#include "ui/gfx/geometry/quad_f.h"
#include "ui/gfx/geometry/rect_f.h"
#include "v8/include/cppgc/member.h"

namespace mitto::snap_coordinator {
namespace {

// This is experimentally determined and corresponds to the UA decided
// parameter as mentioned in spec.
constexpr float kProximityRatio = 1.0 / 3.0;

SnapAlignment AdjustForRtlWritingMode(SnapAlignment align) {
  if (align == SnapAlignment::kStart) {
    return SnapAlignment::kEnd;
  }
  if (align == SnapAlignment::kEnd) {
    return SnapAlignment::kStart;
  }
  return align;
}

// Snap types are categorized according to the spec
// https://drafts.csswg.org/css-scroll-snap-1/#snap-axis
ScrollSnapType GetPhysicalSnapType(const ComputedStyle& style) {
  ScrollSnapType type = style.GetScrollSnapType();
  const bool is_horizontal = style.IsHorizontalWritingMode();
  if (type.axis == SnapAxis::kInline) {
    type.axis = is_horizontal ? SnapAxis::kX : SnapAxis::kY;
  } else if (type.axis == SnapAxis::kBlock) {
    type.axis = is_horizontal ? SnapAxis::kY : SnapAxis::kX;
  }
  // Writing mode does not affect the other cases.
  return type;
}

// https://drafts.csswg.org/css-scroll-snap-1/#scroll-snap-align
// After normalization:
//   * inline corresponds to x, and block corresponds to y
//   * start corresponds to left or top
//   * end corresponds to right or bottom
// In other words, the adjusted logical properties map to a physical layout
// as if the writing mode were horizontal left to right and top to bottom.
ScrollSnapAlign GetPhysicalAlignment(const ComputedStyle& area_style,
                                     const ComputedStyle& container_style,
                                     const PhysicalRect& area_rect,
                                     const PhysicalSize& container_size) {
  const ScrollSnapAlign align = area_style.GetScrollSnapAlign();

  // Start and end alignments are resolved with respect to the writing mode of
  // the snap container unless the scroll snap area is larger than the snapport,
  // in which case they are resolved with respect to the writing mode of the box
  // itself. (This allows items in a container to have consistent snap alignment
  // in general, while ensuring that start always aligns the item to allow
  // reading its contents from the beginning.)
  const WritingDirectionMode container_direction =
      container_style.GetWritingDirection();
  const WritingDirectionMode area_direction = area_style.GetWritingDirection();
  const bool flip_x = area_rect.Width() > container_size.width
                          ? area_direction.IsFlippedX()
                          : container_direction.IsFlippedX();
  const bool flip_y = area_rect.Height() > container_size.height
                          ? area_direction.IsFlippedY()
                          : container_direction.IsFlippedY();

  const bool is_horizontal = container_direction.IsHorizontal();
  const SnapAlignment x = is_horizontal ? align.inline_ : align.block;
  const SnapAlignment y = is_horizontal ? align.block : align.inline_;
  return {.block = flip_y ? AdjustForRtlWritingMode(y) : y,
          .inline_ = flip_x ? AdjustForRtlWritingMode(x) : x};
}

SnapAreaData CalculateSnapAreaData(Element& element,
                                   const LayoutBox& area,
                                   const LayoutBox& container) {
  // Calculate the bounding box of all fragments of `area`, relative to
  // `container`.
  std::vector<gfx::QuadF> quads;
  QuadsInAncestor(area, quads, &container,
                  {MapCoordinatesMode::kIgnoreScrollOffset});
  PhysicalRect area_rect;
  for (const gfx::QuadF& quad : quads) {
    area_rect.UniteIfNonZero(PhysicalRect::EnclosingRect(quad.BoundingBox()));
  }
  const ComputedStyle& style = area.Style();
  // ScrollMarginStrut().
  area_rect.Expand(PhysicalBoxStrut(LayoutUnit(style.ScrollMarginTop()),
                                    LayoutUnit(style.ScrollMarginRight()),
                                    LayoutUnit(style.ScrollMarginBottom()),
                                    LayoutUnit(style.ScrollMarginLeft())));
  return {.align = GetPhysicalAlignment(style, container.Style(), area_rect,
                                        container.StitchedSize()),
          .rect = gfx::RectF(area_rect),
          .must_snap = style.ScrollSnapStop() == EScrollSnapStop::kAlways,
          .has_focus_within = element.HasFocusWithin(),
          .id = element.SnapAreaId()};
}

// The areas of each scroll container, in the order of the flat tree. The tree
// of boxes holds them.
using AreasByContainer =
    absl::flat_hash_map<const LayoutBox*, std::vector<const LayoutBox*>>;

bool IsSnapArea(const LayoutBox& box) {
  // One without a fragment is not in the layout.
  return box.Style().GetScrollSnapAlign() != ScrollSnapAlign() &&
         box.GetElement() && box.PhysicalFragmentCount() != 0;
}

// The next object that is laid out.
LayoutObject* NextLaidOut(const LayoutObject& object) {
  const auto* const box = DynamicTo<LayoutBox>(&object);
  return box && box->ChildLayoutBlockedByDisplayLock()
             ? object.NextInPreOrderAfterChildren()
             : object.NextInPreOrder();
}

// LayoutObject::ContainingScrollContainer().
LayoutBox* ContainingScrollContainer(const LayoutObject& object) {
  LayoutBox* container = object.ContainingBlock();
  while (container && !container->IsScrollContainer()) {
    container = container->ContainingBlock();
  }
  return container;
}

// FragmentBuilder::PropagateSnapAreas(): the nearest scroll container around an
// area takes it, whether or not it snaps.
AreasByContainer FindSnapAreas(LayoutView& view) {
  AreasByContainer areas_by_container;
  for (const LayoutObject* object = &view; object;
       object = NextLaidOut(*object)) {
    const auto* const box = DynamicTo<LayoutBox>(object);
    if (!box || !IsSnapArea(*box)) {
      continue;
    }
    if (const LayoutBox* const container = ContainingScrollContainer(*box)) {
      areas_by_container[container].push_back(box);
    }
  }
  return areas_by_container;
}

// Element::SetTargetedSnapAreaIdsForSnapContainers(): the area of `container`
// that the document's :target is or is in, the innermost one, or 0.
SnapAreaId FindTargetedSnapArea(const LayoutBox& container) {
  Element* const target = container.GetDocument().CssTarget();
  SnapAreaId targeted_area_id = 0;
  const LayoutBox* box =
      target ? DynamicTo<LayoutBox>(target->GetLayoutObject()) : nullptr;
  while (box) {
    const ComputedStyle& style = box->Style();
    if (box->IsScrollContainer() && !style.GetScrollSnapType().is_none) {
      if (box == &container) {
        return targeted_area_id;
      }
      targeted_area_id = 0;
    }
    // Prefer associating snap containers with their innermost snap targets.
    if (!targeted_area_id && style.GetScrollSnapAlign() != ScrollSnapAlign()) {
      if (Element* const element = box->GetElement()) {
        targeted_area_id = element->SnapAreaId();
      }
      box = ContainingScrollContainer(*box);
      continue;
    }
    box = box->ContainingBlock();
  }
  return 0;
}

// ParentSnapAreaOffset(): how far before `area`, which comes next in the list
// of `container`, the nearest area around it is, or 0. `indices` has the places
// of those before it.
size_t ParentSnapAreaOffset(
    const LayoutBox& area,
    const LayoutBox& container,
    const absl::flat_hash_map<const LayoutBox*, size_t>& indices) {
  for (const LayoutBox* box = area.ContainingBlock(); box && box != &container;
       box = box->ContainingBlock()) {
    if (const auto parent = indices.find(box); parent != indices.end()) {
      return indices.size() - parent->second;
    }
  }
  return 0;
}

// UpdateSnapContainerData(). Returns whether `container` has other data than
// before.
bool UpdateSnapContainerData(LayoutBox& container,
                             const std::vector<const LayoutBox*>& areas) {
  ScrollableArea& scrollable_area = container.EnsureScrollableArea();
  const ComputedStyle& style = container.Style();
  const ScrollSnapType type = GetPhysicalSnapType(style);
  SnapContainerData data(type);
  data.set_max_position(scrollable_area.ScrollOffsetToPosition(
      ScrollOffset(scrollable_area.MaximumScrollOffset())));
  data.set_targeted_area_id(FindTargetedSnapArea(container));

  // Scroll-padding represents inward offsets from the corresponding edge of
  // the scrollport.
  // https://drafts.csswg.org/css-scroll-snap-1/#scroll-padding
  // Its percentages are of the corresponding dimension of the scrollport, while
  // those of a normal padding are of the width. We use MinimumValueForLength
  // here to ensure `auto` is resolved to LayoutUnit().
  PhysicalRect container_rect = OverflowClipRect(container);
  container_rect.Contract(PhysicalBoxStrut(
      MinimumValueForLength(style.ScrollPaddingTop(), container_rect.Height()),
      MinimumValueForLength(style.ScrollPaddingRight(), container_rect.Width()),
      MinimumValueForLength(style.ScrollPaddingBottom(),
                            container_rect.Height()),
      MinimumValueForLength(style.ScrollPaddingLeft(),
                            container_rect.Width())));
  data.set_rect(gfx::RectF(container_rect));
  data.set_has_horizontal_writing_mode(style.IsHorizontalWritingMode());
  if (type.strictness == SnapStrictness::kProximity) {
    PhysicalSize size = container_rect.size;
    size.Scale(kProximityRatio);
    data.set_proximity_range(
        gfx::PointF(size.width.ToFloat(), size.height.ToFloat()));
  }

  const SnapContainer* const old_container = scrollable_area.GetSnapContainer();
  const TargetSnapAreaIds old_target_ids =
      old_container ? old_container->Data().target_ids() : TargetSnapAreaIds();
  // The targets are preserved only if their areas are still present.
  TargetSnapAreaIds target_ids;
  HeapValueVector<cppgc::Member<Element>> elements;
  absl::flat_hash_map<const LayoutBox*, size_t> indices;
  for (const LayoutBox* const area : areas) {
    Element& element = *area->GetElement();
    SnapAreaData area_data = CalculateSnapAreaData(element, *area, container);
    area_data.parent_offset = ParentSnapAreaOffset(*area, container, indices);
    indices.try_emplace(area, indices.size());
    if (old_target_ids.x == area_data.id) {
      target_ids.x = area_data.id;
    }
    if (old_target_ids.y == area_data.id) {
      target_ids.y = area_data.id;
    }
    data.AddSnapArea(area_data);
    elements.push_back(&element);
  }
  data.set_target_ids(target_ids);
  if (old_container && old_container->Data() == data) {
    return false;
  }
  scrollable_area.SetSnapContainerData(std::move(data), elements);
  return true;
}

// Whether the last layout left `object` with where it snaps to.
bool HasSnapContainer(const LayoutObject& object) {
  const auto* const box = DynamicTo<LayoutBox>(&object);
  const ScrollableArea* const area = box ? box->GetScrollableArea() : nullptr;
  return area && area->GetSnapContainer();
}

}  // namespace

bool HasScrollSnapping(const LayoutView& view) {
  for (const LayoutObject* object = &view; object;
       object = object->NextInPreOrder()) {
    const ComputedStyle& style = object->Style();
    if (!style.GetScrollSnapType().is_none ||
        style.ScrollInitialTarget() != EScrollInitialTarget::kNone ||
        HasSnapContainer(*object)) {
      return true;
    }
  }
  return false;
}

void ApplyScrollInitialTargets(
    LayoutView& view,
    const HeapValueVector<cppgc::Member<LayoutBox>>& containers) {
  // The first one in each container.
  absl::flat_hash_map<const LayoutBox*, const LayoutObject*> targets;
  for (const LayoutObject* object = &view; object;
       object = NextLaidOut(*object)) {
    // A text has the style of its parent, and an inline box that no fragment
    // stands for is not in the layout.
    if (object->IsText() ||
        object->Style().ScrollInitialTarget() == EScrollInitialTarget::kNone) {
      continue;
    }
    const auto* const inline_box = DynamicTo<LayoutInline>(object);
    if (inline_box && !inline_box->ShouldCreateBoxFragment()) {
      continue;
    }
    if (const LayoutBox* const container = ContainingScrollContainer(*object)) {
      targets.try_emplace(container, object);
    }
  }
  // One that a layout inside a container query took away is not in there.
  for (LayoutBox* const container : containers) {
    const auto target = targets.find(container);
    if (target != targets.end()) {
      container->EnsureScrollableArea().ApplyScrollInitialTarget(
          *target->second);
      targets.erase(target);
    }
  }
}

void UpdateSnapContainers(LayoutView& view) {
  AreasByContainer areas_by_container = FindSnapAreas(view);
  // A container that snaps moves none of the others.
  std::vector<ScrollableArea*> areas_to_snap;
  for (LayoutObject* object = &view; object; object = NextLaidOut(*object)) {
    auto* const container = DynamicTo<LayoutBox>(object);
    if (!container || !container->IsScrollContainer()) {
      continue;
    }
    ScrollableArea* const scrollable_area = container->GetScrollableArea();
    const bool had_data =
        scrollable_area && scrollable_area->GetSnapContainer();
    if (container->Style().GetScrollSnapType().is_none) {
      if (had_data) {
        scrollable_area->ClearSnapContainer();
      }
      continue;
    }
    const std::vector<const LayoutBox*>& areas = areas_by_container[container];
    if (areas.empty() && !had_data) {
      continue;
    }
    // One that is on its way does not snap for this change any more: by the
    // time the scroll is over, the data is what it was.
    if (UpdateSnapContainerData(*container, areas) &&
        !container->GetScrollableArea()->HasRunningAnimation()) {
      areas_to_snap.push_back(container->GetScrollableArea());
    }
  }
  for (ScrollableArea* const scrollable_area : areas_to_snap) {
    scrollable_area->SnapAfterLayout();
  }
}

}  // namespace mitto::snap_coordinator
