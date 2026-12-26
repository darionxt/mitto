// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/layout/out_of_flow_layout_part.h

#ifndef MITTO_LAYOUT_OUT_OF_FLOW_LAYOUT_PART_H_
#define MITTO_LAYOUT_OUT_OF_FLOW_LAYOUT_PART_H_

#include <map>
#include <optional>

#include "mitto/dom/heap_value_vector.h"
#include "mitto/geometry/layout_unit.h"
#include "mitto/geometry/physical_size.h"
#include "mitto/layout/absolute_utils.h"
#include "mitto/layout/block_node.h"
#include "mitto/layout/box_fragment_builder.h"
#include "mitto/layout/constraint_space.h"
#include "mitto/layout/geometry/box_sides.h"
#include "mitto/layout/geometry/box_strut.h"
#include "mitto/layout/geometry/logical_offset.h"
#include "mitto/layout/geometry/logical_rect.h"
#include "mitto/layout/geometry/logical_size.h"
#include "mitto/layout/geometry/static_position.h"
#include "mitto/layout/inline_containing_block_utils.h"
#include "mitto/layout/oof_positioned_node.h"
#include "mitto/style/writing_direction_mode.h"
#include "v8/include/cppgc/macros.h"

namespace mitto {

class AnchorEvaluatorImpl;
class ComputedStyle;
class LayoutInline;
class LayoutResult;

// Lays out the absolutely positioned and fixed boxes that a box contains, once
// its own size is known, and passes the others on to the box around it.
// BoxFragmentBuilder::HandleOofsAndSpecialDescendants() runs it. See
// FragmentBuilder::AddOutOfFlowChildCandidate() for how they get here.
class OutOfFlowLayoutPart {
  CPPGC_STACK_ALLOCATED();

 public:
  static void Run(BoxFragmentBuilder* builder) {
    // If there are no OOFs inside, we can skip OOF layout, except if this is
    // the root. There may be top-layer nodes still to be added.
    if (!builder->HasOutOfFlowPositionedCandidates() && !builder->IsRoot()) {
      return;
    }
    OutOfFlowLayoutPart(builder).Run();
  }

  explicit OutOfFlowLayoutPart(BoxFragmentBuilder* container_builder);
  OutOfFlowLayoutPart(const OutOfFlowLayoutPart&) = delete;
  OutOfFlowLayoutPart& operator=(const OutOfFlowLayoutPart&) = delete;
  ~OutOfFlowLayoutPart();
  void Run();

 private:
  // What the insets and percentages of a box are of. An inline box that
  // contains positioned ones has one of its own, by its lines.
  struct ContainingBlockInfo {
    CPPGC_DISALLOW_NEW();

   public:
    // The writing direction of the container.
    WritingDirectionMode writing_direction = {WritingMode::kHorizontalTb,
                                              TextDirection::kLtr};
    // Size and offset of the container, in its border box.
    LogicalRect rect;
    // Size and offset of what the container can scroll to, if it scrolls, which
    // counts for a box with an anchor. See:
    // https://drafts.csswg.org/css-position-4/#scrollable-containing-block
    std::optional<LogicalRect> scroll_rect;
    // How far a fixed box with an anchor can come out of the viewport.
    std::optional<LogicalRect> scroll_limit_rect;
    // Used to determine the scroll direction for:
    // https://drafts.csswg.org/css-align-3/#auto-safety-position
    LogicalBoxSides scroll_direction = LogicalBoxSides(false);
  };

  // Information needed to lay out a positioned node.
  struct NodeInfo {
    CPPGC_STACK_ALLOCATED();

   public:
    BlockNode node;
    LogicalStaticPosition static_position;
    ContainingBlockInfo container_info;
  };

  // Stores the calculated offset for a positioned node, along with the
  // information that was used in calculating it that will be used, in addition
  // to the information in NodeInfo, to perform a final layout pass.
  struct OffsetInfo {
    CPPGC_STACK_ALLOCATED();

   public:
    // Absolutized inset property values. Not necessarily the insets of the box.
    BoxStrut insets_for_get_computed_style;
    // Offset to container's border box.
    LogicalOffset offset;
    // Holds the initial layout result if we needed to know the size in order
    // to calculate the offset. If it is set, the final layout is this one.
    const LayoutResult* initial_layout_result = nullptr;

    // The following fields are in the writing-direction of the candidate, and
    // are used for creating the constraint space for layout.
    LogicalSize container_content_size;
    LayoutUnit imcb_block_size;
    AutoSizeBehavior block_auto_size_behavior = AutoSizeBehavior::kFitContent;

    LogicalOofDimensions node_dimensions;

    // What position-try-order compares, for a box that has fallbacks.
    std::optional<PhysicalSize> imcb_size_for_try_order;

    bool inline_size_depends_on_min_max_sizes = false;
  };

  const ContainingBlockInfo& GetContainingBlockInfo(
      const LogicalOofPositionedNode& candidate) const;
  // Finds that of each inline box that contains some of `candidates`.
  void ComputeInlineContainingBlocks(
      const HeapValueVector<LogicalOofPositionedNode>& candidates);
  // AddInlineContainingBlockInfo(), for one inline box in a block of
  // `container_size`.
  ContainingBlockInfo InlineContainingBlockInfo(
      const ComputedStyle& inline_style,
      const InlineContainingBlockGeometry& geometry,
      const PhysicalSize& container_size) const;

  const BlockNode Node() const { return container_builder_.Node(); }
  const ConstraintSpace& GetConstraintSpace() const {
    return container_builder_.GetConstraintSpace();
  }

  void LayoutCandidates(
      const HeapValueVector<LogicalOofPositionedNode>& candidates);

  const LayoutResult* LayoutOOFNode(const NodeInfo& node_info,
                                    OffsetInfo& offset_info);

  // The size and the place of a box, with the fallback that it takes.
  OffsetInfo CalculateOffset(const NodeInfo& node_info);
  // The same with `candidate_style`, which the box has. With
  // `try_fit_available_space` it gives none where the box does not fit.
  std::optional<OffsetInfo> TryCalculateOffset(
      const NodeInfo& node_info,
      const ComputedStyle& style,
      const AnchorEvaluatorImpl& anchor_evaluator,
      bool try_fit_available_space);

  const LayoutResult* Layout(const NodeInfo& node_info,
                             const OffsetInfo& offset_info);

  bool IsContainingBlockForCandidate(
      const LogicalOofPositionedNode& candidate) const;

  const LayoutResult* GenerateFragment(const NodeInfo& node_info,
                                       const OffsetInfo& offset_info);

  // Keeps the static position of a child of the container on the box, which
  // simplified layout starts from.
  void SaveStaticPosition(const LogicalOofPositionedNode& candidate) const;

  BoxFragmentBuilder& container_builder_;
  ContainingBlockInfo default_containing_block_;
  // That of fixed boxes at the viewport, which scrolling does not reach.
  std::optional<ContainingBlockInfo> viewport_containing_block_;
  // Those of the inline boxes among the lines of the container, which keep
  // them.
  std::map<const LayoutInline*, ContainingBlockInfo> inline_containing_blocks_;
  const bool is_absolute_container_;
  const bool is_fixed_container_;
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_OUT_OF_FLOW_LAYOUT_PART_H_
