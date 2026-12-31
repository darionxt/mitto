// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009 Apple Inc.
//               All rights reserved.
// Copyright (C) 2006 Apple Computer, Inc.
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

#include "mitto/layout/layout_view.h"

#include <stddef.h>

#include <set>

#include "base/check.h"
#include "base/dcheck_is_on.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/dom/box_tree.h"
#include "mitto/dom/document.h"
#include "mitto/layout/casting.h"
#include "mitto/layout/layout_box.h"
#include "mitto/layout/layout_box_model_object.h"
#include "mitto/layout/layout_object.h"
#include "mitto/layout/layout_result.h"
#include "mitto/layout/paint_layer.h"
#include "mitto/layout/physical_box_fragment.h"
#include "v8/include/cppgc/macros.h"

namespace mitto {

LayoutView::LayoutView(Document& document) : LayoutBlockFlow(&document) {
  AddType(kView);
  SetInline(false);
  SetIntrinsicLogicalWidthsDirty(kMarkOnlyThis);
}

void LayoutView::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(box_tree_);
  visitor->Trace(hit_test_layers_);
  visitor->Trace(layout_subtree_roots_);
  visitor->Trace(kept_scroll_anchor_disabling_);
  visitor->Trace(laid_out_but_not_in_blink_);
  visitor->Trace(last_results_);
  visitor->Trace(svg_resource_targets_);
  LayoutBlockFlow::Trace(visitor);
}

void LayoutView::ClearLayoutSubtreeRoots() {
  // The view needs a layout each time here, but maybe not in Blink.
  if (!NeedsLayoutButNotInBlink()) {
    for (size_t i = 0; i < layout_subtree_roots_.size(); ++i) {
      LayoutBox* const root = layout_subtree_roots_[i];
      if (root->View() == this && root->NeedsLayout() &&
          !root->NeedsLayoutButNotInBlink()) {
        root->SetContainersNeedLayoutInBlink();
      }
    }
  }
  layout_subtree_roots_.clear();
}

void LayoutView::WillLayOutButNotInBlink(LayoutBox& box) {
  laid_out_but_not_in_blink_.push_back(&box);
  last_results_.push_back(
      box.PhysicalFragmentCount() > 0 ? box.GetLayoutResult(0) : nullptr);
}

void LayoutView::RestoreAfterLayoutsNotInBlink() {
  CPPGC_PLUGIN_IGNORE("|laid_out_but_not_in_blink_| holds the boxes.")
  std::set<const LayoutObject*> laid_out_in_blink;
  // From the last one on, as what a box had before the layout comes with the
  // first of those that tell of it.
  for (size_t i = laid_out_but_not_in_blink_.size(); i > 0; --i) {
    LayoutBox* const box = laid_out_but_not_in_blink_[i - 1];
    const LayoutResult* const last_result = last_results_[i - 1];
    // A container query may have taken it out of the tree since.
    const bool has_reading_flow = box->View() && box->IsReadingFlowContainer();
    if (kept_scroll_anchor_disabling_.empty() && !has_reading_flow) {
      continue;
    }
    if (!box->View() || !last_result ||
        box->IsInAnotherSpaceSince(*last_result)) {
      laid_out_in_blink.insert(box);
    } else if (has_reading_flow) {
      box->GetPhysicalFragment(0)->KeepReadingFlowNodes(
          To<PhysicalBoxFragment>(last_result->GetPhysicalFragment()));
    }
  }
  for (size_t i = 0; i < kept_scroll_anchor_disabling_.size(); ++i) {
    LayoutObject* const object = kept_scroll_anchor_disabling_[i];
    if (object->View() && !laid_out_in_blink.contains(object->LaidOutWith())) {
      object->SetScrollAnchorDisablingStyleChanged(true);
    }
  }
  kept_scroll_anchor_disabling_.clear();
  laid_out_but_not_in_blink_.clear();
  last_results_.clear();
}

const char* LayoutView::GetName() const {
  return "LayoutView";
}

bool LayoutView::IsChildAllowed(LayoutObject* child,
                                const ComputedStyle& style) const {
  return child->IsBox();
}

void LayoutView::SetInitialContainingBlockSize(const PhysicalSize& size) {
  if (size == initial_containing_block_size_) {
    return;
  }
  initial_containing_block_size_ = size;
  ++initial_containing_block_resizes_;
  SetChildNeedsLayout();
}

void LayoutView::UpdateStickyPositions(LayoutBox& container) {
  if (!has_sticky_boxes_) {
    return;
  }
  bool has_sticky_boxes = false;
  // A container comes before what is in it.
  for (LayoutObject* object = &container; object;
       object = object->NextInPreOrder(&container)) {
    if (auto* const box = DynamicTo<LayoutBoxModelObject>(object)) {
      box->UpdateStickyPosition();
      has_sticky_boxes = has_sticky_boxes || box->IsStickyPositioned();
    }
  }
  if (&container == this) {
    has_sticky_boxes_ = has_sticky_boxes;
  }
}

void LayoutView::SetContainsAnnotations() {
  if (contains_annotations_) {
    return;
  }
  contains_annotations_ = true;
  SetNeedsLayout();
}

const PaintLayerTree& LayoutView::HitTestLayers() const {
  if (!hit_test_layers_) {
    hit_test_layers_ = bindings::MakeGarbageCollected<PaintLayerTree>(*this);
    return *hit_test_layers_;
  }
#if DCHECK_IS_ON()
  // Or else something changed and did not drop them.
  DCHECK(hit_test_layers_->IsUpToDate(*this));
#endif
  return *hit_test_layers_;
}

bool LayoutView::AffectedByResizedInitialContainingBlock(
    const LayoutBox& box) const {
  return box.initial_containing_block_resizes_ !=
         initial_containing_block_resizes_;
}

}  // namespace mitto
