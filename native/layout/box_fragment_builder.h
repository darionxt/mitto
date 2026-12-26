// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Builds the fragment of a box.
//
// Upstream: third_party/blink/renderer/core/layout/box_fragment_builder.h
// Upstream: third_party/blink/renderer/core/layout/box_fragment_builder.cc
// Upstream: third_party/blink/renderer/core/layout/out_of_flow_layout_part.cc

#ifndef MITTO_LAYOUT_BOX_FRAGMENT_BUILDER_H_
#define MITTO_LAYOUT_BOX_FRAGMENT_BUILDER_H_

#include <optional>
#include <utility>

#include "base/check_op.h"
#include "base/dcheck_is_on.h"
#include "mitto/dom/heap_value_vector.h"
#include "mitto/layout/block_break_token.h"
#include "mitto/layout/block_node.h"
#include "mitto/layout/casting.h"
#include "mitto/layout/fragment_builder.h"
#include "mitto/layout/geometry/box_sides.h"
#include "mitto/layout/geometry/box_strut.h"
#include "mitto/layout/geometry/fragment_geometry.h"
#include "mitto/layout/geometry/logical_rect.h"
#include "mitto/layout/physical_box_fragment.h"

namespace mitto {

class FragmentItemsBuilder;
class GridLayoutData;
class TableFragmentData;

class BoxFragmentBuilder final : public FragmentBuilder {
  CPPGC_STACK_ALLOCATED();

 public:
  BoxFragmentBuilder(LayoutInputNode node,
                     const ComputedStyle* style,
                     const ConstraintSpace& space,
                     WritingDirectionMode writing_direction,
                     const BlockBreakToken* previous_break_token);

  // Build a fragment for a box that has no node, as a non-atomic inline has
  // none.
  BoxFragmentBuilder(LayoutObject* layout_object,
                     const ComputedStyle* style,
                     const ConstraintSpace& space,
                     WritingDirectionMode writing_direction);

  ~BoxFragmentBuilder();

  // Sets the size, the borders, the padding and the scrollbars the box starts
  // with. The block-size may be indefinite.
  void SetInitialFragmentGeometry(
      const FragmentGeometry& initial_fragment_geometry);

  const FragmentGeometry& InitialFragmentGeometry() const {
    DCHECK(initial_fragment_geometry_);
    return *initial_fragment_geometry_;
  }

  const BlockBreakToken* PreviousBreakToken() const {
    return To<BlockBreakToken>(previous_break_token_);
  }

  // A box that is broken has a block-size of its own in each of its fragments,
  // so the methods of the base class do not say which of them is meant.
  LayoutUnit BlockSize() const = delete;
  void SetBlockSize(LayoutUnit block_size) = delete;

  // Set the total border-box block-size of all the fragments to be generated
  // from this node. If we're not participating in a block fragmentation
  // context, this is the block-size of the one fragment.
  void SetFragmentsTotalBlockSize(LayoutUnit block_size) {
    size_.block_size = block_size;
  }
  LayoutUnit FragmentsTotalBlockSize() const {
    DCHECK(HasBlockSize());
    return size_.block_size;
  }

  // Set the final block-size of this fragment.
  void SetFragmentBlockSize(LayoutUnit block_size) {
    size_.block_size = block_size;
  }
  LayoutUnit FragmentBlockSize() const {
    DCHECK(HasBlockSize());
    return size_.block_size;
  }

  LayoutUnit FragmentInlineSize() const {
    DCHECK_NE(size_.inline_size, kIndefiniteSize);
    return size_.inline_size;
  }

  void SetIntrinsicBlockSize(LayoutUnit intrinsic_block_size) {
    intrinsic_block_size_ = intrinsic_block_size;
  }
  LayoutUnit IntrinsicBlockSize() const { return intrinsic_block_size_; }

  const BoxStrut& Borders() const { return InitialFragmentGeometry().border; }
  const BoxStrut& Scrollbar() const {
    return InitialFragmentGeometry().scrollbar;
  }
  const BoxStrut& Padding() const { return InitialFragmentGeometry().padding; }
  const LogicalSize& InitialBorderBoxSize() const {
    return InitialFragmentGeometry().border_box_size;
  }

  // The same, without the sides that this fragment does not have, as another
  // one of the same box has them.
  BoxStrut ApplicableBorders() const {
    return ExcludedSidesTruncated(Borders());
  }
  BoxStrut ApplicableScrollbar() const {
    return ExcludedSidesTruncated(Scrollbar());
  }
  BoxStrut ApplicablePadding() const {
    return ExcludedSidesTruncated(Padding());
  }

