// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The layout of a block container: margins that collapse, floats and what has
// to get past them, and formatting contexts.
//
// Upstream: third_party/blink/renderer/core/layout/block_layout_algorithm.h
// Upstream: third_party/blink/renderer/core/layout/block_layout_algorithm.cc

#ifndef MITTO_LAYOUT_BLOCK_LAYOUT_ALGORITHM_H_
#define MITTO_LAYOUT_BLOCK_LAYOUT_ALGORITHM_H_

#include <optional>

#include "base/compiler_specific.h"
#include "mitto/geometry/layout_unit.h"
#include "mitto/layout/block_break_token.h"
#include "mitto/layout/block_node.h"
#include "mitto/layout/box_fragment_builder.h"
#include "mitto/layout/exclusions/exclusion_space.h"
#include "mitto/layout/geometry/margin_strut.h"
#include "mitto/layout/inline/inline_child_layout_context.h"
#include "mitto/layout/inline/inline_node.h"
#include "mitto/layout/layout_algorithm.h"
#include "mitto/layout/layout_result.h"
#include "mitto/layout/physical_box_fragment.h"
#include "mitto/style/length.h"

namespace mitto {

class ConstraintSpace;
class InlineBreakToken;
class LogicalFragment;
class PhysicalFragment;

// This struct is used for communicating to a child the position of the previous
// inflow child. This will be used to calculate the position of the next child.
struct PreviousInflowPosition {
  LayoutUnit logical_block_offset;
  MarginStrut margin_strut;
  // > 0: Block-end annotation space of the previous line
  // < 0: Block-end annotation overflow of the previous line
  //  0: No annotation space and no annotation overflow
  LayoutUnit block_end_annotation_space;
  // Block-end annotation space of the previous sibling block.
  LayoutUnit previous_sibling_block_end_annotation_space;
  bool self_collapsing_child_had_clearance;
};

// This struct holds information for the current inflow child. The data is not
// useful outside of handling this single inflow child.
struct InflowChildData {
  InflowChildData(BfcOffset bfc_offset_estimate,
                  const MarginStrut& margin_strut,
                  const BoxStrut& margins,
                  bool is_pushed_by_floats = false)
      : bfc_offset_estimate(bfc_offset_estimate),
        margin_strut(margin_strut),
        margins(margins),
        is_pushed_by_floats(is_pushed_by_floats) {}

  InflowChildData(const InflowChildData&) = default;

