// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
//           (C) 2007 David Smith (catfish.man@gmail.com)
// Copyright (C) 2003, 2004, 2005, 2006, 2007, 2008, 2009, 2010, 2011 Apple Inc.
//               All rights reserved.
// Copyright (C) Research In Motion Limited 2010. All rights reserved.
//           (C) 2005 Allan Sandfeld Jensen (kde@carewolf.com)
//           (C) 2005, 2006 Samuel Weinig (sam.weinig@gmail.com)
// Copyright (C) 2005, 2006, 2007, 2008, 2009, 2010 Apple Inc.
//               All rights reserved.
// Copyright (C) 2013 Adobe Systems Incorporated. All rights reserved.
// Copyright (C) 2005, 2006, 2007, 2008, 2009 Apple Inc. All rights reserved.
// Copyright (C) 2010 Google Inc. All rights reserved.
// Copyright (C) 2003, 2004, 2005, 2006, 2007, 2008, 2009 Apple Inc.
//               All rights reserved.
//           (C) 2000 Dirk Mueller (mueller@kde.org)
//           (C) 2004 Allan Sandfeld Jensen (kde@carewolf.com)
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2011 Apple Inc.
//               All rights reserved.
// Copyright (C) 2009 Google Inc. All rights reserved.
// Copyright (C) 2009 Torch Mobile Inc. All rights reserved.
//               (http://www.torchmobile.com/)
// Copyright (C) 2006 Oliver Hunt <ojh16@student.canterbury.ac.nz>
// Copyright (C) 2006 Apple Inc. All rights reserved.
// Copyright (C) 1999 Antti Koivisto (koivisto@kde.org)
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009, 2010 Apple Inc. All rights
// reserved.
// Copyright (C) 2011 Adobe Systems Incorporated. All rights reserved.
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
// Copyright 2023 The Chromium Authors
// Copyright 2018 The Chromium Authors
// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/layout/layout_block.cc
// Upstream: third_party/blink/renderer/core/layout/layout_block_flow.cc
// Upstream: third_party/blink/renderer/core/layout/layout_box.cc
// Upstream: third_party/blink/renderer/core/layout/layout_box_model_object.cc
// Upstream: third_party/blink/renderer/core/layout/layout_inline.cc
// Upstream: third_party/blink/renderer/core/layout/layout_object.cc
// Upstream: third_party/blink/renderer/core/layout/outline_rect_collector.cc
// Upstream: third_party/blink/renderer/core/layout/outline_type.h
// Upstream: third_party/blink/renderer/core/layout/physical_box_fragment.cc
// Upstream: third_party/blink/renderer/core/layout/svg/layout_svg_inline.cc
// Upstream: third_party/blink/renderer/core/style/computed_style.cc

#include "mitto/layout/outline_rects.h"

#include <optional>

#include "base/check.h"
#include "base/notreached.h"
#include "mitto/dom/document.h"
#include "mitto/dom/element.h"
#include "mitto/dom/node.h"
#include "mitto/geometry/physical_offset.h"
#include "mitto/layout/casting.h"
#include "mitto/layout/inline/fragment_item.h"
#include "mitto/layout/inline/fragment_items.h"
#include "mitto/layout/inline/inline_cursor.h"
#include "mitto/layout/layout_box.h"
#include "mitto/layout/layout_box_model_object.h"
#include "mitto/layout/layout_inline.h"
#include "mitto/layout/layout_object.h"
#include "mitto/layout/layout_text.h"
#include "mitto/layout/layout_text_combine.h"
#include "mitto/layout/map_coordinates.h"
#include "mitto/layout/paint_layer.h"
#include "mitto/layout/physical_box_fragment.h"
#include "mitto/layout/physical_fragment.h"
#include "mitto/layout/physical_fragment_link.h"
#include "mitto/style/computed_style.h"

