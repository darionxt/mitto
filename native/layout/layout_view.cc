// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009 Apple Inc.
//               All rights reserved.
// Copyright (C) 2006 Apple Computer, Inc.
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

#include "mitto/layout/layout_view.h"

#include "base/check.h"
#include "base/dcheck_is_on.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/dom/box_tree.h"
#include "mitto/dom/document.h"
#include "mitto/layout/casting.h"
#include "mitto/layout/layout_box.h"
#include "mitto/layout/layout_box_model_object.h"
#include "mitto/layout/layout_object.h"
#include "mitto/layout/paint_layer.h"

namespace mitto {

LayoutView::LayoutView(Document& document) : LayoutBlockFlow(&document) {
  AddType(kView);
  SetInline(false);
  SetIntrinsicLogicalWidthsDirty(kMarkOnlyThis);
}

void LayoutView::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(box_tree_);
  visitor->Trace(hit_test_layers_);
  visitor->Trace(svg_resource_targets_);
  LayoutBlockFlow::Trace(visitor);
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
