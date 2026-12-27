// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/layout/simplified_layout_algorithm.h"

#include <optional>

#include "base/check.h"
#include "base/check_op.h"
#include "base/dcheck_is_on.h"
#include "mitto/layout/constraint_space.h"
#include "mitto/layout/geometry/writing_mode_converter.h"
#include "mitto/layout/layout_result.h"
#include "mitto/layout/length_utils.h"
#include "mitto/layout/logical_box_fragment.h"
#include "mitto/layout/logical_fragment.h"
#include "mitto/layout/physical_box_fragment.h"
#include "mitto/style/computed_style.h"

namespace mitto {

SimplifiedLayoutAlgorithm::SimplifiedLayoutAlgorithm(
    const LayoutAlgorithmParams& params,
    const LayoutResult& result)
    : LayoutAlgorithm(params),
      previous_result_(result),
      writing_direction_(Style().GetWritingDirection()),
      previous_physical_container_size_(result.GetPhysicalFragment().Size()) {
  DCHECK(!Node().IsReplaced());

  const bool is_block_flow = Node().IsBlockFlow();
  const auto& physical_fragment =
      To<PhysicalBoxFragment>(result.GetPhysicalFragment());

  container_builder_.SetIsNewFormattingContext(
      physical_fragment.IsFormattingContextRoot());

  container_builder_.SetIsFirstForNode(physical_fragment.IsFirstForNode());

  if (physical_fragment.IsFragmentationContextRoot()) {
    container_builder_.SetIsBlockFragmentationContextRoot();
  }

  if (Node().IsGrid()) {
    container_builder_.SetGridLayoutData(result.GetGridLayoutData());
  }
  container_builder_.SetTableFragmentData(
      physical_fragment.GetTableFragmentData());
  if (physical_fragment.IsHiddenDueToLayout()) {
    container_builder_.SetIsHiddenDueToLayout(true);
  }

  if (is_block_flow && !physical_fragment.IsFieldsetContainer()) {
    container_builder_.SetIsInlineFormattingContext(
        Node().IsInlineFormattingContextRoot());
    container_builder_.SetStyleVariant(physical_fragment.GetStyleVariant());

    if (result.SubtreeModifiedMarginStrut())
      container_builder_.SetSubtreeModifiedMarginStrut();
    container_builder_.SetEndMarginStrut(result.EndMarginStrut());

    // Ensure that the parent layout hasn't asked us to move our BFC position.
    DCHECK(GetConstraintSpace().GetBfcOffset() ==
           previous_result_.GetConstraintSpaceForCaching().GetBfcOffset());
    container_builder_.SetBfcLineOffset(result.BfcLineOffset());
    if (result.BfcBlockOffset())
      container_builder_.SetBfcBlockOffset(*result.BfcBlockOffset());

    if (result.LinesUntilClamp()) {
      container_builder_.SetLinesUntilClamp(result.LinesUntilClamp());
    }

    container_builder_.SetExclusionSpace(result.GetExclusionSpace());

    if (result.IsSelfCollapsing())
      container_builder_.SetIsSelfCollapsing();
    if (result.IsPushedByFloats())
      container_builder_.SetIsPushedByFloats();
    container_builder_.SetAdjoiningObjectTypes(
        result.GetAdjoiningObjectTypes());
  } else {
    // Only block-flow layout sets the following fields.
    DCHECK(physical_fragment.IsFormattingContextRoot());
    DCHECK(!Node().IsInlineFormattingContextRoot());
    DCHECK(physical_fragment.GetStyleVariant() == StyleVariant::kStandard);

    DCHECK(!result.SubtreeModifiedMarginStrut());
    DCHECK(result.EndMarginStrut().IsEmpty());

    DCHECK(GetConstraintSpace().GetBfcOffset() == BfcOffset());
    DCHECK_EQ(result.BfcLineOffset(), LayoutUnit());
    DCHECK_EQ(result.BfcBlockOffset().value_or(LayoutUnit()), LayoutUnit());

    DCHECK(!result.LinesUntilClamp());

    DCHECK(result.GetExclusionSpace().IsEmpty());

    DCHECK(!result.IsSelfCollapsing());
    DCHECK(!result.IsPushedByFloats());
    DCHECK_EQ(result.GetAdjoiningObjectTypes(), kAdjoiningNone);

    if (physical_fragment.IsFieldsetContainer()) {
      container_builder_.SetIsFieldsetContainer();
    }
  }

  if (auto first_baseline = physical_fragment.FirstBaseline())
    container_builder_.SetFirstBaseline(*first_baseline);
  if (auto last_baseline = physical_fragment.LastBaseline())
    container_builder_.SetLastBaseline(*last_baseline);
  if (physical_fragment.UseLastBaselineForInlineBaseline())
    container_builder_.SetUseLastBaselineForInlineBaseline();
  if (physical_fragment.IsTablePart()) {
    container_builder_.SetIsTablePart();
  }

  container_builder_.SetIntrinsicBlockSize(result.IntrinsicBlockSize());

  auto ComputeNewBlockSize = [&]() -> LayoutUnit {
    return ComputeBlockSizeForFragment(
        GetConstraintSpace(), Node(), BorderPadding(),
        result.IntrinsicBlockSize(),
        container_builder_.InitialBorderBoxSize().inline_size);
  };

  // Only block-flow is allowed to change its block-size during "simplified"
  // layout, all other layout types must remain the same size.
  if (is_block_flow) {
    container_builder_.SetFragmentBlockSize(ComputeNewBlockSize());
  } else {
    const LayoutUnit old_block_size =
        LogicalFragment(writing_direction_, physical_fragment).BlockSize();
#if DCHECK_IS_ON()
    // Tables, sections, rows don't respect the typical block-sizing rules.
    if (!Node().IsTable() && !physical_fragment.IsTablePart()) {
      DCHECK_EQ(old_block_size, ComputeNewBlockSize());
    }
#endif
    container_builder_.SetFragmentBlockSize(old_block_size);
  }
}

const LayoutResult* SimplifiedLayoutAlgorithm::Layout() {
  // Since simplified layout's |Layout()| function deals with laying out
  // children, we can early out if we are display-locked.
  if (Node().ChildLayoutBlockedByDisplayLock())
    return container_builder_.ToBoxFragment();

  // What is in lines has to be laid out with them.
  if (Node().IsInlineFormattingContextRoot()) {
    return nullptr;
  }

  const auto& previous_fragment =
      To<PhysicalBoxFragment>(previous_result_.GetPhysicalFragment());

  for (const auto& child_link : previous_fragment.Children()) {
    const auto& child_fragment = *child_link.get();

    // We'll add OOF-positioned candidates below.
    if (child_fragment.IsOutOfFlowPositioned())
      continue;

    // We don't need to relayout list-markers.
    if (child_fragment.IsListMarker()) {
      AddChildFragment(child_link, child_fragment);
      continue;
    }

    // Add the (potentially updated) layout result.
    const LayoutResult* result =
        BlockNode(To<LayoutBox>(child_fragment.GetMutableLayoutObject()))
            .SimplifiedLayout(child_fragment);

    // The child may have failed "simplified" layout! (Due to adding/removing
    // scrollbars). In this case we also return a nullptr, indicating a full
    // layout is required.
    if (!result)
      return nullptr;

    const MarginStrut end_margin_strut = result->EndMarginStrut();
    // No margins should pierce outside formatting-context roots.
    DCHECK(!result->GetPhysicalFragment().IsFormattingContextRoot() ||
           end_margin_strut.IsEmpty());

    AddChildFragment(child_link, result->GetPhysicalFragment(),
                     &end_margin_strut, result->IsSelfCollapsing());
  }

  // Iterate through all our OOF-positioned children and add them as candidates.
  for (LayoutInputNode child = Node().FirstChild(); child;
       child = child.NextSibling()) {
    if (!child.IsOutOfFlowPositioned())
      continue;

    container_builder_.AddOutOfFlowChildCandidate(
        To<BlockNode>(child), child.GetLayoutBox()->GetStaticPosition());
  }

  // Some layout types (grid) manually calculate their inflow-bounds rather
  // than use the value determined inside the builder. Just explicitly set this
  // from the previous fragment for all types.
  if (previous_fragment.InflowBounds()) {
    LogicalRect inflow_bounds =
        WritingModeConverter(writing_direction_,
                             previous_physical_container_size_)
            .ToLogical(*previous_fragment.InflowBounds());
    container_builder_.SetInflowBounds(inflow_bounds);
  }
  container_builder_.SetHasAdjoiningObjectDescendants(
      previous_fragment.HasAdjoiningObjectDescendants());
  container_builder_.SetMayHaveDescendantAboveBlockStart(
      previous_fragment.MayHaveDescendantAboveBlockStart());
  container_builder_.SetHasDescendantThatDependsOnPercentageBlockSize(
      previous_result_.HasDescendantThatDependsOnPercentageBlockSize());

  container_builder_.HandleOofsAndSpecialDescendants();

  return container_builder_.ToBoxFragment();
}

void SimplifiedLayoutAlgorithm::AddChildFragment(
    const PhysicalFragmentLink& old_fragment,
    const PhysicalFragment& new_fragment,
    const MarginStrut* margin_strut,
    bool is_self_collapsing) {
  DCHECK(old_fragment->Size() == new_fragment.Size());

  // Determine the previous position in the logical coordinate system.
  LogicalOffset child_offset =
      WritingModeConverter(writing_direction_,
                           previous_physical_container_size_)
          .ToLogical(old_fragment.Offset(), new_fragment.Size());
  // Any relative offset will have already been applied, avoid re-adding one.
  std::optional<LogicalOffset> relative_offset = LogicalOffset();

  // Add the new fragment to the builder.
  container_builder_.AddChild(new_fragment, child_offset, margin_strut,
                              is_self_collapsing, relative_offset);
}

}  // namespace mitto
