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
//           (C) 2007 David Smith (catfish.man@gmail.com)
// Copyright (C) 2003, 2004, 2005, 2006, 2007, 2008, 2009, 2010, 2011 Apple Inc.
//               All rights reserved.
// Copyright (C) Research In Motion Limited 2010. All rights reserved.
// Copyright (C) 2000 Lars Knoll (knoll@kde.org)
// Copyright (C) 2006 Apple Computer, Inc.
// Copyright (C) 2003, 2004, 2005, 2006, 2007, 2008, 2009 Apple Inc.
//               All rights reserved.
// Copyright (C) 2000 Dirk Mueller (mueller@kde.org)
// Copyright (C) 2004, 2006, 2007 Apple Inc. All rights reserved.
// Copyright (C) Research In Motion Limited 2011-2012. All rights reserved.
// (C) 1999 Lars Knoll (knoll@kde.org)
// Copyright (C) 2004, 2005, 2006, 2007 Apple Inc. All rights reserved.
// Copyright (C) 2006 Andrew Wellington (proton@wiretapped.net)
// Copyright (C) 2006 Graham Dennis (graham.dennis@gmail.com)
//           (C) 2000 Antti Koivisto (koivisto@kde.org)
// Copyright (C) 2003, 2004, 2005, 2006, 2007, 2008, 2009, 2012 Apple Inc.
//               All rights reserved.
// Copyright (C) 2006 Oliver Hunt <ojh16@student.canterbury.ac.nz>
// Copyright (C) 2006 Apple Computer Inc.
// Copyright (C) 2007 Nikolas Zimmermann <zimmermann@kde.org>
// Copyright (C) 2008 Rob Buis <buis@kde.org>
// Copyright (C) 2004, 2005, 2007 Nikolas Zimmermann <zimmermann@kde.org>
// Copyright (C) 2004, 2005, 2007, 2008, 2009 Rob Buis <buis@kde.org>
// Copyright (C) 2007 Eric Seidel <eric@webkit.org>
// Copyright (C) 2009 Google, Inc.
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
// Copyright (C) 2013 Google Inc. All rights reserved.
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
// Copyright 2016 The Chromium Authors
// Copyright 2020 The Chromium Authors
// Copyright 2019 The Chromium Authors
// Copyright 2018 The Chromium Authors
// Copyright 2021 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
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

#include "mitto/layout/position_for_point.h"

#include <limits>
#include <optional>

#include "base/check.h"
#include "base/notreached.h"
#include "mitto/dom/editing_utilities.h"
#include "mitto/dom/element.h"
#include "mitto/dom/node.h"
#include "mitto/geometry/affine_transform.h"
#include "mitto/layout/casting.h"
#include "mitto/layout/geometry/logical_offset.h"
#include "mitto/layout/geometry/logical_rect.h"
#include "mitto/layout/geometry/physical_rect.h"
#include "mitto/layout/geometry/writing_mode_converter.h"
#include "mitto/layout/inline/bidi_adjustment.h"
#include "mitto/layout/inline/fragment_item.h"
#include "mitto/layout/inline/fragment_items.h"
#include "mitto/layout/inline/inline_caret_position.h"
#include "mitto/layout/inline/inline_cursor.h"
#include "mitto/layout/inline/offset_mapping.h"
#include "mitto/layout/layout_block.h"
#include "mitto/layout/layout_block_flow.h"
#include "mitto/layout/layout_box.h"
#include "mitto/layout/layout_inline.h"
#include "mitto/layout/layout_object.h"
#include "mitto/layout/layout_replaced.h"
#include "mitto/layout/layout_text.h"
#include "mitto/layout/layout_view.h"
#include "mitto/layout/map_coordinates.h"
#include "mitto/layout/paint_layer.h"
#include "mitto/layout/physical_box_fragment.h"
#include "mitto/layout/svg/layout_svg_inline_text.h"
#include "mitto/layout/svg/layout_svg_root.h"
#include "mitto/layout/svg/layout_svg_text.h"
#include "mitto/layout/svg/svg_layout_support.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/computed_style_constants.h"
#include "mitto/text/text_direction.h"
#include "ui/gfx/geometry/point.h"
#include "ui/gfx/geometry/point_f.h"
#include "ui/gfx/geometry/rect.h"
#include "ui/gfx/geometry/rect_f.h"

