// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/layout/list/unpositioned_list_marker.h"

#include <algorithm>

#include "base/check.h"
#include "mitto/layout/block_node.h"
#include "mitto/layout/box_fragment_builder.h"
#include "mitto/layout/casting.h"
#include "mitto/layout/constraint_space.h"
#include "mitto/layout/exclusions/exclusion_space.h"
#include "mitto/layout/geometry/bfc_offset.h"
#include "mitto/layout/geometry/logical_offset.h"
#include "mitto/layout/geometry/logical_size.h"
#include "mitto/layout/inline/fragment_items_builder.h"
#include "mitto/layout/inline/physical_line_box_fragment.h"
#include "mitto/layout/layout_result.h"
#include "mitto/layout/list/layout_outside_list_marker.h"
#include "mitto/layout/list/list_marker.h"
#include "mitto/layout/logical_box_fragment.h"
#include "mitto/layout/physical_box_fragment.h"
#include "mitto/style/computed_style.h"

namespace mitto {

UnpositionedListMarker::UnpositionedListMarker(const BlockNode& node)
    : marker_(To<LayoutOutsideListMarker>(node.GetLayoutBox())) {}

// Compute the inline offset of the marker, relative to the list item.
// The marker is relative to the border box of the list item and has nothing
// to do with the content offset.
// Open issue at https://github.com/w3c/csswg-drafts/issues/2361
LayoutUnit UnpositionedListMarker::InlineOffset(
    LayoutUnit marker_inline_size) const {
  DCHECK(marker_);
  return list_marker::InlineOffsetOutside(
      marker_->Style(), list_marker::ListItemOf(*marker_).Style(),
      marker_inline_size);
}

const LayoutResult* UnpositionedListMarker::Layout(
    const ConstraintSpace& parent_space,
    const ComputedStyle& parent_style) const {
  DCHECK(marker_);
  // We need the first-line baseline from the list-marker, instead of the
  // typical atomic-inline baseline.
  return BlockNode(marker_).LayoutAtomicInline(parent_space, parent_style,
                                               parent_space.UseFirstLineStyle(),
                                               BaselineAlgorithmType::kDefault);
}

std::optional<LayoutUnit> UnpositionedListMarker::ContentAlignmentBaseline(
    const ConstraintSpace& space,
    const PhysicalFragment& content) const {
  // Compute the baseline of the child content.
  if (content.IsLineBox()) {
    const auto& line_box = To<PhysicalLineBoxFragment>(content);

    // If this child is an empty line-box, the list marker should be aligned
    // with the next non-empty line box produced. (This can occur with floats
    // producing empty line-boxes).
    if (line_box.IsEmptyLineBox() && line_box.GetBreakToken()) {
      return std::nullopt;
    }

    return line_box.Metrics().ascent;
  }

  // If this child content does not have any line boxes, the list marker
  // should be aligned to the first line box of next child.
  // https://github.com/w3c/csswg-drafts/issues/2417
  return LogicalBoxFragment(space.GetWritingDirection(),
                            To<PhysicalBoxFragment>(content))
      .FirstBaseline();
}

void UnpositionedListMarker::AddToBox(
    const ConstraintSpace& space,
    FontBaseline baseline_type,
    const BoxStrut& border_scrollbar_padding,
    const LayoutResult& marker_layout_result,
    LayoutUnit content_baseline,
    LayoutUnit* block_offset,
    BoxFragmentBuilder* container_builder) const {
  const auto& marker_physical_fragment =
      To<PhysicalBoxFragment>(marker_layout_result.GetPhysicalFragment());

  // Compute the inline offset of the marker.
  const LogicalBoxFragment marker_fragment(space.GetWritingDirection(),
                                           marker_physical_fragment);
  LogicalOffset marker_offset(InlineOffset(marker_fragment.InlineSize()),
                              *block_offset);

  // Adjust the block offset to align baselines of the marker and the content.
  const FontHeight marker_metrics = marker_fragment.BaselineMetrics(
      /*margins=*/LineBoxStrut(), baseline_type);
  const LayoutUnit baseline_adjust = content_baseline - marker_metrics.ascent;
  if (baseline_adjust >= 0) {
    marker_offset.block_offset += baseline_adjust;
  } else {
    // If the ascent of the marker is taller than the ascent of the content,
    // push the content down.
    *block_offset -= baseline_adjust;
  }
  marker_offset.inline_offset += ComputeIntrudedFloatOffset(
      space, *container_builder, border_scrollbar_padding,
      marker_offset.block_offset);

  if (FragmentItemsBuilder* items_builder = container_builder->ItemsBuilder()) {
    items_builder->AddListMarker(marker_physical_fragment, marker_offset);
    return;
  }
  container_builder->AddResult(marker_layout_result, marker_offset);
}

void UnpositionedListMarker::AddToBoxWithoutLineBoxes(
    const ConstraintSpace& space,
    const LayoutResult& marker_layout_result,
    BoxFragmentBuilder* container_builder,
    LayoutUnit* intrinsic_block_size) const {
  // When there are no line boxes, marker is top-aligned to the list item.
  // https://github.com/w3c/csswg-drafts/issues/2417
  const LogicalSize marker_size =
      ToLogicalSize(marker_layout_result.GetPhysicalFragment().Size(),
                    space.GetWritingMode());
  const LogicalOffset offset(InlineOffset(marker_size.inline_size),
                             LayoutUnit());
  container_builder->AddResult(marker_layout_result, offset);

  // Whether the list marker should affect the block size or not is not
  // well-defined, but 3 out of 4 impls do.
  // https://github.com/w3c/csswg-drafts/issues/2418
  //
  // The BFC block-offset has been resolved after layout marker. We'll always
  // include the marker into the block-size.
  if (container_builder->BfcBlockOffset()) {
    *intrinsic_block_size =
        std::max(marker_size.block_size, *intrinsic_block_size);
    container_builder->SetIntrinsicBlockSize(*intrinsic_block_size);
    container_builder->SetFragmentsTotalBlockSize(
        std::max(marker_size.block_size, container_builder->Size().block_size));
  }
}

// Find the opportunity for marker, and compare it to ListItem, then compute the
// diff as intruded offset.
LayoutUnit UnpositionedListMarker::ComputeIntrudedFloatOffset(
    const ConstraintSpace& space,
    const BoxFragmentBuilder& container_builder,
    const BoxStrut& border_scrollbar_padding,
    LayoutUnit marker_block_offset) const {
  // If the BFC block-offset isn't resolved, the intruded offset isn't
  // available either.
  if (!container_builder.BfcBlockOffset()) {
    return LayoutUnit();
  }
  // Because opportunity.rect is in the content area of LI, so origin_offset
  // should plus border_scrollbar_padding.inline_start, and available_size
  // should minus border_scrollbar_padding.
  const BfcOffset origin_offset = {
      container_builder.BfcLineOffset() + border_scrollbar_padding.inline_start,
      *container_builder.BfcBlockOffset() + marker_block_offset};
  const LayoutUnit available_size =
      container_builder.ChildAvailableSize().inline_size;
  const TextDirection direction = marker_->Style().Direction();
  const LayoutOpportunity opportunity =
      space.GetExclusionSpace().FindLayoutOpportunity(
          origin_offset, available_size, direction);
  if (direction == TextDirection::kLtr) {
    // If Ltr, compare the left side.
    if (opportunity.rect.LineStartOffset() > origin_offset.line_offset) {
      return opportunity.rect.LineStartOffset() - origin_offset.line_offset;
    }
  } else if (opportunity.rect.LineEndOffset() <
             origin_offset.line_offset + available_size) {
    // If Rtl, Compare the right side.
    return origin_offset.line_offset + available_size -
           opportunity.rect.LineEndOffset();
  }
  return LayoutUnit();
}

}  // namespace mitto
