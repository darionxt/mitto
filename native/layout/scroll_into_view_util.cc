// Copyright 2022 The Chromium Authors
// Copyright 2013 The Chromium Authors
// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Copyright (C) 2006, 2007, 2008 Apple Inc. All rights reserved.
//
// Portions are Copyright (C) 1998 Netscape Communications Corporation.
//
// Other contributors:
//   Robert O'Callahan <roc+@cs.cmu.edu>
//   David Baron <dbaron@dbaron.org>
//   Christian Biesinger <cbiesinger@web.de>
//   Randall Jesup <rjesup@wgate.com>
//   Roland Mainz <roland.mainz@informatik.med.uni-giessen.de>
//   Josh Soref <timeless@mac.com>
//   Boris Zbarsky <bzbarsky@mit.edu>
//
// This library is free software; you can redistribute it and/or
// modify it under the terms of the GNU Lesser General Public
// License as published by the Free Software Foundation; either
// version 2.1 of the License, or (at your option) any later version.
//
// This library is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
// Lesser General Public License for more details.
//
// You should have received a copy of the GNU Lesser General Public
// License along with this library; if not, write to the Free Software
// Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA 02110-1301, USA
//
// Alternatively, the contents of this file may be used under the terms
// of either the Mozilla Public License Version 1.1, found at
// http://www.mozilla.org/MPL/ (the "MPL") or the GNU General Public
// License Version 2.0, found at http://www.fsf.org/copyleft/gpl.html
// (the "GPL"), in which case the provisions of the MPL or the GPL are
// applicable instead of those above.  If you wish to allow use of your
// version of this file only under the terms of one of those two
// licenses (the MPL or the GPL) and not to allow others to use your
// version of this file under the LGPL, indicate your decision by
// deletingthe provisions above and replace them with the notice and
// other provisions required by the MPL or the GPL, as the case may be.
// If you do not delete the provisions above, a recipient may use your
// version of this file under any of the LGPL, the MPL or the GPL.

#include "mitto/layout/scroll_into_view_util.h"

#include <algorithm>

#include "mitto/dom/document.h"
#include "mitto/dom/element.h"
#include "mitto/dom/frame.h"
#include "mitto/dom/html_frame_owner_element.h"
#include "mitto/dom/remote_window.h"
#include "mitto/dom/scroll_promise_resolver.h"
#include "mitto/dom/window.h"
#include "mitto/geometry/layout_unit.h"
#include "mitto/geometry/physical_offset.h"
#include "mitto/layout/anchor_position_scroll_data.h"
#include "mitto/layout/casting.h"
#include "mitto/layout/layout_box.h"
#include "mitto/layout/layout_object.h"
#include "mitto/layout/layout_view.h"
#include "mitto/layout/map_coordinates.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/writing_mode_utils.h"

namespace mitto {

namespace {

using Behavior = ScrollAlignment::Behavior;

struct LayoutRange {
  LayoutUnit Length() const { return end - start; }

