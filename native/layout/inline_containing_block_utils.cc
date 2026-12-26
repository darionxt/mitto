// Copyright 2021 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/layout/inline/inline_containing_block_utils.cc

#include "mitto/layout/inline_containing_block_utils.h"

#include <map>

#include "base/check.h"
#include "base/check_op.h"
#include "mitto/layout/casting.h"
#include "mitto/layout/inline/fragment_item.h"
#include "mitto/layout/inline/fragment_items_builder.h"
#include "mitto/layout/inline/physical_line_box_fragment.h"
#include "mitto/layout/layout_inline.h"
#include "mitto/layout/physical_box_fragment.h"

namespace mitto {

namespace {

// The first and the last line that an inline box has fragments on, by their
// numbers, which start at 1.
struct LineBoxRange {
  int start = 0;
  int end = 0;
};

}  // namespace

void ComputeInlineContainerGeometry(const FragmentItemsBuilder& items,
                                    InlineContainingBlockMap& containers) {
  DCHECK(!containers.empty());
  std::map<const LayoutInline*, LineBoxRange> line_boxes;
  int line_box = 0;
  bool is_empty_line_box = false;
  for (const FragmentItemsBuilder::ItemWithOffset& item : items.Items()) {
    // Track the current linebox.
    if (const PhysicalLineBoxFragment* const line = item->LineBoxFragment()) {
      ++line_box;
      is_empty_line_box = line->IsEmptyLineBox();
      continue;
    }

    // We only care about inlines which have generated a box fragment.
    const PhysicalBoxFragment* const box = item->BoxFragment();
    const auto* const key =
        box ? DynamicTo<LayoutInline>(box->GetLayoutObject()) : nullptr;
    if (!key) {
      continue;
    }
    // See if we need the containing block information for this inline.
    const auto it = containers.find(key);
    if (it == containers.end()) {
      continue;
    }

    InlineContainingBlockGeometry& geometry = it->second;
    LineBoxRange& range = line_boxes[key];
    DCHECK_GT(line_box, 0);
    const PhysicalRect& fragment_rect = item->RectInContainerFragment();
    if (range.start == line_box) {
      // Unite the start rect with the fragment's rect.
      geometry.start_fragment_union_rect.Unite(fragment_rect);
    } else if (!range.start) {
      // This is the first linebox we've encountered, initialize the containing
      // block geometry.
      range = {line_box, line_box};
      geometry = {fragment_rect, fragment_rect};
    }

    if (range.end == line_box) {
      // Unite the end rect with the fragment's rect.
      geometry.end_fragment_union_rect.Unite(fragment_rect);
    } else if (!is_empty_line_box) {
      // We've found a new "end" linebox, update the containing block geometry.
      range.end = line_box;
      geometry.end_fragment_union_rect = fragment_rect;
    }
  }
  DCHECK_EQ(line_boxes.size(), containers.size());
}

}  // namespace mitto
