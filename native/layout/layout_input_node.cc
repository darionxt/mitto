// Copyright 2017 The Chromium Authors
// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/layout/layout_input_node.h"

#include "base/check.h"
#include "mitto/dom/document.h"
#include "mitto/dom/element.h"
#include "mitto/dom/html_input_element.h"
#include "mitto/dom/input_type.h"
#include "mitto/layout/block_node.h"
#include "mitto/layout/layout_view.h"
#include "mitto/layout/list/layout_list_item.h"
#include "mitto/layout/list/layout_outside_list_marker.h"
#include "mitto/layout/table/layout_table_cell.h"
#include "mitto/layout/table/layout_table_column.h"
#include "mitto/layout/table/layout_table_section.h"

namespace mitto {

LayoutInputNode LayoutInputNode::NextSibling() const {
  return IsInline() ? LayoutInputNode(nullptr)
                    : To<BlockNode>(*this).NextSibling();
}

BlockNode LayoutInputNode::ListMarkerBlockNodeIfListItem() const {
  const auto* const list_item = DynamicTo<LayoutListItem>(box_.Get());
  if (!list_item || ChildLayoutBlockedByDisplayLock()) {
    return BlockNode(nullptr);
  }
  return BlockNode(DynamicTo<LayoutOutsideListMarker>(list_item->Marker()));
}

bool LayoutInputNode::ListMarkerOccupiesWholeLine() const {
  DCHECK(IsListMarker());
  return To<LayoutOutsideListMarker>(*box_).NeedsOccupyWholeLine();
}

bool LayoutInputNode::IsQuirkyContainer() const {
  return GetDocument().InQuirksMode() &&
         (box_->IsBody() || box_->IsTableCell());
}

bool LayoutInputNode::CanMatchSizeContainerQueries() const {
  const Node* const node = GetDOMNode();
  return node && node->IsElementNode() &&
         Style().IsContainerForSizeContainerQueries();
}

PhysicalSize LayoutInputNode::InitialContainingBlockSize() const {
  return box_->View()->InitialContainingBlockSize();
}

bool LayoutInputNode::IsSlider() const {
  const Element* const element = box_->GetElement();
  if (!element || !element->HasHTMLTagName(u"input")) {
    return false;
  }
  return static_cast<const HTMLInputElement*>(element)->GetInputType().type() ==
         InputType::Type::kRange;
}

const ComputedStyle& LayoutInputNode::FirstLineStyle() const {
  return box_->FirstLineStyleRef();
}

bool LayoutInputNode::IsEmptyTableSection() const {
  return box_->IsTableSection() &&
         To<LayoutTableSection>(box_.Get())->IsEmpty();
}

size_t LayoutInputNode::TableColumnSpan() const {
  DCHECK(IsTableCol() || IsTableColgroup());
  return To<LayoutTableColumn>(box_.Get())->Span();
}

size_t LayoutInputNode::TableCellColspan() const {
  DCHECK(box_->IsTableCell());
  return To<LayoutTableCell>(box_.Get())->ColSpan();
}

size_t LayoutInputNode::TableCellRowspan() const {
  DCHECK(box_->IsTableCell());
  return To<LayoutTableCell>(box_.Get())->ComputedRowSpan();
}

}  // namespace mitto
