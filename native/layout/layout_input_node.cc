// Copyright 2017 The Chromium Authors
// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/layout/layout_input_node.h"

#include <optional>
#include <utility>

#include "base/check.h"
#include "mitto/dom/document.h"
#include "mitto/dom/element.h"
#include "mitto/dom/html_input_element.h"
#include "mitto/dom/input_type.h"
#include "mitto/dom/shadow_element_utils.h"
#include "mitto/layout/block_node.h"
#include "mitto/layout/layout_replaced.h"
#include "mitto/layout/layout_view.h"
#include "mitto/layout/list/layout_list_item.h"
#include "mitto/layout/list/layout_outside_list_marker.h"
#include "mitto/layout/natural_sizing_info.h"
#include "mitto/layout/table/layout_table_cell.h"
#include "mitto/layout/table/layout_table_column.h"
#include "mitto/layout/table/layout_table_section.h"

namespace mitto {

bool LayoutInputNode::IsTextControlPlaceholder() const {
  return IsBlock() && mitto::IsTextControlPlaceholder(box_->GetNode());
}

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

void LayoutInputNode::IntrinsicSize(
    std::optional<LayoutUnit>* computed_inline_size,
    std::optional<LayoutUnit>* computed_block_size) const {
  DCHECK(IsReplaced());

  GetOverrideIntrinsicSize(computed_inline_size, computed_block_size);
  if (*computed_inline_size && *computed_block_size) {
    return;
  }

  const PhysicalNaturalSizingInfo sizing_info =
      To<LayoutReplaced>(*box_).ComputeNaturalSizingInfo();

  std::optional<LayoutUnit> intrinsic_inline_size =
      sizing_info.has_width ? std::make_optional(sizing_info.size.width)
                            : std::nullopt;
  std::optional<LayoutUnit> intrinsic_block_size =
      sizing_info.has_height ? std::make_optional(sizing_info.size.height)
                             : std::nullopt;
  if (!IsHorizontalWritingMode()) {
    std::swap(intrinsic_inline_size, intrinsic_block_size);
  }

  if (!*computed_inline_size) {
    *computed_inline_size = intrinsic_inline_size;
  }
  if (!*computed_block_size) {
    *computed_block_size = intrinsic_block_size;
  }
}

void LayoutInputNode::GetOverrideIntrinsicSize(
    std::optional<LayoutUnit>* computed_inline_size,
    std::optional<LayoutUnit>* computed_block_size) const {
  DCHECK(IsReplaced());

  const LayoutUnit override_inline_size = OverrideIntrinsicContentInlineSize();
  if (override_inline_size != kIndefiniteSize) {
    *computed_inline_size = override_inline_size;
  } else if (ShouldApplyInlineSizeContainment()) {
    *computed_inline_size = LayoutUnit();
  }

  const LayoutUnit override_block_size = OverrideIntrinsicContentBlockSize();
  if (override_block_size != kIndefiniteSize) {
    *computed_block_size = override_block_size;
  } else if (ShouldApplyBlockSizeContainment()) {
    *computed_block_size = LayoutUnit();
  }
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

bool LayoutInputNode::IsSliderThumb() const {
  return IsBlock() && mitto::IsSliderThumb(GetDOMNode());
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
