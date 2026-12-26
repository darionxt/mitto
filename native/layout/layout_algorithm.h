// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// What the layout algorithms have in common.
//
// Upstream: third_party/blink/renderer/core/layout/layout_algorithm.h

#ifndef MITTO_LAYOUT_LAYOUT_ALGORITHM_H_
#define MITTO_LAYOUT_LAYOUT_ALGORITHM_H_

#include <optional>

#include "base/check.h"
#include "mitto/geometry/layout_unit.h"
#include "mitto/layout/block_break_token.h"
#include "mitto/layout/block_node.h"
#include "mitto/layout/break_appeal.h"
#include "mitto/layout/casting.h"
#include "mitto/layout/constraint_space.h"
#include "mitto/layout/early_break.h"
#include "mitto/layout/fragmentation_utils.h"
#include "mitto/layout/geometry/bfc_offset.h"
#include "mitto/layout/geometry/box_strut.h"
#include "mitto/layout/geometry/fragment_geometry.h"
#include "mitto/layout/geometry/logical_size.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/computed_style_constants.h"
#include "v8/include/cppgc/macros.h"

namespace mitto {

class ColumnSpannerPath;
class LayoutResult;

// Parameters to pass when creating a layout algorithm for a block node.
struct LayoutAlgorithmParams {
  CPPGC_STACK_ALLOCATED();

 public:
  LayoutAlgorithmParams(BlockNode node,
                        const FragmentGeometry& fragment_geometry,
                        const ConstraintSpace& space)
      : node(node), fragment_geometry(fragment_geometry), space(space) {}

  BlockNode node;
  const FragmentGeometry& fragment_geometry;
  const ConstraintSpace& space;
  const BlockBreakToken* break_token = nullptr;
  const EarlyBreak* early_break = nullptr;
  const ColumnSpannerPath* column_spanner_path = nullptr;
  const LayoutResult* previous_result = nullptr;
};

// Base class template for all layout algorithms.
//
// Subclassed template specializations (actual layout algorithms) are required
// to define the following two functions:
//
//   MinMaxSizesResult ComputeMinMaxSizes(const MinMaxSizesInput&);
//   const LayoutResult* Layout();
//
// ComputeMinMaxSizes() should compute the min-content and max-content intrinsic
// sizes for the given box. The result should not take any min-width, max-width
// or width properties into account.
//
// Layout() is the actual layout function. Lays out the children and descendants
// within the constraints given by the ConstraintSpace. Returns a layout result
// with the resulting layout information.
template <typename InputNodeType,
          typename BoxFragmentBuilderType,
          typename BreakTokenType>
class LayoutAlgorithm {
  CPPGC_STACK_ALLOCATED();

 public:
  LayoutAlgorithm(InputNodeType node,
                  const ComputedStyle* style,
                  const ConstraintSpace& space,
                  TextDirection direction,
                  const BreakTokenType* break_token)
      : node_(node),
        container_builder_(node,
                           style,
                           space,
                           {space.GetWritingMode(), direction},
                           break_token) {}

  // Constructor for algorithms that use BoxFragmentBuilder and
  // BlockBreakToken.
  explicit LayoutAlgorithm(const LayoutAlgorithmParams& params)
      : node_(To<InputNodeType>(params.node)),
        early_break_(params.early_break),
        container_builder_(
            params.node,
            &params.node.Style(),
            params.space,
            {params.space.GetWritingMode(), params.space.Direction()},
            params.break_token) {
    container_builder_.SetIsNewFormattingContext(
        params.space.IsNewFormattingContext());
    container_builder_.SetInitialFragmentGeometry(params.fragment_geometry);
    if (params.space.HasBlockFragmentation() ||
        IsBreakInside(params.break_token)) [[unlikely]] {
      SetupFragmentBuilderForFragmentation(
          params.space, params.node, params.break_token, &container_builder_);
    }
  }

