// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
//           (C) 2000 Dirk Mueller (mueller@kde.org)
//           (C) 2004 Allan Sandfeld Jensen (kde@carewolf.com)
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2011 Apple Inc.
//               All rights reserved.
// Copyright (C) 2009 Google Inc. All rights reserved.
// Copyright (C) 2009 Torch Mobile Inc. All rights reserved.
//               (http://www.torchmobile.com/)
// Copyright (C) 2000 Lars Knoll (knoll@kde.org)
//           (C) 2000 Antti Koivisto (koivisto@kde.org)
// Copyright (C) 2003, 2004, 2005, 2006, 2007, 2008, 2009, 2012 Apple Inc.
//               All rights reserved.
//           (C) 2005 Allan Sandfeld Jensen (kde@carewolf.com)
//           (C) 2005, 2006 Samuel Weinig (sam.weinig@gmail.com)
// Copyright (C) 2005, 2006, 2007, 2008, 2009, 2010 Apple Inc.
//               All rights reserved.
// Copyright (C) 2013 Adobe Systems Incorporated. All rights reserved.
// Copyright (C) 2003, 2006, 2007 Apple Inc. All rights reserved.
// Copyright (C) 2005, 2006, 2007, 2008, 2009 Apple Inc. All rights reserved.
// Copyright (C) 2010 Google Inc. All rights reserved.
// Copyright (C) 2003, 2006, 2007, 2009 Apple Inc. All rights reserved.
// Copyright (C) 2003, 2004, 2005, 2006, 2007, 2008, 2009 Apple Inc.
//               All rights reserved.
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009 Apple Inc.
//               All rights reserved.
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
// Copyright (C) 2006, 2007, 2008, 2009, 2010, 2011, 2012 Apple Inc. All rights
// reserved.
//
// Portions are Copyright (C) 1998 Netscape Communications Corporation.
//
// Other contributors:
//   Robert O'Callahan <roc+@cs.cmu.edu>
//   David Baron <dbaron@dbaron.org>
//   Christian Biesinger <cbiesinger@gmail.com>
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
//
// Copyright 2023 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/layout/map_coordinates.h"

#include <algorithm>
#include <unordered_map>
#include <vector>

#include "base/check.h"
#include "base/check_op.h"
#include "mitto/dom/document.h"
#include "mitto/dom/element.h"
#include "mitto/dom/node.h"
#include "mitto/dom/shadow_root.h"
#include "mitto/layout/block_break_token.h"
#include "mitto/layout/casting.h"
#include "mitto/layout/layout_box.h"
#include "mitto/layout/layout_box_model_object.h"
#include "mitto/layout/layout_inline.h"
#include "mitto/layout/layout_object.h"
#include "mitto/layout/layout_view.h"
#include "mitto/layout/physical_box_fragment.h"
#include "mitto/layout/scrollbars.h"
#include "mitto/layout/sticky_position.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/length_functions.h"
#include "mitto/style/length_types.h"
#include "mitto/style/style_box_types.h"
#include "ui/gfx/geometry/rect.h"
#include "ui/gfx/geometry/rect_conversions.h"

