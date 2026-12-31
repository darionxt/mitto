// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/layout/out_of_flow_layout_part.h

#ifndef MITTO_LAYOUT_OUT_OF_FLOW_LAYOUT_PART_H_
#define MITTO_LAYOUT_OUT_OF_FLOW_LAYOUT_PART_H_

#include <stddef.h>

#include <map>
#include <optional>

#include "base/check.h"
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
#include "mitto/layout/non_overflowing_scroll_range.h"
#include "mitto/layout/oof_node_for_fragmentation.h"
#include "mitto/layout/oof_positioned_node.h"
#include "mitto/style/writing_direction_mode.h"
#include "v8/include/cppgc/macros.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

class AnchorEvaluatorImpl;
class BlockBreakToken;
class ComputedStyle;
class LayoutBox;
class LayoutObject;
class LayoutResult;
class PhysicalBoxFragment;
class SimplifiedOofLayoutAlgorithm;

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
    if (!builder->HasOutOfFlowPositionedCandidates() &&
        !builder->HasOutOfFlowFragmentainerDescendants() &&
        !builder->HasMulticolsWithPendingOOFs() && !builder->IsRoot()) {
      return;
    }
    OutOfFlowLayoutPart(builder).Run();
  }

  explicit OutOfFlowLayoutPart(BoxFragmentBuilder* container_builder);
  OutOfFlowLayoutPart(const OutOfFlowLayoutPart&) = delete;
  OutOfFlowLayoutPart& operator=(const OutOfFlowLayoutPart&) = delete;
  ~OutOfFlowLayoutPart();
  void Run();

  // What the positioned boxes in the columns of one line mean for how tall the
  // columns are to be. It is found out before the columns are final, so that
  // nothing is added to the builder.
  struct ColumnBalancingInfo {
    CPPGC_STACK_ALLOCATED();

   public:
    ColumnBalancingInfo();
    ColumnBalancingInfo(const ColumnBalancingInfo&) = delete;
    ColumnBalancingInfo& operator=(const ColumnBalancingInfo&) = delete;
    ~ColumnBalancingInfo();

    HeapValueVector<LogicalOofNodeForFragmentation> fragmentainer_descendants;

    // The smallest space shortage found while laying out the members of
    // |fragmentainer_descendants| within the set of existing
    // |FragmentationContextChildren|.
    LayoutUnit minimal_space_shortage = kIndefiniteSize;

    // The number of new columns needed to hold the
    // |fragmentainer_descendants| within the existing set of columns.
    int num_new_columns = 0;

    // True if there is any violating breaks found when performing layout on the
    // |fragmentainer_descendants|. Since break avoidance rules don't apply to
    // OOFs, this can only happen when a monolithic OOF has to overflow.
    bool has_violating_break = false;
  };

  // For a multicol container that is balancing the columns of one line.
  // `columns` are those of the line, which the builder does not have yet.
  void SetColumnBalancingInfo(ColumnBalancingInfo* column_balancing_info,
                              FragmentBuilder::ChildrenVector* columns) {
    DCHECK(column_balancing_info);
    DCHECK(columns);
    column_balancing_info_ = column_balancing_info;
    child_fragment_storage_ = columns;
  }

  // Lays out the positioned boxes in the columns of a multicol container, as
  // Run() does too. The container calls it itself before a spanner, and to
  // balance its columns.
  void HandleFragmentation();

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
    // The relative positioned offset to be applied after fragmentation is
    // completed.
    LogicalOffset relative_offset;
    bool is_hidden_due_to_layout = false;
  };

  // If we are in a nested fragmentation context, this is what is kept for each
  // child of an inner multicol container.
  struct MulticolChildInfo {
    CPPGC_DISALLOW_NEW();

   public:
    void Trace(cppgc::Visitor* visitor) const {
      visitor->Trace(parent_break_token);
    }

    // The break token of the multicol container fragment that has the child, if
    // the child is the column that the fragment ends with.
    cppgc::Member<const BlockBreakToken> parent_break_token;
  };

  // Information needed to lay out a positioned node.
  struct NodeInfo {
    CPPGC_DISALLOW_NEW();

   public:
    NodeInfo();
    NodeInfo(const NodeInfo&);
    NodeInfo& operator=(const NodeInfo&);
    ~NodeInfo();

    BlockNode Node() const { return BlockNode(box.Get()); }
    void Trace(cppgc::Visitor* visitor) const;

    cppgc::Member<LayoutBox> box;
    LogicalStaticPosition static_position;
    ContainingBlockInfo container_info;

    // These are for a node that is laid out in columns only.
    OofContainingBlock<LogicalOffset> containing_block;
    OofContainingBlock<LogicalOffset> fixedpos_containing_block;
    OofInlineContainer<LogicalOffset> fixedpos_inline_container;
    // Where to go on, if the node has a fragment in a column before.
    cppgc::Member<const BlockBreakToken> break_token;
    bool requires_content_before_breaking = false;
  };

  // Stores the calculated offset for a positioned node, along with the
  // information that was used in calculating it that will be used, in addition
  // to the information in NodeInfo, to perform a final layout pass.
  struct OffsetInfo {
    CPPGC_DISALLOW_NEW();

   public:
    OffsetInfo();
    OffsetInfo(const OffsetInfo&);
    OffsetInfo& operator=(const OffsetInfo&);
    ~OffsetInfo();

    void Trace(cppgc::Visitor* visitor) const {
      visitor->Trace(initial_layout_result);
      visitor->Trace(non_overflowing_scroll_ranges);
    }

    // Absolutized inset property values. Not necessarily the insets of the box.
    BoxStrut insets_for_get_computed_style;
    // Offset to container's border box.
    LogicalOffset offset;
    // Holds the initial layout result if we needed to know the size in order
    // to calculate the offset. If it is set, the final layout is this one,
    // unless the box has to be broken.
    cppgc::Member<const LayoutResult> initial_layout_result;

    // The following fields are in the writing-direction of the candidate, and
    // are used for creating the constraint space for layout.
    LogicalSize container_content_size;
    LayoutUnit imcb_block_size;
    AutoSizeBehavior block_auto_size_behavior = AutoSizeBehavior::kFitContent;

    LogicalOofDimensions node_dimensions;

    // The offset from the block-start of the fragmentation context root, as if
    // all columns were stacked. |offset| gets relative to the column that the
    // node starts in.
    LogicalOffset original_offset;

    // What position-try-order compares, for a box that has fallbacks.
    std::optional<PhysicalSize> imcb_size_for_try_order;

    bool inline_size_depends_on_min_max_sizes = false;

    // Whether the box goes along with its default anchor's scrollers along the
    // axis: an inset or `anchor-center` places it by that anchor there, or by
    // one in the same scroll container.
    bool needs_scroll_adjustment_in_x = false;
    bool needs_scroll_adjustment_in_y = false;
    // That of the fallback that was chosen, or those of all that were tried if
    // none fits.
    HeapValueVector<NonOverflowingScrollRange> non_overflowing_scroll_ranges;
  };

  struct NodeToLayout {
    CPPGC_DISALLOW_NEW();

   public:
    NodeToLayout();
    NodeToLayout(const NodeInfo& node_info, const OffsetInfo& offset_info);
    NodeToLayout(const NodeToLayout&);
    NodeToLayout& operator=(const NodeToLayout&);
    ~NodeToLayout();

    void Trace(cppgc::Visitor* visitor) const {
      visitor->Trace(node_info);
      visitor->Trace(offset_info);
    }

    NodeInfo node_info;
    OffsetInfo offset_info;
  };

  // The block that has the lines of some inline boxes that contain positioned
  // ones.
  struct InlineContainerBlock {
    CPPGC_STACK_ALLOCATED();

   public:
    WritingDirectionMode writing_direction;
    PhysicalSize size;
    bool is_hidden_due_to_layout = false;

    // These are for a block in columns only: its relative offset to the
    // fragmentation context root, and its offset without that.
    LogicalOffset relative_offset;
    LogicalOffset offset;
    bool is_in_columns = false;
  };

  const ContainingBlockInfo& GetContainingBlockInfo(
      const LogicalOofPositionedNode& candidate);
  // Finds that of each inline box that contains some of `candidates`.
  void ComputeInlineContainingBlocks(
      const HeapValueVector<LogicalOofPositionedNode>& candidates);
  // The same for boxes in columns, whose containing blocks are laid out.
  void ComputeInlineContainingBlocksForFragmentainer(
      const HeapValueVector<LogicalOofNodeForFragmentation>& descendants);
  void AddInlineContainingBlockInfo(
      const InlineContainingBlockMap& inline_container_fragments,
      const InlineContainerBlock& block);

  const BlockNode Node() const { return container_builder_.Node(); }
  const ConstraintSpace& GetConstraintSpace() const {
    return container_builder_.GetConstraintSpace();
  }

  void LayoutCandidates(
      const HeapValueVector<LogicalOofPositionedNode>& candidates);

  void HandleMulticolsWithPendingOOFs();
  // Lays out what an inner multicol container has. This one is the outermost.
  void LayoutOOFsInMulticol(
      const MulticolWithPendingOofs<LogicalOffset>& multicol_info);

  // Layout the OOF nodes that are descendants of a fragmentation context root.
  // |multicol_children| holds the children of an inner multicol if we are
  // laying out OOF elements inside a nested fragmentation context.
  void LayoutFragmentainerDescendants(
      HeapValueVector<LogicalOofNodeForFragmentation> descendants,
      LogicalOffset fragmentainer_progression,
      bool outer_context_has_fixedpos_container = false,
      const HeapValueVector<MulticolChildInfo>* multicol_children = nullptr);
  // Those of `descendants` from `next` on, up to one that later ones may refer
  // to. Returns where to go on.
  size_t LayoutNextFragmentainerDescendants(
      const HeapValueVector<LogicalOofNodeForFragmentation>& descendants,
      size_t next,
      LogicalOffset fragmentainer_progression);

  AnchorEvaluatorImpl CreateAnchorEvaluator(
      const NodeInfo& node_info,
      bool is_inside_fragmentation_context) const;

  NodeInfo SetupNodeInfo(const LogicalOofPositionedNode& oof_node);

  // If |fragmentainer_constraint_space| is given, it is that of a column, which
  // the box is broken in.
  const LayoutResult* LayoutOOFNode(
      NodeToLayout& oof_node_to_layout,
      const ConstraintSpace* fragmentainer_constraint_space = nullptr,
      bool is_last_fragmentainer_so_far = false);

  // The size and the place of a box, with the fallback that it takes.
  OffsetInfo CalculateOffset(const NodeInfo& node_info,
                             bool is_inside_fragmentation_context);
  OffsetInfo CalculateOffset(const NodeInfo& node_info,
                             bool is_inside_fragmentation_context,
                             AnchorEvaluatorImpl& anchor_evaluator);
  // The same with `candidate_style`, which the box has. With `out_range` it
  // gives none where the box does not fit, and puts the range there either way.
  std::optional<OffsetInfo> TryCalculateOffset(
      const NodeInfo& node_info,
      const ComputedStyle& style,
      const AnchorEvaluatorImpl& anchor_evaluator,
      NonOverflowingScrollRange* out_range = nullptr);

  const LayoutResult* Layout(
      const NodeToLayout& oof_node_to_layout,
      const ConstraintSpace* fragmentainer_constraint_space,
      bool is_last_fragmentainer_so_far);

  bool IsContainingBlockForCandidate(
      const LogicalOofPositionedNode& candidate) const;

  const LayoutResult* GenerateFragment(
      const NodeToLayout& oof_node_to_layout,
      const ConstraintSpace* fragmentainer_constraint_space,
      bool is_last_fragmentainer_so_far);

  // Performs layout on the OOFs stored in |pending_descendants| and
  // |fragmented_descendants|, adding them as children in the fragmentainer
  // found at the provided |index|. If a fragmentainer does not already exist at
  // the given |index|, one will be created. The OOFs stored in
  // |fragmented_descendants| are those that are continuing layout from a
  // previous fragmentainer. |fragmented_descendants| will be updated to contain
  // those that broke in this one, if any.
  void LayoutOOFsInFragmentainer(
      HeapValueVector<NodeToLayout>& pending_descendants,
      size_t index,
      LogicalOffset fragmentainer_progression,
      bool has_oofs_in_later_fragmentainer,
      HeapValueVector<NodeToLayout>* fragmented_descendants);
  void AddOOFToFragmentainer(
      NodeToLayout& descendant,
      const ConstraintSpace& fragmentainer_space,
      LogicalOffset fragmentainer_offset,
      size_t index,
      bool is_last_fragmentainer_so_far,
      SimplifiedOofLayoutAlgorithm* algorithm,
      HeapValueVector<NodeToLayout>* fragmented_descendants);
  ConstraintSpace GetFragmentainerConstraintSpace(size_t index) const;
  // Compute in which fragmentainer the OOF element will start its layout and
  // position the offset relative to that fragmentainer.
  size_t ComputeStartFragmentIndexAndRelativeOffset(
      LayoutUnit block_estimate,
      LogicalOffset* offset) const;

  // The columns, and what is between them, such as spanners.
  const FragmentBuilder::ChildrenVector& FragmentationContextChildren() const {
    DCHECK(container_builder_.IsBlockFragmentationContextRoot());
    return child_fragment_storage_ ? *child_fragment_storage_
                                   : container_builder_.Children();
  }
  size_t ChildCount() const { return FragmentationContextChildren().size(); }
  const PhysicalBoxFragment& GetChildFragment(size_t index) const;
  // Append a fragmentainer to the list of children in the builder or in the
  // columns to balance.
  void AddFragmentainer(const PhysicalBoxFragment& fragmentainer,
                        LogicalOffset fragmentainer_offset);
  const BlockBreakToken* PreviousFragmentainerBreakToken(size_t index) const;

  // Keeps the static position of a child of the container on the box, which
  // simplified layout starts from.
  void SaveStaticPosition(const LogicalOofPositionedNode& candidate) const;

  BoxFragmentBuilder& container_builder_;
  ContainingBlockInfo default_containing_block_;
  // That of fixed boxes at the viewport, which scrolling does not reach.
  std::optional<ContainingBlockInfo> viewport_containing_block_;
  // Those of the inline boxes among the lines of the container, and of all
  // boxes in the columns of it that contain positioned ones.
  CPPGC_PLUGIN_IGNORE("The layout tree holds the boxes.")
  std::map<const LayoutObject*, ContainingBlockInfo> containing_blocks_map_;
  // Those whose containing block goes on after a spanner.
  HeapValueVector<LogicalOofNodeForFragmentation> delayed_descendants_;
  // Holds the children of an inner multicol if we are laying out OOF elements
  // inside a nested fragmentation context.
  const HeapValueVector<MulticolChildInfo>* multicol_children_ = nullptr;
  // If set, we are currently attempting to balance the columns of a multicol.
  // In which case, we need to know how much any OOF fragmentainer descendants
  // will affect column balancing, if any, without actually adding the OOFs to
  // the associated columns.
  ColumnBalancingInfo* column_balancing_info_ = nullptr;
  FragmentBuilder::ChildrenVector* child_fragment_storage_ = nullptr;
  // The consumed block size of previous fragmentainers. This is accumulated and
  // used as we add OOF elements to fragmentainers.
  LayoutUnit fragmentainer_consumed_block_size_;
  const bool is_absolute_container_;
  const bool is_fixed_container_;
  // If set, the positioned boxes are for an outer fragmentation context root,
  // which has the columns that this box is in.
  const bool should_add_outer_fragmentainer_children_;
  // If a fixedpos containing block was found in the outer fragmentation
  // context.
  bool outer_context_has_fixedpos_container_ = false;
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_OUT_OF_FLOW_LAYOUT_PART_H_
