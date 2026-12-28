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

class BreakTokenAlgorithmData;
class ColumnSpannerPath;
class EarlyBreak;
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

  // Get border+padding for each box side.
  //
  // This value is node-specific (not for an individual fragment), and is used
  // to resolve the final box size, but is not used to position descendants.
  // This distinction matters for block fragmentation. Resolving the final box
  // size means the "stitched" box size (sum of the block-size of all
  // fragments). If box decorations are to be cloned, it must be reflected in
  // this value, meaning that computed border+padding is multiplied by the
  // number of fragments (so that e.g. a <div style="padding:20px;
  // height:100px;"> split into two fragments get a stitched border-box size of
  // 180px).
  const BoxStrut& BorderPadding() const {
    DCHECK(initial_fragment_geometry_);
    return border_padding_;
  }

  // Get border+padding+scrollbar for each box side.
  //
  // This value is fragment-specific, and is used to position descendants and to
  // calculate the intrinsic block-size, but not to resolve the final box
  // size. This distinction matters for block fragmentation. When box
  // decorations are to be sliced (i.e. not cloned), the block-start
  // border+padding size is truncated to 0 after fragmentation breaks, and this
  // will be reflected here, so that we don't make room for block-start
  // border+padding at the beginning of each fragment (only the first).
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

  void UpdateBorderPaddingForClonedBoxDecorations();

  const LogicalSize& ChildAvailableSize() const {
    DCHECK(initial_fragment_geometry_);
    return child_available_size_;
  }

  BlockNode Node() const { return To<BlockNode>(node_); }

  // Be sure to use the layout result that's relevant for propagation and block
  // fragmentation considerations. This will normally just be the layout result
  // that's passed to the function, but if this is a line box with a block
  // inside (aka. block-in-inline), it will return the layout result for the
  // block instead.
  const LayoutResult& LayoutResultForPropagation(
      const LayoutResult& layout_result) const;

  // Add a break token for a child that doesn't yet have any fragments, because
  // its first fragment is to be produced in the next fragmentainer. This will
  // add a break token for the child, but no fragment. Break appeal should
  // always be provided for regular in-flow children. For other types of
  // children it may be omitted, if the break shouldn't affect the appeal of
  // breaking inside this container.
  void AddBreakBeforeChild(LayoutInputNode child,
                           std::optional<BreakAppeal> appeal,
                           bool is_forced_break);

  // Add a layout result and propagate info from it. This involves appending the
  // fragment and its relative offset to the builder, but also keeping track of
  // out-of-flow positioned descendants.
  //
  // `margins` are what the child's margins came to, if the caller worked them
  // out. `relative_offset` is the one of `position: relative`, which is worked
  // out here if it is not given.
  void AddResult(
      const LayoutResult& child_layout_result,
      LogicalOffset offset,
      std::optional<const BoxStrut> margins = std::nullopt,
      std::optional<LogicalOffset> relative_offset = std::nullopt,
      const OofInlineContainer<LogicalOffset>* inline_container = nullptr);

  // Add a child fragment and propagate info from it. Called by AddResult().
  // Other callers should call AddResult() instead of this when possible, since
  // there is information in the layout result that might need to be propagated.
  void AddChild(
      const PhysicalFragment& child,
      LogicalOffset child_offset,
      const MarginStrut* margin_strut = nullptr,
      bool is_self_collapsing = false,
      std::optional<LogicalOffset> relative_offset = std::nullopt,
      const OofInlineContainer<LogicalOffset>* inline_container = nullptr);

  // Manually add a break token to the builder. Note that we're assuming that
  // this break token is for content in the same flow as this parent.
  void AddBreakToken(const BreakToken* token, bool is_in_parallel_flow = false);

  // Before layout we'll determine whether we can tell for sure that the node
  // (or what's left of it to lay out, in case we've already broken) will fit in
  // the current fragmentainer. If this is the case, we'll know that any
  // block-end padding and border will come at the end of this fragment, and, if
  // it's the first fragment for the node, this will make us ensure some child
  // content before allowing breaks. See MustStayInCurrentFragmentainer().
  void SetIsKnownToFitInFragmentainer(bool b) {
    is_known_to_fit_in_fragmentainer_ = b;
  }
  bool IsKnownToFitInFragmentainer() const {
    return is_known_to_fit_in_fragmentainer_;
  }

  void SetIsBlockSizeForFragmentationClamped() {
    is_block_size_for_fragmentation_clamped_ = true;
  }

  // If a node fits in one fragmentainer due to restricted block-size, it must
  // stay there, even if the first piece of child content should require more
  // space than that (which would normally push the entire node into the next
  // fragmentainer, since there typically is no valid breakpoint before the
  // first child - only *between* siblings). Furthermore, any first piece of
  // child content also needs to stay in the current fragmentainer, even if this
  // causes fragmentainer overflow. This is not mandated by any spec, but it is
  // compatible with Gecko, and is required in order to print Google Docs.
  //
  // See https://github.com/w3c/csswg-drafts/issues/6056#issuecomment-951767882
  bool MustStayInCurrentFragmentainer() const {
    return is_known_to_fit_in_fragmentainer_ && is_first_for_node_;
  }

  // Specify whether this will be the first fragment generated for the node.
  void SetIsFirstForNode(bool is_first) { is_first_for_node_ = is_first; }

  bool ShouldCloneBoxEndDecorations() const {
    return should_clone_box_end_decorations_;
  }
  void SetShouldCloneBoxEndDecorations(bool b) {
    should_clone_box_end_decorations_ = b;
  }

  void SetShouldPreventBreakBeforeBlockEndDecorations(bool b) {
    should_prevent_break_before_block_end_decorations_ = b;
  }
  bool ShouldPreventBreakBeforeBlockEndDecorations() const {
    return should_prevent_break_before_block_end_decorations_;
  }

  void SetIsMonolithic(bool b) { is_monolithic_ = b; }

  // Set how much of the block-size we've used so far for this box. This will be
  // the sum of the block-size of all previous fragments PLUS the one we're
  // building now.
  void SetConsumedBlockSize(LayoutUnit size) { consumed_block_size_ = size; }

  void SetSequenceNumber(unsigned sequence_number) {
    sequence_number_ = sequence_number;
  }

  // During regular layout a break token is created at the end of layout, if
  // required. When re-using a previous fragment and its children, though, we
  // may want to just re-use the break token as well.
  void PresetNextBreakToken(const BreakToken* break_token) {
    // We should either do block fragmentation as part of normal layout, or
    // pre-set a break token.
    DCHECK(!did_break_self_);
    DCHECK(child_break_tokens_.empty());

    break_token_ = break_token;
  }

  // Return true if we broke inside this node on our own initiative (typically
  // not because of a child break, but rather due to the size of this node).
  bool DidBreakSelf() const { return did_break_self_; }
  void SetDidBreakSelf() { did_break_self_ = true; }

  // Return true if a break has been inserted, doesn't matter if it's in the
  // same flow or not. As long as there are only breaks in parallel flows, we
  // may continue layout, but when we're done, we'll need to create a break
  // token for this fragment nevertheless, so that we re-enter, descend and
  // resume at the broken children in the next fragmentainer.
  // Repeated content does not count, as it is no reason to go on.
  bool HasInsertedChildBreak() const;

  // Return true if we need to break inside this node, due to content needing
  // space in a subsequent fragmentainer. This should only be called at the end
  // of layout, after having laid out all children.
  bool ShouldBreakInsideForContent() const {
    // If there's an outgoing inline break-token at this point, and we're about
    // to finish layout, it means that inline layout needs to continue in the
    // next fragmentainer.
    //
    // Out-of-flow layout of fragmentainers doesn't insert break-before tokens
    // for OOFs that are to start in a later fragmentainer. But we still want
    // the fragmentainer to create a break token, since there's going to be
    // more.
    return HasInsertedChildBreak() || last_inline_break_token_ ||
           has_subsequent_children_;
  }

  // Return true if the node is going to break, and resume in a subsequent
  // fragmentainer.
  //
  // Calling this before `FinishFragmentation()` has been performed on the node
  // is undefined behavior.
  bool ShouldBreak() const {
    return DidBreakSelf() || ShouldBreakInsideForContent();
  }

  // Return true if we need to break before or inside any in-flow child that
  // doesn't establish a parallel flow. When this happens, we want to finish our
  // fragment, create a break token, and resume in the next fragmentainer.
  bool HasInflowChildBreakInside() const {
    return has_inflow_child_break_inside_;
  }

  void SetInitialBreakBefore(EBreakBetween break_before) {
    initial_break_before_ = break_before;
  }
  void SetInitialBreakBeforeIfNeeded(EBreakBetween break_before) {
    if (!initial_break_before_) {
      initial_break_before_ = break_before;
    }
  }

  EBreakBetween PreviousBreakAfter() const { return previous_break_after_; }
  void SetPreviousBreakAfter(EBreakBetween break_after) {
    previous_break_after_ = break_after;
  }

  // Join/"collapse" the previous (stored) break-after value with the next
  // break-before value, to determine how to deal with breaking between two
  // in-flow siblings.
  EBreakBetween JoinedBreakBetweenValue(EBreakBetween break_before) const;

  // Return the number of line boxes laid out.
  int LineCount() const { return line_count_; }

  // Set when we have iterated over all the children. This means that all
  // children have been fully laid out, or have break tokens. No more children
  // left to discover.
  void SetHasSeenAllChildren() { has_seen_all_children_ = true; }
  bool HasSeenAllChildren() const { return has_seen_all_children_; }

  void SetHasSubsequentChildren() { has_subsequent_children_ = true; }

  void SetIsAtBlockEnd() { is_at_block_end_ = true; }
  bool IsAtBlockEnd() const { return is_at_block_end_; }

  void SetIsTruncatedByFragmentationLine() {
    is_truncated_by_fragmentation_line_ = true;
  }

  void SetEarlyBreak(const EarlyBreak* breakpoint) {
    early_break_ = breakpoint;
  }
  bool HasEarlyBreak() const { return early_break_; }
  const EarlyBreak& GetEarlyBreak() const {
    DCHECK(early_break_);
    return *early_break_;
  }

  // If a box that spans all the columns is found when there are breaks in
  // parallel flows, those have to be finished before the spanner is handled. In
  // such cases `has_column_spanner_` may be true while `column_spanner_path_`
  // is not set.
  void SetHasColumnSpanner() {
    has_column_spanner_ = true;

    // Adding a spanner automatically counts as an in-flow child break (no
    // content that's defined after it should appear in columns preceding it),
    // even if the container might be in a parallel flow.
    has_inflow_child_break_inside_ = true;
  }
  void SetColumnSpannerPath(const ColumnSpannerPath& spanner_path) {
    column_spanner_path_ = &spanner_path;
    SetHasColumnSpanner();
  }
  bool FoundColumnSpanner() const {
    DCHECK(has_column_spanner_ || !column_spanner_path_);
    return has_column_spanner_;
  }
  void SetIsEmptySpannerParent(bool is_empty_spanner_parent) {
    DCHECK(FoundColumnSpanner());
    is_empty_spanner_parent_ = is_empty_spanner_parent;
  }
  bool IsEmptySpannerParent() const { return is_empty_spanner_parent_; }

  // See LayoutResult::ShouldForceSameFragmentationFlow().
  void SetShouldForceSameFragmentationFlow() {
    should_force_same_fragmentation_flow_ = true;
  }
  bool ShouldForceSameFragmentationFlow() const {
    return should_force_same_fragmentation_flow_;
  }