  BfcOffset bfc_offset_estimate;
  MarginStrut margin_strut;
  BoxStrut margins;
  bool is_pushed_by_floats = false;
};

// A class for general block layout (e.g. a <div> with no special style).
// Lays out the children in sequence.
class BlockLayoutAlgorithm
    : public LayoutAlgorithm<BlockNode, BoxFragmentBuilder, BlockBreakToken> {
 public:
  explicit BlockLayoutAlgorithm(const LayoutAlgorithmParams& params);

  ~BlockLayoutAlgorithm();

  void SetupRelayoutData(const BlockLayoutAlgorithm& previous, RelayoutType);
  void SetBoxType(PhysicalFragment::BoxType type);

  MinMaxSizesResult ComputeMinMaxSizes(const MinMaxSizesInput&);
  const LayoutResult* Layout();

 private:
  NOINLINE const LayoutResult* HandleNonsuccessfulLayoutResult(
      const LayoutResult*);

  NOINLINE const LayoutResult* LayoutInlineChild(const InlineNode& node);
  // Ditto, for OptimalInlineChildLayoutContext.
  template <uint32_t capacity>
  NOINLINE const LayoutResult* LayoutWithOptimalInlineChildLayoutContext(
      const InlineNode& child);

  inline const LayoutResult* Layout(
      InlineChildLayoutContext* inline_child_layout_context);

  const LayoutResult* FinishLayout(PreviousInflowPosition*);

  // Return the BFC block offset of this block.
  LayoutUnit BfcBlockOffset() const {
    // If we have resolved our BFC block offset, use that.
    if (container_builder_.BfcBlockOffset())
      return *container_builder_.BfcBlockOffset();
    // Otherwise fall back to the BFC block offset assigned by the parent
    // algorithm.
    return GetConstraintSpace().GetBfcOffset().block_offset;
  }

  // Return the BFC block offset of the next block-start border edge (for some
  // child) we'd get if we commit pending margins.
  LayoutUnit NextBorderEdge(
      const PreviousInflowPosition& previous_inflow_position) const {
    return BfcBlockOffset() + previous_inflow_position.logical_block_offset +
           previous_inflow_position.margin_strut.Sum();
  }

  LogicalSize PercentageSizeForChild(const LayoutInputNode& child) {
    return child.IsReplaced() ? replaced_child_percentage_size_
                              : child_percentage_size_;
  }

  BoxStrut CalculateMargins(LayoutInputNode child,
                            bool is_new_fc,
                            LayoutUnit* additional_line_offset);

  // How much room the annotations of the first line have over it.
  LayoutUnit ComputeInitialBlockStartAnnotationSpace() const;

  // Creates a new constraint space for the current child.
  ConstraintSpace CreateConstraintSpaceForChild(
      const LayoutInputNode child,
      const BreakToken* child_break_token,
      const InflowChildData& child_data,
      const LogicalSize child_available_size,
      bool is_new_fc,
      const std::optional<LayoutUnit> bfc_block_offset = std::nullopt,
      bool has_clearance_past_adjoining_floats = false,
      LayoutUnit block_start_annotation_space = LayoutUnit(),
      LayoutUnit previous_sibling_block_end_annotation_space = LayoutUnit());

  // @return Estimated BFC block offset for the "to be layout" child.
  InflowChildData ComputeChildData(const PreviousInflowPosition&,
                                   LayoutInputNode,
                                   bool is_new_fc);

  PreviousInflowPosition ComputeInflowPosition(
      const PreviousInflowPosition&,
      const LayoutInputNode child,
      const InflowChildData&,
      const std::optional<LayoutUnit>& child_bfc_block_offset,
      const LogicalOffset&,
      const LayoutResult&,
      const LogicalFragment&,
      bool self_collapsing_child_had_clearance);

  // Position an self-collapsing child using the parent BFC block-offset.
  // The fragment doesn't know its offset, but we can still calculate its BFC
  // position because the parent fragment's BFC is known.
  // Example:
  //   BFC Offset is known here because of the padding.
  //   <div style="padding: 1px">
  //     <div id="zero" style="margin: 1px"></div>
  LayoutUnit PositionSelfCollapsingChildWithParentBfc(
      const LayoutInputNode& child,
      const ConstraintSpace& child_space,
      const InflowChildData& child_data,
      const LayoutResult&) const;

  void HandleOutOfFlowPositioned(const PreviousInflowPosition&,
                                 const BlockNode&);
  void HandleFloat(const PreviousInflowPosition&, BlockNode);

  // This uses the LayoutOpporunityIterator to position the fragment.
  //
  // An element that establishes a new formatting context must not overlap the
  // margin box of any floats within the current BFC.
  //
  // Example:
  // <div id="container">
  //   <div id="float"></div>
  //   <div id="new-fc" style="margin-top: 20px;"></div>
  // </div>
  // 1) If #new-fc is small enough to fit the available space right from #float
  //    then it will be placed there and we collapse its margin.
  // 2) If #new-fc is too big then we need to clear its position and place it
  //    below #float ignoring its vertical margin.
  //
  // Returns false if we need to abort layout, because a previously unknown BFC
  // block offset has now been resolved.
  LayoutResult::EStatus HandleNewFormattingContext(
      LayoutInputNode child,
      const BlockBreakToken* child_break_token,
      PreviousInflowPosition*);

  // Performs the actual layout of a new formatting context. This may be called
  // multiple times from HandleNewFormattingContext.
  const LayoutResult* LayoutNewFormattingContext(
      LayoutInputNode child,
      const BlockBreakToken* child_break_token,
      const InflowChildData&,
      BfcOffset origin_offset,
      bool abort_if_cleared,
      BfcOffset* out_child_bfc_offset,
      BoxStrut* out_resolved_margins);

  // Handle an in-flow child.
  // Returns false if we need to abort layout, because a previously unknown BFC
  // block offset has now been resolved. (Same as HandleNewFormattingContext).
  LayoutResult::EStatus HandleInflow(
      LayoutInputNode child,
      const BreakToken* child_break_token,
      PreviousInflowPosition*,
      InlineChildLayoutContext*,
      const InlineBreakToken** previous_inline_break_token);

  LayoutResult::EStatus FinishInflow(
      LayoutInputNode child,
      const BreakToken* child_break_token,
      const ConstraintSpace&,
      bool has_clearance_past_adjoining_floats,
      const LayoutResult*,
      InflowChildData*,
      PreviousInflowPosition*,
      InlineChildLayoutContext*,
      const InlineBreakToken** previous_inline_break_token);

  // Whether what follows is past the last line that `-webkit-line-clamp` shows.
  bool IsPastClampPoint() const {
    return lines_until_clamp_ && *lines_until_clamp_ <= 0;
  }
  // Whether the last line got its ellipsis for nothing, as no line follows.
  bool ShouldRelayoutWithNoForcedTruncate() const;
  // Takes the lines of a child off the number that is left.
  void UpdateLineClampAfterLayout(
      const LayoutResult& layout_result,
      const PreviousInflowPosition& previous_inflow_position);

  // Where the baseline of a line with nothing in it is.
  LayoutUnit BaselineForEmptyLine() const;

  // Positions a list marker for the specified block content.
  // Return false if it aborts when resolving BFC block offset for LI.
  bool PositionListMarker(const LayoutResult& layout_result,
                          LogicalOffset* content_offset,
                          PreviousInflowPosition* previous_inflow_position);

  // Positions a list marker when the block does not have any line boxes.
  // Return false if it aborts when resolving BFC block offset for LI.
  bool PositionListMarkerWithoutLineBoxes(
      PreviousInflowPosition* previous_inflow_position);

  // Propagates the baseline from the given |child| if needed.
  void PropagateBaselineFromLineBox(const PhysicalFragment& child,
                                    LayoutUnit block_offset);
  void PropagateBaselineFromBlockChild(const PhysicalFragment& child,
                                       const BoxStrut& margins,
                                       LayoutUnit block_offset);

  // If still unresolved, resolve the fragment's BFC block offset.
  //
  // This includes applying clearance, so the |bfc_block_offset| passed won't
  // be the final BFC block-offset, if it wasn't large enough to get past all
  // relevant floats. The updated BFC block-offset can be read out with
  // |ContainerBfcBlockOffset()|.
  //
  // If the |forced_bfc_block_offset| has a value, it will override the given
  // |bfc_block_offset|. Typically this comes from the input constraints, when
  // the current node has clearance past adjoining floats, or has a re-layout
  // due to a child resolving the BFC block-offset.
  //
  // In addition to resolving our BFC block offset, this will also position
  // pending floats, and update our in-flow layout state.
  //
  // Returns false if resolving the BFC block-offset resulted in needing to
  // abort layout. It will always return true otherwise. If the BFC
  // block-offset was already resolved, this method does nothing (and returns
  // true).
  bool ResolveBfcBlockOffset(
      PreviousInflowPosition*,
      LayoutUnit bfc_block_offset,
      const std::optional<LayoutUnit> forced_bfc_block_offset);

  // This passes in the |forced_bfc_block_offset| from the input constraints,
  // which is almost always desired.
  bool ResolveBfcBlockOffset(PreviousInflowPosition* previous_inflow_position,
                             LayoutUnit bfc_block_offset) {
    return ResolveBfcBlockOffset(previous_inflow_position, bfc_block_offset,
                                 GetConstraintSpace().ForcedBfcBlockOffset());
  }

  // A very common way to resolve the BFC block offset is to simply commit the
  // pending margin, so here's a convenience overload for that.
  bool ResolveBfcBlockOffset(PreviousInflowPosition* previous_inflow_position) {
    return ResolveBfcBlockOffset(previous_inflow_position,
                                 NextBorderEdge(*previous_inflow_position));
  }

  // Mark this fragment as modifying its incoming margin-strut if it hasn't
  // resolved its BFC block-offset yet.
  void SetSubtreeModifiedMarginStrutIfNeeded(const Length* margin = nullptr) {
    if (container_builder_.BfcBlockOffset())
      return;

    if (margin && margin->IsZero())
      return;

    container_builder_.SetSubtreeModifiedMarginStrut();
  }

  // Return true if the BFC block offset has changed and this means that we
  // need to abort layout.
  bool NeedsAbortOnBfcBlockOffsetChange() const;

  // Calculates logical offset for the current fragment using either {@code
  // intrinsic_block_size_} when the fragment doesn't know it's offset or
  // {@code known_fragment_offset} if the fragment knows it's offset
  // @return Fragment's offset relative to the fragment's parent.
  LogicalOffset CalculateLogicalOffset(
      const LogicalFragment& fragment,
      LayoutUnit child_bfc_line_offset,
      const std::optional<LayoutUnit>& child_bfc_block_offset);

  // In quirks mode the body element will stretch to fit the viewport.
  //
  // In order to determine the final block-size we need to take the available
  // block-size minus the total block-direction margin.
  //
  // This block-direction margin is non-trivial to calculate for the body
  // element, and is computed upfront for the |ClampIntrinsicBlockSize|
  // function.
  std::optional<LayoutUnit> CalculateQuirkyBodyMarginBlockSum(
      const MarginStrut& end_margin_strut);

  LogicalSize child_percentage_size_;
  LogicalSize replaced_child_percentage_size_;

  // The last in-flow child laid out that isn't self-collapsing. If trailing
  // margins are to be trimmed, the outgoing block-end margin from this child is
  // where to start trimming.
  LayoutInputNode last_non_self_collapsing_child_ = nullptr;

  // In relayout for end margin trimming, this is the child after which margin
  // trimming should start. It will be set to nullptr when the child is
  // reached. If it's nullptr initially, it means that the entire container is
  // self-collapsing.
  LayoutInputNode pending_margin_end_trim_child_ = nullptr;

  // The incoming margin strut at the start of layout.
  MarginStrut incoming_margin_strut_;

  // Intrinsic block size based on child layout and containment.
  LayoutUnit intrinsic_block_size_;

  // How many lines `-webkit-line-clamp` still shows, if it applies. It is below
  // 0 if there is something past the last one.
  std::optional<int> lines_until_clamp_;
  // What it was at the start, for another layout of this box.
  int initial_lines_until_clamp_ = 0;
  // Where the last shown line ends, once it is reached.
  std::optional<PreviousInflowPosition> previous_inflow_position_when_clamped_;
  // Set in another layout that goes without clamping.
  bool ignore_line_clamp_ : 1 = false;

  // Set if we're resuming layout of a node that has already produced fragments.
  bool is_resuming_ : 1 = false;

  // Set when we're to abort if the BFC block offset gets resolved or updated.
  // Sometimes we walk past elements (i.e. floats) that depend on the BFC block
  // offset being known (in order to position and lay themselves out properly).
  // When this happens, and we finally manage to resolve (or update) the BFC
  // block offset at some subsequent element, we need to check if this flag is
  // set, and abort layout if it is.
  bool abort_when_bfc_block_offset_updated_ : 1 = false;

  // Set when performing an extra layout pass to correctly truncate trailing
  // margins for end margin trimming.
  bool is_relayout_for_margin_end_trim_ : 1 = false;

  // Set if last_non_self_collapsing_child_ should be left as-is, because we're
  // in a relayout pass (but not necessarily in a relayout pass for margin
  // trimming).
  bool is_last_non_self_collapsing_child_determined_ : 1 = false;
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_BLOCK_LAYOUT_ALGORITHM_H_
