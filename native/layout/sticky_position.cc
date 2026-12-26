// Copyright 2016 The Chromium Authors
// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
//           (C) 2005 Allan Sandfeld Jensen (kde@carewolf.com)
//           (C) 2005, 2006 Samuel Weinig (sam.weinig@gmail.com)
// Copyright (C) 2005, 2006, 2007, 2008, 2009 Apple Inc. All rights reserved.
// Copyright (C) 2010 Google Inc. All rights reserved.
// Copyright (C) 2005, 2006, 2007, 2008, 2009, 2010 Apple Inc.
//               All rights reserved.
// Copyright (C) 2013 Adobe Systems Incorporated. All rights reserved.
//           (C) 2000 Dirk Mueller (mueller@kde.org)
//           (C) 2004 Allan Sandfeld Jensen (kde@carewolf.com)
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2011 Apple Inc.
//               All rights reserved.
// Copyright (C) 2009 Google Inc. All rights reserved.
// Copyright (C) 2009 Torch Mobile Inc. All rights reserved.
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

#include "mitto/layout/sticky_position.h"

#include <algorithm>

#include "base/check.h"
#include "mitto/geometry/physical_size.h"
#include "mitto/layout/casting.h"
#include "mitto/layout/geometry/box_strut.h"
#include "mitto/layout/geometry/physical_rect.h"
#include "mitto/layout/layout_box.h"
#include "mitto/layout/layout_box_model_object.h"
#include "mitto/layout/layout_inline.h"
#include "mitto/layout/layout_object.h"
#include "mitto/layout/map_coordinates.h"
#include "mitto/layout/physical_box_fragment.h"
#include "mitto/layout/scrollable_area.h"
#include "mitto/layout/table/layout_table.h"
#include "mitto/layout/table/layout_table_cell.h"
#include "mitto/layout/table/layout_table_row.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/length.h"
#include "mitto/style/length_functions.h"
#include "mitto/style/writing_direction_mode.h"
#include "ui/gfx/geometry/point.h"

namespace mitto {

namespace {

// BoxEdge.
struct Range {
  LayoutUnit End() const { return offset + size; }