namespace mitto {

namespace {

// LayoutObject::NonPseudoNode(): its node, which is not a pseudo-element's.
Node* NonPseudoNode(const LayoutObject& object) {
  Node* const node = object.GetNode();
  return node && node->GetPseudoId() == kPseudoIdNone ? node : nullptr;
}

// PhysicalFragment::NonPseudoNode().
Node* NonPseudoNode(const PhysicalBoxFragment& fragment) {
  return fragment.IsCSSBox() ? NonPseudoNode(*fragment.GetLayoutObject())
                             : nullptr;
}

// LayoutBox::ResolvedDirection(): the direction of the line's run that holds
// an atomic inline, or its own.
TextDirection ResolvedDirection(const LayoutBox& box) {
  if (box.IsInInlineFormattingContext() && box.IsInline()) {
    InlineCursor cursor;
    cursor.MoveTo(box);
    if (cursor) {
      return cursor.Current().ResolvedDirection();
    }
  }
  return box.Style().Direction();
}

// LayoutBox::CreateWritingModeConverter().
WritingModeConverter CreateWritingModeConverter(const LayoutBox& box) {
  return WritingModeConverter(
      {box.Style().GetWritingMode(), TextDirection::kLtr}, box.StitchedSize());
}

// LayoutBox::LogicalRectInContainer().
LogicalRect LogicalRectInContainer(const LayoutBox& box) {
  return CreateWritingModeConverter(*box.LocationContainer())
      .ToLogical(PhysicalRect(box.PhysicalLocation(), box.StitchedSize()));
}

// LayoutBox::LogicalWidth() and LogicalHeight().
LayoutUnit LogicalWidth(const LayoutBox& box) {
  const PhysicalSize size = box.StitchedSize();
  return box.Style().IsHorizontalWritingMode() ? size.width : size.height;
}
LayoutUnit LogicalHeight(const LayoutBox& box) {
  const PhysicalSize size = box.StitchedSize();
  return box.Style().IsHorizontalWritingMode() ? size.height : size.width;
}

// LayoutObject::FindPosition(): a position by the nearest object with a node,
// after this one first, then before it, then its ancestors.
PositionWithAffinity FindPosition(const LayoutObject& object) {
  // We don't want to cross the boundary between editable and non-editable
  // regions of the document, but that is either impossible or at least
  // extremely unlikely in any normal case because we stop as soon as we
  // find a single non-anonymous layoutObject.

  // Find a nearby non-anonymous layoutObject.
  const LayoutObject* child = &object;
  while (const LayoutObject* parent = child->Parent()) {
    // Find non-anonymous content after.
    for (const LayoutObject* layout_object = child->NextInPreOrder(parent);
         layout_object; layout_object = layout_object->NextInPreOrder(parent)) {
      if (const Node* node = NonPseudoNode(*layout_object)) {
        return PositionWithAffinity(
            Position::FirstPositionInOrBeforeNode(*node));
      }
    }

    // Find non-anonymous content before.
    for (const LayoutObject* layout_object = child->PreviousInPreOrder();
         layout_object; layout_object = layout_object->PreviousInPreOrder()) {
      if (layout_object == parent) {
        break;
      }
      if (const Node* node = NonPseudoNode(*layout_object)) {
        return PositionWithAffinity(Position::LastPositionInOrAfterNode(*node));
      }
    }

    // Use the parent itself unless it too is anonymous.
    if (const Node* node = NonPseudoNode(*parent)) {
      return PositionWithAffinity(Position::FirstPositionInOrBeforeNode(*node));
    }

    // Repeat at the next level up.
    child = parent;
  }

  // Everything was anonymous. Give up.
  return PositionWithAffinity();
}

// LayoutObject::GeneratingNode(): the node of `object` or of its nearest
// ancestor that has one, or for a pseudo-element the element it is of.
const Node* GeneratingNode(const LayoutObject& object) {
  const LayoutObject* current = &object;
  while (current && !current->GetNode()) {
    current = current->Parent();
  }
  if (!current) {
    return nullptr;
  }
  // PseudoElement::UltimateOriginatingElement(), by the parent that the box
  // tree gave it.
  const Node* node = current->GetNode();
  while (node && node->GetPseudoId() != kPseudoIdNone) {
    node = node->BoxState().parent.Get();
  }
  return node;
}

// LayoutBlock's IsEditingBoundary(): whether the editability of `box` differs
// from that of its closest ancestor that has a node.
bool IsEditingBoundary(const LayoutBox& box) {
  const Node* const node = NonPseudoNode(box);
  if (!node) {
    return false;
  }
  const LayoutObject* const parent = box.Parent();
  if (!parent) {
    return false;
  }
  const Node* const parent_node = GeneratingNode(*parent);
  if (!parent_node) {
    return false;
  }
  return IsEditable(*node) != IsEditable(*parent_node);
}

// LayoutBlock::PositionForPointIfOutsideAtomicInlineLevel().
PositionWithAffinity PositionForPointIfOutsideAtomicInlineLevel(
    const LayoutBlock& block,
    const PhysicalOffset& point) {
  DCHECK(block.IsInline());
  const LogicalOffset logical_offset =
      WritingModeConverter(
          {block.Style().GetWritingMode(), ResolvedDirection(block)},
          block.StitchedSize())
          .ToLogical(point, PhysicalSize());

  // Which side did |point| miss on? The inline direction takes precedence over
  // the block direction.
  bool before;
  if (logical_offset.inline_offset < 0) {
    before = true;
  } else if (logical_offset.inline_offset >= LogicalWidth(block)) {
    before = false;
  } else if (logical_offset.block_offset < 0) {
    before = true;
  } else if (logical_offset.block_offset >= LogicalHeight(block)) {
    before = false;
  } else {
    // |point| is inside; let the caller resolve the position normally.
    return PositionWithAffinity();
  }

  // At an editing boundary the position must stay outside, or clicking next to
  // <div contenteditable style="display:inline-block"> pulls focus into it; the
  // LayoutObject position helpers all resolve back inside, so anchor on the
  // parent instead.
  if (IsEditingBoundary(block)) {
    const Node* const node = NonPseudoNode(block);
    DCHECK(node);
    const Position position =
        before ? Position::BeforeNode(*node) : Position::AfterNode(*node);
    // Re-anchor onto the parent; this box itself is the editing boundary.
    const Position position_in_parent = position.ToOffsetInAnchor();
    if (position_in_parent.IsNotNull()) {
      return PositionWithAffinity(position_in_parent);
    }
  }
  return before ? FirstPositionInOrBeforeThis(block)
                : LastPositionInOrAfterThis(block);
}

// LayoutBox::PositionForPointInFragments().
PositionWithAffinity PositionForPointInFragments(const LayoutBox& box,
                                                 const PhysicalOffset& target) {
  DCHECK_GT(box.PhysicalFragmentCount(), 0u);
  if (box.PhysicalFragmentCount() == 1) {
    return PositionForPoint(*box.GetPhysicalFragment(0), target);
  }

  // When |box| is block fragmented, find the closest fragment.
  const PhysicalBoxFragment* closest_fragment = nullptr;
  PhysicalOffset closest_fragment_offset;
  LayoutUnit shortest_square_distance = LayoutUnit::Max();
  for (size_t i = 0; i < box.PhysicalFragmentCount(); ++i) {
    const PhysicalBoxFragment& fragment = *box.GetPhysicalFragment(i);
    // If |fragment| contains |target|, call its |PositionForPoint|.
    const PhysicalOffset fragment_offset = fragment.OffsetFromOwnerLayoutBox();
    const PhysicalSize distance =
        PhysicalRect(fragment_offset, fragment.Size()).DistanceAsSize(target);
    if (distance.IsZero()) {
      return PositionForPoint(fragment, target - fragment_offset);
    }

    // Otherwise find the closest fragment.
    const LayoutUnit square_distance =
        distance.width * distance.width + distance.height * distance.height;
    if (square_distance < shortest_square_distance || !closest_fragment) {
      shortest_square_distance = square_distance;
      closest_fragment = &fragment;
      closest_fragment_offset = fragment_offset;
    }
  }
  DCHECK(closest_fragment);
  return PositionForPoint(*closest_fragment, target - closest_fragment_offset);
}

// LayoutBlock::PositionForPoint().
PositionWithAffinity PositionForPointInBlock(const LayoutBlock& block,
                                             const PhysicalOffset& point) {
  if (block.IsInline()) {
    const PositionWithAffinity position =
        PositionForPointIfOutsideAtomicInlineLevel(block, point);
    if (!position.IsNull()) {
      return position;
    }
  }

  if (block.PhysicalFragmentCount()) {
    return PositionForPointInFragments(block, point);
  }

  // LayoutBox::PositionForPoint(), which is LayoutObject's.
  return CreatePositionWithAffinity(block, 0);
}

// LayoutBlockFlow::PositionForPoint().
PositionWithAffinity PositionForPointInBlockFlow(const LayoutBlockFlow& block,
                                                 const PhysicalOffset& point) {
  if (block.IsInline()) {
    const PositionWithAffinity position =
        PositionForPointIfOutsideAtomicInlineLevel(block, point);
    if (!position.IsNull()) {
      return position;
    }
  }
  if (!block.ChildrenInline()) {
    return PositionForPointInBlock(block, point);
  }

  if (block.PhysicalFragmentCount()) {
    return PositionForPointInFragments(block, point);
  }

  return CreatePositionWithAffinity(block, 0);
}

// LayoutReplaced's SelectionTopAndBottom(): the block start and end of the
// line that holds an inline replaced box, or of the box itself.
std::pair<LayoutUnit, LayoutUnit> SelectionTopAndBottom(
    const LayoutReplaced& layout_replaced,
    const LogicalRect& rect) {
  // TODO(layout-dev): This code is buggy if the replaced element is relative
  // positioned.

  // The fallback answer when we can't find the containing line box of
  // |layout_replaced|.
  const std::pair<LayoutUnit, LayoutUnit> fallback(rect.BlockStartOffset(),
                                                   rect.BlockEndOffset());

  if (layout_replaced.IsInline() &&
      layout_replaced.IsInInlineFormattingContext()) {
    // Step 1: Find the line box containing |layout_replaced|.
    InlineCursor line_box;
    line_box.MoveTo(layout_replaced);
    if (!line_box) {
      return fallback;
    }
    line_box.MoveToContainingLine();
    if (!line_box) {
      return fallback;
    }

    // Step 2: Return the logical top and bottom of the line box.
    // TODO(layout-dev): Use selection top & bottom instead of line's, or decide
    // if we still want to distinguish line and selection heights in NG.
    const ComputedStyle& line_style = line_box.Current().Style();
    const auto writing_direction = line_style.GetWritingDirection();
    const WritingModeConverter converter(writing_direction,
                                         line_box.ContainerFragment().Size());
    const PhysicalRect physical_rect =
        line_box.CurrentRectInFirstContainerFragment();
    const LogicalRect logical_rect = converter.ToLogical(physical_rect);
    return {logical_rect.offset.block_offset, logical_rect.BlockEndOffset()};
  }

  return fallback;
}

// LayoutReplaced::PositionForPoint().
PositionWithAffinity PositionForPointInReplaced(const LayoutReplaced& replaced,
                                                const PhysicalOffset& point) {
  const LogicalRect logical_rect = LogicalRectInContainer(replaced);
  const auto [top, bottom] = SelectionTopAndBottom(replaced, logical_rect);

  const LogicalOffset logical_point =
      CreateWritingModeConverter(*replaced.LocationContainer())
          .ToLogical(point + replaced.PhysicalLocation(), {});
  const LayoutUnit block_direction_position = logical_point.block_offset;
  const LayoutUnit line_direction_position = logical_point.inline_offset;

  if (block_direction_position < top) {
    return PositionBeforeThis(replaced);  // coordinates are above
  }

  if (block_direction_position >= bottom) {
    return PositionAfterThis(replaced);  // coordinates are below
  }

  if (replaced.GetNode()) {
    const bool is_at_left_side =
        line_direction_position <=
        logical_rect.offset.inline_offset + logical_rect.InlineSize() / 2;
    const bool is_at_start =
        is_at_left_side == IsLtr(ResolvedDirection(replaced));
    if (is_at_start) {
      return PositionBeforeThis(replaced);
    }
    return PositionAfterThis(replaced);
  }

  return CreatePositionWithAffinity(replaced, 0);
}

// LayoutText::PositionForPoint().
PositionWithAffinity PositionForPointInText(const LayoutText& text,
                                            const PhysicalOffset& point) {
  if (!text.IsInInlineFormattingContext()) {
    return CreatePositionWithAffinity(text, 0);
  }
  // Because of Texts in "position:relative" can be outside of line box, we
  // attempt to find a fragment containing |point|.
  InlineCursor cursor;
  cursor.MoveTo(text);
  const LayoutBlockFlow* const containing_block_flow =
      cursor.GetLayoutBlockFlow();
  DCHECK(containing_block_flow);
  PhysicalOffset point_in_contents = point;
  if (containing_block_flow->IsScrollContainer()) {
    point_in_contents += ScrolledContentOffset(*containing_block_flow);
  }
  const PhysicalBoxFragment* container_fragment = nullptr;
  PhysicalOffset point_in_container_fragment;
  for (; cursor; cursor.MoveToNextForSameLayoutObject()) {
    DCHECK(&cursor.ContainerFragment());
    if (container_fragment != &cursor.ContainerFragment()) {
      container_fragment = &cursor.ContainerFragment();
      point_in_container_fragment =
          point_in_contents - container_fragment->OffsetFromOwnerLayoutBox();
    }
    if (!ToEnclosingRect(cursor.Current().RectInContainerFragment())
             .Contains(ToFlooredPoint(point_in_container_fragment))) {
      continue;
    }
    if (const PositionWithAffinity position_with_affinity =
            PositionForPointInChild(cursor, point_in_container_fragment)) {
      // Note: Due by Bidi adjustment, |position_with_affinity| isn't
      // relative to this.
      return AdjustForEditingBoundary(position_with_affinity);
    }
  }
  // Try for leading and trailing spaces between lines.
  return PositionForPoint(*containing_block_flow, point);
}

// LayoutSVGInlineText::PositionForPoint().
PositionWithAffinity PositionForPointInSVGInlineText(
    const LayoutSVGInlineText& text,
    const PhysicalOffset& point) {
  DCHECK(text.IsInInlineFormattingContext());
  InlineCursor cursor;
  cursor.MoveTo(text);
  InlineCursor last_hit_cursor;
  PhysicalOffset last_hit_transformed_point;
  LayoutUnit closest_distance = LayoutUnit::Max();
  for (; cursor; cursor.MoveToNextForSameLayoutObject()) {
    const PhysicalOffset transformed_point =
        cursor.CurrentItem()->MapPointInContainer(point);
    const PhysicalRect item_rect = cursor.Current().RectInContainerFragment();
    LayoutUnit distance;
    if (!item_rect.Contains(transformed_point) ||
        !PositionForPointInChild(cursor, transformed_point)) {
      distance = item_rect.SquaredDistanceTo(transformed_point);
    }
    // Intentionally apply '<=', not '<', because we'd like to choose a later
    // item.
    if (distance <= closest_distance) {
      closest_distance = distance;
      last_hit_cursor = cursor;
      last_hit_transformed_point = transformed_point;
    }
  }
  if (last_hit_cursor) {
    // Note: Due by Bidi adjustment, the position isn't relative to `text`.
    return AdjustForEditingBoundary(
        PositionForPointInChild(last_hit_cursor, last_hit_transformed_point));
  }
  return CreatePositionWithAffinity(text, 0);
}

// LayoutSVGText::PositionForPoint().
PositionWithAffinity PositionForPointInSVGText(
    const LayoutSVGText& svg_text,
    const PhysicalOffset& point_in_contents) {
  const gfx::PointF point(point_in_contents);
  float min_distance = std::numeric_limits<float>::max();
  const LayoutSVGInlineText* closest_inline_text = nullptr;
  for (const LayoutObject* descendant = svg_text.FirstChild(); descendant;
       descendant = descendant->NextInPreOrder(&svg_text)) {
    const auto* const text = DynamicTo<LayoutSVGInlineText>(descendant);
    if (!text) {
      continue;
    }
    const float distance =
        (descendant->ObjectBoundingBox().ClosestPoint(point) - point)
            .LengthSquared();
    if (distance >= min_distance) {
      continue;
    }
    min_distance = distance;
    closest_inline_text = text;
  }
  if (!closest_inline_text) {
    return CreatePositionWithAffinity(svg_text, 0);
  }
  return PositionForPointInSVGInlineText(*closest_inline_text,
                                         point_in_contents);
}

// LayoutSVGRoot::PositionForPoint(), of a hit on nothing in the svg.
PositionWithAffinity PositionForPointInSVGRoot(const LayoutSVGRoot& svg_root,
                                               const PhysicalOffset& point) {
  const gfx::PointF point_in_svg =
      svg_root.LocalToBorderBoxTransform().Inverse().MapPoint(
          gfx::PointF(point));
  const LayoutSVGText* const closest_text =
      svg_layout_support::FindClosestLayoutSVGText(svg_root, point_in_svg);
  if (!closest_text) {
    return PositionForPointInReplaced(svg_root, point);
  }

  AffineTransform transform = closest_text->LocalToSVGParentTransform();
  const PhysicalOffset location = closest_text->PhysicalLocation();
  transform.Translate(location.left.ToDouble(), location.top.ToDouble());
  for (const LayoutObject* parent = closest_text->Parent();
       !parent->IsSVGRoot(); parent = parent->Parent()) {
    transform = parent->LocalToSVGParentTransform() * transform;
  }
  return PositionForPointInSVGText(
      *closest_text, PhysicalOffset::FromPointFRound(
                         transform.Inverse().MapPoint(point_in_svg)));
}

// PhysicalBoxFragment's IsHitTestCandidate().
bool IsHitTestCandidate(const PhysicalBoxFragment& fragment) {
  return fragment.Size().height &&
         fragment.Style().Visibility() == EVisibility::kVisible &&
         !fragment.IsFloatingOrOutOfFlowPositioned();
}

// IsFlexibleBoxWithSingleChildElement(): a flex container whose node has one
// element child.
bool IsFlexibleBoxWithSingleChildElement(const LayoutObject& layout_object) {
  const Node* const node = layout_object.GetNode();
  if (!node || !layout_object.IsFlexibleBox()) {
    return false;
  }
  const Element* first_child = nullptr;
  const Element* last_child = nullptr;
  for (const Node* child = node->FirstChild(); child;
       child = child->NextSibling()) {
    if (child->IsElementNode()) {
      if (!first_child) {
        first_child = static_cast<const Element*>(child);
      }
      last_child = static_cast<const Element*>(child);
    }
  }
  return first_child == last_child;
}

bool ShouldUsePositionForPointInBlockFlowDirection(
    const LayoutObject& layout_object) {
  // If it is not a layout block flow,  it should return false to prevent table
  // elements like `<tr>` from being included. Additionally, if it is a flex
  // block and it has only one child element, it should also return false.
  if (!IsA<LayoutBlockFlow>(layout_object) &&
      !IsFlexibleBoxWithSingleChildElement(layout_object)) {
    return false;
  }
  if (layout_object.Style().SpecifiesColumns()) {
    // Columns are laid out in inline direction.
    return false;
  }
  return true;
}

// IsNextToNestedEditableAtomicInline(): whether `position` sits in a
// container that is not editable directly beside an editable atomic inline.
bool IsNextToNestedEditableAtomicInline(const Position& position) {
  const Node* const container = position.ComputeContainerNode();
  if (!container || IsEditable(*container)) {
    return false;
  }
  // ComputeNodeBeforePosition() and ComputeNodeAfterPosition(): the box is
  // the node on either side of |position|.
  const Node* before = nullptr;
  const Node* after = nullptr;
  switch (position.AnchorType()) {
    case PositionAnchorType::kBeforeAnchor:
      before = position.AnchorNode()->PreviousSibling();
      after = position.AnchorNode();
      break;
    case PositionAnchorType::kAfterAnchor:
      before = position.AnchorNode();
      after = position.AnchorNode()->NextSibling();
      break;
    case PositionAnchorType::kAfterChildren:
      before = position.AnchorNode()->LastChild();
      break;
    case PositionAnchorType::kOffsetInAnchor: {
      if (position.AnchorNode()->IsCharacterDataNode()) {
        break;
      }
      const uint32_t offset = position.OffsetInContainerNode();
      const Node* child = position.AnchorNode()->FirstChild();
      for (uint32_t i = 0; child && i < offset; ++i) {
        before = child;
        child = child->NextSibling();
      }
      after = child;
      break;
    }
  }
  for (const Node* child : {before, after}) {
    if (!child || !IsEditable(*child)) {
      continue;
    }
    const LayoutObject* const layout_object = child->GetLayoutObject();
    if (layout_object && layout_object->IsAtomicInline()) {
      return true;
    }
  }
  return false;
}

// The members of PhysicalBoxFragment that PositionForPoint() calls.
PositionWithAffinity PositionForPointByClosestChild(
    const PhysicalBoxFragment& fragment,
    PhysicalOffset point_in_contents);

// PositionForPointRespectingEditingBoundaries(): `point_in_child` in
// `child`, or just before or after it where its editability differs from
// that of `fragment`.
PositionWithAffinity PositionForPointRespectingEditingBoundaries(
    const PhysicalBoxFragment& fragment,
    const PhysicalBoxFragment& child,
    PhysicalOffset point_in_child) {
  Node* const child_node = NonPseudoNode(child);
  if (!child.IsCSSBox() || !child_node) {
    return PositionForPoint(child, point_in_child);
  }

  // First make sure that the editability of the parent and child agree.
  // TODO(layout-dev): Could we just walk the DOM tree instead here?
  const LayoutObject* ancestor = fragment.GetSelfOrContainerLayoutObject();
  while (ancestor && !NonPseudoNode(*ancestor)) {
    ancestor = ancestor->Parent();
  }
  if (!ancestor || !ancestor->Parent() ||
      (HasLayer(*ancestor) && ancestor->Parent()->IsLayoutView()) ||
      IsEditable(*NonPseudoNode(*ancestor)) == IsEditable(*child_node)) {
    return PositionForPoint(child, point_in_child);
  }

  // If editiability isn't the same in the ancestor and the child, then we
  // return a visible position just before or after the child, whichever side is
  // closer.
  const WritingModeConverter converter(child.Style().GetWritingDirection(),
                                       child.Size());
  const LogicalOffset logical_point_in_child =
      converter.ToLogical(point_in_child, PhysicalSize());
  const LayoutUnit logical_child_inline_size =
      converter.ToLogical(child.Size()).inline_size;
  if (logical_point_in_child.inline_offset < logical_child_inline_size / 2) {
    return PositionBeforeThis(*child.GetLayoutObject());
  }
  return PositionAfterThis(*child.GetLayoutObject());
}

PositionWithAffinity PositionForPointByClosestChild(
    const PhysicalBoxFragment& fragment,
    PhysicalOffset point_in_contents) {
  const PhysicalFragmentLink* closest_child = nullptr;
  LayoutUnit shortest_distance = LayoutUnit::Max();
  bool found_hit_test_candidate = false;
  const PhysicalSize pixel_size(LayoutUnit(1), LayoutUnit(1));
  const PhysicalRect point_rect(point_in_contents, pixel_size);

  // This is a general-purpose algorithm for finding the nearest child. There
  // may be cases where want to introduce specialized algorithms that e.g. takes
  // the progression direction into account (so that we can break earlier, or
  // even add special behavior). Children in block containers progress in the
  // block direction, for instance, while table cells progress in the inline
  // direction. Flex containers may progress in the inline direction, reverse
  // inline direction, block direction or reverse block direction. Multicol
  // containers progress both in the inline direction (columns) and block
  // direction (column rows and spanners).
  for (const PhysicalFragmentLink& child : fragment.Children()) {
    const auto& box_fragment = To<PhysicalBoxFragment>(*child.fragment);
    const bool is_hit_test_candidate = IsHitTestCandidate(box_fragment);
    if (!is_hit_test_candidate) {
      if (found_hit_test_candidate) {
        continue;
      }
      // We prefer valid hit-test candidates, but if there are no such children,
      // we'll lower our requirements somewhat. The exact reasoning behind the
      // details here is unknown, but it is something that evolved during
      // WebKit's early years.
      if (box_fragment.Style().Visibility() != EVisibility::kVisible ||
          (box_fragment.Children().empty() && !box_fragment.IsBlockFlow())) {
        continue;
      }
    }

    const PhysicalRect child_rect(child.offset, child->Size());
    LayoutUnit horizontal_distance;
    if (child_rect.X() > point_rect.X()) {
      horizontal_distance = child_rect.X() - point_rect.X();
    } else if (point_rect.Right() > child_rect.Right()) {
      horizontal_distance = point_rect.Right() - child_rect.Right();
    }
    LayoutUnit vertical_distance;
    if (child_rect.Y() > point_rect.Y()) {
      vertical_distance = child_rect.Y() - point_rect.Y();
    } else if (point_rect.Bottom() > child_rect.Bottom()) {
      vertical_distance = point_rect.Bottom() - child_rect.Bottom();
    }

    if (!horizontal_distance && !vertical_distance) {
      // We actually hit a child. We're done.
      closest_child = &child;
      break;
    }

    const LayoutUnit distance = horizontal_distance * horizontal_distance +
                                vertical_distance * vertical_distance;

    if (shortest_distance > distance ||
        (is_hit_test_candidate && !found_hit_test_candidate)) {
      // This child is either closer to the point than any previous child, or
      // this is the first child that is an actual hit-test candidate.
      shortest_distance = distance;
      closest_child = &child;
      found_hit_test_candidate = is_hit_test_candidate;
    }
  }

  if (!closest_child) {
    return FirstPositionInOrBeforeThis(
        *fragment.GetSelfOrContainerLayoutObject());
  }
  return PositionForPoint(To<PhysicalBoxFragment>(*closest_child->fragment),
                          point_in_contents - closest_child->offset);
}

PositionWithAffinity PositionForPointInBlockFlowDirection(
    const PhysicalBoxFragment& fragment,
    PhysicalOffset point_in_contents) {
  // Note: Children of <table> and "columns" are not laid out in block flow
  // direction.
  DCHECK(!fragment.GetSelfOrContainerLayoutObject()->IsTable());
  DCHECK(ShouldUsePositionForPointInBlockFlowDirection(
      *fragment.GetSelfOrContainerLayoutObject()));

  const bool blocks_are_flipped =
      IsFlippedBlocksWritingMode(fragment.Style().GetWritingMode());
  const WritingModeConverter converter(fragment.Style().GetWritingDirection(),
                                       fragment.Size());
  const LogicalOffset logical_point_in_contents =
      converter.ToLogical(point_in_contents, PhysicalSize());

  // Loop over block children to find a child logically below
  // |point_in_contents|.
  const PhysicalFragmentLink* last_candidate_box = nullptr;
  for (const PhysicalFragmentLink& child : fragment.Children()) {
    const auto& box_fragment = To<PhysicalBoxFragment>(*child.fragment);
    if (!IsHitTestCandidate(box_fragment)) {
      continue;
    }
    // We hit child if our click is above the bottom of its padding box (like
    // IE6/7 and FF3).
    const LogicalRect logical_child_rect =
        converter.ToLogical(PhysicalRect(child.offset, box_fragment.Size()));
    if (logical_point_in_contents.block_offset <
            logical_child_rect.BlockEndOffset() ||
        (blocks_are_flipped && logical_point_in_contents.block_offset ==
                                   logical_child_rect.BlockEndOffset())) {
      // |child| is logically below |point_in_contents|.
      return PositionForPointRespectingEditingBoundaries(
          fragment, box_fragment, point_in_contents - child.offset);
    }

    // |last_candidate_box| is logical above |point_in_contents|.
    last_candidate_box = &child;
  }

  // Here all children are logically above |point_in_contents|.
  if (last_candidate_box) {
    return PositionForPointRespectingEditingBoundaries(
        fragment, To<PhysicalBoxFragment>(*last_candidate_box->fragment),
        point_in_contents - last_candidate_box->offset);
  }

  // We only get here if there are no hit test candidate children below the
  // click.
  return PositionForPointByClosestChild(fragment, point_in_contents);
}

PositionWithAffinity PositionForPointInTable(
    const PhysicalBoxFragment& fragment,
    PhysicalOffset point_in_contents) {
  const LayoutObject& layout_object =
      *fragment.GetSelfOrContainerLayoutObject();
  DCHECK(layout_object.IsTable());
  if (!NonPseudoNode(layout_object)) {
    return PositionForPointByClosestChild(fragment, point_in_contents);
  }

  // Adjust for writing-mode:vertical-rl
  const PhysicalSize size = fragment.Size();
  const LayoutUnit adjusted_left =
      IsFlippedBlocksWritingMode(fragment.Style().GetWritingMode())
          ? size.width - point_in_contents.left
          : point_in_contents.left;
  if (adjusted_left < 0 || adjusted_left > size.width ||
      point_in_contents.top < 0 || point_in_contents.top > size.height) {
    // |point_in_contents| is outside of <table>.
    if (adjusted_left <= size.width / 2) {
      return FirstPositionInOrBeforeThis(layout_object);
    }
    return LastPositionInOrAfterThis(layout_object);
  }

  return PositionForPointByClosestChild(fragment, point_in_contents);
}

// ShouldIgnoreForPositionForPoint() of an item.
bool ShouldIgnoreForPositionForPoint(const FragmentItem& item) {
  switch (item.Type()) {
    case FragmentItem::kBox:
      if (const PhysicalBoxFragment* box_fragment = item.BoxFragment()) {
        if (box_fragment->IsInlineBox()) {
          // We ignore inline box to avoid to call |PositionForPointInChild()|
          // with empty inline box, e.g. <div>ab<b></b></div>.
          return true;
        }
        if (box_fragment->IsBlockInInline()) {
          return false;
        }
        // Skip pseudo-element ::before/::after
        return !NonPseudoNode(*item.GetLayoutObject());
      }
      // Skip virtually "culled" inline box, e.g. <span>foo</span>
      DCHECK(item.GetLayoutObject()->IsLayoutInline());
      return true;
    case FragmentItem::kGeneratedText:
      return true;
    case FragmentItem::kText:
      // Returns true when |item.GetLayoutObject().IsStyleGenerated()|.
      return item.IsGeneratedText();
    case FragmentItem::kLine:
      return true;
    case FragmentItem::kInvalid:
      NOTREACHED();
  }
  return false;
}

// ShouldIgnoreForPositionForPoint() of a line: one with neither a block in
// inline nor an inline leaf.
bool ShouldIgnoreForPositionForPoint(const InlineCursor& line) {
  if (line.CurrentItem()->Type() != FragmentItem::kLine) {
    return false;
  }
  for (InlineCursor cursor = line.CursorForDescendants(); cursor;
       cursor.MoveToNext()) {
    if (cursor.CurrentItem()->IsBlockInInline()) {
      // We should enter block-in-inline.
      return false;
    }
    if (cursor.Current().IsInlineLeaf()) {
      return false;
    }
  }
  // There are no block-in-inline and inline leaf.
  // Note: editing/selection/last-empty-inline.html requires this to skip
  // empty <span> with padding.
  return true;
}

// InlineCursor::GetTextOffsetForEndOfLine().
uint32_t GetTextOffsetForEndOfLine(const InlineCursor& line,
                                   const InlineCursor& last_leaf) {
  uint32_t text_offset = last_leaf.Current().TextOffset().start;
  if (line.Current().BaseDirection() ==
          last_leaf.Current().ResolvedDirection() &&
      !last_leaf.Current().IsLineBreak()) {
    text_offset = last_leaf.Current().TextOffset().end;
  }
  return text_offset;
}

}  // namespace

PositionWithAffinity ToPositionInDomTreeWithAffinity(
    const InlineCaretPosition& caret_position) {
  const InlineCursorPosition& current = caret_position.cursor.Current();
  if (caret_position.position_type != InlineCaretPositionType::kAtTextOffset) {
    const Node* const node = NonPseudoNode(*current.GetLayoutObject());
    if (!node) {
      return PositionWithAffinity();
    }
    return caret_position.position_type == InlineCaretPositionType::kBeforeBox
               ? PositionWithAffinity(Position::BeforeNode(*node))
               : PositionWithAffinity(Position::AfterNode(*node),
                                      TextAffinity::kUpstream);
  }

  const OffsetMapping* const mapping =
      OffsetMapping::GetFor(current.GetLayoutObject());
  if (!mapping) {
    return PositionWithAffinity();
  }
  const uint32_t text_offset = caret_position.text_offset;
  const TextAffinity affinity = text_offset == current.TextEndOffset()
                                    ? TextAffinity::kUpstream
                                    : TextAffinity::kDownstream;
  const std::optional<OffsetMapping::DOMPosition> position =
      affinity == TextAffinity::kDownstream
          ? mapping->GetLastPosition(text_offset)
          : mapping->GetFirstPosition(text_offset);
  if (!position) {
    return PositionWithAffinity();
  }
  return PositionWithAffinity(Position(position->node, position->offset),
                              affinity);
}

PositionWithAffinity PositionForPoint(const LayoutObject& object,
                                      const PhysicalOffset& point) {
  if (object.IsBR()) {
    // LayoutBR::PositionForPoint().
    return PositionBeforeThis(object);
  }
  if (const auto* svg_inline_text = DynamicTo<LayoutSVGInlineText>(object)) {
    return PositionForPointInSVGInlineText(*svg_inline_text, point);
  }
  if (const auto* text = DynamicTo<LayoutText>(object)) {
    return PositionForPointInText(*text, point);
  }
  if (const auto* inline_box = DynamicTo<LayoutInline>(object)) {
    // LayoutInline::PositionForPoint().
    // FIXME: Does not deal with relative positioned inlines (should it?)
    if (const LayoutBlockFlow* block_flow =
            inline_box->FragmentItemsContainer()) {
      return PositionForPoint(*block_flow, point);
    }
    return CreatePositionWithAffinity(*inline_box, 0);
  }
  if (const auto* svg_root = DynamicTo<LayoutSVGRoot>(object)) {
    return PositionForPointInSVGRoot(*svg_root, point);
  }
  if (const auto* replaced = DynamicTo<LayoutReplaced>(object)) {
    return PositionForPointInReplaced(*replaced, point);
  }
  if (object.IsTableRow()) {
    // LayoutTableRow::PositionForPoint(): LayoutBlock::PositionForPoint is
    // wrong for rows, so LayoutBox's, which is LayoutObject's.
    return CreatePositionWithAffinity(object, 0);
  }
  if (const auto* svg_text = DynamicTo<LayoutSVGText>(object)) {
    return PositionForPointInSVGText(*svg_text, point);
  }
  if (const auto* block_flow = DynamicTo<LayoutBlockFlow>(object)) {
    return PositionForPointInBlockFlow(*block_flow, point);
  }
  if (const auto* block = DynamicTo<LayoutBlock>(object)) {
    return PositionForPointInBlock(*block, point);
  }
  // LayoutObject::PositionForPoint().
  return CreatePositionWithAffinity(object, 0);
}

PositionWithAffinity PositionForPoint(const PhysicalBoxFragment& fragment,
                                      PhysicalOffset point) {
  const LayoutObject& layout_object =
      *fragment.GetSelfOrContainerLayoutObject();
  if (layout_object.IsLayoutReplaced()) {
    // TODO(layout-dev): Would be better if the fragment code could handle this.
    return PositionForPoint(layout_object, point);
  }
  PhysicalOffset point_in_contents = point;
  if (fragment.IsScrollContainer()) {
    point_in_contents += ScrolledContentOffset(To<LayoutBox>(layout_object));
  }

  if (layout_object.ChildPaintBlockedByDisplayLock()) {
    return AdjustForEditingBoundary(
        Position::FirstPositionInOrBeforeNode(*layout_object.GetNode()));
  }

  if (const FragmentItems* items = fragment.Items()) {
    InlineCursor cursor(fragment, *items);
    if (const PositionWithAffinity position =
            PositionForPointInInlineFormattingContext(cursor, point_in_contents,
                                                      fragment)) {
      // Adjusting would snap a deliberately-outside position back in.
      if (IsNextToNestedEditableAtomicInline(position.GetPosition())) {
        return position;
      }
      return AdjustForEditingBoundary(position);
    }
    return CreatePositionWithAffinity(layout_object, 0);
  }

  if (layout_object.IsTable()) {
    return PositionForPointInTable(fragment, point_in_contents);
  }

  if (ShouldUsePositionForPointInBlockFlowDirection(layout_object)) {
    return PositionForPointInBlockFlowDirection(fragment, point_in_contents);
  }

  return PositionForPointByClosestChild(fragment, point_in_contents);
}

PositionWithAffinity CreatePositionWithAffinity(const LayoutObject& object,
                                                int offset,
                                                TextAffinity affinity) {
  // If this is a non-anonymous layoutObject in an editable area, then it's
  // simple.
  Node* const node = NonPseudoNode(object);
  if (!node) {
    return FindPosition(object);
  }
  return AdjustForEditingBoundary(
      PositionWithAffinity(Position(node, offset), affinity));
}

PositionWithAffinity FirstPositionInOrBeforeThis(const LayoutObject& object) {
  if (Node* const node = NonPseudoNode(object)) {
    return AdjustForEditingBoundary(
        Position::FirstPositionInOrBeforeNode(*node));
  }
  return FindPosition(object);
}

PositionWithAffinity LastPositionInOrAfterThis(const LayoutObject& object) {
  if (Node* const node = NonPseudoNode(object)) {
    return AdjustForEditingBoundary(Position::LastPositionInOrAfterNode(*node));
  }
  return FindPosition(object);
}

PositionWithAffinity PositionAfterThis(const LayoutObject& object) {
  if (Node* const node = NonPseudoNode(object)) {
    return AdjustForEditingBoundary(Position::AfterNode(*node));
  }
  return FindPosition(object);
}

PositionWithAffinity PositionBeforeThis(const LayoutObject& object) {
  if (Node* const node = NonPseudoNode(object)) {
    return AdjustForEditingBoundary(Position::BeforeNode(*node));
  }
  return FindPosition(object);
}

PositionWithAffinity PositionForPointInInlineFormattingContext(
    InlineCursor& cursor,
    const PhysicalOffset& point,
    const PhysicalBoxFragment& container) {
  DCHECK(cursor.HasRoot());
  const auto writing_direction = container.Style().GetWritingDirection();
  const PhysicalSize& container_size = container.Size();
  const WritingModeConverter container_converter{writing_direction,
                                                 container_size};
  const LayoutUnit point_block_offset =
      container_converter
          .ToLogical(point,
                     // |point| is actually a pixel with size 1x1.
                     PhysicalSize(LayoutUnit(1), LayoutUnit(1)))
          .block_offset;

  // Stores the closest line box child after |point| in the block direction.
  // Used if we can't find any child |point| falls in to resolve the position.
  InlineCursorPosition closest_line_after;
  LayoutUnit closest_line_after_block_offset = LayoutUnit::Min();

  // Stores the closest line box child before |point| in the block direction.
  // Used if we can't find any child |point| falls in to resolve the position.
  InlineCursorPosition closest_line_before;
  LayoutUnit closest_line_before_block_offset = LayoutUnit::Max();

  while (cursor) {
    const FragmentItem* const child_item = cursor.CurrentItem();
    DCHECK(child_item);
    if (child_item->Type() == FragmentItem::kLine) {
      if (ShouldIgnoreForPositionForPoint(cursor)) {
        cursor.MoveToNextSkippingChildren();
        continue;
      }
      // Try to resolve if |point| falls in a line box in block direction.
      const LayoutUnit child_block_offset =
          container_converter
              .ToLogical(child_item->OffsetInContainerFragment(),
                         child_item->Size())
              .block_offset;
      if (point_block_offset < child_block_offset) {
        if (child_block_offset < closest_line_before_block_offset) {
          closest_line_before_block_offset = child_block_offset;
          closest_line_before = cursor.Current();
        }
        cursor.MoveToNextSkippingChildren();
        continue;
      }

      // Hitting on line bottom doesn't count, to match legacy behavior.
      const LayoutUnit child_block_end_offset =
          child_block_offset +
          ToLogicalSize(child_item->Size(), writing_direction.GetWritingMode())
              .block_size;
      if (point_block_offset >= child_block_end_offset) {
        if (child_block_end_offset > closest_line_after_block_offset) {
          closest_line_after_block_offset = child_block_end_offset;
          closest_line_after = cursor.Current();
        }
        cursor.MoveToNextSkippingChildren();
        continue;
      }

      if (const PositionWithAffinity child_position =
              PositionForPointInInlineBox(cursor, point)) {
        return child_position;
      }
      cursor.MoveToNextSkippingChildren();
      continue;
    }
    DCHECK_NE(child_item->Type(), FragmentItem::kText);
    cursor.MoveToNext();
  }

  // At here, |point| is not inside any line in |this|:
  //   |closest_line_before|
  //   |point|
  //   |closest_line_after|
  // A Page edits as Chrome on Windows does (frame_selection.h), where
  // ShouldMoveCaretToHorizontalBoundaryWhenPastTopOrBottom() is false: a point
  // past the lines goes into the nearest line, not to its start or end.
  if (closest_line_before) {
    cursor.MoveTo(closest_line_before);
    if (const PositionWithAffinity child_position =
            PositionForPointInInlineBox(cursor, point)) {
      return child_position;
    }
  }

  if (closest_line_after) {
    cursor.MoveTo(closest_line_after);
    if (const PositionWithAffinity child_position =
            PositionForPointInInlineBox(cursor, point)) {
      return child_position;
    }
  }

  return PositionWithAffinity();
}

PositionWithAffinity PositionForPointInInlineBox(const InlineCursor& cursor,
                                                 const PhysicalOffset& point) {
  const FragmentItem* const container = cursor.CurrentItem();
  DCHECK(container);
  DCHECK(container->Type() == FragmentItem::kLine ||
         container->Type() == FragmentItem::kBox);
  const auto writing_direction = container->Style().GetWritingDirection();
  const PhysicalSize& container_size = container->Size();
  const WritingModeConverter container_converter{writing_direction,
                                                 container_size};
  const LayoutUnit point_inline_offset =
      container_converter
          .ToLogical(point,
                     // |point| is actually a pixel with size 1x1.
                     PhysicalSize(LayoutUnit(1), LayoutUnit(1)))
          .inline_offset;

  // Stores the closest child before |point| in the inline direction. Used if we
  // can't find any child |point| falls in to resolve the position.
  InlineCursorPosition closest_child_before;
  LayoutUnit closest_child_before_inline_offset = LayoutUnit::Min();

  // Stores the closest child after |point| in the inline direction. Used if we
  // can't find any child |point| falls in to resolve the position.
  InlineCursorPosition closest_child_after;
  LayoutUnit closest_child_after_inline_offset = LayoutUnit::Max();

  InlineCursor descendants = cursor.CursorForDescendants();
  for (; descendants; descendants.MoveToNext()) {
    const FragmentItem* const child_item = descendants.CurrentItem();
    DCHECK(child_item);
    if (ShouldIgnoreForPositionForPoint(*child_item)) {
      continue;
    }
    const LayoutUnit child_inline_offset =
        container_converter
            .ToLogical(child_item->OffsetInContainerFragment(),
                       child_item->Size())
            .inline_offset;
    if (point_inline_offset < child_inline_offset) {
      if (child_item->IsFloating()) {
        continue;
      }
      if (child_inline_offset < closest_child_after_inline_offset) {
        closest_child_after_inline_offset = child_inline_offset;
        closest_child_after = descendants.Current();
      }
      continue;
    }
    const LayoutUnit child_inline_end_offset =
        child_inline_offset +
        ToLogicalSize(child_item->Size(), writing_direction.GetWritingMode())
            .inline_size;
    if (point_inline_offset >= child_inline_end_offset) {
      if (child_item->IsFloating()) {
        continue;
      }
      if (child_inline_end_offset > closest_child_before_inline_offset) {
        closest_child_before_inline_offset = child_inline_end_offset;
        closest_child_before = descendants.Current();
      }
      continue;
    }

    // |point_inline_offset| is in |child_item|.
    if (const PositionWithAffinity child_position =
            PositionForPointInChild(descendants, point)) {
      return child_position;
    }
  }

  // Note: We don't snap a point before/after of "float" to "float",
  // |closest_child_after| and |closest_child_before| can not be a box for
  // "float".
  // Note: Float boxes are appeared in |FragmentItems| as DOM order, so,
  // "float:right" can be placed anywhere instead of at end of items.
  if (closest_child_after) {
    descendants.MoveTo(closest_child_after);
    if (const PositionWithAffinity child_position =
            PositionForPointInChild(descendants, point)) {
      return child_position;
    }
    if (closest_child_after->BoxFragment()) {
      DCHECK(!closest_child_after->IsFloating());
      if (const PositionWithAffinity child_position =
              PositionForPointInInlineBox(descendants, point)) {
        return child_position;
      }
    }
  }

  if (closest_child_before) {
    descendants.MoveTo(closest_child_before);
    if (const PositionWithAffinity child_position =
            PositionForPointInChild(descendants, point)) {
      return child_position;
    }
    if (closest_child_before->BoxFragment()) {
      DCHECK(!closest_child_before->IsFloating());
      if (const PositionWithAffinity child_position =
              PositionForPointInInlineBox(descendants, point)) {
        return child_position;
      }
    }
  }

  return PositionWithAffinity();
}

PositionWithAffinity PositionForPointInChild(
    const InlineCursor& cursor,
    const PhysicalOffset& point_in_container) {
  DCHECK(cursor.CurrentItem());
  const FragmentItem& child_item = *cursor.CurrentItem();
  switch (child_item.Type()) {
    case FragmentItem::kText:
      return PositionForPointInText(
          child_item,
          point_in_container - child_item.OffsetInContainerFragment(), cursor);
    case FragmentItem::kGeneratedText:
      break;
    case FragmentItem::kBox:
      if (const PhysicalBoxFragment* box_fragment = child_item.BoxFragment()) {
        if (!box_fragment->IsInlineBox()) {
          // In case of inline block with with block formatting context that
          // has block children.
          // Example: <b style="display:inline-block"><div>b</div></b>
          return PositionForPoint(
              *child_item.GetLayoutObject(),
              point_in_container - child_item.OffsetInContainerFragment());
        }
      } else {
        // |LayoutInline| used to be culled.
      }
      DCHECK(child_item.GetLayoutObject()->IsLayoutInline());
      break;
    case FragmentItem::kLine:
    case FragmentItem::kInvalid:
      NOTREACHED();
  }
  return PositionWithAffinity();
}

PositionWithAffinity PositionForPointInText(const InlineCursor& cursor,
                                            uint32_t text_offset) {
  DCHECK(cursor.Current().IsText());
  if (cursor.HasRoot()) {
    return PositionForPointInText(*cursor.CurrentItem(), text_offset, cursor);
  }
  return PositionWithAffinity();
}

PositionWithAffinity PositionForStartOfLine(const InlineCursor& cursor) {
  DCHECK(cursor.Current().IsLineBox());
  InlineCursor first_leaf = cursor.CursorForDescendants();
  if (IsLtr(cursor.Current().BaseDirection())) {
    first_leaf.MoveToFirstNonPseudoLeaf();
  } else {
    first_leaf.MoveToLastNonPseudoLeaf();
  }
  if (!first_leaf) {
    return PositionWithAffinity();
  }
  const LayoutObject& layout_object =
      first_leaf.Current()->IsBlockInInline()
          ? *first_leaf.Current().GetLayoutObject()->SlowFirstChild()
          : *first_leaf.Current().GetLayoutObject();
  Node* const node = NonPseudoNode(layout_object);
  CHECK(node) << "MoveToFirstLeaf returns invalid node";
  if (!node->IsTextNode()) {
    return PositionWithAffinity(Position::BeforeNode(*node));
  }
  const uint32_t text_offset = cursor.Current().BaseDirection() ==
                                       first_leaf.Current().ResolvedDirection()
                                   ? first_leaf.Current().TextOffset().start
                                   : first_leaf.Current().TextOffset().end;
  return PositionForPointInText(first_leaf, text_offset);
}

PositionWithAffinity PositionForEndOfLine(const InlineCursor& cursor) {
  DCHECK(cursor.Current().IsLineBox());
  InlineCursor last_leaf = cursor.CursorForDescendants();
  if (IsLtr(cursor.Current().BaseDirection())) {
    last_leaf.MoveToLastNonPseudoLeaf();
  } else {
    last_leaf.MoveToFirstNonPseudoLeaf();
  }
  if (!last_leaf) {
    return PositionWithAffinity();
  }
  const LayoutObject& layout_object =
      last_leaf.Current()->IsBlockInInline()
          ? *last_leaf.Current().GetLayoutObject()->SlowFirstChild()
          : *last_leaf.Current().GetLayoutObject();
  Node* const node = NonPseudoNode(layout_object);
  CHECK(node) << "MoveToLastLeaf returns invalid node";
  if (node->IsElementNode() &&
      static_cast<const Element*>(node)->HasHTMLTagName(u"br")) {
    return PositionWithAffinity(Position::BeforeNode(*node));
  }
  if (!node->IsTextNode()) {
    return PositionWithAffinity(Position::AfterNode(*node));
  }
  const uint32_t text_offset = GetTextOffsetForEndOfLine(cursor, last_leaf);
  return PositionForPointInText(last_leaf, text_offset);
}

PositionWithAffinity PositionForPointInText(const FragmentItem& item,
                                            const PhysicalOffset& point,
                                            const InlineCursor& cursor) {
  DCHECK_EQ(item.Type(), FragmentItem::kText);
  DCHECK_EQ(cursor.CurrentItem(), &item);
  if (item.IsGeneratedText()) {
    return PositionWithAffinity();
  }
  return PositionForPointInText(
      item, TextOffsetForPoint(item, point, cursor.Items()), cursor);
}

PositionWithAffinity PositionForPointInText(const FragmentItem& item,
                                            uint32_t text_offset,
                                            const InlineCursor& cursor) {
  DCHECK_EQ(item.Type(), FragmentItem::kText);
  DCHECK_EQ(cursor.CurrentItem(), &item);
  DCHECK_LE(text_offset, item.EndOffset());
  const InlineCaretPosition unadjusted_position{
      cursor, InlineCaretPositionType::kAtTextOffset, text_offset};
  if (text_offset > item.StartOffset() && text_offset < item.EndOffset()) {
    return ToPositionInDomTreeWithAffinity(unadjusted_position);
  }
  return ToPositionInDomTreeWithAffinity(AdjustForHitTest(unadjusted_position));
}

uint32_t TextOffsetForPoint(const FragmentItem& item,
                            const PhysicalOffset& point,
                            const FragmentItems& items) {
  DCHECK_EQ(item.Type(), FragmentItem::kText);
  const WritingModeConverter converter(
      {item.GetWritingMode(), TextDirection::kLtr}, item.Size());
  const LayoutUnit point_in_line_direction =
      converter.ToLogical(point, PhysicalSize()).inline_offset;
  if (const fonts::ShapeResult* shape_result = item.TextShapeResult()) {
    return shape_result->CaretOffsetForHitTest(
               item.ScaleInlineOffset(point_in_line_direction),
               item.Text(items)) +
           item.StartOffset();
  }

  // Flow control fragments such as forced line break, tabulation, soft-wrap
  // opportunities, etc. do not have ShapeResult.
  DCHECK(item.IsFlowControl());

  // Zero-inline-size objects such as newline always return the start offset.
  const LogicalSize size = converter.ToLogical(item.Size());
  if (!size.inline_size) {
    return item.StartOffset();
  }

  // Sized objects such as tabulation returns the next offset if the given point
  // is on the right half.
  const LayoutUnit inline_offset =
      IsLtr(item.ResolvedDirection())
          ? point_in_line_direction
          : size.inline_size - point_in_line_direction;
  DCHECK_EQ(1u, item.TextLength());
  return inline_offset <= size.inline_size / 2 ? item.StartOffset()
                                               : item.EndOffset();
}

}  // namespace mitto