  const BoxStrut& BorderPadding() const {
    DCHECK(initial_fragment_geometry_);
    return border_padding_;
  }

  // Return block-start/end border+scrollbar+padding that the fragment has
  // itself, which a later fragment of a broken box does not have at its
  // block-start.
  const BoxStrut& BorderScrollbarPadding() const {
    DCHECK(initial_fragment_geometry_);
    return border_scrollbar_padding_;
  }

  // Return the original block-start border/scrollbar/padding that was set by
  // SetInitialFragmentGeometry().
  LayoutUnit OriginalBorderScrollbarPaddingBlockStart() const {
    return original_border_scrollbar_padding_block_start_;
  }

  void ClearBorderScrollbarPaddingBlockStart() {
    border_scrollbar_padding_.block_start = LayoutUnit();
  }
  void ClearBorderScrollbarPaddingBlockEnd() {
    border_scrollbar_padding_.block_end = LayoutUnit();
  }

  const LogicalSize& ChildAvailableSize() const {
    DCHECK(initial_fragment_geometry_);
    return child_available_size_;
  }

  BlockNode Node() const { return To<BlockNode>(node_); }

  // Add a layout result and propagate info from it. This involves appending the
  // fragment and its relative offset to the builder, but also keeping track of
  // out-of-flow positioned descendants.
  //
  // `margins` are what the child's margins came to, if the caller worked them
  // out. `relative_offset` is the one of `position: relative`, which is worked
  // out here if it is not given.
  void AddResult(const LayoutResult& child_layout_result,
                 LogicalOffset offset,
                 std::optional<const BoxStrut> margins = std::nullopt,
                 std::optional<LogicalOffset> relative_offset = std::nullopt,
                 const LayoutInline* inline_container = nullptr);

  // Add a child fragment and propagate info from it. Called by AddResult().
  // Other callers should call AddResult() instead of this when possible, since
  // there is information in the layout result that might need to be propagated.
  void AddChild(const PhysicalFragment& child,
                LogicalOffset child_offset,
                const MarginStrut* margin_strut = nullptr,
                bool is_self_collapsing = false,
                std::optional<LogicalOffset> relative_offset = std::nullopt,
                const LayoutInline* inline_container = nullptr);

  // Where layout stopped in the box, for the break token that the fragment
  // gets if a fragmentainer ended inside it.
  void AddBreakToken(const BreakToken* token) {
    child_break_tokens_.push_back(token);
  }
  void SetIsFirstForNode(bool is_first) { is_first_for_node_ = is_first; }
  void SetHasSeenAllChildren() { has_seen_all_children_ = true; }
  bool HasSeenAllChildren() const { return has_seen_all_children_; }
  void SetIsAtBlockEnd() { is_at_block_end_ = true; }
  bool IsAtBlockEnd() const { return is_at_block_end_; }
  void SetConsumedBlockSize(LayoutUnit size) { consumed_block_size_ = size; }
  void SetSequenceNumber(unsigned sequence_number) {
    sequence_number_ = sequence_number;
  }

  // See |PhysicalBoxFragment::InflowBounds|.
  void SetInflowBounds(const LogicalRect& inflow_bounds) {
    DCHECK_NE(box_type_, PhysicalFragment::BoxType::kInlineBox);
    DCHECK(node_.IsScrollContainer());
#if DCHECK_IS_ON()
    is_inflow_bounds_explicitly_set_ = true;
#endif
    inflow_bounds_ = inflow_bounds;
  }
  const std::optional<LogicalRect>& InflowBounds() const {
    return inflow_bounds_;
  }

  void SetIsTablePart() { is_table_part_ = true; }

  // The builder of the fragment items of the lines, while the lines of an
  // inline formatting context are laid out. The fragment takes the items.
  FragmentItemsBuilder* ItemsBuilder() const { return items_builder_; }
  void SetItemsBuilder(FragmentItemsBuilder* builder) {
    items_builder_ = builder;
  }

  void SetIsInlineFormattingContext(bool is_inline_formatting_context) {
    is_inline_formatting_context_ = is_inline_formatting_context;
  }

  // The |LineLogicalBoxSides| are for an inline box, whose sides are those of
  // the line.
  void SetSidesToInclude(LineLogicalBoxSides sides_to_include) {
    sides_to_include_ = sides_to_include;
  }
  void SetSidesToInclude(LogicalBoxSides sides_to_include) {
    sides_to_include_ = LineLogicalBoxSides(sides_to_include, Direction());
  }

  // Either this function or SetLastBaseline must be called for a box that has
  // a baseline to align its container's other children with.
  void SetFirstBaseline(LayoutUnit baseline) { first_baseline_ = baseline; }
  const std::optional<LayoutUnit>& FirstBaseline() const {
    return first_baseline_;
  }

