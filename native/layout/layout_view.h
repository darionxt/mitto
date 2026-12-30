// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
// Copyright (C) 2006 Apple Computer, Inc.
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009 Apple Inc.
//               All rights reserved.
// Copyright (C) 1998, 1999 Torben Weis <weis@kde.org>
//                     1999 Lars Knoll <knoll@kde.org>
//                     1999 Antti Koivisto <koivisto@kde.org>
//                     2000 Dirk Mueller <mueller@kde.org>
// Copyright (C) 2004, 2005, 2006, 2007, 2008 Apple Inc. All rights reserved.
//           (C) 2006 Graham Dennis (graham.dennis@gmail.com)
//           (C) 2006 Alexey Proskuryakov (ap@nypop.com)
// Copyright (C) 2009 Google Inc. All rights reserved.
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
// Copyright 2015 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The root of the box tree, whose node is the document: the initial containing
// block, as large as the viewport. The box of the root element is in it.
//
// Upstream: third_party/blink/renderer/core/frame/layout_subtree_root_list.cc
// Upstream: third_party/blink/renderer/core/frame/local_frame_view.cc
// Upstream: third_party/blink/renderer/core/layout/layout_view.h
// Upstream: third_party/blink/renderer/core/layout/layout_view.cc

#ifndef MITTO_LAYOUT_LAYOUT_VIEW_H_
#define MITTO_LAYOUT_LAYOUT_VIEW_H_

#include <optional>

#include "mitto/dom/heap_vector.h"
#include "mitto/geometry/physical_size.h"
#include "mitto/layout/layout_block_flow.h"
#include "mitto/layout/svg/svg_resource_targets.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

class BoxTree;
class PaintLayerTree;

class LayoutView final : public LayoutBlockFlow {
 public:
  explicit LayoutView(Document& document);

  void Trace(cppgc::Visitor* visitor) const override;

  const char* GetName() const override;

  // What updates the styles of these boxes, or null in tests without one.
  BoxTree* GetBoxTree() const { return box_tree_.Get(); }
  void SetBoxTree(BoxTree& box_tree) { box_tree_ = &box_tree; }

  bool IsChildAllowed(LayoutObject* child,
                      const ComputedStyle& style) const override;

  // The size of the viewport, which the root box is laid out in. Where it is
  // another one than before, some boxes far down the tree are to be laid out
  // again, which the view cannot mark, as it does not know them. They ask
  // AffectedByResizedInitialContainingBlock().
  PhysicalSize InitialContainingBlockSize() const {
    return initial_containing_block_size_;
  }
  void SetInitialContainingBlockSize(const PhysicalSize& size);
  // Whether the size has changed since the last layout of `box`, which depended
  // on it.
  bool AffectedByResizedInitialContainingBlock(const LayoutBox& box) const;
  // How often the size has changed.
  unsigned InitialContainingBlockResizes() const {
    return initial_containing_block_resizes_;
  }

  // Whether a box has been laid out by what only stands in for its kind of
  // layout, so that the geometry of the document is not Chrome's.
  bool HasStandInLayout() const { return has_stand_in_layout_; }
  void SetHasStandInLayout() { has_stand_in_layout_ = true; }

  // How many columns the layout of an outermost multicol container has made so
  // far, or nothing outside of one.
  std::optional<int>& ColumnsMade() { return columns_made_; }

  // Whether some box may be sticky, so that a layout has to find where each is
  // kept.
  bool HasStickyBoxes() const { return has_sticky_boxes_; }
  void SetHasStickyBoxes(bool value) { has_sticky_boxes_ = value; }
  // LocalFrameView::ExecutePendingStickyUpdates() and
  // PaintLayerScrollableArea::InvalidatePaintForStickyDescendants(): finds
  // anew where the sticky boxes in `container` are kept, after a layout of the
  // view or a scroll of another box.
  void UpdateStickyPositions(LayoutBox& container);

  // LocalFrameView::ScheduleRelayoutOfSubtree(): Blink lays `root` out without
  // its containers, unless something else has it start at the view.
  void ScheduleRelayoutOfSubtree(LayoutBox& root) {
    layout_subtree_roots_.push_back(&root);
  }
  // LocalFrameView::ClearLayoutSubtreeRootsAndMarkContainingBlocks(), which is
  // for the start of each layout.
  void ClearLayoutSubtreeRoots();

  // A layout ends what a change of an object's style says of scroll anchoring,
  // and gives the items of a reading flow an order, which Blink's simplified
  // layout loses, but only where Blink lays the object out too. That shows at
  // the end, as a box may be laid out in several passes and get another size in
  // the last. So each box that Blink has no other reason to lay out is told of
  // before the first pass, and each object whose word such a layout ends.
  void WillLayOutButNotInBlink(LayoutBox& box);
  void KeepScrollAnchorDisablingStyleChange(LayoutObject& object) {
    kept_scroll_anchor_disabling_.push_back(&object);
  }
  // Gives those of the objects their word back, and those of the boxes the
  // order of their items, or the lack of one, that Blink does not lay out.
  void RestoreAfterLayoutsNotInBlink();

  // True if the document contains any ruby annotations or emphasis marks, or
  // did. It enables annotation space computation for all inline formatting
  // contexts.
  bool ContainsAnnotations() const { return contains_annotations_; }
  // This should be called when the style of any LayoutObject changes to have
  // ruby annotations or text-emphasis marks.
  void SetContainsAnnotations();

  // The layers of the boxes, which the first hit test makes and the next ones
  // take, as a mouse that moves asks for one after the other of the same boxes.
  // The styles and the layout are to be up to date.
  const PaintLayerTree& HitTestLayers() const;
  // The layers go, since they say which boxes have one, how those are stacked
  // and what transforms them, and since they count on the boxes' fragments. All
  // of that comes from the styles, the tree of the boxes and their layout, so
  // whatever changes one of these calls this. A scroll does not need to.
  void DropHitTestLayers() { hit_test_layers_ = nullptr; }

  // What the url()s of boxes in SVG name.
  SvgResourceTargets& GetSvgResourceTargets() { return svg_resource_targets_; }

 private:
  cppgc::Member<BoxTree> box_tree_;
  mutable cppgc::Member<PaintLayerTree> hit_test_layers_;
  HeapVector<LayoutBox> layout_subtree_roots_;
  HeapVector<LayoutObject> kept_scroll_anchor_disabling_;
  // Each box and the result that it had before, or null.
  HeapVector<LayoutBox> laid_out_but_not_in_blink_;
  HeapVector<const LayoutResult> last_results_;
  PhysicalSize initial_containing_block_size_;
  unsigned initial_containing_block_resizes_ = 0;
  std::optional<int> columns_made_;
  bool has_stand_in_layout_ = false;
  bool has_sticky_boxes_ = false;
  bool contains_annotations_ = false;
  SvgResourceTargets svg_resource_targets_;
};

template <>
struct DowncastTraits<LayoutView> {
  static bool AllowFrom(const LayoutObject& object) {
    return object.IsLayoutView();
  }
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_LAYOUT_VIEW_H_
