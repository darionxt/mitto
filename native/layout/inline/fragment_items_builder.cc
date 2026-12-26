// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/layout/inline/fragment_items_builder.h"

#include "base/check_op.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/layout/geometry/logical_size.h"
#include "mitto/layout/geometry/writing_mode_converter.h"
#include "mitto/layout/inline/fragment_items.h"
#include "mitto/layout/inline/inline_node_data.h"
#include "mitto/layout/inline/logical_line_item.h"
#include "mitto/layout/inline/physical_line_box_fragment.h"
#include "mitto/layout/physical_box_fragment.h"
#include "mitto/layout/svg/svg_text_layout_algorithm.h"

namespace mitto {

FragmentItemsBuilder::ItemWithOffset::ItemWithOffset() = default;
FragmentItemsBuilder::ItemWithOffset::ItemWithOffset(const ItemWithOffset&) =
    default;
FragmentItemsBuilder::ItemWithOffset::ItemWithOffset(ItemWithOffset&&) =
    default;
FragmentItemsBuilder::ItemWithOffset&
FragmentItemsBuilder::ItemWithOffset::operator=(const ItemWithOffset&) =
    default;
FragmentItemsBuilder::ItemWithOffset&
FragmentItemsBuilder::ItemWithOffset::operator=(ItemWithOffset&&) = default;
FragmentItemsBuilder::ItemWithOffset::~ItemWithOffset() = default;

FragmentItemsBuilder::FragmentItemsBuilder(
    WritingDirectionMode writing_direction)
    : line_container_pool_(
          bindings::MakeGarbageCollected<LogicalLineContainer>()),
      node_(nullptr),
      writing_direction_(writing_direction) {}

FragmentItemsBuilder::FragmentItemsBuilder(
    const InlineNode& node,
    WritingDirectionMode writing_direction,
    bool is_block_fragmented)
    : FragmentItemsBuilder(writing_direction) {
  node_ = node;
  const InlineItemsData& items_data = node.ItemsData(false);
  text_content_ = items_data.text_content;
  const InlineItemsData& first_line = node.ItemsData(true);
  if (&items_data != &first_line) {
    first_line_text_content_ = first_line.text_content;
  }

  // For a very large inline formatting context, the vector reallocation becomes
  // hot. Estimate the number of items by assuming 40 characters can fit in a
  // line, and each line contains 3 items; a line box, an inline box, and a
  // text. If it will require more than |kInitialCapacity|, reserve the
  // estimated size to avoid vector reallocation.
  if (!is_block_fragmented) {
    const size_t estimated_item_count = text_content_.size() / 40 * 3;
    if (estimated_item_count > 128 * 2) [[unlikely]] {
      items_.reserve(estimated_item_count);
    }
  }
}

FragmentItemsBuilder::~FragmentItemsBuilder() {
  ReleaseCurrentLogicalLineContainer();

  // Delete leftovers that were associated, but were not added. Clear() is
  // explicitly called here for memory performance.
  DCHECK(line_container_pool_);
  line_container_pool_->Clear();
  for (const LineContainerEntry& entry : line_container_map_) {
    if (entry.container.Get() != line_container_pool_.get()) {
      entry.container->Clear();
    }
  }
}

void FragmentItemsBuilder::ReleaseCurrentLogicalLineContainer() {
  if (!current_line_container_) {
    return;
  }
  if (current_line_container_.get() == line_container_pool_.get()) {
    DCHECK(is_line_items_pool_acquired_);
    is_line_items_pool_acquired_ = false;
  } else {
    current_line_container_->Clear();
  }
  current_line_container_ = nullptr;
}

void FragmentItemsBuilder::MoveCurrentLogicalLineItemsToMap() {
  if (!current_line_container_) {
    DCHECK(!current_line_fragment_);
    return;
  }
  DCHECK(current_line_fragment_);
  line_container_map_.push_back(
      {current_line_fragment_.get(), current_line_container_.get()});
  current_line_fragment_ = nullptr;
  current_line_container_ = nullptr;
}

LogicalLineContainer* FragmentItemsBuilder::AcquireLogicalLineContainer() {
  if (line_container_pool_ && !is_line_items_pool_acquired_) {
    is_line_items_pool_acquired_ = true;
    return line_container_pool_;
  }
  MoveCurrentLogicalLineItemsToMap();
  DCHECK(!current_line_container_);
  current_line_container_ =
      bindings::MakeGarbageCollected<LogicalLineContainer>();
  return current_line_container_;
}

const LogicalLineItems& FragmentItemsBuilder::GetLogicalLineItems(
    const PhysicalLineBoxFragment& line_fragment) const {
  if (&line_fragment == current_line_fragment_.get()) {
    DCHECK(current_line_container_);
    return current_line_container_->BaseLine();
  }
  for (const LineContainerEntry& entry : line_container_map_) {
    if (entry.fragment.Get() == &line_fragment) {
      return entry.container->BaseLine();
    }
  }
  NOTREACHED();
}

void FragmentItemsBuilder::AssociateLogicalLineContainer(
    LogicalLineContainer* line_container,
    const PhysicalFragment& line_fragment) {
  DCHECK(!current_line_container_ ||
         current_line_container_.get() == line_container);
  current_line_container_ = line_container;
  DCHECK(!current_line_fragment_);
  current_line_fragment_ = &line_fragment;
}

void FragmentItemsBuilder::AddLine(const PhysicalLineBoxFragment& line_fragment,
                                   const LogicalOffset& offset) {
  DCHECK(!is_converted_to_physical_);
  if (&line_fragment == current_line_fragment_.get()) {
    DCHECK(current_line_container_);
    current_line_fragment_ = nullptr;
  } else {
    MoveCurrentLogicalLineItemsToMap();
    DCHECK(!current_line_container_);
    for (size_t i = 0; i < line_container_map_.size(); ++i) {
      if (line_container_map_[i].fragment.Get() == &line_fragment) {
        current_line_container_ = line_container_map_[i].container.Get();
        line_container_map_.EraseAt(i);
        break;
      }
    }
    DCHECK(current_line_container_);
  }
  LogicalLineContainer* line_container = current_line_container_;
  LogicalLineItems& line_items = line_container->BaseLine();

  // Reserve the capacity for (children + line box item).
  const size_t size_before = items_.size();
  const size_t estimated_size =
      size_before + line_container->EstimatedFragmentItemCount();
  items_.reserve(estimated_size);

  // Add an empty item so that the start of the line can be set later.
  const size_t line_start_index = items_.size();
  items_.emplace_back(offset, line_fragment);

  AddItems(line_items.AsSpan());

  for (const LogicalLineContainer::AnnotationLine& annotation_line :
       line_container->AnnotationLineList()) {
    const size_t annotation_line_start_index = items_.size();
    const LogicalLineItem* const first_child =
        annotation_line->FirstInFlowChild();
    if (!first_child) {
      continue;
    }

    // If the line is hidden (e.g. in a collapsed column), annotations on that
    // line should be hidden as well.
    if (line_fragment.IsHiddenDueToLayout()) {
      for (LogicalLineItem& item : *annotation_line.line_items) {
        item.is_hidden_due_to_layout = true;
      }
    }

    const LogicalOffset line_offset = first_child->Offset();
    const PhysicalSize size = ToPhysicalSize(
        LogicalSize(annotation_line->LastInFlowChild()->rect.InlineEndOffset() -
                        line_offset.inline_offset,
                    annotation_line.metrics.LineHeight()),
        GetWritingMode());
    // The offset must be relative to the base line box for now.
    items_.emplace_back(line_offset, size, line_fragment);
    AddItems(annotation_line->AsSpan());
    items_[annotation_line_start_index].item.SetDescendantsCount(
        static_cast<uint32_t>(items_.size() - annotation_line_start_index));
  }

  // All children are added. Create an item for the start of the line.
  FragmentItem& line_item = items_[line_start_index].item;
  const size_t item_count = items_.size() - line_start_index;
  DCHECK_EQ(line_item.DescendantsCount(), 1u);
  line_item.SetDescendantsCount(static_cast<uint32_t>(item_count));

  // Keep children's offsets relative to |line|. They will be adjusted later in
  // |ConvertToPhysical()|.

  ReleaseCurrentLogicalLineContainer();

  DCHECK_LE(items_.size(), estimated_size);
}

void FragmentItemsBuilder::AddItems(base::span<LogicalLineItem> child_span) {
  DCHECK(!is_converted_to_physical_);

  const WritingMode writing_mode = GetWritingMode();
  for (size_t i = 0; i < child_span.size();) {
    LogicalLineItem& child = child_span[i];
    // OOFs lines should have been already handled.
    DCHECK(!child.out_of_flow_positioned_box);
    if (!child.CanCreateFragmentItem()) {
      ++i;
      continue;
    }

    if (child.children_count <= 1) {
      // Take the offset before moving |child|.
      const LogicalOffset child_offset = child.rect.offset;
      items_.emplace_back(child_offset, std::move(child), writing_mode);
      ++i;
      continue;
    }

    // Children of inline boxes are flattened and added to |items_|, with the
    // count of descendant items to preserve the tree structure.
    //
    // Add an empty item so that the start of the box can be set later.
    const uint32_t children_count = child.children_count;
    const size_t box_start_index = items_.size();
    const LogicalOffset child_offset = child.rect.offset;
    items_.emplace_back(child_offset, std::move(child), writing_mode);

    // Add all children, including their desendants, skipping this item.
    CHECK_GE(children_count, 1u);  // 0 will loop infinitely.
    AddItems(child_span.subspan(i + 1, children_count - 1));
    i += children_count;

    // All children are added. Compute how many items are actually added. The
    // number of items added may be different from |children_count|.
    const size_t item_count = items_.size() - box_start_index;
    FragmentItem& box_item = items_[box_start_index].item;
    DCHECK_EQ(box_item.DescendantsCount(), 1u);
    box_item.SetDescendantsCount(static_cast<uint32_t>(item_count));
  }
}

void FragmentItemsBuilder::AddListMarker(
    const PhysicalBoxFragment& marker_fragment,
    const LogicalOffset& offset) {
  DCHECK(!is_converted_to_physical_);

  // Resolved direction matters only for inline items, and outside list markers
  // are not inline.
  const TextDirection resolved_direction = TextDirection::kLtr;
  items_.emplace_back(offset, marker_fragment, resolved_direction);
}

void FragmentItemsBuilder::ConvertToPhysical(const PhysicalSize& outer_size) {
  if (is_converted_to_physical_) {
    return;
  }

  const WritingModeConverter converter(GetWritingDirection(), outer_size);
  // Children of lines have line-relative offsets. Use line-writing mode to
  // convert their logical offsets. Use `kLtr` because inline items are after
  // bidi-reoder, and that their offset is visual, not logical.
  WritingModeConverter line_converter(
      {ToLineWritingMode(GetWritingMode()), TextDirection::kLtr});

  for (size_t i = 0; i < items_.size(); ++i) {
    ItemWithOffset& item_with_offset = items_[i];
    FragmentItem* item = &item_with_offset.item;
    item->SetOffset(
        converter.ToPhysical(item_with_offset.offset, item->Size()));

    // Transform children of lines separately from children of the block,
    // because they may have different directions from the block. To do
    // this, their offsets are relative to their containing line box.
    if (item->Type() == FragmentItem::kLine) {
      uint32_t descendants_count = item->DescendantsCount();
      DCHECK(descendants_count);
      if (descendants_count) {
        const PhysicalRect line_box_bounds = item->RectInContainerFragment();
        line_converter.SetOuterSize(line_box_bounds.size);
        while (--descendants_count) {
          ++i;
          CHECK_NE(i, items_.size());
          ItemWithOffset& descendant_item_with_offset = items_[i];
          item = &descendant_item_with_offset.item;
          item->SetOffset(
              line_converter.ToPhysical(descendant_item_with_offset.offset,
                                        item->Size()) +
              line_box_bounds.offset);
        }
      }
    }
  }

  is_converted_to_physical_ = true;
}

void FragmentItemsBuilder::MoveChildrenInDirection(LayoutUnit offset,
                                                   bool is_block_direction) {
  DCHECK(!is_converted_to_physical_);
  for (size_t i = 0; i < items_.size(); ++i) {
    ItemWithOffset& item_with_offset = items_[i];
    const FragmentItem* item = &item_with_offset.item;
    if (item->Type() == FragmentItem::kLine) {
      if (is_block_direction) {
        item_with_offset.offset.block_offset += offset;
      } else {
        item_with_offset.offset.inline_offset += offset;
      }
      i += item->DescendantsCount() - 1;
      DCHECK_LE(i, items_.size());
      continue;
    }
    // Items of a box that is not in a line, such as an outside list marker.
    if (is_block_direction) {
      item_with_offset.offset.block_offset += offset;
    } else {
      item_with_offset.offset.inline_offset += offset;
    }
  }
}

const FragmentItems* FragmentItemsBuilder::ToFragmentItems(PhysicalSize& size) {
  ConvertToPhysical(size);
  if (node_ && node_.IsSvgText()) {
    size =
        SvgTextLayoutAlgorithm(node_, GetWritingMode()).Layout(*this, items_);
  }
  return bindings::MakeGarbageCollected<FragmentItems>(this);
}

}  // namespace mitto