  LayoutUnit start;
  LayoutUnit end;
};

LayoutRange RangeFrom(const PhysicalRect& rect, PhysicalAxis axis) {
  return axis == PhysicalAxis::kHorizontal
             ? LayoutRange{rect.X(), rect.Right()}
             : LayoutRange{rect.Y(), rect.Bottom()};
}

LayoutRange IntersectRange(const LayoutRange& a, const LayoutRange& b) {
  return {std::max(a.start, b.start), std::min(a.end, b.end)};
}

// Full intersection if one range completely encapsulates the other.
bool FullyIntersects(const LayoutRange& a, const LayoutRange& b) {
  const LayoutUnit length = IntersectRange(a, b).Length();
  return length == a.Length() || length == b.Length();
}

bool PartiallyIntersects(const LayoutRange& a, const LayoutRange& b) {
  return IntersectRange(a, b).Length() > LayoutUnit();
}

// The offset along one axis at which `expose`, the range to show with its
// margin, is where `alignment` has it in `scrollport`. The ranges count from
// the scroll origin.
float ScrollOffsetToExpose(const LayoutRange& scrollport,
                           const LayoutRange& expose_no_margin,
                           const LayoutRange& expose,
                           float current_offset,
                           const ScrollAlignment& alignment) {
  // CalculateScrollAlignment(): the margin counts for whether all of the range
  // shows, but not for whether some of it does.
  Behavior behavior = alignment.rect_hidden;
  if (FullyIntersects(scrollport, expose)) {
    behavior = alignment.rect_visible;
  } else if (PartiallyIntersects(scrollport, expose_no_margin)) {
    behavior = alignment.rect_partial;
  }
  if (behavior == Behavior::kClosestEdge) {
    // That is the end of a range which is beyond the scrollport's and smaller,
    // or before it and larger.
    const bool is_end =
        (expose.end > scrollport.end &&
         expose.Length() < scrollport.Length()) ||
        (expose.end < scrollport.end && expose.Length() > scrollport.Length());
    behavior = is_end ? Behavior::kEnd : Behavior::kStart;
  }

  // The scrollport as it was before any scroll.
  const LayoutUnit scrolled = LayoutUnit::FromFloatRound(current_offset);
  const LayoutUnit start = scrollport.start - scrolled;
  const LayoutUnit end = scrollport.end - scrolled;
  switch (behavior) {
    case Behavior::kNoScroll:
      return current_offset;
    case Behavior::kCenter:
      return ((expose.start + expose.end - (start + end)) / 2).ToFloat();
    case Behavior::kStart:
    case Behavior::kClosestEdge:
      return (expose.start - start).ToFloat();
    case Behavior::kEnd:
      return (expose.end - end).ToFloat();
  }
}

// GetScrollableAreaForLayoutBox(). The view is a scroll container, too.
ScrollableArea* ScrollableAreaOf(LayoutBox& box) {
  return box.IsScrollContainer() ? &box.EnsureScrollableArea() : nullptr;
}

// Whether no scroll of its frame moves `box`. One that is anchored moves with
// its anchor when the frame scrolls:
// https://www.w3.org/TR/css-anchor-position/#scroll
bool IsFixedToFrame(const LayoutBox& box) {
  if (box.Style().GetPosition() != EPosition::kFixed ||
      box.Container() != box.View()) {
    return false;
  }
  const Element* const element = box.GetElement();
  const AnchorPositionScrollData* const data =
      element ? element->GetAnchorPositionScrollData() : nullptr;
  return !data || !data->NeedsScrollAdjustmentSinceLayout();
}

void AdjustRectToNotEmpty(PhysicalRect& rect) {
  if (rect.Width() <= LayoutUnit()) {
    rect.SetWidth(LayoutUnit(1));
  }
  if (rect.Height() <= LayoutUnit()) {
    rect.SetHeight(LayoutUnit(1));
  }
}

HTMLFrameOwnerElement* FrameOwnerOf(const Document& document) {
  const Window* const window = document.DefaultView();
  const Frame* const frame = window ? window->GetFrame() : nullptr;
  return frame ? frame->Owner() : nullptr;
}

// Whether Chrome has the frames of the two documents in one process.
bool AreInSameProcess(const Document& a, const Document& b) {
  const Window* const window_a = a.DefaultView();
  const Window* const window_b = b.DefaultView();
  return window_a && window_b &&
         IsInSameProcess(window_a->Process(), window_b->Process());
}

// Whether a scroll into view in the frame of `document` can continue in the
// frame of `parent`, whose element shows it.
bool AllowedToPropagateToParent(const Document& document,
                                const Document& parent,
                                const ScrollIntoViewParams& params) {
  return params.cross_origin_boundaries ||
         Window::CanAccessFrame(*parent.DefaultView(), *document.DefaultView());
}

}  // namespace

namespace scroll_into_view_util {

ScrollAlignment ResolveToPhysicalAlignment(LogicalPosition inline_position,
                                           LogicalPosition block_position,
                                           PhysicalAxis axis,
                                           const ComputedStyle& style) {
  const bool is_inline_axis =
      (axis == PhysicalAxis::kHorizontal) == style.IsHorizontalWritingMode();
  const PhysicalToLogical<Behavior> to_logical(
      style.GetWritingDirection(), /*top=*/Behavior::kStart,
      /*right=*/Behavior::kEnd, /*bottom=*/Behavior::kEnd,
      /*left=*/Behavior::kStart);
  switch (is_inline_axis ? inline_position : block_position) {
    case LogicalPosition::kCenter:
      return ScrollAlignment::Always(Behavior::kCenter);
    case LogicalPosition::kNearest:
      return ScrollAlignment::ToEdgeIfNeeded();
    case LogicalPosition::kStart:
      return ScrollAlignment::Always(is_inline_axis ? to_logical.InlineStart()
                                                    : to_logical.BlockStart());
    case LogicalPosition::kEnd:
      return ScrollAlignment::Always(is_inline_axis ? to_logical.InlineEnd()
                                                    : to_logical.BlockEnd());
  }
}

ScrollOffset GetScrollOffsetToExpose(
    const ScrollableArea& scrollable_area,
    const PhysicalRect& local_expose_rect,
    const PhysicalBoxStrut& expose_scroll_margin,
    const ScrollAlignment& align_x,
    const ScrollAlignment& align_y) {
  // Represent the rect in the container's scroll-origin coordinate.
  PhysicalRect expose_rect_no_margin = local_expose_rect;
  expose_rect_no_margin.Move(scrollable_area.LocalToScrollOriginOffset());
  PhysicalRect expose_rect = expose_rect_no_margin;
  expose_rect.Expand(expose_scroll_margin);
  // Prevent degenerate cases by giving the visible rect a minimum non-0 size.
  PhysicalRect visible_rect = scrollable_area.VisibleScrollSnapportRect();
  const LayoutUnit minimum = LayoutUnit::FromRawValue(1);
  visible_rect.SetWidth(std::max(visible_rect.Width(), minimum));
  visible_rect.SetHeight(std::max(visible_rect.Height(), minimum));

  const auto offset_along = [&](PhysicalAxis axis, float current_offset,
                                const ScrollAlignment& alignment) {
    return ScrollOffsetToExpose(
        RangeFrom(visible_rect, axis), RangeFrom(expose_rect_no_margin, axis),
        RangeFrom(expose_rect, axis), current_offset, alignment);
  };
  const ScrollOffset& current_offset = scrollable_area.GetScrollOffset();
  return ScrollOffset(
      offset_along(PhysicalAxis::kHorizontal, current_offset.x(), align_x),
      offset_along(PhysicalAxis::kVertical, current_offset.y(), align_y));
}

bool ScrollRectToVisible(const LayoutObject& target,
                         const PhysicalRect& absolute_rect,
                         const ScrollIntoViewParams& params,
                         ScrollPromiseResolver* resolver) {
  LayoutBox* const enclosing_box = target.EnclosingBox();
  if (!enclosing_box) {
    return false;
  }
  // If we've already skipped the layout object, we shouldn't skip scrolling
  // an ancestor scrolling container.
  const bool include_self = params.include_self || &target != enclosing_box;
  const ComputedStyle& style = target.Style();
  const PhysicalBoxStrut scroll_margin(LayoutUnit(style.ScrollMarginTop()),
                                       LayoutUnit(style.ScrollMarginRight()),
                                       LayoutUnit(style.ScrollMarginBottom()),
                                       LayoutUnit(style.ScrollMarginLeft()));

  // PerformBubblingScrollIntoViewWithResult(). A document element has no
  // nearest scroller, but its scroll ends with the frames of its process.
  const bool stops_at_scroller =
      params.only_nearest_container && !target.IsDocumentElement();
  bool has_stand_in_layout = target.View()->HasStandInLayout();
  PhysicalRect rect = absolute_rect;
  LayoutBox* box = enclosing_box;
  while (true) {
    AdjustRectToNotEmpty(rect);
    ScrollableArea* const area =
        include_self || box != enclosing_box ? ScrollableAreaOf(*box) : nullptr;
    if (area) {
      rect = area->ScrollIntoView(rect, scroll_margin, params,
                                  resolver ? resolver->CreateScrollCallback()
                                           : ScrollableArea::ScrollCallback());
    }

    // Within a document scrolls bubble along the containing block chain.
    const bool is_fixed_to_frame = IsFixedToFrame(*box);
    if (!is_fixed_to_frame) {
      LayoutBox* const containing_block = box->ContainingBlock();
      if (stops_at_scroller && (area || !containing_block)) {
        return has_stand_in_layout;
      }
      if (containing_block) {
        box = containing_block;
        continue;
      }
    }

    // Otherwise, we're bubbling across a frame boundary.
    Document* document = &box->GetDocument();
    HTMLFrameOwnerElement* owner = FrameOwnerOf(*document);
    if (is_fixed_to_frame) {
      // The frames around it could still show more of the box, but Blink stops
      // here, for the pages that go by it (https://crbug.com/1334265). What it
      // asks another process for comes from the outermost frame of this one,
      // which takes the rect for its own.
      while (owner && AreInSameProcess(*document, owner->GetDocument())) {
        document = &owner->GetDocument();
        owner = FrameOwnerOf(*document);
      }
      if (document != &box->GetDocument()) {
        // Blink lays out the frames around a document before it. Here nothing
        // may have asked for a layout of this one yet.
        document->UpdateStyleAndLayout();
      }
    }
    if (!owner ||
        !AllowedToPropagateToParent(*document, owner->GetDocument(), params)) {
      return has_stand_in_layout;
    }
    const bool is_in_same_process =
        AreInSameProcess(*document, owner->GetDocument());
    if (is_in_same_process && params.only_nearest_container) {
      return has_stand_in_layout;
    }
    owner->GetDocument().UpdateStyleAndLayout();
    auto* const owner_box = DynamicTo<LayoutBox>(owner->GetLayoutObject());
    const LayoutView* const view = document->GetLayoutView();
    if (!owner_box || !view) {
      return has_stand_in_layout;
    }
    has_stand_in_layout |= owner_box->View()->HasStandInLayout();
    if (!is_in_same_process) {
      // RemoteFrame::ScrollRectToVisible(), which the parent's process runs a
      // little later: the owner is what it shows, with its own margin, and the
      // rect counts from its border's corner rather than from its content's.
      // The browser has cut it to the frame by then, as
      // ScrollRectToVisibleInParentFrame() does, which leaves the frame's
      // corner of one that is beyond it. The promise does not wait for this.
      rect = Intersection(rect,
                          PhysicalRect(PhysicalOffset(),
                                       view->InitialContainingBlockSize()));
      ScrollIntoViewParams parent_params = params;
      parent_params.include_self = true;
      parent_params.only_nearest_container = false;
      has_stand_in_layout |= ScrollRectToVisible(
          *owner_box, LocalToAncestorRect(*owner_box, rect, owner_box->View()),
          parent_params);
      return has_stand_in_layout;
    }
    rect.Move(PhysicalContentBoxRect(*owner_box).offset);
    rect = LocalToAncestorRect(*owner_box, rect, owner_box->View());
    box = owner_box;
  }
}

}  // namespace scroll_into_view_util

}  // namespace mitto