namespace mitto {

namespace {

// LayoutObject::OffsetFromScrollableContainer().
PhysicalOffset OffsetFromScrollableContainer(const LayoutObject& object,
                                             const LayoutObject& container) {
  DCHECK(container.IsScrollContainer());

  if (object.IsFixedPositioned() && container.IsLayoutView()) {
    return PhysicalOffset();
  }

  return -ScrolledContentOffset(To<LayoutBox>(container));
}

// LayoutBoxModelObject::StickyPositionOffset(), or nothing for what is not
// sticky, or not kept anywhere. A sticky inline box does not move yet.
PhysicalOffset StickyPositionOffset(const LayoutObject& object) {
  const auto* const box = DynamicTo<LayoutBox>(object);
  const StickyPosition* const sticky_position =
      box ? box->GetStickyPosition() : nullptr;
  return sticky_position ? sticky_position->Offset() : PhysicalOffset();
}

// LayoutBox::PaddingOutsets(): the padding that layout gave the box.
PhysicalBoxStrut PaddingOutsets(const LayoutBox& box) {
  return box.PhysicalFragmentCount() ? box.GetPhysicalFragment(0)->Padding()
                                     : PhysicalBoxStrut();
}

bool IsTableOrTableCell(const Node& node) {
  if (!node.IsElementNode()) {
    return false;
  }
  const auto& element = static_cast<const Element&>(node);
  return element.HasHTMLTagName(u"table") || element.HasHTMLTagName(u"td") ||
         element.HasHTMLTagName(u"th");
}

// LayoutBoxModelObject::AdjustedPositionRelativeTo().
PhysicalOffset AdjustedPositionRelativeTo(const LayoutBoxModelObject& object,
                                          const PhysicalOffset& start_point,
                                          const Element* offset_parent) {
  // If the element is the HTML body element or doesn't have a parent
  // return 0 and stop this algorithm.
  if (object.IsBody() || !object.Parent()) {
    return PhysicalOffset();
  }

  PhysicalOffset reference_point = start_point;

  // If the offsetParent is null, return the distance between the canvas origin
  // and the left/top border edge of the element and stop this algorithm.
  if (!offset_parent) {
    return reference_point;
  }

  if (const auto* offset_parent_object =
          DynamicTo<LayoutBoxModelObject>(offset_parent->GetLayoutObject())) {
    if (!object.IsOutOfFlowPositioned()) {
      reference_point += StickyPositionOffset(object);

      // Note that we may fail to find |offsetParent| while walking the
      // container chain, if |offsetParent| is an inline split into
      // continuations: <body style="display:inline;" id="offsetParent">
      // <div id="this">
      // This is why we have to do a nullptr check here.
      for (const LayoutObject* current = object.Container();
           current && current->GetNode() != offset_parent;
           current = current->Container()) {
        if (const auto* box = DynamicTo<LayoutBox>(current)) {
          reference_point += box->PhysicalLocation();
        }
      }

      if (offset_parent_object->IsBox() && offset_parent_object->IsBody() &&
          !offset_parent_object->IsPositioned()) {
        reference_point +=
            To<LayoutBox>(offset_parent_object)->PhysicalLocation();
      }
    }

    // Blink takes an inline offset parent's first line box's corner off
    // here, which lines do not have yet.

    if (const auto* box_parent = DynamicTo<LayoutBox>(offset_parent_object)) {
      if (!box_parent->IsBody()) {
        reference_point -= box_parent->BorderOutsets().Offset();
      }
    }
  }

  return reference_point;
}

// LayoutBox::BoundingBoxRelativeToFirstFragment(). A box has one fragment
// until boxes break across fragmentainers, whose later ones Blink places from
// the first.
PhysicalRect BoundingBoxRelativeToFirstFragment(const LayoutBox& box) {
  PhysicalRect bounding_rect;
  for (size_t i = 0; i < box.PhysicalFragmentCount(); ++i) {
    const PhysicalBoxFragment& fragment = *box.GetPhysicalFragment(i);
    bounding_rect.UniteEvenIfEmpty(
        PhysicalRect(PhysicalOffset(), fragment.Size()));
    if (const BlockBreakToken* break_token = fragment.GetBreakToken()) {
      if (break_token->IsAtBlockEnd()) {
        // Ignore subsequent fragments that are just there to hold overflowing
        // children.
        break;
      }
    }
  }
  return bounding_rect;
}

}  // namespace

PhysicalOffset OffsetFromContainer(const LayoutObject& object,
                                   const LayoutObject& container) {
  DCHECK_EQ(&container, object.Container());
  // LayoutBoxModelObject::OffsetFromContainerInternal().
  PhysicalOffset offset = StickyPositionOffset(object);
  // LayoutBox::OffsetFromContainerInternal(): the location that layout gave
  // the box.
  if (const auto* box = DynamicTo<LayoutBox>(object)) {
    offset += box->PhysicalLocation();
  }
  // LayoutObject::OffsetFromContainerInternal().
  if (container.IsScrollContainer()) {
    offset += OffsetFromScrollableContainer(object, container);
  }
  return offset;
}

PhysicalOffset OffsetFromAncestor(const LayoutObject& object,
                                  const LayoutObject* ancestor_container) {
  DCHECK(ancestor_container);
  if (ancestor_container == &object) {
    return PhysicalOffset();
  }

  PhysicalOffset offset;
  const LayoutObject* curr_container = &object;
  LayoutObject::AncestorSkipInfo skip_info(ancestor_container);
  do {
    const LayoutObject* next_container = curr_container->Container(&skip_info);

    // This means we reached the top without finding container.
    CHECK(next_container);
    offset += OffsetFromContainer(*curr_container, *next_container);
    curr_container = next_container;
  } while (curr_container != ancestor_container &&
           !skip_info.AncestorSkipped());
  if (skip_info.AncestorSkipped()) {
    DCHECK(curr_container);
    offset -= OffsetFromAncestor(*ancestor_container, curr_container);
  }

  return offset;
}

void MapLocalToAncestor(const LayoutObject& object,
                        const LayoutBoxModelObject* ancestor,
                        TransformState& transform_state,
                        MapCoordinatesFlags mode) {
  CHECK_EQ(transform_state.Direction(),
           TransformState::kApplyTransformDirection);
  if (ancestor == &object) {
    return;
  }

  // LayoutView::MapLocalToAncestor(): the view maps to nothing further.
  if (object.IsLayoutView()) {
    return;
  }

  LayoutObject::AncestorSkipInfo skip_info(ancestor);
  const LayoutObject* container = object.Container(&skip_info);
  if (!container) {
    return;
  }

  // If we skipped an ancestor, it must mean we have an ancestor that was passed
  // in.
  CHECK(!skip_info.AncestorSkipped() || ancestor);

  transform_state.Move(OffsetFromContainer(object, *container));

  if (skip_info.AncestorSkipped()) {
    // There can't be a transform between |ancestor| and |o|, because transforms
    // create containers, so it should be safe to just subtract the delta
    // between the ancestor and |o|.
    transform_state.Move(-OffsetFromAncestor(*ancestor, container));
    return;
  }

  MapLocalToAncestor(*container, ancestor, transform_state, mode);
}

void MapAncestorToLocal(const LayoutObject& object,
                        const LayoutBoxModelObject* ancestor,
                        TransformState& transform_state,
                        MapCoordinatesFlags mode) {
  CHECK_EQ(transform_state.Direction(),
           TransformState::kUnapplyInverseTransformDirection);
  if (&object == ancestor) {
    return;
  }

  // LayoutView::MapAncestorToLocal().
  if (object.IsLayoutView()) {
    return;
  }

  LayoutObject::AncestorSkipInfo skip_info(ancestor);
  const LayoutObject* container = object.Container(&skip_info);
  if (!container) {
    return;
  }

  if (!skip_info.AncestorSkipped()) {
    MapAncestorToLocal(*container, ancestor, transform_state, mode);
  }

  transform_state.Move(OffsetFromContainer(object, *container));

  if (skip_info.AncestorSkipped()) {
    transform_state.Move(-OffsetFromAncestor(*ancestor, container));
  }
}

gfx::PointF LocalToAncestorPoint(const LayoutObject& object,
                                 const gfx::PointF& local_point,
                                 const LayoutBoxModelObject* ancestor,
                                 MapCoordinatesFlags mode) {
  TransformState transform_state(TransformState::kApplyTransformDirection,
                                 local_point);
  MapLocalToAncestor(object, ancestor, transform_state, mode);
  transform_state.Flatten();

  return transform_state.LastPlanarPoint();
}

PhysicalOffset LocalToAncestorPoint(const LayoutObject& object,
                                    const PhysicalOffset& local_point,
                                    const LayoutBoxModelObject* ancestor,
                                    MapCoordinatesFlags mode) {
  return PhysicalOffset::FromPointFRound(
      LocalToAncestorPoint(object, gfx::PointF(local_point), ancestor, mode));
}

gfx::QuadF LocalToAncestorQuad(const LayoutObject& object,
                               const gfx::QuadF& local_quad,
                               const LayoutBoxModelObject* ancestor,
                               MapCoordinatesFlags mode) {
  // Track the point at the center of the quad's bounding box. As
  // MapLocalToAncestor() calls OffsetFromContainer(), it will use that point
  // as the reference point to decide which column's transform to apply in
  // multiple-column blocks.
  TransformState transform_state(TransformState::kApplyTransformDirection,
                                 local_quad.BoundingBox().CenterPoint(),
                                 local_quad);
  MapLocalToAncestor(object, ancestor, transform_state, mode);
  transform_state.Flatten();

  return transform_state.LastPlanarQuad();
}

gfx::QuadF LocalRectToAncestorQuad(const LayoutObject& object,
                                   const PhysicalRect& rect,
                                   const LayoutBoxModelObject* ancestor,
                                   MapCoordinatesFlags mode) {
  return LocalToAncestorQuad(object, gfx::QuadF(gfx::RectF(rect)), ancestor,
                             mode);
}

PhysicalRect LocalToAncestorRect(const LayoutObject& object,
                                 const PhysicalRect& rect,
                                 const LayoutBoxModelObject* ancestor,
                                 MapCoordinatesFlags mode) {
  return PhysicalRect::EnclosingRect(
      LocalRectToAncestorQuad(object, rect, ancestor, mode).BoundingBox());
}

gfx::PointF AncestorToLocalPoint(const LayoutObject& object,
                                 const LayoutBoxModelObject* ancestor,
                                 const gfx::PointF& container_point,
                                 MapCoordinatesFlags mode) {
  TransformState transform_state(
      TransformState::kUnapplyInverseTransformDirection, container_point);
  MapAncestorToLocal(object, ancestor, transform_state, mode);
  transform_state.Flatten();

  return transform_state.LastPlanarPoint();
}

PhysicalOffset AncestorToLocalPoint(const LayoutObject& object,
                                    const LayoutBoxModelObject* ancestor,
                                    const PhysicalOffset& container_point,
                                    MapCoordinatesFlags mode) {
  return PhysicalOffset::FromPointFRound(AncestorToLocalPoint(
      object, ancestor, gfx::PointF(container_point), mode));
}

gfx::QuadF AncestorToLocalQuad(const LayoutObject& object,
                               const LayoutBoxModelObject* ancestor,
                               const gfx::QuadF& quad,
                               MapCoordinatesFlags mode) {
  TransformState transform_state(
      TransformState::kUnapplyInverseTransformDirection,
      quad.BoundingBox().CenterPoint(), quad);
  MapAncestorToLocal(object, ancestor, transform_state, mode);
  transform_state.Flatten();
  return transform_state.LastPlanarQuad();
}

PhysicalRect AncestorToLocalRect(const LayoutObject& object,
                                 const LayoutBoxModelObject* ancestor,
                                 const PhysicalRect& rect,
                                 MapCoordinatesFlags mode) {
  return PhysicalRect::EnclosingRect(
      AncestorToLocalQuad(object, ancestor, gfx::QuadF(gfx::RectF(rect)), mode)
          .BoundingBox());
}

void QuadsInAncestor(const LayoutObject& object,
                     std::vector<gfx::QuadF>& quads,
                     const LayoutBoxModelObject* ancestor,
                     MapCoordinatesFlags mode) {
  if (object.IsLayoutView()) {
    // LayoutView::QuadsInAncestorInternal(): the size of its scrollable area,
    // which is the view's own.
    quads.push_back(LocalRectToAncestorQuad(
        object,
        PhysicalRect(PhysicalOffset(), To<LayoutBox>(object).StitchedSize()),
        ancestor, mode));
    return;
  }
  // LayoutBox::QuadsInAncestorInternal(): the border box of each fragment, of
  // which a box has one until boxes break across fragmentainers, whose later
  // ones Blink places from the first.
  if (const auto* box = DynamicTo<LayoutBox>(object)) {
    if (box->PhysicalFragmentCount()) {
      quads.push_back(LocalRectToAncestorQuad(
          object,
          PhysicalRect(PhysicalOffset(), box->GetPhysicalFragment(0)->Size()),
          ancestor, mode));
    }
  }
}

gfx::RectF AbsoluteBoundingBoxRectF(const LayoutObject& object,
                                    MapCoordinatesFlags flags) {
  DCHECK(!flags.Has(MapCoordinatesMode::kIgnoreTransforms));
  std::vector<gfx::QuadF> quads;
  AbsoluteQuads(object, quads, flags);

  if (quads.empty()) {
    return gfx::RectF();
  }

  gfx::RectF result = quads[0].BoundingBox();
  for (size_t i = 1; i < quads.size(); ++i) {
    result.Union(quads[i].BoundingBox());
  }
  return result;
}

gfx::Rect AbsoluteBoundingBoxRect(const LayoutObject& object,
                                  MapCoordinatesFlags flags) {
  DCHECK(!flags.Has(MapCoordinatesMode::kIgnoreTransforms));
  std::vector<gfx::QuadF> quads;
  AbsoluteQuads(object, quads, flags);

  if (quads.empty()) {
    return gfx::Rect();
  }

  gfx::RectF result;
  for (const gfx::QuadF& quad : quads) {
    result.Union(quad.BoundingBox());
  }
  return gfx::ToEnclosingRect(result);
}

PhysicalRect PhysicalBorderBoxRect(const LayoutBox& box) {
  return PhysicalRect(PhysicalOffset(), box.StitchedSize());
}

PhysicalRect PhysicalContentBoxRect(const LayoutBox& box) {
  PhysicalRect rect = box.PhysicalPaddingBoxRect();
  rect.Contract(PaddingOutsets(box));
  rect.size.ClampNegativeToZero();
  return rect;
}

PhysicalOffset ScrolledContentOffset(const LayoutBox& box) {
  DCHECK(box.IsScrollContainer());
  return PhysicalOffset();
}

PhysicalRect ScrollContainerOverflowRect(const LayoutBox& box) {
  // PaintLayerScrollableArea::UpdateScrollDimensions(). The layout viewport
  // can be larger than the document's scrollable overflow when top controls
  // are hidden. Expand the overflow here to ensure that our contents size >=
  // visible size.
  PhysicalRect overflow_rect = box.ScrollableOverflowRect();
  overflow_rect.Unite(
      PhysicalRect(overflow_rect.offset, box.PhysicalPaddingBoxRect().size));
  return overflow_rect;
}

gfx::Size ScrollContainerContentsSize(const LayoutBox& box) {
  // PixelSnappedContentsSize() of the padding box's corner.
  return ToPixelSnappedRect(PhysicalRect(box.PhysicalPaddingBoxRect().offset,
                                         ScrollContainerOverflowRect(box).size))
      .size();
}

LayoutUnit ScrollWidth(const LayoutBox& box) {
  if (box.IsScrollContainer()) {
    return ScrollContainerOverflowRect(box).Width();
  }
  const ComputedStyle& style = box.Style();
  if ((style.ScrollbarGutter() & kScrollbarGutterStable) &&
      style.OverflowBlockDirection() == EOverflow::kHidden) {
    // Without a scrollable area, which a box that is no scroll container has
    // none of.
    return box.ScrollableOverflowRect().Width();
  }
  // For objects with scrollable overflow, this matches IE.
  const PhysicalRect overflow_rect = box.ScrollableOverflowRect();
  if (!style.GetWritingDirection().IsFlippedX()) {
    return std::max(box.PhysicalPaddingBoxRect().Width(),
                    overflow_rect.Right() - box.BorderOutsets().left);
  }
  return box.PhysicalPaddingBoxRect().Width() -
         std::min(LayoutUnit(), overflow_rect.X() - box.BorderOutsets().left);
}

LayoutUnit ScrollHeight(const LayoutBox& box) {
  if (box.IsScrollContainer()) {
    return ScrollContainerOverflowRect(box).Height();
  }
  const ComputedStyle& style = box.Style();
  if ((style.ScrollbarGutter() & kScrollbarGutterStable) &&
      style.OverflowBlockDirection() == EOverflow::kHidden) {
    return box.ScrollableOverflowRect().Height();
  }
  // For objects with visible overflow, this matches IE.
  // FIXME: Need to work right with writing modes.
  return std::max(
      box.PhysicalPaddingBoxRect().Height(),
      box.ScrollableOverflowRect().Bottom() - box.BorderOutsets().top);
}

namespace {

// InfiniteIntRect(): a rect that holds any other, whose edges convert among
// int, float and LayoutUnit losslessly.
constexpr gfx::Rect InfiniteIntRect() {
  constexpr int kInfiniteXY = LayoutUnit::Min().ToInt() / 4;
  constexpr int kInfiniteWH = LayoutUnit::Max().ToInt() / 2;
  return gfx::Rect(kInfiniteXY, kInfiniteXY, kInfiniteWH, kInfiniteWH);
}

// LayoutObject::HasCSSClip().
bool HasCSSClip(const LayoutObject& object) {
  return object.IsOutOfFlowPositioned() && !object.Style().HasAutoClip();
}

// LayoutObject::ShouldClipOverflowAlongEitherAxis(), which only a box does.
bool ShouldClipOverflowAlongEitherAxis(const LayoutObject& object) {
  const auto* box = DynamicTo<LayoutBox>(object);
  return box && box->GetOverflowClipAxes() != kNoOverflowClip;
}

// LayoutObject::HasClipRelatedProperty().
bool HasClipRelatedProperty(const LayoutObject& object) {
  // CSS clip applies clip to the current element and all descendants.
  // CSS overflow clip applies only to containing-block descendants.
  // CSS contain:paint applies to all descendants by making itself a containing
  // block for all descendants.
  if (HasCSSClip(object) || ShouldClipOverflowAlongEitherAxis(object)) {
    return true;
  }
  // Paint containment establishes isolation which creates clip isolation nodes.
  // Style & Layout containment also establish isolation.
  return object.ShouldApplyPaintContainment() ||
         (object.Style().ContainsStyle() &&
          object.ShouldApplyLayoutContainment());
}

// ApplyVisibleOverflowToClipRect(): no clip along an axis that is visible.
void ApplyVisibleOverflowToClipRect(OverflowClipAxes overflow_clip,
                                    PhysicalRect& clip_rect) {
  DCHECK_NE(overflow_clip, kOverflowClipBothAxis);
  const gfx::Rect infinite_rect(InfiniteIntRect());
  if ((overflow_clip & kOverflowClipX) == kNoOverflowClip) {
    clip_rect.offset.left = LayoutUnit(infinite_rect.x());
    clip_rect.size.width = LayoutUnit(infinite_rect.width());
  }
  if ((overflow_clip & kOverflowClipY) == kNoOverflowClip) {
    clip_rect.offset.top = LayoutUnit(infinite_rect.y());
    clip_rect.size.height = LayoutUnit(infinite_rect.height());
  }
}

// LayoutBox::ExcludeScrollbars() of the scrollbars alone, as overflow clips
// take them out: the room that `scrollbar-gutter` keeps hides nothing, and an
// overlay scrollbar takes no room.
void ExcludeScrollbars(const LayoutBox& box, PhysicalRect& rect) {
  const Scrollbars* const scrollbars = box.GetScrollbars();
  if (!scrollbars) {
    return;
  }
  const LayoutUnit vertical_width(scrollbars->VerticalWidth(box));
  const LayoutUnit horizontal_height(scrollbars->HorizontalHeight(box));
  if (box.Style().ShouldPlaceVerticalScrollbarOnLeft()) {
    rect.offset.left += vertical_width;
  }
  rect.size.width -= vertical_width;
  rect.size.height -= horizontal_height;
  rect.size.ClampNegativeToZero();
}

// LayoutBox::ContainedContentsScroll().
bool ContainedContentsScroll(const LayoutBox& box,
                             const LayoutObject& contents) {
  if (box.IsLayoutView() &&
      contents.Style().GetPosition() == EPosition::kFixed) {
    return false;
  }
  return box.IsScrollContainer();
}

// LayoutBox::ApplyBoxClips().
bool ApplyBoxClips(const LayoutBox& box,
                   TransformState& transform_state,
                   VisualRectFlags visual_rect_flags) {
  if (visual_rect_flags.Has(VisualRectFlag::kSkipAncestorAndViewportClips)) {
    return true;
  }
  transform_state.Flatten();
  PhysicalRect rect = PhysicalRect::EnclosingRect(
      transform_state.LastPlanarQuad().BoundingBox());

  bool does_intersect;
  // This won't work fully correctly for fixed-position elements, who should
  // receive CSS clip but for whom the current object is not in the containing
  // block chain.
  const PhysicalRect clip_rect = ClippingRect(box);
  if (visual_rect_flags.Has(VisualRectFlag::kEdgeInclusive)) {
    does_intersect = rect.InclusiveIntersect(clip_rect);
  } else {
    rect.Intersect(clip_rect);
    does_intersect = !rect.IsEmpty();
  }
  transform_state.SetQuad(gfx::QuadF(gfx::RectF(rect)));

  return does_intersect;
}

// LayoutBox::MapContentsRectToBoxSpace(): from the coordinates of `box`'s
// contents to its own, through its scroll offset and its clips.
bool MapContentsRectToBoxSpace(const LayoutBox& box,
                               TransformState& transform_state,
                               const LayoutObject& contents,
                               VisualRectFlags visual_rect_flags) {
  if (!HasClipRelatedProperty(box)) {
    return true;
  }

  if (ContainedContentsScroll(box, contents)) {
    transform_state.Move(-ScrolledContentOffset(box));
  }

  return ApplyBoxClips(box, transform_state, visual_rect_flags);
}

// LayoutBox::MapVisualRectToContainer() of a box without a transform: by its
// offset in the container, then through the container's scroll and clips.
// Transforms, and with them the accumulation of preserve-3d, come later.
bool MapVisualRectToContainer(const LayoutBox& box,
                              const LayoutObject& container,
                              const PhysicalOffset& container_offset,
                              const LayoutObject* ancestor,
                              VisualRectFlags visual_rect_flags,
                              TransformState& transform_state) {
  // If there is no transform on this box, adjust for container offset and
  // container scrolling, then apply container clip.
  transform_state.Move(container_offset);
  if (const auto* container_box = DynamicTo<LayoutBox>(container);
      container_box && &container != ancestor &&
      !MapContentsRectToBoxSpace(*container_box, transform_state, box,
                                 visual_rect_flags)) {
    return false;
  }
  return true;
}

bool MapToVisualRectInAncestorSpaceInternal(
    const LayoutObject& object,
    const LayoutBoxModelObject* ancestor,
    TransformState& transform_state,
    VisualRectFlags visual_rect_flags);

// LayoutView::MapToVisualRectInAncestorSpaceInternal(). A Page's document is
// its outermost main frame's, which no frame owns and which maps to nothing
// further. The view's clip of the viewport is its overflow clip, which a box
// in it has met on the way.
bool ViewToVisualRectInAncestorSpace(const LayoutView& view,
                                     const LayoutBoxModelObject* ancestor,
                                     TransformState& transform_state,
                                     VisualRectFlags visual_rect_flags) {
  // Blink applies the view's transform of full page zooming first, which it
  // never has here, as the zoom is in layout's units.
  transform_state.Flatten();

  if (ancestor == &view) {
    return true;
  }

  const bool apply_viewport_clip =
      !visual_rect_flags.Has(VisualRectFlag::kSkipAncestorAndViewportClips);

  PhysicalRect rect = PhysicalRect::EnclosingRect(
      transform_state.LastPlanarQuad().BoundingBox());
  const bool apply_overflow_clip =
      apply_viewport_clip &&
      !visual_rect_flags.Has(VisualRectFlag::kDontApplyMainFrameOverflowClip);
  const bool apply_viewport_transform =
      visual_rect_flags.Has(VisualRectFlag::kApplyRemoteViewportTransform);

  // When mapping into the viewport space (ancestor == nullptr) for the
  // outermost main frame, apply the local visual viewport transform (page
  // scale + visual viewport location), which is the identity, as the visual
  // viewport is the layout viewport: nothing zooms it by pinching. Apply the
  // same local-root viewport clipping semantics as the GeometryMapper
  // viewport fast path.
  if (apply_viewport_transform && apply_overflow_clip) {
    // LayoutView::ViewRect(): the frame's size, which the view's is.
    const PhysicalRect view_rectangle = PhysicalBorderBoxRect(view);
    if (visual_rect_flags.Has(VisualRectFlag::kEdgeInclusive)) {
      if (!rect.InclusiveIntersect(view_rectangle)) {
        transform_state.SetQuad(gfx::QuadF(gfx::RectF(rect)));
        return false;
      }
    } else {
      rect.Intersect(view_rectangle);
    }
  }

  // LocalFrameView::MapToVisualRectInRemoteRootFrame(): this is the top-level
  // frame, so no mapping necessary.
  transform_state.SetQuad(gfx::QuadF(gfx::RectF(rect)));
  return true;
}

// LayoutBox::MapToVisualRectInAncestorSpaceInternal(). Blink first inflates
// the rect by the box's filters, which computed style does not have yet, and
// maps an element that a canvas draws through the canvas, which none does.
bool BoxToVisualRectInAncestorSpace(const LayoutBox& box,
                                    const LayoutBoxModelObject* ancestor,
                                    TransformState& transform_state,
                                    VisualRectFlags visual_rect_flags) {
  if (ancestor == &box) {
    return true;
  }

  LayoutObject::AncestorSkipInfo skip_info(ancestor);
  const LayoutObject* const container = box.Container(&skip_info);
  if (!container) {
    return true;
  }

  // Blink adds the scroll of an anchored box's anchor here, which no box has
  // yet.
  const PhysicalOffset container_offset =
      box.PhysicalLocation() + StickyPositionOffset(box);

  if (!MapVisualRectToContainer(box, *container, container_offset, ancestor,
                                visual_rect_flags, transform_state)) {
    return false;
  }

  if (skip_info.AncestorSkipped()) {
    // If the ancestor is below the container, then we need to map the rect into
    // ancestor's coordinates.
    const PhysicalOffset ancestor_container_offset =
        OffsetFromAncestor(*ancestor, container);
    transform_state.Move(-ancestor_container_offset);
    return true;
  }

  if (box.IsFixedPositioned() && container == ancestor &&
      container->IsLayoutView() && container->IsScrollContainer()) {
    // LayoutView::OffsetForFixedPosition(): the view's scroll offset.
    transform_state.Move(ScrolledContentOffset(To<LayoutBox>(*container)));
  }

  return MapToVisualRectInAncestorSpaceInternal(
      *container, ancestor, transform_state, visual_rect_flags);
}

// LayoutInline::MapToVisualRectInAncestorSpaceInternal(). Blink moves a
// sticky inline box by its offset, which none has yet.
bool InlineToVisualRectInAncestorSpace(const LayoutInline& inline_box,
                                       const LayoutBoxModelObject* ancestor,
                                       TransformState& transform_state,
                                       VisualRectFlags visual_rect_flags) {
  if (ancestor == &inline_box) {
    return true;
  }

  const LayoutObject* const container = inline_box.Container();
  DCHECK_EQ(container, inline_box.Parent());
  if (!container) {
    return true;
  }

  if (const auto* container_box = DynamicTo<LayoutBox>(container);
      container_box && container != ancestor &&
      !MapContentsRectToBoxSpace(*container_box, transform_state, inline_box,
                                 visual_rect_flags)) {
    return false;
  }

  return MapToVisualRectInAncestorSpaceInternal(
      *container, ancestor, transform_state, visual_rect_flags);
}

// LayoutObject::MapToVisualRectInAncestorSpaceInternal(), and the overrides
// of the view, boxes and inline boxes.
bool MapToVisualRectInAncestorSpaceInternal(
    const LayoutObject& object,
    const LayoutBoxModelObject* ancestor,
    TransformState& transform_state,
    VisualRectFlags visual_rect_flags) {
  if (const auto* view = DynamicTo<LayoutView>(object)) {
    return ViewToVisualRectInAncestorSpace(*view, ancestor, transform_state,
                                           visual_rect_flags);
  }
  if (const auto* box = DynamicTo<LayoutBox>(object)) {
    return BoxToVisualRectInAncestorSpace(*box, ancestor, transform_state,
                                          visual_rect_flags);
  }
  if (const auto* inline_box = DynamicTo<LayoutInline>(object)) {
    return InlineToVisualRectInAncestorSpace(
        *inline_box, ancestor, transform_state, visual_rect_flags);
  }

  // For any layout object that doesn't override this method (the main example
  // is LayoutText), the rect is assumed to be in the parent's coordinate space.

  if (ancestor == &object) {
    return true;
  }

  if (const LayoutObject* parent = object.Parent()) {
    if (const auto* parent_box = DynamicTo<LayoutBox>(parent)) {
      if (parent != ancestor &&
          !MapContentsRectToBoxSpace(*parent_box, transform_state, object,
                                     visual_rect_flags)) {
        return false;
      }
    }
    return MapToVisualRectInAncestorSpaceInternal(
        *parent, ancestor, transform_state, visual_rect_flags);
  }
  return true;
}

}  // namespace

bool MapToVisualRectInAncestorSpace(const LayoutObject& object,
                                    const LayoutBoxModelObject* ancestor,
                                    PhysicalRect& rect,
                                    VisualRectFlags visual_rect_flags) {
  gfx::RectF float_rect(rect);
  const bool intersects = MapToVisualRectInAncestorSpace(
      object, ancestor, float_rect, visual_rect_flags);
  rect = PhysicalRect::EnclosingRect(float_rect);
  return intersects;
}

bool MapToVisualRectInAncestorSpace(const LayoutObject& object,
                                    const LayoutBoxModelObject* ancestor,
                                    gfx::RectF& rect,
                                    VisualRectFlags visual_rect_flags) {
  // Blink takes the paint property trees with kUseGeometryMapper where it
  // can, which give the same.
  TransformState transform_state(TransformState::kApplyTransformDirection,
                                 gfx::QuadF(rect));
  const bool intersects = MapToVisualRectInAncestorSpaceInternal(
      object, ancestor, transform_state, visual_rect_flags);
  transform_state.Flatten();
  rect = transform_state.LastPlanarQuad().BoundingBox();
  return intersects;
}

PhysicalRect OverflowClipRect(const LayoutBox& box) {
  // The view, which is the effective root scroller, clips at its view rect,
  // which its border box is.
  PhysicalRect clip_rect = PhysicalBorderBoxRect(box);
  clip_rect.Contract(box.BorderOutsets());

  // Blink snaps the rect of a video and of embedded content beforehand, which
  // have no boxes of their own yet.

  if (box.HasNonVisibleOverflow()) {
    const OverflowClipAxes overflow_clip = box.GetOverflowClipAxes();
    if (overflow_clip != kOverflowClipBothAxis) {
      ApplyVisibleOverflowToClipRect(overflow_clip, clip_rect);
    } else if (box.ShouldApplyOverflowClipMargin()) {
      const StyleOverflowClipMargin& margin = *box.Style().OverflowClipMargin();
      switch (margin.GetReferenceBox()) {
        case StyleOverflowClipMargin::ReferenceBox::kBorderBox:
          clip_rect.Expand(box.BorderOutsets());
          break;
        case StyleOverflowClipMargin::ReferenceBox::kPaddingBox:
          break;
        case StyleOverflowClipMargin::ReferenceBox::kContentBox:
          clip_rect.Contract(PaddingOutsets(box));
          break;
      }
      clip_rect.Inflate(LayoutUnit(margin.GetMargin()));
    }
  }

  if (box.IsScrollContainer()) {
    // The additional gutters created by scrollbar-gutter don't occlude the
    // content underneath, so they should not be clipped out here.
    // See https://crbug.com/710214
    ExcludeScrollbars(box, clip_rect);
  }

  return clip_rect;
}

PhysicalRect CSSClipRect(const LayoutBox& box) {
  const PhysicalSize stitched_size = box.StitchedSize();
  PhysicalRect clip_rect(PhysicalOffset(), stitched_size);
  const LayoutUnit width = stitched_size.width;
  const LayoutUnit height = stitched_size.height;
  const LengthBox& clip = box.Style().Clip();

  if (!clip.Left().IsAuto()) {
    const LayoutUnit c = ValueForLength(clip.Left(), width);
    clip_rect.offset.left += c;
    clip_rect.size.width -= c;
  }

  if (!clip.Right().IsAuto()) {
    clip_rect.size.width -= width - ValueForLength(clip.Right(), width);
  }

  if (!clip.Top().IsAuto()) {
    const LayoutUnit c = ValueForLength(clip.Top(), height);
    clip_rect.offset.top += c;
    clip_rect.size.height -= c;
  }

  if (!clip.Bottom().IsAuto()) {
    clip_rect.size.height -= height - ValueForLength(clip.Bottom(), height);
  }

  return clip_rect;
}

PhysicalRect ClippingRect(const LayoutBox& box) {
  PhysicalRect result(InfiniteIntRect());
  if (ShouldClipOverflowAlongEitherAxis(box)) {
    result = OverflowClipRect(box);
  }
  if (HasCSSClip(box)) {
    result.Intersect(CSSClipRect(box));
  }
  return result;
}

const Node& TreeScopeRoot(const Node& node) {
  if (const ShadowRoot* const shadow_root = node.ContainingShadowRoot()) {
    return *shadow_root;
  }
  return node.GetDocument();
}

TreeScopeRoots::TreeScopeRoots() = default;

TreeScopeRoots::~TreeScopeRoots() = default;

const Node& TreeScopeRoots::Of(const Node& node) {
  std::vector<const Node*> passed;
  const Node* tree_root = &node;
  for (const Node* current = &node; current; current = current->ParentNode()) {
    if (const auto found = tree_roots_.find(current);
        found != tree_roots_.end()) {
      tree_root = found->second;
      break;
    }
    passed.push_back(current);
    tree_root = current;
  }
  for (const Node* passed_node : passed) {
    tree_roots_.emplace(passed_node, tree_root);
  }
  if (tree_root->IsShadowRoot()) {
    return *tree_root;
  }
  return node.GetDocument();
}

std::vector<const Node*> AncestorTreeScopes(const Element& element,
                                            TreeScopeRoots& roots) {
  std::vector<const Node*> scopes;
  for (const Element* ancestor = &element; ancestor;
       ancestor = ancestor->OwnerShadowHost()) {
    scopes.push_back(&roots.Of(*ancestor));
  }
  return scopes;
}

Element* OffsetParent(const LayoutObject& object, const Element* base) {
  // Spec: https://drafts.csswg.org/cssom-view-1/#dom-htmlelement-offsetparent
  if (object.IsDocumentElement() || object.IsBody()) {
    return nullptr;
  }

  bool in_position_fixed = object.IsFixedPositioned();
  TreeScopeRoots roots;
  std::vector<const Node*> ancestor_tree_scopes;
  if (base) {
    ancestor_tree_scopes = AncestorTreeScopes(*base, roots);
  }
  const float effective_zoom = object.Style().EffectiveZoom();
  Node* node = nullptr;
  for (LayoutObject* ancestor = object.Parent(); ancestor;
       ancestor = ancestor->Parent()) {
    node = ancestor->GetNode();

    if (!node) {
      continue;
    }

    // If |base| was provided, then we should not return an Element which is
    // closed shadow hidden from |base|. If we keep going up the flat tree, then
    // we will eventually get to a node which is not closed shadow hidden from
    // |base|. https://github.com/w3c/csswg-drafts/issues/159
    if (base &&
        !std::ranges::contains(ancestor_tree_scopes, &roots.Of(*node))) {
      // If a fixed position containing block is found within the shadow tree,
      // we should treat it as exiting the fixed position mode.
      if (ancestor->CanContainFixedPositionObjects()) {
        in_position_fixed = false;
      } else if (ancestor->IsFixedPositioned()) {
        in_position_fixed = true;
      }
      continue;
    }

    if (in_position_fixed) {
      // If the computed value of the position property of ancestor is fixed,
      // and no ancestor establishes a fixed position containing block,
      // terminate this algorithm and return null.
      if (ancestor->CanContainFixedPositionObjects()) {
        break;
      }
    } else {
      if (ancestor->CanContainAbsolutePositionObjects()) {
        break;
      }

      if (node->IsElementNode() &&
          static_cast<const Element&>(*node).HasHTMLTagName(u"body")) {
        break;
      }

      if (!object.IsPositioned() && IsTableOrTableCell(*node)) {
        break;
      }
    }

    // Webkit specific extension where offsetParent stops at zoom level changes.
    if (effective_zoom != ancestor->Style().EffectiveZoom()) {
      break;
    }

    in_position_fixed |= ancestor->IsFixedPositioned();
  }

  return node && node->IsElementNode() ? static_cast<Element*>(node) : nullptr;
}

PhysicalOffset OffsetPoint(const LayoutBoxModelObject& object,
                           const Element* offset_parent) {
  // LayoutBox::OffsetPoint(). LayoutInline's starts at its first line box's
  // corner, which lines do not have yet.
  const auto* box = DynamicTo<LayoutBox>(object);
  return AdjustedPositionRelativeTo(
      object, box ? box->PhysicalLocation() : PhysicalOffset(), offset_parent);
}

LayoutUnit OffsetWidth(const LayoutBoxModelObject& object) {
  const auto* box = DynamicTo<LayoutBox>(object);
  return box ? BoundingBoxRelativeToFirstFragment(*box).size.width
             : LayoutUnit();
}

LayoutUnit OffsetHeight(const LayoutBoxModelObject& object) {
  const auto* box = DynamicTo<LayoutBox>(object);
  return box ? BoundingBoxRelativeToFirstFragment(*box).size.height
             : LayoutUnit();
}

}  // namespace mitto