  LayoutAlgorithm(const LayoutAlgorithm&) = delete;
  LayoutAlgorithm& operator=(const LayoutAlgorithm&) = delete;

 protected:
  // Protected (non-virtual) destructor, to make sure that the destructor is
  // invoked directly on subclasses.
  ~LayoutAlgorithm() = default;

  enum RelayoutType {
    kNoRelayout = 0,
    kRelayoutIgnoringLineClamp = 1 << 0,
    kRelayoutForMarginTrim = 1 << 1,
    kRelayoutIgnoringChildScrollbarChanges = 1 << 2,
    kRelayoutForEarlyBreak = 1 << 3,
    kRelayoutWithoutFragmentation = 1 << 4,
    kRelayoutAsLastTableBox = 1 << 5,
  };
  // Bitmask of active relayout types (`RelayoutType`).
  using RelayoutMode = int;

  const ConstraintSpace& GetConstraintSpace() const {
    return container_builder_.GetConstraintSpace();
  }

  const ComputedStyle& Style() const { return node_.Style(); }

  BfcOffset ContainerBfcOffset() const {
    DCHECK(container_builder_.BfcBlockOffset());
    return {container_builder_.BfcLineOffset(),
            *container_builder_.BfcBlockOffset()};
  }

  const InputNodeType& Node() const { return node_; }

  const BreakTokenType* GetBreakToken() const {
    return container_builder_.PreviousBreakToken();
  }

  const BoxStrut& Borders() const { return container_builder_.Borders(); }
  const BoxStrut& Scrollbar() const { return container_builder_.Scrollbar(); }
  const BoxStrut& Padding() const { return container_builder_.Padding(); }
  const BoxStrut& BorderPadding() const {
    return container_builder_.BorderPadding();
  }
  const BoxStrut& BorderScrollbarPadding() const {
    return container_builder_.BorderScrollbarPadding();
  }
  const LogicalSize& ChildAvailableSize() const {
    return container_builder_.ChildAvailableSize();
  }

  ExclusionSpace& GetExclusionSpace() {
    return container_builder_.GetExclusionSpace();
  }

  LayoutUnit FragmentainerCapacityForChildren() const {
    return FragmentainerCapacity(container_builder_, /*is_for_children=*/true);
  }

  LayoutUnit FragmentainerOffsetForChildren() const {
    return FragmentainerOffset(container_builder_, /*is_for_children=*/true);
  }

  LayoutUnit FragmentainerSpaceLeftForChildren() const {
    return FragmentainerSpaceLeft(container_builder_, /*is_for_children=*/true);
  }

  bool MovePastBreakpoint(const LayoutResult& layout_result,
                          LayoutUnit fragmentainer_block_offset,
                          BreakAppeal appeal_before) {
    return ::mitto::MovePastBreakpoint(
        GetConstraintSpace(), layout_result, fragmentainer_block_offset,
        FragmentainerCapacityForChildren(), appeal_before, &container_builder_);
  }

  bool MovePastBreakpoint(LayoutInputNode child,
                          const LayoutResult& layout_result,
                          LayoutUnit fragmentainer_block_offset,
                          BreakAppeal appeal_before) {
    return ::mitto::MovePastBreakpoint(
        GetConstraintSpace(), child, layout_result, fragmentainer_block_offset,
        FragmentainerCapacityForChildren(), appeal_before, &container_builder_);
  }

  BreakStatus BreakBeforeChildIfNeeded(LayoutInputNode child,
                                       const LayoutResult& layout_result,
                                       LayoutUnit fragmentainer_block_offset,
                                       bool has_container_separation) {
    return ::mitto::BreakBeforeChildIfNeeded(
        child, layout_result, fragmentainer_block_offset,
        FragmentainerCapacityForChildren(), has_container_separation,
        &container_builder_);
  }