  LayoutUnit offset;
  LayoutUnit size;
};

Range RangeOf(const PhysicalRect& rect, PhysicalAxis axis) {
  return axis == PhysicalAxis::kHorizontal ? Range{rect.X(), rect.Width()}
                                           : Range{rect.Y(), rect.Height()};
}

bool ScrollsAlong(const LayoutBox& box, PhysicalAxis axis) {
  return static_cast<bool>(ScrollableAxes(box) &
                           (axis == PhysicalAxis::kHorizontal
                                ? kPhysicalAxesHorizontal
                                : kPhysicalAxesVertical));
}

// Null where none is, as `overflow: clip` on the root element makes it.
const LayoutBox* ScrollContainerOf(const LayoutBoxModelObject& object,
                                   PhysicalAxis axis) {
  const LayoutBox* container = object.ContainingBlock();
  while (container && !ScrollsAlong(*container, axis)) {
    container = container->ContainingBlock();
  }
  return container;
}

// Whether a fixed box around `object` keeps it from moving with what is in
// `scroll_container`.
bool IsFixedToView(const LayoutBoxModelObject& object,
                   const LayoutBox& scroll_container) {
  if (!scroll_container.IsLayoutView()) {
    return false;
  }
  const LayoutBoxModelObject* outermost = &object;
  while (outermost->ContainingBlock() != &scroll_container) {
    outermost = outermost->ContainingBlock();
  }
  return outermost->IsFixedPositioned();
}

// How far the constraining rect of a scroll container is from where it is
// before any scroll: by LayoutBox::ComputeStickyConstrainingRect() back from
// the scroll origin, and by ComputeOffset() on by the scroll position.
LayoutUnit ScrollOffsetOf(const LayoutBoxModelObject& object,
                          const LayoutBox& scroll_container,
                          PhysicalAxis axis) {
  const bool horizontal = axis == PhysicalAxis::kHorizontal;
  if (IsFixedToView(object, scroll_container)) {
    // If the sticky object is fixed to view, it doesn't scroll, so ignore
    // the scroll position.
    const gfx::Point origin = ScrollOrigin(scroll_container);
    return -LayoutUnit(horizontal ? origin.x() : origin.y());
  }
  const PhysicalOffset offset = ScrolledContentOffset(scroll_container);
  return horizontal ? offset.left : offset.top;
}

// LayoutBoxModelObject::StickyContainer(), without the anonymous ones. That of
// a cell or a row is the table.
const LayoutBox& StickyContainerOf(const LayoutBoxModelObject& object) {
  const LayoutBox* container;
  if (const auto* const cell = DynamicTo<LayoutTableCell>(object)) {
    container = cell->Table();
  } else if (const auto* const row = DynamicTo<LayoutTableRow>(object)) {
    container = row->Table();
  } else {
    container = object.ContainingBlock();
  }
  while (container->IsAnonymous()) {
    container = container->ContainingBlock();
  }
  return *container;
}

// LayoutObject::LocalToAncestorRect(), without transforms, scroll offsets and
// sticky offsets.
PhysicalOffset OffsetIn(const LayoutBox& ancestor, const LayoutBox& box) {
  PhysicalOffset offset;
  for (const LayoutBox* current = &box; current && current != &ancestor;
       current = current->LocationContainer()) {
    offset += current->PhysicalLocation();
  }
  return offset;
}

// Where `object` is in `scroll_container` without any sticky offset.
PhysicalRect StickyBoxRect(const LayoutBoxModelObject& object,
                           const LayoutBox& scroll_container) {
  if (const auto* const layout_inline = DynamicTo<LayoutInline>(object)) {
    PhysicalRect rect = layout_inline->PhysicalLinesBoundingBox();
    // The block that holds the lines.
    rect.Move(OffsetIn(scroll_container, *layout_inline->ContainingBlock()));
    return rect;
  }
  const auto& box = To<LayoutBox>(object);
  return PhysicalRect(OffsetIn(scroll_container, box), box.StitchedSize());
}

PhysicalBoxStrut PaddingOutsets(const LayoutBox& box) {
  return box.PhysicalFragmentCount() ? box.GetPhysicalFragment(0)->Padding()
                                     : PhysicalBoxStrut();
}

// The area in `scroll_container` that `object` may move in, whose containing
// block is `sticky_container`.
PhysicalRect ContainingBlockRect(const LayoutBoxModelObject& object,
                                 const LayoutBox& sticky_container,
                                 const LayoutBox& scroll_container) {
  const PhysicalBoxStrut padding = PaddingOutsets(sticky_container);
  PhysicalRect rect;
  if (&sticky_container == &scroll_container) {
    rect = sticky_container.ScrollableOverflowRect();
  } else {
    rect = sticky_container.PhysicalPaddingBoxRect();
    rect.Move(OffsetIn(scroll_container, sticky_container));
  }
  // This is removing the padding of the containing block's overflow rect to
  // get the flow box rectangle and removing the margin of the sticky element
  // to ensure that space between the sticky element and its containing flow
  // box. It is an open issue whether the margin should collapse. See
  // https://www.w3.org/TR/css-position-3/#sticky-pos
  rect.Contract(padding);

  PhysicalRect content = sticky_container.PhysicalPaddingBoxRect();
  content.Contract(padding);
  const LayoutUnit max_width =
      sticky_container.Style().IsHorizontalWritingMode() ? content.Width()
                                                         : content.Height();
  const ComputedStyle& style = object.Style();
  rect.ContractEdges(MinimumValueForLength(style.MarginTop(), max_width),
                     MinimumValueForLength(style.MarginRight(), max_width),
                     MinimumValueForLength(style.MarginBottom(), max_width),
                     MinimumValueForLength(style.MarginLeft(), max_width));
  return rect;
}

// LayoutObject::FindFirstStickyContainer(): the position of the first sticky
// box from `object` up to `below`, without that one, or null.
const StickyPosition* FirstStickyPosition(const LayoutObject& object,
                                          const LayoutBox& below) {
  for (const LayoutObject* ancestor = &object; ancestor && ancestor != &below;
       ancestor = ancestor->Container()) {
    const auto* const box = DynamicTo<LayoutBoxModelObject>(ancestor);
    if (box && box->GetStickyPosition()) {
      return box->GetStickyPosition();
    }
  }
  return nullptr;
}

// LayoutBoxModelObject::ComputeStickyPositionConstraints() and
// PerAxisData::ComputeOffset(), for one axis.
StickyPosition::Axis ComputeAxis(const LayoutBoxModelObject& object,
                                 PhysicalAxis axis,
                                 const Length& min_length,
                                 const Length& max_length) {
  StickyPosition::Axis result;
  const LayoutBox* const scroll_container = ScrollContainerOf(object, axis);
  if (!scroll_container) {
    return result;
  }
  const LayoutBox& sticky_container = StickyContainerOf(object);
  // The sticky offset applied to those around affects us as follows, even if
  // this one has no insets of its own along the axis:
  //
  //   1. A sticky box between ourselves and our containing block, a nested
  //      inline parent, shifts only the sticky box and not the containing
  //      block.
  //   2. A sticky box between our containing block (inclusive) and our scroll
  //      ancestor (exclusive) shifts both.
  const StickyPosition* const around_sticky_box =
      FirstStickyPosition(*object.Container(), sticky_container);
  const LayoutUnit ancestor_sticky_box_offset =
      around_sticky_box
          ? around_sticky_box->AxisData(axis).total_sticky_box_offset
          : LayoutUnit();
  const StickyPosition* const around_containing_block =
      FirstStickyPosition(sticky_container, *scroll_container);
  const LayoutUnit ancestor_containing_block_offset =
      around_containing_block ? around_containing_block->AxisData(axis)
                                    .total_containing_block_offset
                              : LayoutUnit();
  const auto set_totals = [&] {
    result.total_sticky_box_offset = ancestor_sticky_box_offset + result.offset;
    result.total_containing_block_offset =
        ancestor_containing_block_offset + result.total_sticky_box_offset;
  };
  if (min_length.IsAuto() && max_length.IsAuto()) {
    set_totals();
    return result;
  }

  // LayoutBox::ComputeStickyConstrainingRect().
  PhysicalRect constraining_rect = OverflowClipRect(*scroll_container);
  constraining_rect.Contract(PaddingOutsets(*scroll_container));
  Range constraining = RangeOf(constraining_rect, axis);
  constraining.offset += ScrollOffsetOf(object, *scroll_container, axis);
  Range containing_block = RangeOf(
      ContainingBlockRect(object, sticky_container, *scroll_container), axis);
  Range sticky_box = RangeOf(StickyBoxRect(object, *scroll_container), axis);

  if (!min_length.IsAuto()) {
    result.min_inset = MinimumValueForLength(min_length, constraining.size);
  }
  if (!max_length.IsAuto()) {
    result.max_inset = MinimumValueForLength(max_length, constraining.size);
  }
  std::optional<LayoutUnit> min_inset = result.min_inset;
  std::optional<LayoutUnit> max_inset = result.max_inset;
  // Reduce the end inset if there is not enough space to honor both insets.
  if (min_inset && max_inset) {
    const LayoutUnit free_space =
        constraining.size - sticky_box.size - *min_inset - *max_inset;
    if (free_space < LayoutUnit()) {
      const WritingDirectionMode writing_direction =
          sticky_container.Style().GetWritingDirection();
      const bool is_flipped = axis == PhysicalAxis::kHorizontal
                                  ? writing_direction.IsFlippedX()
                                  : writing_direction.IsFlippedY();
      (is_flipped ? *min_inset : *max_inset) += free_space;
    }
  }

  sticky_box.offset +=
      ancestor_sticky_box_offset + ancestor_containing_block_offset;
  containing_block.offset += ancestor_containing_block_offset;

  // We now attempt to shift sticky_box to obey the specified sticky
  // constraints, whilst always staying within our containing block. As per the
  // spec, 'left' overrides 'right' and 'top' overrides 'bottom'.
  if (max_inset) {
    const LayoutUnit limit = constraining.End() - *max_inset;
    const LayoutUnit delta = (limit - sticky_box.End()).ClampPositiveToZero();
    const LayoutUnit available_space =
        (containing_block.offset - sticky_box.offset).ClampPositiveToZero();
    result.offset += std::max(delta, available_space);
  }
  if (min_inset) {
    const LayoutUnit limit = constraining.offset + *min_inset;
    const LayoutUnit delta = (limit - sticky_box.offset).ClampNegativeToZero();
    const LayoutUnit available_space =
        (containing_block.End() - sticky_box.End()).ClampNegativeToZero();
    result.offset += std::min(delta, available_space);
  }
  set_totals();
  return result;
}

}  // namespace

StickyPosition::StickyPosition(const LayoutBoxModelObject& object) {
  DCHECK(object.IsStickyPositioned());
  const ComputedStyle& style = object.Style();
  x_ = ComputeAxis(object, PhysicalAxis::kHorizontal, style.Left(),
                   style.Right());
  y_ =
      ComputeAxis(object, PhysicalAxis::kVertical, style.Top(), style.Bottom());
}

}  // namespace mitto
