// Copyright 2021 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/layout/inline/inline_containing_block_utils.cc

#include "mitto/layout/inline_containing_block_utils.h"

#include <stddef.h>

#include <map>

#include "base/check.h"
#include "base/check_op.h"
#include "mitto/geometry/layout_unit.h"
#include "mitto/geometry/physical_offset.h"
#include "mitto/layout/block_break_token.h"
#include "mitto/layout/casting.h"
#include "mitto/layout/geometry/writing_mode_converter.h"
#include "mitto/layout/inline/fragment_item.h"
#include "mitto/layout/inline/fragment_items.h"
#include "mitto/layout/inline/fragment_items_builder.h"
#include "mitto/layout/inline/physical_line_box_fragment.h"
#include "mitto/layout/layout_box.h"
#include "mitto/layout/layout_inline.h"
#include "mitto/layout/physical_box_fragment.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/writing_direction_mode.h"
#include "v8/include/cppgc/macros.h"

namespace mitto {

namespace {

// The first and the last line that an inline box has fragments on, by their
// numbers, which start at 1.
struct LineBoxRange {
  int start = 0;
  int end = 0;
};

// Goes through the items of one or more fragments of a block in their order.
class GeometryGatherer {
  CPPGC_STACK_ALLOCATED();

 public:
  explicit GeometryGatherer(InlineContainingBlockMap& containers)
      : containers_(containers) {
    DCHECK(!containers_.empty());
  }

  // How many of the boxes have been found.
  size_t FoundCount() const { return line_boxes_.size(); }

  // `convert_rect` gives the place of an item in the block from that in its
  // fragment.
  template <typename ConvertRect>
  void Add(const FragmentItem& item, const ConvertRect& convert_rect) {
    // Track the current linebox.
    if (const PhysicalLineBoxFragment* const line = item.LineBoxFragment()) {
      ++line_box_;
      is_empty_line_box_ = line->IsEmptyLineBox();
      return;
    }

    // We only care about inlines which have generated a box fragment.
    const PhysicalBoxFragment* const box = item.BoxFragment();
    const auto* const key =
        box ? DynamicTo<LayoutInline>(box->GetLayoutObject()) : nullptr;
    if (!key) {
      return;
    }
    // See if we need the containing block information for this inline.
    const auto it = containers_.find(key);
    if (it == containers_.end()) {
      return;
    }

    InlineContainingBlockGeometry& geometry = it->second;
    LineBoxRange& range = line_boxes_[key];
    DCHECK_GT(line_box_, 0);
    const PhysicalRect fragment_rect =
        convert_rect(item.RectInContainerFragment());
    if (range.start == line_box_) {
      // Unite the start rect with the fragment's rect.
      geometry.start_fragment_union_rect.Unite(fragment_rect);
    } else if (!range.start) {
      // This is the first linebox we've encountered, initialize the containing
      // block geometry.
      range = {line_box_, line_box_};
      geometry.start_fragment_union_rect = fragment_rect;
      geometry.end_fragment_union_rect = fragment_rect;
    }

    if (range.end == line_box_) {
      // Unite the end rect with the fragment's rect.
      geometry.end_fragment_union_rect.Unite(fragment_rect);
    } else if (!is_empty_line_box_) {
      // We've found a new "end" linebox, update the containing block geometry.
      range.end = line_box_;
      geometry.end_fragment_union_rect = fragment_rect;
    }
  }

 private:
  InlineContainingBlockMap& containers_;
  CPPGC_PLUGIN_IGNORE("The layout tree holds the boxes.")
  std::map<const LayoutInline*, LineBoxRange> line_boxes_;
  int line_box_ = 0;
  bool is_empty_line_box_ = false;
};

}  // namespace

void ComputeInlineContainerGeometry(const FragmentItemsBuilder& items,
                                    InlineContainingBlockMap& containers) {
  GeometryGatherer gatherer(containers);
  for (const FragmentItemsBuilder::ItemWithOffset& item : items.Items()) {
    gatherer.Add(*item, [](const PhysicalRect& rect) { return rect; });
  }
  DCHECK_EQ(gatherer.FoundCount(), containers.size());
}

void ComputeInlineContainerGeometryForFragmentainer(
    const LayoutBox& box,
    const PhysicalSize& accumulated_containing_block_size,
    InlineContainingBlockMap& containers) {
  const WritingDirectionMode writing_direction =
      box.Style().GetWritingDirection();
  const WritingModeConverter containing_block_converter(
      writing_direction, accumulated_containing_block_size);

  // Used to keep track of the block contribution from previous fragments
  // so that the child offsets are relative to the top of the containing block,
  // as if all fragments are stacked.
  LayoutUnit current_block_offset;

  GeometryGatherer gatherer(containers);
  for (size_t index = 0; index < box.PhysicalFragmentCount(); ++index) {
    const PhysicalBoxFragment& fragment = *box.GetPhysicalFragment(index);
    const PhysicalOffset offset = containing_block_converter.ToPhysical(
        LogicalOffset(LayoutUnit(), current_block_offset),
        accumulated_containing_block_size);
    if (const FragmentItems* const items = fragment.Items()) {
      const WritingModeConverter fragment_converter(writing_direction,
                                                    fragment.Size());
      for (const FragmentItem& item : items->Items()) {
        gatherer.Add(item, [&](const PhysicalRect& rect) {
          // Convert the offset to be relative to the containing block such that
          // all containing block fragments are stacked.
          PhysicalRect stacked_rect = containing_block_converter.ToPhysical(
              fragment_converter.ToLogical(rect));
          stacked_rect.offset += offset;
          return stacked_rect;
        });
      }
    }
    if (const BlockBreakToken* const break_token = fragment.GetBreakToken()) {
      current_block_offset = break_token->ConsumedBlockSize();
    }
  }
}

}  // namespace mitto