  void SetLastBaseline(LayoutUnit baseline) { last_baseline_ = baseline; }
  const std::optional<LayoutUnit>& LastBaseline() const {
    return last_baseline_;
  }

  // Sets both the first and last baseline to the same value.
  void SetBaselines(LayoutUnit baseline) {
    first_baseline_ = baseline;
    last_baseline_ = baseline;
  }
  void ClearBaselines() {
    first_baseline_ = std::nullopt;
    last_baseline_ = std::nullopt;
  }

  // Lets the parent use the last baseline in place of the first one if this is
  // an inline-block.
  void SetUseLastBaselineForInlineBaseline() {
    use_last_baseline_for_inline_baseline_ = true;
  }

  void SetGridLayoutData(const GridLayoutData* grid_layout_data) {
    grid_layout_data_ = grid_layout_data;
  }
  const GridLayoutData* GetGridLayoutData() const { return grid_layout_data_; }

  // Where the grid and the columns of a table are.
  void SetTableFragmentData(const TableFragmentData* table_fragment_data) {
    table_fragment_data_ = table_fragment_data;
  }

  // The children's nodes in the order that reading-flow gives them, for a
  // flex or grid container that has one.
  void SetReadingFlowNodes(
      HeapValueVector<cppgc::Member<mitto::Node>>&& nodes) {
    reading_flow_nodes_ = std::move(nodes);
  }

  // Moves all the children by `offset` in the block or inline direction, with
  // everything else that has a place in the box. To be called once all the
  // children are there, and before the positioned ones are.
  void MoveChildrenInDirection(LayoutUnit offset, bool is_block_direction);

  // Says that the size is final, and lays out the positioned boxes that go by
  // it. Every algorithm calls this once it has set the size, before
  // ToBoxFragment().
  void HandleOofsAndSpecialDescendants();

  // Creates the fragment. Can only be called once.
  const LayoutResult* ToBoxFragment() {
    DCHECK_NE(GetBoxType(), PhysicalFragment::kInlineBox);
    return ToBoxFragment(GetWritingMode());
  }
  const LayoutResult* ToInlineBoxFragment();

 private:
  BoxStrut ExcludedSidesTruncated(const BoxStrut& strut) const;

  // Grows |inflow_bounds_| by an inflow child of a scroll container.
  void UniteInflowBounds(const PhysicalFragment& child,
                         LogicalOffset child_offset,
                         const MarginStrut* margin_strut,
                         bool is_self_collapsing);

  const LayoutResult* ToBoxFragment(WritingMode block_or_line_writing_mode);

  const FragmentGeometry* initial_fragment_geometry_ = nullptr;
  FragmentItemsBuilder* items_builder_ = nullptr;
  BoxStrut border_padding_;
  BoxStrut border_scrollbar_padding_;
  LayoutUnit original_border_scrollbar_padding_block_start_;
  LogicalSize child_available_size_;

  LayoutUnit intrinsic_block_size_;
  std::optional<LogicalRect> inflow_bounds_;

  std::optional<LayoutUnit> first_baseline_;
  std::optional<LayoutUnit> last_baseline_;
  LineLogicalBoxSides sides_to_include_;
  HeapValueVector<cppgc::Member<mitto::Node>> reading_flow_nodes_;
  // Held on the stack with the builder, as Blink holds it.
  const GridLayoutData* grid_layout_data_ = nullptr;
  const TableFragmentData* table_fragment_data_ = nullptr;

  // What the break token needs.
  LayoutUnit consumed_block_size_;
  unsigned sequence_number_ = 0;
  bool has_seen_all_children_ = false;
  bool is_at_block_end_ = false;

  bool is_table_part_ = false;
  bool is_initial_block_size_indefinite_ = false;
  bool is_inline_formatting_context_;
  bool is_first_for_node_ = true;
  bool has_moved_children_ = false;
  bool use_last_baseline_for_inline_baseline_ = false;

#if DCHECK_IS_ON()
  // If any fragment has been added with an offset including the relative
  // position, we also need the inflow-bounds set explicitly.
  bool needs_inflow_bounds_explicitly_set_ = false;
  bool is_inflow_bounds_explicitly_set_ = false;

  // If any fragment has been added with an offset including the relative
  // position, we also need the initial (without relative position)
  // may_have_descendant_above_block_start_ flag explicitly set.
  bool needs_may_have_descendant_above_block_start_explicitly_set_ = false;
#endif

  friend class BlockBreakToken;
  friend class LayoutResult;
  friend class PhysicalBoxFragment;
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_BOX_FRAGMENT_BUILDER_H_