#if DCHECK_IS_ON()
  // Nothing here was set for a layout that takes no part in fragmentation.
  void CheckNoBlockFragmentation() const;
#endif

  void SetHasForcedBreak() {
    has_forced_break_ = true;
    minimal_space_shortage_ = kIndefiniteSize;
  }
  bool HasForcedBreak() const { return has_forced_break_; }

  // Propagate the break-before/break-after of the child (if applicable).
  void PropagateChildBreakValues(const LayoutResult& child_layout_result);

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
  void SetIsFieldsetContainer() { is_fieldset_container_ = true; }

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

  // What the break token is to keep for the layout algorithm.
  void SetBreakTokenData(const BreakTokenAlgorithmData* data) {
    break_token_data_ = data;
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

  // Adjusts the offsets of the containing blocks of a positioned box in columns
  // to be from the first fragment of the containing block, if it is this box
  // that is being laid out, and it has been resumed after a break.
  void AdjustFragmentainerDescendant(
      LogicalOofNodeForFragmentation& descendant,
      bool only_fixedpos_containing_block = false);
  void AdjustFixedposContainingBlockForFragmentainerDescendants();
  void AdjustFixedposContainingBlockForInnerMulticols();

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

  // Propagate fragmentation details. This includes checking whether we have
  // fragmented in this flow, break appeal, column spanner detection, and column
  // balancing hints.
  void PropagateBreakInfo(const LayoutResult& child_layout_result,
                          LogicalOffset offset);

  // Creates the break token if the box breaks, and settles what its container
  // has to know about its fragmentation.
  void FinishBreakInfo();

  const LayoutResult* ToBoxFragment(WritingMode block_or_line_writing_mode);

  const FragmentGeometry* initial_fragment_geometry_ = nullptr;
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

  // See LayoutResult::BlockSizeForFragmentation().
  LayoutUnit block_size_for_fragmentation_;
  LayoutUnit consumed_block_size_;
  unsigned sequence_number_ = 0;

  // The break-before value on the initial child we cannot honor. There's no
  // valid class A break point before a first child, only *between* siblings.
  std::optional<EBreakBetween> initial_break_before_;

  // The break-after value of the previous in-flow sibling.
  EBreakBetween previous_break_after_ = EBreakBetween::kAuto;

  const ColumnSpannerPath* column_spanner_path_ = nullptr;
  const BreakTokenAlgorithmData* break_token_data_ = nullptr;

  bool has_seen_all_children_ = false;
  bool has_subsequent_children_ = false;
  bool is_at_block_end_ = false;
  bool is_known_to_fit_in_fragmentainer_ = false;
  bool is_block_size_for_fragmentation_clamped_ = false;
  bool is_monolithic_ = true;
  bool is_truncated_by_fragmentation_line_ = false;
  bool has_column_spanner_ = false;
  bool is_empty_spanner_parent_ = false;
  bool should_force_same_fragmentation_flow_ = false;
  bool should_clone_box_end_decorations_ = false;
  bool should_prevent_break_before_block_end_decorations_ = false;
  bool did_break_self_ = false;
  bool has_inflow_child_break_inside_ = false;
  bool has_forced_break_ = false;

  bool is_table_part_ = false;
  bool is_fieldset_container_ = false;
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
