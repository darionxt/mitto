// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/layout/scrollable_overflow_calculator.h"

#include <algorithm>
#include <optional>

#include "base/check_op.h"
#include "mitto/geometry/layout_unit.h"
#include "mitto/layout/inline/fragment_item.h"
#include "mitto/layout/inline/physical_line_box_fragment.h"
#include "mitto/layout/layout_box.h"
#include "mitto/layout/layout_text_combine.h"
#include "mitto/layout/map_coordinates.h"
#include "mitto/layout/physical_box_fragment.h"
#include "ui/gfx/geometry/rect_f.h"
#include "ui/gfx/geometry/transform.h"

namespace mitto {

namespace {

// What `child_fragment` adds to the overflow of its container, `container`
// of `container_size`.
PhysicalRect ScrollableOverflowForPropagation(
    const PhysicalBoxFragment& child_fragment,
    const LayoutBox& container,
    const PhysicalSize& container_size) {
  // The cells of a collapsed column, and empty ones that `empty-cells` hides,
  // keep their size and add no overflow.
  if (child_fragment.IsHiddenDueToLayout()) {
    return {};
  }

  // If the fragment is anonymous, just return its scrollable-overflow.
  if (!child_fragment.IsCSSBox()) {
    return child_fragment.ScrollableOverflow();
  }

  PhysicalRect overflow({}, child_fragment.Size());
  if (!child_fragment.ShouldApplyLayoutContainment() &&
      !child_fragment.IsInlineBox()) {
    PhysicalRect child_overflow = child_fragment.ScrollableOverflow();
    const OverflowClipAxes clip_axes = child_fragment.GetOverflowClipAxes();
    if (child_fragment.ShouldApplyOverflowClipMargin()) {
      DCHECK_EQ(clip_axes, kOverflowClipBothAxis);
      PhysicalRect clip_rect = overflow;
      clip_rect.Expand(child_fragment.OverflowClipMarginOutsets());
      child_overflow.Intersect(clip_rect);
    } else {
      if (clip_axes & kOverflowClipX) {
        child_overflow.offset.left = LayoutUnit();
        child_overflow.size.width = child_fragment.Size().width;
      }
      if (clip_axes & kOverflowClipY) {
        child_overflow.offset.top = LayoutUnit();
        child_overflow.size.height = child_fragment.Size().height;
      }
    }
    overflow.UniteEvenIfEmpty(child_overflow);
  }

  // Apply any transforms to the overflow.
  if (std::optional<gfx::Transform> transform = GetTransformForChildFragment(
          child_fragment, container, container_size)) {
    overflow =
        PhysicalRect::EnclosingRect(transform->MapRect(gfx::RectF(overflow)));
  }
  return overflow;
}

}  // namespace

ScrollableOverflowCalculator::ScrollableOverflowCalculator(
    const BlockNode& node,
    bool is_css_box,
    const PhysicalBoxStrut& borders,
    const PhysicalBoxStrut& scrollbar,
    const PhysicalBoxStrut& padding,
    const PhysicalSize& size)
    : node_(node),
      size_(size),
      is_scroll_container_(is_css_box && node.IsScrollContainer()),
      is_view_(node.IsView()),
      is_horizontal_(IsHorizontalWritingMode(node.Style().GetWritingMode())),
      has_left_overflow_(is_css_box && node.HasLeftOverflow()),
      has_top_overflow_(is_css_box && node.HasTopOverflow()),
      padding_(padding),
      padding_rect_({}, size) {
  DCHECK(!node.IsReplaced());
  padding_rect_.Contract(borders + scrollbar);
  padding_rect_.size.ClampNegativeToZero();
  scrollable_overflow_ = padding_rect_;
}

PhysicalRect ScrollableOverflowCalculator::Result(
    const std::optional<PhysicalRect>& inflow_bounds) {
  if (!inflow_bounds || !is_scroll_container_)
    return scrollable_overflow_;

  PhysicalOffset start_offset = inflow_bounds->MinXMinYCorner() -
                                PhysicalOffset(padding_.left, padding_.top);
  PhysicalOffset end_offset = inflow_bounds->MaxXMaxYCorner() +
                              PhysicalOffset(padding_.right, padding_.bottom);

  PhysicalRect inflow_overflow = {
      start_offset, PhysicalSize(end_offset.left - start_offset.left,
                                 end_offset.top - start_offset.top)};
  inflow_overflow = AdjustOverflowForScrollOrigin(inflow_overflow);

  scrollable_overflow_.UniteEvenIfEmpty(inflow_overflow);
  return scrollable_overflow_;
}

void ScrollableOverflowCalculator::AddChild(
    const PhysicalBoxFragment& child_fragment,
    const PhysicalOffset& offset) {
  // What is fixed to the viewport does not scroll.
  if (is_view_ && child_fragment.IsFixedPositioned()) {
    return;
  }
  PhysicalRect child_overflow = ScrollableOverflowForPropagation(
      child_fragment, *node_.GetLayoutBox(), size_);
  child_overflow.offset += offset;
  AddOverflow(child_overflow, child_fragment.IsFragmentainerBox());
}

void ScrollableOverflowCalculator::AddTableSelfRect() {
  AddOverflow({PhysicalOffset(), size_}, /*child_is_fragmentainer=*/false);
}

void ScrollableOverflowCalculator::AddItems(
    const LayoutObject* layout_object,
    base::span<const FragmentItem> items) {
  bool has_hanging = false;
  PhysicalRect line_rect;

  // |LayoutTextCombine| doesn't not cause scrollable overflow because
  // combined text fits in 1em by using width variant font or scaling.
  if (IsA<LayoutTextCombine>(layout_object)) [[unlikely]] {
    return;
  }

  for (const FragmentItem& item : items) {
    if (item.IsHiddenDueToLayout()) {
      continue;
    }

    if (const auto* line_box = item.LineBoxFragment()) {
      has_hanging = line_box->HasHanging();
      line_rect = item.RectInContainerFragment();

      if (line_rect.IsEmpty()) {
        continue;
      }

      scrollable_overflow_.UniteEvenIfEmpty(line_rect);
      continue;
    }

    if (item.IsText()) {
      PhysicalRect child_overflow = item.RectInContainerFragment();
      if (has_hanging) [[unlikely]] {
        child_overflow = AdjustOverflowForHanging(line_rect, child_overflow);
      }
      AddOverflow(child_overflow, /*child_is_fragmentainer=*/false);
      continue;
    }

    if (const auto* child_box_fragment = item.BoxFragment()) {
      // Use the default box-fragment overflow logic.
      PhysicalRect child_overflow = ScrollableOverflowForPropagation(
          *child_box_fragment, *node_.GetLayoutBox(), size_);
      child_overflow.offset += item.OffsetInContainerFragment();

      // Only inline-boxes (not atomic-inlines) should be adjusted.
      if (child_box_fragment->IsInlineBox() && has_hanging) {
        child_overflow = AdjustOverflowForHanging(line_rect, child_overflow);
      }

      AddOverflow(child_overflow, /*child_is_fragmentainer=*/false);
      continue;
    }
  }
}

PhysicalRect ScrollableOverflowCalculator::AdjustOverflowForHanging(
    const PhysicalRect& line_rect,
    PhysicalRect overflow) const {
  if (is_horizontal_) {
    if (overflow.offset.left < line_rect.offset.left) {
      overflow.offset.left = line_rect.offset.left;
    }
    if (overflow.Right() > line_rect.Right()) {
      overflow.ShiftRightEdgeTo(line_rect.Right());
    }
  } else {
    if (overflow.offset.top < line_rect.offset.top) {
      overflow.offset.top = line_rect.offset.top;
    }
    if (overflow.Bottom() > line_rect.Bottom()) {
      overflow.ShiftBottomEdgeTo(line_rect.Bottom());
    }
  }
  return overflow;
}

void ScrollableOverflowCalculator::AddOverflow(PhysicalRect child_overflow,
                                               bool child_is_fragmentainer) {
  if (is_scroll_container_) {
    child_overflow = AdjustOverflowForScrollOrigin(child_overflow);
  }
  // A fragmentainer may result in an overflow, even if it is empty. For
  // example, an overflow as a result of a non-zero column gap.
  if (!child_overflow.IsEmpty() || child_is_fragmentainer) {
    scrollable_overflow_.UniteEvenIfEmpty(child_overflow);
  }
}

PhysicalRect ScrollableOverflowCalculator::AdjustOverflowForScrollOrigin(
    const PhysicalRect& overflow) const {
  LayoutUnit left_offset =
      has_left_overflow_
          ? std::min(padding_rect_.Right(), overflow.offset.left)
          : std::max(padding_rect_.offset.left, overflow.offset.left);

  LayoutUnit right_offset =
      !has_left_overflow_
          ? std::max(padding_rect_.offset.left, overflow.Right())
          : std::min(padding_rect_.Right(), overflow.Right());

  LayoutUnit top_offset =
      has_top_overflow_
          ? std::min(padding_rect_.Bottom(), overflow.offset.top)
          : std::max(padding_rect_.offset.top, overflow.offset.top);

  LayoutUnit bottom_offset =
      !has_top_overflow_ ? std::max(padding_rect_.offset.top, overflow.Bottom())
                         : std::min(padding_rect_.Bottom(), overflow.Bottom());

  return {PhysicalOffset(left_offset, top_offset),
          PhysicalSize(right_offset - left_offset, bottom_offset - top_offset)};
}

}  // namespace mitto
