// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// What the layout algorithms have in common.
//
// Upstream: third_party/blink/renderer/core/layout/layout_algorithm.h

#ifndef MITTO_LAYOUT_LAYOUT_ALGORITHM_H_
#define MITTO_LAYOUT_LAYOUT_ALGORITHM_H_

#include "base/check.h"
#include "mitto/layout/block_node.h"
#include "mitto/layout/casting.h"
#include "mitto/layout/constraint_space.h"
#include "mitto/layout/geometry/bfc_offset.h"
#include "mitto/layout/geometry/box_strut.h"
#include "mitto/layout/geometry/fragment_geometry.h"
#include "mitto/layout/geometry/logical_size.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/computed_style_constants.h"
#include "v8/include/cppgc/macros.h"

namespace mitto {

class BlockBreakToken;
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
        container_builder_(
            params.node,
            &params.node.Style(),
            params.space,
            {params.space.GetWritingMode(), params.space.Direction()},
            params.break_token) {
    container_builder_.SetIsNewFormattingContext(
        params.space.IsNewFormattingContext());
    container_builder_.SetInitialFragmentGeometry(params.fragment_geometry);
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

  // Copy data from the previous layout algorithm that's causing us to relayout,
  // and set up any new relayout data for the additional relayout type.
  // Subclasses that have data to set up on their own should override this
  // function and do their stuff in addition to calling this function.
  void SetupRelayoutData(const LayoutAlgorithm& previous_algorithm,
                         RelayoutType relayout_type) {
    container_builder_.SetBoxType(
        previous_algorithm.container_builder_.GetBoxType());
  }

  // Re-run this layout algorithm for the specified type of relayout.
  template <typename Algorithm>
  const LayoutResult* Relayout(RelayoutType relayout_type) const {
    // Don't retry with the same type.
    DCHECK(!(relayout_mode_ & relayout_type));

    LayoutAlgorithmParams params(Node(),
                                 container_builder_.InitialFragmentGeometry(),
                                 GetConstraintSpace());
    params.break_token = GetBreakToken();

    Algorithm relayout_algorithm(params);
    relayout_algorithm.relayout_mode_ = relayout_mode_ | relayout_type;
    relayout_algorithm.SetupRelayoutData(*static_cast<const Algorithm*>(this),
                                         relayout_type);
    return relayout_algorithm.Layout();
  }

  InputNodeType node_;

  BoxFragmentBuilderType container_builder_;

  // The relayout types that are currently active. Every time Relayout() is
  // called, another RelayoutType is added to this field.
  RelayoutMode relayout_mode_ = kNoRelayout;
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_LAYOUT_ALGORITHM_H_
