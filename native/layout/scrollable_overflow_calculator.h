// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// How far what is in a fragment goes beyond it, which says what a scroll
// container can scroll to.
//
// Upstream: third_party/blink/renderer/core/layout/scrollable_overflow_calculator.h
// Upstream: third_party/blink/renderer/core/layout/scrollable_overflow_calculator.cc

#ifndef MITTO_LAYOUT_SCROLLABLE_OVERFLOW_CALCULATOR_H_
#define MITTO_LAYOUT_SCROLLABLE_OVERFLOW_CALCULATOR_H_

#include <optional>

#include "base/containers/span.h"

#include "mitto/geometry/physical_offset.h"
#include "mitto/geometry/physical_size.h"
#include "mitto/layout/block_node.h"
#include "mitto/layout/geometry/box_strut.h"
#include "mitto/layout/geometry/physical_rect.h"
#include "v8/include/cppgc/macros.h"

namespace mitto {

class FragmentItem;
class LayoutObject;
class PhysicalBoxFragment;

// This class contains the logic for correctly determining the
// scrollable-overflow (also known as layout-overflow) for a fragment.
// https://drafts.csswg.org/css-overflow-3/#scrollable
class ScrollableOverflowCalculator {
  CPPGC_STACK_ALLOCATED();

 public:
  ScrollableOverflowCalculator(const BlockNode&,
                               bool is_css_box,
                               const PhysicalBoxStrut& borders,
                               const PhysicalBoxStrut& scrollbar,
                               const PhysicalBoxStrut& padding,
                               const PhysicalSize& size);

  // Applies the final adjustments given the bounds of any inflow children
  // (|inflow_bounds|), and returns the final scrollable-overflow.
  PhysicalRect Result(const std::optional<PhysicalRect>& inflow_bounds);

  // Adds scrollable-overflow from |child_fragment|, at |offset|.
  void AddChild(const PhysicalBoxFragment& child_fragment,
                const PhysicalOffset& offset);

  // Adds the border box of a table, whose collapsed borders may reach into it.
  void AddTableSelfRect();

  // Adds scrollable-overflow from the fragment items of the lines.
  void AddItems(const LayoutObject* layout_object,
                base::span<const FragmentItem> items);

 private:
  PhysicalRect AdjustOverflowForHanging(const PhysicalRect& line_rect,
                                        PhysicalRect overflow) const;
  PhysicalRect AdjustOverflowForScrollOrigin(
      const PhysicalRect& overflow) const;

  void AddOverflow(PhysicalRect child_overflow, bool child_is_fragmentainer);

  const BlockNode node_;
  const PhysicalSize size_;
  const bool is_scroll_container_;
  const bool is_view_;
  const bool is_horizontal_;
  const bool has_left_overflow_;
  const bool has_top_overflow_;
  const PhysicalBoxStrut padding_;

  PhysicalRect padding_rect_;
  PhysicalRect scrollable_overflow_;
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_SCROLLABLE_OVERFLOW_CALCULATOR_H_