  // Copy data from the previous layout algorithm that's causing us to relayout,
  // and set up any new relayout data for the additional relayout type.
  // Subclasses that have data to set up on their own should override this
  // function and do their stuff in addition to calling this function.
  void SetupRelayoutData(const LayoutAlgorithm& previous_algorithm,
                         RelayoutType relayout_type) {
    if (relayout_mode_ & kRelayoutForEarlyBreak) {
      // We're not going to run out of space in the next layout pass, since
      // we're breaking earlier, so no space shortage will be detected. Repeat
      // what we found in this pass.
      container_builder_.PropagateSpaceShortage(
          previous_algorithm.container_builder_.MinimalSpaceShortage());
    }

    if (relayout_type != kRelayoutForEarlyBreak) {
      early_break_ = previous_algorithm.early_break_;
    }
    container_builder_.SetBoxType(
        previous_algorithm.container_builder_.GetBoxType());
  }

  // Re-run this layout algorithm for the specified type of relayout.
  template <typename Algorithm>
  const LayoutResult* Relayout(RelayoutType relayout_type,
                               const EarlyBreak* breakpoint = nullptr) const {
    // Don't retry with the same type.
    DCHECK(!(relayout_mode_ & relayout_type));

    // Early-breaks are only expected if we're actually re-laying out for an
    // early-break.
    DCHECK(!breakpoint || relayout_type == kRelayoutForEarlyBreak);

    std::optional<const ConstraintSpace> new_space;
    RelayoutMode new_relayout_mode = relayout_mode_ | relayout_type;
    if (new_relayout_mode & kRelayoutWithoutFragmentation) {
      // We'll relayout with a special cloned constraint space that disables
      // further fragmentation (but rather lets clipped child content "overflow"
      // past the fragmentation line). This means that the cached constraint
      // space will still be set up to do block fragmentation, but that should
      // be the right thing, since, as far as input is concerned, this node is
      // meant to perform block fragmentation (and it may already have produced
      // multiple fragments, but this one will be the last).
      new_space.emplace(GetConstraintSpace().CloneWithoutFragmentation());
    }

    LayoutAlgorithmParams params(
        Node(), container_builder_.InitialFragmentGeometry(),
        new_space ? new_space.value() : GetConstraintSpace());
    params.break_token = GetBreakToken();
    params.early_break = breakpoint;

    Algorithm relayout_algorithm(params);
    relayout_algorithm.relayout_mode_ = new_relayout_mode;
    relayout_algorithm.SetupRelayoutData(*static_cast<const Algorithm*>(this),
                                         relayout_type);
    return relayout_algorithm.Layout();
  }

  // Lay out again, this time with a predefined good breakpoint that we
  // discovered in the first pass. This happens when we run out of space in a
  // fragmentainer at an less-than-ideal location, due to breaking restrictions,
  // such as orphans, widows, break-before:avoid or break-after:avoid.
  template <typename Algorithm>
  const LayoutResult* RelayoutAndBreakEarlier(const EarlyBreak& breakpoint) {
    // Not allowed to recurse!
    DCHECK(!early_break_);

    return Relayout<Algorithm>(kRelayoutForEarlyBreak, &breakpoint);
  }

  // Lay out again, this time without block fragmentation. This happens when a
  // block-axis clipped node reaches the end, but still has content inside that
  // wants to break. We don't want any zero-sized clipped fragments that
  // contribute to superfluous fragmentainers.
  template <typename Algorithm>
  const LayoutResult* RelayoutWithoutFragmentation() {
    DCHECK(GetConstraintSpace().HasBlockFragmentation());
    return Relayout<Algorithm>(kRelayoutWithoutFragmentation);
  }

  InputNodeType node_;

  // When set, this will specify where to break before or inside. If not set,
  // the algorithm will need to figure out where to break on its own.
  const EarlyBreak* early_break_ = nullptr;

  BoxFragmentBuilderType container_builder_;

  // The relayout types that are currently active. Every time Relayout() is
  // called, another RelayoutType is added to this field.
  RelayoutMode relayout_mode_ = kNoRelayout;
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_LAYOUT_ALGORITHM_H_