namespace mitto {

namespace {

using Rects = std::vector<PhysicalRect>;

enum class OutlineType {
  // Of an outline with a style of its own.
  kDontIncludeBlockInkOverflow,
  // Of a focus ring.
  kIncludeBlockInkOverflow,
  // With what is positioned in it, too.
  kIncludeBlockInkOverflowForAnchor,
};

// ComputedStyle::OutlineRectsShouldIncludeBlockInkOverflow().
OutlineType OutlineTypeOf(const ComputedStyle& style) {
  return style.OutlineStyleIsAuto() ? OutlineType::kIncludeBlockInkOverflow
                                    : OutlineType::kDontIncludeBlockInkOverflow;
}

// VectorOutlineRectCollector::Combine(): those of `descendant`, which has a
// layer and so may have a transform, as `ancestor` has them.
void Combine(Rects& rects,
             const Rects& descendant_rects,
             const LayoutObject& descendant,
             const LayoutBoxModelObject* ancestor,
             const PhysicalOffset& post_offset) {
  for (const PhysicalRect& descendant_rect : descendant_rects) {
    PhysicalRect rect =
        LocalToAncestorRect(descendant, descendant_rect, ancestor);
    rect.Move(post_offset);
    rects.push_back(rect);
  }
}

void AddRectsOfChildren(const LayoutBoxModelObject& object,
                        const PhysicalOffset& additional_offset,
                        OutlineType type,
                        Rects& rects);
void AddRectsOfFragment(const PhysicalBoxFragment& fragment,
                        const PhysicalOffset& additional_offset,
                        OutlineType type,
                        Rects& rects);
void AddRectsOfItems(InlineCursor cursor,
                     const PhysicalOffset& additional_offset,
                     OutlineType type,
                     const LayoutBoxModelObject* containing_block,
                     Rects& rects);

// PhysicalBoxFragment::AddSelfOutlineRects().
void AddSelfRectsOfFragment(const PhysicalBoxFragment& fragment,
                            const PhysicalOffset& additional_offset,
                            OutlineType type,
                            Rects& rects) {
  const Node* const node = fragment.GetNode();
  if (type != OutlineType::kDontIncludeBlockInkOverflow && node &&
      node->IsElementNode() &&
      static_cast<const Element*>(node)->HasHTMLTagName(u"a")) {
    type = OutlineType::kIncludeBlockInkOverflowForAnchor;
  }
  AddRectsOfFragment(fragment, additional_offset, type, rects);
}

// PhysicalBoxFragment::InlineContainerFragmentIfOutlineOwner(): the fragment
// that holds the lines, for the first one of an inline box in it, which has the
// rects of all of the box's in it. Each column has a fragment of its own.
const PhysicalBoxFragment* ContainerIfOutlineOwner(
    const PhysicalBoxFragment& fragment) {
  DCHECK(fragment.IsInlineBox());
  InlineCursor cursor;
  cursor.MoveTo(*fragment.GetLayoutObject());
  DCHECK(cursor);
  if (cursor.Current().BoxFragment() == &fragment) {
    return &cursor.ContainerFragment();
  }
  if (!cursor.IsBlockFragmented()) {
    return nullptr;
  }
  while (true) {
    const uint32_t previous_index = cursor.ContainerFragmentIndex();
    cursor.MoveToNextForSameLayoutObject();
    DCHECK(cursor);
    if (cursor.Current().BoxFragment() == &fragment) {
      return cursor.ContainerFragmentIndex() != previous_index
                 ? &cursor.ContainerFragment()
                 : nullptr;
    }
  }
}

// PhysicalBoxFragment::AddOutlineRectsForDescendant(). A column has no box of
// its own, so `containing_block` is null for what is in one, and Blink then has
// the rects of a box with a layer count from the view.
void AddRectsOfDescendantFragment(const PhysicalFragmentLink& descendant,
                                  const PhysicalOffset& additional_offset,
                                  OutlineType type,
                                  const LayoutBoxModelObject* containing_block,
                                  Rects& rects) {
  if (descendant->IsListMarker()) {
    return;
  }
  const auto* const box = DynamicTo<PhysicalBoxFragment>(descendant.get());
  if (!box) {
    return;
  }
  const LayoutObject* const layout_object = box->GetLayoutObject();
  if (box->IsCSSBox() && HasLayer(*layout_object)) {
    Rects descendant_rects;
    AddRectsOfFragment(*box, PhysicalOffset(), type, descendant_rects);
    Combine(rects, descendant_rects, *layout_object, containing_block,
            additional_offset);
    return;
  }
  if (!box->IsInlineBox()) {
    AddSelfRectsOfFragment(*box, additional_offset + descendant.Offset(), type,
                           rects);
    return;
  }
  // As an optimization, an ancestor has added rects for its line boxes covering
  // descendants' line boxes, so descendants don't need to add line boxes again.
  // For example, if the parent is a LayoutBlock, it adds rects for its line box
  // which cover the line boxes of this LayoutInline. So the LayoutInline needs
  // to add rects for children and continuations only.
  if (ContainerIfOutlineOwner(*box)) {
    // We don't pass additional_offset here because the function requires
    // additional_offset to be the offset from the containing block.
    AddRectsOfChildren(To<LayoutInline>(*layout_object), PhysicalOffset(), type,
                       rects);
  }
}

// PhysicalBoxFragment::AddOutlineRectsForInlineBox(), in the coordinates of the
// block that holds the lines.
void AddRectsOfInlineFragment(const PhysicalBoxFragment& fragment,
                              const PhysicalOffset& additional_offset,
                              OutlineType type,
                              Rects& rects) {
  const PhysicalBoxFragment* const container =
      ContainerIfOutlineOwner(fragment);
  if (!container) {
    return;
  }
  // In order to compute united outlines, collect all rectangles of inline
  // fragments for |LayoutInline| if |fragment| is the first inline fragment.
  // Otherwise return none.
  //
  // When |LayoutInline| is block fragmented, unite rectangles for each block
  // fragment.
  const auto& layout_object = To<LayoutInline>(*fragment.GetLayoutObject());
  Rects cursor_rects;
  InlineCursor cursor(*container);
  cursor.MoveTo(layout_object);
  DCHECK(cursor);
  for (; cursor; cursor.MoveToNextForSameLayoutObject()) {
    const InlineCursorPosition& current = cursor.Current();
    if (!current.Size().IsZero() && !current.BoxFragment()->IsOpaque()) {
      cursor_rects.push_back(current.RectInContainerFragment());
    }
    // Add descendants if any, in the container-relative coordinate.
    if (current.HasChildren()) {
      AddRectsOfItems(cursor.CursorForDescendants(), PhysicalOffset(), type,
                      &layout_object, cursor_rects);
    }
  }
  if (cursor_rects.empty()) {
    return;
  }
  for (PhysicalRect& rect : cursor_rects) {
    rect.Move(additional_offset);
    rects.push_back(rect);
  }

  if (type == OutlineType::kIncludeBlockInkOverflowForAnchor &&
      !fragment.HasNonVisibleOverflow()) {
    for (const PhysicalFragmentLink& child : container->Children()) {
      if (child->IsOutOfFlowPositioned() &&
          child->GetLayoutObject()->ContainerForAbsolutePosition() ==
              &layout_object) {
        AddRectsOfDescendantFragment(child, additional_offset, type,
                                     &layout_object, rects);
      }
    }
  }
}

// PhysicalBoxFragment::AddOutlineRectsForCursor(), from `cursor` on.
void AddRectsOfItems(InlineCursor cursor,
                     const PhysicalOffset& additional_offset,
                     OutlineType type,
                     const LayoutBoxModelObject* containing_block,
                     Rects& rects) {
  const auto* const text_combine =
      DynamicTo<LayoutTextCombine>(containing_block);
  while (cursor) {
    const FragmentItem& item = *cursor.Current().Item();
    if (item.IsLayoutObjectDestroyedOrMoved()) [[unlikely]] {
      cursor.MoveToNext();
      continue;
    }
    switch (item.Type()) {
      case FragmentItem::kLine:
        // A line has no rect of its own.
        break;
      case FragmentItem::kGeneratedText:
      case FragmentItem::kText: {
        if (type == OutlineType::kDontIncludeBlockInkOverflow) {
          break;
        }
        PhysicalRect rect = item.RectInContainerFragment();
        if (text_combine) [[unlikely]] {
          rect = text_combine->AdjustRectForBoundingBox(rect);
        }
        rect.Move(additional_offset);
        rects.push_back(rect);
        break;
      }
      case FragmentItem::kBox:
        if (const PhysicalBoxFragment* const child_box = item.BoxFragment()) {
          DCHECK(!child_box->IsOutOfFlowPositioned());
          AddRectsOfDescendantFragment(
              {child_box, item.OffsetInContainerFragment()}, additional_offset,
              type, containing_block, rects);
          // Skip descendants as they were already added.
          DCHECK(item.IsInlineBox() || item.DescendantsCount() == 1);
          cursor.MoveToNextSkippingChildren();
          continue;
        }
        break;
      case FragmentItem::kInvalid:
        NOTREACHED();
    }
    cursor.MoveToNext();
  }
}

// PhysicalBoxFragment::AddOutlineRectsForNormalChildren().
void AddRectsOfChildFragments(const PhysicalBoxFragment& fragment,
                              OutlineType type,
                              const LayoutBoxModelObject* containing_block,
                              Rects& rects) {
  if (const FragmentItems* const items = fragment.Items()) {
    // If `fragment` has items, its children are either line boxes, which the
    // items handle, or positioned, which should be ignored.
    AddRectsOfItems(InlineCursor(fragment, *items), PhysicalOffset(), type,
                    containing_block, rects);
    return;
  }
  for (const PhysicalFragmentLink& child : fragment.Children()) {
    // Outlines of out-of-flow positioned descendants are handled in
    // AddRectsOfFragment().
    if (!child->IsOutOfFlowPositioned()) {
      AddRectsOfDescendantFragment(child, PhysicalOffset(), type,
                                   containing_block, rects);
    }
  }
}

// PhysicalBoxFragment::AddOutlineRects().
void AddRectsOfFragment(const PhysicalBoxFragment& fragment,
                        const PhysicalOffset& additional_offset,
                        OutlineType type,
                        Rects& rects) {
  if (fragment.IsInlineBox()) {
    AddRectsOfInlineFragment(fragment, additional_offset, type, rects);
    return;
  }
  // For anonymous blocks, the children add outline rects.
  if (!fragment.IsAnonymousBlockFlow()) {
    rects.emplace_back(additional_offset, fragment.Size());
  }
  if (type == OutlineType::kDontIncludeBlockInkOverflow ||
      fragment.HasNonVisibleOverflow()) {
    return;
  }
  const auto* const containing_block =
      To<LayoutBoxModelObject>(fragment.GetLayoutObject());
  Rects child_rects;
  AddRectsOfChildFragments(fragment, type, containing_block, child_rects);
  for (PhysicalRect& rect : child_rects) {
    rect.Move(additional_offset);
    rects.push_back(rect);
  }
  if (type == OutlineType::kIncludeBlockInkOverflowForAnchor) {
    for (const PhysicalFragmentLink& child : fragment.Children()) {
      if (child->IsOutOfFlowPositioned()) {
        AddRectsOfDescendantFragment(child, additional_offset, type,
                                     containing_block, rects);
      }
    }
  }
}

// LayoutBox::AddOutlineRects() and those of LayoutBlock and LayoutBlockFlow.
void AddRectsOfBox(const LayoutBox& box,
                   const PhysicalOffset& additional_offset,
                   OutlineType type,
                   Rects& rects) {
  if (box.IsLayoutBlockFlow() && box.PhysicalFragmentCount() == 1) {
    const PhysicalBoxFragment& fragment = *box.GetPhysicalFragment(0);
    if (fragment.HasItems()) {
      AddSelfRectsOfFragment(fragment, additional_offset, type, rects);
      return;
    }
  }
  // For anonymous blocks, the children add outline rects.
  if (!box.IsLayoutBlock() || !box.IsAnonymous()) {
    rects.emplace_back(additional_offset, box.StitchedSize());
  }
  if (type != OutlineType::kDontIncludeBlockInkOverflow &&
      box.IsLayoutBlock() && !box.HasNonVisibleOverflow()) {
    AddRectsOfChildren(box, additional_offset, type, rects);
  }
}

// LayoutInline::CollectLineBoxRects().
void AddRectsOfLines(const LayoutInline& inline_box, Rects& rects) {
  if (!inline_box.IsInInlineFormattingContext()) {
    return;
  }
  InlineCursor cursor;
  cursor.MoveToIncludingCulledInline(inline_box);
  for (; cursor; cursor.MoveToNextForSameLayoutObject()) {
    if (!IsInChildRubyText(inline_box, cursor.Current().GetLayoutObject())) {
      rects.push_back(cursor.CurrentRectInFirstContainerFragment());
    }
  }
}

// LayoutBoxModelObject::AddOutlineRectsForDescendant(), of a child of `parent`.
void AddRectsOfChild(const LayoutBoxModelObject& parent,
                     const LayoutObject& child,
                     const PhysicalOffset& additional_offset,
                     OutlineType type,
                     Rects& rects) {
  if (child.IsText()) {
    return;
  }
  const auto* const box = DynamicTo<LayoutBox>(child);
  if (HasLayer(child)) {
    Rects child_rects;
    if (box) {
      AddRectsOfBox(*box, PhysicalOffset(), type, child_rects);
    } else {
      const auto& inline_box = To<LayoutInline>(child);
      AddRectsOfLines(inline_box, child_rects);
      AddRectsOfChildren(inline_box, PhysicalOffset(), type, child_rects);
    }
    Combine(rects, child_rects, child, &parent, additional_offset);
    return;
  }
  if (box) {
    AddRectsOfBox(*box, additional_offset + box->PhysicalLocation(), type,
                  rects);
    return;
  }
  // The lines of the box around it cover those of an inline box, as above.
  AddRectsOfChildren(To<LayoutInline>(child), additional_offset, type, rects);
}

// LayoutBoxModelObject::AddOutlineRectsForNormalChildren().
void AddRectsOfChildren(const LayoutBoxModelObject& object,
                        const PhysicalOffset& additional_offset,
                        OutlineType type,
                        Rects& rects) {
  for (const LayoutObject* child = object.SlowFirstChild(); child;
       child = child->NextSibling()) {
    // Outlines of out-of-flow positioned descendants are handled in
    // AddRectsOfFragment().
    if (!child->IsOutOfFlowPositioned()) {
      AddRectsOfChild(object, *child, additional_offset, type, rects);
    }
  }
}

// LayoutInline::FirstLineBoxTopLeftInternal().
std::optional<PhysicalOffset> FirstLineBoxTopLeft(
    const LayoutInline& inline_box) {
  if (!inline_box.IsInInlineFormattingContext()) {
    return std::nullopt;
  }
  InlineCursor cursor;
  cursor.MoveToIncludingCulledInline(inline_box);
  if (!cursor) {
    return std::nullopt;
  }
  return cursor.CurrentOffsetInFirstContainerFragment();
}

// LayoutInline::AnchorPhysicalLocation().
PhysicalOffset AnchorPhysicalLocation(const LayoutInline& inline_box) {
  if (const std::optional<PhysicalOffset> location =
          FirstLineBoxTopLeft(inline_box)) {
    return *location;
  }
  // This object doesn't have fragment/line box, probably because it's an empty
  // and at the beginning/end of a line. Query sibling or parent. The following
  // algorithm works in most cases for anchor elements, though may be inaccurate
  // in some corner cases (e.g. if the sibling is not in the same line).
  if (const LayoutObject* const sibling = inline_box.NextSibling()) {
    if (const auto* const next_inline = DynamicTo<LayoutInline>(sibling)) {
      return AnchorPhysicalLocation(*next_inline);
    }
    if (const auto* const text = DynamicTo<LayoutText>(sibling)) {
      return text->FirstLineBoxTopLeft();
    }
    if (const auto* const box = DynamicTo<LayoutBox>(sibling)) {
      return box->PhysicalLocation();
    }
  }
  if (const auto* const parent =
          DynamicTo<LayoutInline>(inline_box.Parent())) {
    return AnchorPhysicalLocation(*parent);
  }
  return PhysicalOffset();
}

}  // namespace

std::vector<PhysicalRect> OutlineRects(const LayoutInline& inline_box) {
  // LayoutSVGInline::AddOutlineRects(): a <tspan> or an <a> in a <text> has the
  // bounds of its characters, which are where SVG puts them, not its lines.
  if (inline_box.IsSVGInline() && inline_box.IsInInlineFormattingContext()) {
    return {PhysicalRect::EnclosingRect(inline_box.ObjectBoundingBox())};
  }
  Rects rects;
  AddRectsOfLines(inline_box, rects);
  AddRectsOfChildren(inline_box, PhysicalOffset(),
                     OutlineType::kIncludeBlockInkOverflow, rects);
  return rects;
}

PhysicalRect OutlineBounds(const PhysicalBoxFragment& fragment) {
  const LayoutObject& object = *fragment.GetLayoutObject();
  if (object.IsSVGText() && fragment.IsCSSBox()) {
    return fragment.HasItems()
               ? PhysicalRect::EnclosingRect(object.ObjectBoundingBox())
               : PhysicalRect();
  }
  PhysicalOffset offset;
  if (fragment.IsInlineBox()) {
    const PhysicalBoxFragment* const container =
        ContainerIfOutlineOwner(fragment);
    if (!container) {
      return PhysicalRect();
    }
    InlineCursor cursor(*container);
    cursor.MoveTo(object);
    offset -= cursor.Current().OffsetInContainerFragment();
  }
  Rects rects;
  AddSelfRectsOfFragment(fragment, offset, OutlineTypeOf(fragment.Style()),
                         rects);
  return UnionRect(rects);
}

PhysicalRect OutlineBounds(const LayoutInline& inline_box) {
  const OutlineType type = OutlineTypeOf(inline_box.Style());
  Rects rects;
  // The outlines of its lines are in their ink overflow already, unless in
  // quirks mode, where a line can be lower than what is in it.
  if (!inline_box.GetDocument().InNoQuirksMode()) {
    AddRectsOfLines(inline_box, rects);
  }
  AddRectsOfChildren(inline_box, PhysicalOffset(), type, rects);
  return UnionRect(rects);
}

PhysicalRect AbsoluteBoundingBoxRectHandlingEmptyInline(
    const LayoutObject& object) {
  const auto* const inline_box = DynamicTo<LayoutInline>(object);
  if (!inline_box) {
    return PhysicalRect::EnclosingRect(AbsoluteBoundingBoxRectF(object));
  }
  PhysicalRect rect = UnionRect(OutlineRects(*inline_box));
  if (rect.IsEmpty()) {
    rect.offset = AnchorPhysicalLocation(*inline_box);
  }
  return LocalToAbsoluteRect(object, rect);
}

}  // namespace mitto
