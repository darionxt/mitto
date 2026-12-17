// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/layout/block_layout_algorithm.h"

#include <optional>

#include "mitto/layout/constraint_space_builder.h"
#include "mitto/layout/inline/inline_child_layout_context.h"
#include "mitto/layout/inline/inline_node.h"
#include "mitto/layout/layout_result.h"
#include "mitto/layout/length_utils.h"
#include "mitto/layout/logical_box_fragment.h"
#include "mitto/layout/physical_box_fragment.h"
#include "mitto/layout/space_utils.h"

namespace mitto {

BlockLayoutAlgorithm::BlockLayoutAlgorithm(const LayoutAlgorithmParams& params)
    : LayoutAlgorithm(params) {}

BlockLayoutAlgorithm::~BlockLayoutAlgorithm() = default;

MinMaxSizesResult BlockLayoutAlgorithm::ComputeMinMaxSizes(
    const MinMaxSizesInput& input) {
  if (std::optional<MinMaxSizesResult> result =
          CalculateMinMaxSizesIgnoringChildren(Node(),
                                               BorderScrollbarPadding())) {
    return *result;
  }

  MinMaxSizes sizes;
  bool depends_on_block_constraints = false;
  for (LayoutInputNode child = Node().FirstChild(); child;
       child = child.NextSibling()) {
    if (child.IsOutOfFlowPositioned()) {
      continue;
    }
    MinMaxConstraintSpaceBuilder builder(GetConstraintSpace(), Style(), child,
                                         child.CreatesNewFormattingContext());
    builder.SetAvailableBlockSize(ChildAvailableSize().block_size);
    const ConstraintSpace space = builder.ToConstraintSpace();
    const MinMaxSizesResult child_result =
        child.IsInline() ? To<InlineNode>(child).ComputeMinMaxSizes(
                               Style().GetWritingMode(), space, input)
                         : ComputeMinAndMaxContentContribution(
                               Style(), To<BlockNode>(child), space, input);
    sizes.Encompass(child_result.sizes);
    depends_on_block_constraints |= child_result.depends_on_block_constraints;
  }
  sizes += BorderScrollbarPadding().InlineSum();
  return MinMaxSizesResult(sizes, depends_on_block_constraints);
}

const LayoutResult* BlockLayoutAlgorithm::Layout() {
  container_builder_.SetBfcLineOffset(
      GetConstraintSpace().GetBfcOffset().line_offset);
  container_builder_.SetBfcBlockOffset(
      GetConstraintSpace().GetBfcOffset().block_offset);
  container_builder_.SetExclusionSpace(
      GetConstraintSpace().GetExclusionSpace());

  const LogicalSize percentage_size = CalculateChildPercentageSize(
      GetConstraintSpace(), Node(), ChildAvailableSize());
  LogicalOffset offset = BorderScrollbarPadding().StartOffset();
  for (LayoutInputNode child = Node().FirstChild(); child;
       child = child.NextSibling()) {
    if (child.IsOutOfFlowPositioned()) {
      continue;
    }
    ConstraintSpaceBuilder builder(GetConstraintSpace(),
                                   child.Style().GetWritingDirection(),
                                   child.CreatesNewFormattingContext());
    SetOrthogonalFallbackInlineSizeIfNeeded(Style(), child, &builder);
    builder.SetAvailableSize(ChildAvailableSize());
    builder.SetPercentageResolutionSize(percentage_size);
    builder.SetInlineAutoBehavior(AutoSizeBehavior::kStretchImplicit);
    const ConstraintSpace space = builder.ToConstraintSpace();

    const LayoutResult* result;
    if (child.IsInline()) {
      InlineChildLayoutContext context(To<InlineNode>(child),
                                       &container_builder_);
      container_builder_.SetIsInlineFormattingContext(true);
      result = To<InlineNode>(child).Layout(space, /*break_token=*/nullptr,
                                            &context);
    } else {
      result = To<BlockNode>(child).Layout(space);
    }
    container_builder_.AddResult(*result, offset);
    offset.block_offset += LogicalFragment(Style().GetWritingDirection(),
                                           result->GetPhysicalFragment())
                               .BlockSize();
  }

  LayoutUnit intrinsic_block_size =
      offset.block_offset + BorderScrollbarPadding().block_end;
  if (!Node().IsTable()) {
    intrinsic_block_size = ClampIntrinsicBlockSize(
        GetConstraintSpace(), Node(), GetBreakToken(), BorderScrollbarPadding(),
        intrinsic_block_size,
        Node().IsBody() && !Node().CreatesNewFormattingContext()
            ? std::optional<LayoutUnit>(LayoutUnit())
            : std::nullopt);
  }
  container_builder_.SetIntrinsicBlockSize(intrinsic_block_size);
  // The padding of table rows and sections takes no space.
  const BoxStrut border_padding = Node().IsTableRow() || Node().IsTableSection()
                                      ? BoxStrut()
                                      : BorderPadding();
  container_builder_.SetFragmentsTotalBlockSize(ComputeBlockSizeForFragment(
      GetConstraintSpace(), Node(), border_padding, intrinsic_block_size,
      container_builder_.InitialBorderBoxSize().inline_size));
  container_builder_.HandleOofsAndSpecialDescendants();
  return container_builder_.ToBoxFragment();
}

}  // namespace mitto
