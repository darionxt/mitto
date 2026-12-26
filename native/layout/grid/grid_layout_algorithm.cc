// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/layout/grid/grid_layout_algorithm.h"

#include <algorithm>
#include <optional>
#include <utility>
#include <vector>

#include "base/check_op.h"
#include "base/containers/span.h"
#include "base/notreached.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/dom/heap_value_vector.h"
#include "mitto/dom/node.h"
#include "mitto/layout/constraint_space_builder.h"
#include "mitto/layout/disable_layout_side_effects_scope.h"
#include "mitto/layout/grid/grid_baseline_accumulator.h"
#include "mitto/layout/grid/grid_item.h"
#include "mitto/layout/grid/grid_layout_utils.h"
#include "mitto/layout/layout_utils.h"
#include "mitto/layout/length_utils.h"
#include "mitto/layout/logical_box_fragment.h"
#include "mitto/layout/relative_utils.h"

namespace mitto {

GridLayoutAlgorithm::GridLayoutAlgorithm(const LayoutAlgorithmParams& params)
    : LayoutAlgorithm(params) {
  DCHECK(params.space.IsNewFormattingContext());

  const auto& node = Node();
  const auto& constraint_space = GetConstraintSpace();
  const auto border_scrollbar_padding = BorderScrollbarPadding();

  // At various stages of the algorithm we need to know the grid available-size.
  // If it's initially indefinite, we need to know the min/max sizes as well.
  // Initialize all these to the same value.
  grid_available_size_ = grid_min_available_size_ = grid_max_available_size_ =
      ChildAvailableSize();
  ComputeAvailableSizes(border_scrollbar_padding, node, constraint_space,
                        container_builder_, grid_available_size_,
                        grid_min_available_size_, grid_max_available_size_);

  // If block-size containment applies compute the block-size ignoring
  // children (just based on the row definitions).
  if (grid_available_size_.block_size == kIndefiniteSize &&
      node.ShouldApplyBlockSizeContainment()) {
    contain_intrinsic_block_size_ = ComputeIntrinsicBlockSizeIgnoringChildren();

    // Resolve the block-size, and set the available sizes.
    const LayoutUnit block_size = ComputeBlockSizeForFragment(
        constraint_space, node, BorderPadding(), *contain_intrinsic_block_size_,
        container_builder_.InlineSize());

    grid_available_size_.block_size = grid_min_available_size_.block_size =
        grid_max_available_size_.block_size =
            (block_size - border_scrollbar_padding.BlockSum())
                .ClampNegativeToZero();
  }
}

const LayoutResult* GridLayoutAlgorithm::Layout() {
  // Blink lays out again without fragmentation where a grid asks for it;
  // mitto breaks no box across fragmentainers.
  return LayoutInternal();
}

const LayoutResult* GridLayoutAlgorithm::LayoutInternal() {
  // Blink delays the clamping of scroll offsets in a scope here. mitto needs
  // none, as it clamps them once the whole document is laid out.
  GridItems* grid_items = nullptr;
  LayoutUnit intrinsic_block_size;
  HeapValueVector<cppgc::Member<LayoutBox>> oof_children;

  // Blink resumes a grid that broke from the data of its break token, and
  // places its items fragment by fragment, which mitto does not do.
  const GridLayoutSubtree* layout_subtree =
      ComputeGridGeometry(&grid_items, &intrinsic_block_size, &oof_children);

  const auto* layout_data = layout_subtree->LayoutData();
  PlaceGridItems(*grid_items, *layout_subtree);

  const auto& node = Node();
  const auto& border_padding = BorderPadding();
  const auto& constraint_space = GetConstraintSpace();

  const auto block_size = ComputeBlockSizeForFragment(
      constraint_space, node, border_padding, intrinsic_block_size,
      container_builder_.InlineSize());

  // For scrollable overflow purposes grid is unique in that the "inflow-bounds"
  // are the size of the grid, and *not* where the inflow grid items are placed.
  // Explicitly set the inflow-bounds to the grid size.
  if (node.IsScrollContainer()) {
    LogicalOffset offset = {layout_data->Columns().GetSetOffset(0),
                            layout_data->Rows().GetSetOffset(0)};

    LogicalSize size = {layout_data->Columns().CalculateSetSpanSize(),
                        layout_data->Rows().CalculateSetSpanSize()};

    container_builder_.SetInflowBounds(LogicalRect(offset, size));
  }
  container_builder_.SetMayHaveDescendantAboveBlockStart(false);

  // Grid is slightly different to other layout modes in that the contents of
  // the grid won't change if the initial block size changes definiteness (for
  // example). We can safely mark ourselves as not having any children
  // dependent on the block constraints.
  container_builder_.SetHasDescendantThatDependsOnPercentageBlockSize(false);

  container_builder_.SetIntrinsicBlockSize(intrinsic_block_size);

  // When row-gap suppression occurs within a subgrid, the suppression affects
  // the subgrid’s intrinsic block size. However, if the total block size is not
  // updated to reflect this change, the subgrid will render incorrectly because
  // it will still occupy space that should have been accounted for via the
  // suppression. Hence, in such cases the total block size should be aligned
  // with the intrinsic block size after suppression, as this represents the
  // actual size of the subgrid once gap adjustments have been applied.
  if (node.HasCachedPlacementData() &&
      !node.CachedPlacementData().HasStandaloneAxis(
          GridTrackSizingDirection::kForRows)) {
    container_builder_.SetFragmentsTotalBlockSize(intrinsic_block_size);
  } else {
    container_builder_.SetFragmentsTotalBlockSize(block_size);
  }

  if (!oof_children.empty()) {
    PlaceOutOfFlowItems(*layout_data, block_size, oof_children);
  }

  // Store grid layout data for use in computed style and devtools.
  container_builder_.SetGridLayoutData(layout_data);

  SetReadingFlowNodes(*grid_items);

  container_builder_.HandleOofsAndSpecialDescendants();
  return container_builder_.ToBoxFragment();
}

MinMaxSizesResult GridLayoutAlgorithm::ComputeMinMaxSizes(
    const MinMaxSizesInput&) {
  const auto& node = Node();
  const LayoutUnit override_intrinsic_inline_size =
      node.OverrideIntrinsicContentInlineSize();

  auto FixedMinMaxSizes = [&](LayoutUnit size) -> MinMaxSizesResult {
    size += BorderScrollbarPadding().InlineSum();
    return {{size, size}, /* depends_on_block_constraints */ false};
  };

  if (override_intrinsic_inline_size != kIndefiniteSize) {
    return FixedMinMaxSizes(override_intrinsic_inline_size);
  }

  if (const auto* layout_subtree =
          GetGridLayoutSubtreeOf(GetConstraintSpace())) {
    return FixedMinMaxSizes(
        layout_subtree->LayoutData()->Columns().CalculateSetSpanSize());
  }

  // If we have inline size containment ignore all children.
  const auto line_resolver = BuildGridLineResolver();
  auto grid_sizing_tree =
      node.ShouldApplyInlineSizeContainment()
          ? BuildGridSizingTreeIgnoringChildren<GridLayoutAlgorithm>(
                *this, line_resolver)
          : BuildGridSizingTree<GridLayoutAlgorithm>(*this, line_resolver);

  bool depends_on_block_constraints = false;
  auto ComputeTotalColumnSize =
      [&](SizingConstraint sizing_constraint) -> LayoutUnit {
    InitializeTrackSizes(&grid_sizing_tree);

    bool needs_additional_pass = false;
    CompleteTrackSizingAlgorithm(kForColumns, sizing_constraint,
                                 &grid_sizing_tree, &needs_additional_pass);

    const bool needs_additional_pass_for_column_subtree =
        grid_sizing_tree.HasSubgridWithIndefiniteStandaloneAxis() &&
        grid_sizing_tree.HasBlockSizeDependentGridItem();

    if (needs_additional_pass ||
        grid_sizing_tree.HasBlockSizeDependentGridItem()) {
      // If we need to calculate the row geometry, then we have a dependency on
      // our block constraints.
      depends_on_block_constraints = true;
      CompleteTrackSizingAlgorithm(kForRows, sizing_constraint,
                                   &grid_sizing_tree, &needs_additional_pass);

      if (needs_additional_pass || needs_additional_pass_for_column_subtree) {
        InitializeTrackSizes(&grid_sizing_tree, kForColumns);
        CompleteTrackSizingAlgorithm(kForColumns, sizing_constraint,
                                     &grid_sizing_tree);
      }
    }
    return grid_sizing_tree.LayoutData().Columns().CalculateSetSpanSize();
  };

  // If we have text within "auto" column (or similar), it is sized at both
  // min-content and max-content within the `ComputeTotalColumnSize` passes.
  //
  // This will result in two different *row* sizes (min-content having a larger
  // size than max-content).
  //
  // Additionally if we have something with an aspect-ratio, we will trigger
  // the additional pass logic, and as a result can cause the min-content to be
  // larger than the max-content. Encompass in this situation.
  MinMaxSizes sizes;
  sizes.max_size = ComputeTotalColumnSize(SizingConstraint::kMaxContent);
  sizes.Encompass(ComputeTotalColumnSize(SizingConstraint::kMinContent));
  sizes += BorderScrollbarPadding().InlineSum();
  return {sizes, depends_on_block_constraints};
}

MinMaxSizes GridLayoutAlgorithm::ComputeSubgridMinMaxSizes(
    const GridSizingSubtree& sizing_subtree) const {
  DCHECK(sizing_subtree.HasValidRootFor(Node()));

  return {ComputeSubgridIntrinsicSize(sizing_subtree, kForColumns,
                                      SizingConstraint::kMinContent),
          ComputeSubgridIntrinsicSize(sizing_subtree, kForColumns,
                                      SizingConstraint::kMaxContent)};
}

LayoutUnit GridLayoutAlgorithm::ComputeSubgridIntrinsicBlockSize(
    const GridSizingSubtree& sizing_subtree) const {
  DCHECK(sizing_subtree.HasValidRootFor(Node()));

  return ComputeSubgridIntrinsicSize(sizing_subtree, kForRows,
                                     SizingConstraint::kMaxContent);
}

const GridLayoutSubtree* GridLayoutAlgorithm::ComputeGridGeometry(
    GridItems** grid_items,
    LayoutUnit* intrinsic_block_size,
    HeapValueVector<cppgc::Member<LayoutBox>>* oof_children) {
  DCHECK(grid_items && !*grid_items);
  DCHECK(intrinsic_block_size);
  DCHECK(oof_children);

  DCHECK_NE(grid_available_size_.inline_size, kIndefiniteSize);

  const auto& node = Node();
  const auto& constraint_space = GetConstraintSpace();
  const auto& border_scrollbar_padding = BorderScrollbarPadding();

  auto CalculateIntrinsicBlockSize = [&](const GridItems& grid_items,
                                         const GridLayoutData& layout_data) {
    if (contain_intrinsic_block_size_) {
      return *contain_intrinsic_block_size_;
    }

    auto intrinsic_block_size = layout_data.Rows().CalculateSetSpanSize() +
                                border_scrollbar_padding.BlockSum();

    // TODO(layout-dev): This isn't great but matches legacy. Ideally this
    // would only apply when we have only flexible track(s).
    if (grid_items.IsEmpty() && node.HasLineIfEmpty()) {
      intrinsic_block_size = std::max(
          intrinsic_block_size, border_scrollbar_padding.BlockSum() +
                                    node.EmptyLineBlockSize(GetBreakToken()));
    }

    return ClampIntrinsicBlockSize(constraint_space, node, GetBreakToken(),
                                   border_scrollbar_padding,
                                   intrinsic_block_size);
  };

  // If we have a layout subtree in the constraint space, it means we are in a
  // subgrid whose geometry is already computed. We can exit early by simply
  // copying the layout data and constructing our grid items.
  //
  // `parent_is_auto_placed` is set to false because at this point, track sizing
  // has completed, so if we are in a nested grid lanes container, sizing and
  // explicit placement information within this subgrid are known and accurate.
  if (const auto* layout_subtree = GetGridLayoutSubtreeOf(constraint_space)) {
    const auto* layout_data = layout_subtree->LayoutData();

    if (!node.ChildLayoutBlockedByDisplayLock()) {
      bool must_invalidate_placement_cache = false;
      *grid_items = node.ConstructGridItems(
          node.CachedLineResolver(), &must_invalidate_placement_cache,
          /*parent_is_auto_placed=*/false, oof_children);

      DCHECK(!must_invalidate_placement_cache)
          << "We shouldn't need to invalidate the placement cache if we relied "
             "on the cached line resolver; it must produce the same placement.";

      GridTrackSizingAlgorithm::CacheGridItemsProperties(layout_data->Columns(),
                                                         *grid_items);
      GridTrackSizingAlgorithm::CacheGridItemsProperties(layout_data->Rows(),
                                                         *grid_items);
    }

    *intrinsic_block_size =
        CalculateIntrinsicBlockSize(**grid_items, *layout_data);
    return layout_subtree;
  }

  const auto line_resolver = BuildGridLineResolver();
  auto grid_sizing_tree =
      node.ChildLayoutBlockedByDisplayLock()
          ? BuildGridSizingTreeIgnoringChildren<GridLayoutAlgorithm>(
                *this, line_resolver)
          : BuildGridSizingTree<GridLayoutAlgorithm>(*this, line_resolver,
                                                     oof_children);

  InitializeTrackSizes(&grid_sizing_tree);

  bool needs_additional_pass = false;
  CompleteTrackSizingAlgorithm(kForColumns, SizingConstraint::kLayout,
                               &grid_sizing_tree, &needs_additional_pass);
  CompleteTrackSizingAlgorithm(kForRows, SizingConstraint::kLayout,
                               &grid_sizing_tree, &needs_additional_pass);

  const auto& layout_data = grid_sizing_tree.LayoutData();
  *intrinsic_block_size =
      CalculateIntrinsicBlockSize(grid_sizing_tree.GetGridItems(), layout_data);

  const auto& container_style = Style();
  const bool applies_auto_min_size =
      !container_style.AspectRatio().IsAuto() &&
      !container_style.IsOverflowValueScrollableBlock() &&
      container_style.LogicalMinHeight().HasAuto();

  if (grid_available_size_.block_size == kIndefiniteSize ||
      applies_auto_min_size) {
    const auto block_size = ComputeBlockSizeForFragment(
        constraint_space, node, BorderPadding(), *intrinsic_block_size,
        container_builder_.InlineSize());

    DCHECK_NE(block_size, kIndefiniteSize);

    grid_available_size_.block_size = grid_min_available_size_.block_size =
        grid_max_available_size_.block_size =
            (block_size - border_scrollbar_padding.BlockSum())
                .ClampNegativeToZero();

    needs_additional_pass |= NeedsAdditionalLayoutPass(
        container_style, constraint_space, node, BorderPadding(),
        layout_data.SizingCollection(kForRows),
        container_builder_.InlineSize());

    // After resolving the block-size, if we don't need to rerun the track
    // sizing algorithm, simply apply any content alignment to its rows.
    if (!needs_additional_pass && container_style.AlignContent() !=
                                      ComputedStyle::Initial().AlignContent()) {
      auto& track_collection = layout_data.SizingCollection(kForRows);

      // Re-compute the row geometry now that we resolved the available block
      // size. "align-content: space-evenly", etc, require the resolved size.
      auto first_set_geometry =
          GridTrackSizingAlgorithm::ComputeFirstSetGeometry(
              track_collection, container_style, grid_available_size_,
              border_scrollbar_padding);

      track_collection.FinalizeSetsGeometry(first_set_geometry.start_offset,
                                            first_set_geometry.gutter_size);
    }
  }

  if (needs_additional_pass) {
    InitializeTrackSizes(&grid_sizing_tree, kForColumns);
    CompleteTrackSizingAlgorithm(kForColumns, SizingConstraint::kLayout,
                                 &grid_sizing_tree);

    InitializeTrackSizes(&grid_sizing_tree, kForRows);
    CompleteTrackSizingAlgorithm(kForRows, SizingConstraint::kLayout,
                                 &grid_sizing_tree);
  } else if (grid_sizing_tree.HasSubgridWithIndefiniteStandaloneAxis() &&
             grid_sizing_tree.HasBlockSizeDependentGridItem()) {
    // If any subgrid in the tree has an indefinite standalone-axis track
    // collection at first-pass init, item contributions that fed into the
    // initial column sizing were computed against indefinite subgrid rows.
    // The first kForRows pass has now sized those subgrid standalone tracks,
    // so re-run only the column pass with the now-resolved row sizes.
    InitializeTrackSizes(&grid_sizing_tree, kForColumns);
    CompleteTrackSizingAlgorithm(kForColumns, SizingConstraint::kLayout,
                                 &grid_sizing_tree);
  }

  // A standalone subgrid's baseline depends on its own children (which may be
  // nested subgrids), so it can't be resolved until those are finalized. Run a
  // bottom-up pass first: by resolving the innermost subgrids first, every grid
  // has its standalone-axis subgrid baselines populated before the final
  // top-down pass measures it.
  if (grid_sizing_tree.HasDeferredSubgridBaseline()) {
    ResolveBaselinesInStandaloneAxes(GridSizingSubtree(&grid_sizing_tree),
                                     &grid_sizing_tree,
                                     SizingConstraint::kLayout);
  }

  // Calculate final alignment baselines of the entire grid sizing tree.
  if (grid_sizing_tree.HasBaselines()) {
    CompleteFinalBaselineAlignment(&grid_sizing_tree);
  }

  *grid_items = &grid_sizing_tree.GetGridItems();

  grid_sizing_tree.ReleaseTrackSizingData();

  return bindings::MakeGarbageCollected<GridLayoutSubtree>(
      grid_sizing_tree.FinalizeTree());
}

LayoutUnit GridLayoutAlgorithm::ComputeIntrinsicBlockSizeIgnoringChildren()
    const {
  const auto& node = Node();
  const LayoutUnit override_intrinsic_block_size =
      node.OverrideIntrinsicContentBlockSize();
  DCHECK(node.ShouldApplyBlockSizeContainment());

  // First check 'contain-intrinsic-size'.
  if (override_intrinsic_block_size != kIndefiniteSize) {
    return BorderScrollbarPadding().BlockSum() + override_intrinsic_block_size;
  }

  const auto line_resolver = BuildGridLineResolver();
  auto grid_sizing_tree =
      BuildGridSizingTreeIgnoringChildren<GridLayoutAlgorithm>(*this,
                                                               line_resolver);

  InitializeTrackSizes(&grid_sizing_tree, kForRows);
  CompleteTrackSizingAlgorithm(kForRows, SizingConstraint::kLayout,
                               &grid_sizing_tree);

  return grid_sizing_tree.LayoutData().Rows().CalculateSetSpanSize() +
         BorderScrollbarPadding().BlockSum();
}

namespace {

LayoutUnit Baseline(const GridItemData& grid_item,
                    const GridLayoutData& layout_data,
                    GridTrackSizingDirection track_direction) {
  return GetTrackBaseline(grid_item, layout_data, track_direction);
}

LayoutUnit ComputeBlockSizeForSubgrid(const GridSizingSubtree& sizing_subtree,
                                      const GridItemData& subgrid_data,
                                      const ConstraintSpace& space) {
  DCHECK(sizing_subtree);
  DCHECK(subgrid_data.IsSubgrid());

  const auto& node = To<GridNode>(subgrid_data.node);
  return ComputeBlockSizeForFragment(
      space, node,
      ComputeBorders(space, node) + ComputePadding(space, node.Style()),
      node.ComputeSubgridIntrinsicBlockSize(sizing_subtree, space),
      space.AvailableSize().inline_size);
}

}  // namespace

LayoutUnit GridLayoutAlgorithm::ContributionSizeForGridItem(
    const GridSizingSubtree& sizing_subtree,
    GridItemContributionType contribution_type,
    GridTrackSizingDirection track_direction,
    SizingConstraint sizing_constraint,
    GridItemData* grid_item) const {
  DCHECK(grid_item);
  DCHECK(grid_item->IsConsideredForSizing(track_direction));

  const auto& node = grid_item->node;
  const auto& item_style = node.Style();
  const auto& constraint_space = GetConstraintSpace();

  const bool is_for_columns = track_direction == kForColumns;
  const bool is_parallel_with_track_direction =
      is_for_columns == grid_item->is_parallel_with_root_grid;

  const auto writing_mode = constraint_space.GetWritingMode();
  const auto subgridded_item =
      grid_item->is_subgridded_to_parent_grid
          ? sizing_subtree.LookupSubgriddedItemData(*grid_item)
          : SubgriddedItemData(*grid_item, &sizing_subtree.LayoutData(),
                               writing_mode);

  // TODO(ikilpatrick): We'll need to record if any child used an indefinite
  // size for its contribution, such that we can then do the 2nd pass on the
  // track-sizing algorithm.
  const auto space =
      CreateConstraintSpaceForMeasure(subgridded_item, track_direction);

  LayoutUnit baseline_shim;
  auto CalculateBaselineShim = [&](LayoutUnit baseline) -> void {
    const auto track_baseline =
        Baseline(*grid_item, sizing_subtree.LayoutData(), track_direction);

    if (track_baseline == LayoutUnit::Min()) {
      return;
    }

    const auto extra_margin = GetExtraMarginForBaseline(
        ComputeMarginsFor(space, item_style,
                          grid_item->BaselineWritingDirection(track_direction)),
        subgridded_item, track_direction, writing_mode);

    // Determine the delta between the baselines; subtract out the margin so it
    // doesn't get added a second time at the end of this method.
    baseline_shim = track_baseline - baseline - extra_margin;
  };

  auto MinMaxSizesFunc = [&](SizeType type) -> MinMaxSizesResult {
    if (grid_item->IsSubgrid()) {
      return To<GridNode>(node).ComputeSubgridMinMaxSizes(
          sizing_subtree.SubgridSizingSubtree(*grid_item), space);
    }
    return node.ComputeMinMaxSizes(item_style.GetWritingMode(), type, space,
                                   MinMaxSizesInput::Unconstrained());
  };

  auto MinOrMaxContentSize = [&](bool is_min_content) -> LayoutUnit {
    const auto result = ComputeMinAndMaxContentContributionForSelf(
        node, space, MinMaxSizesFunc);

    // The min/max contribution may depend on the block-size of the grid-area:
    // <div style="display: inline-grid; grid-template-columns: auto auto;">
    //   <div style="height: 100%">
    //     <img style="height: 50%;" />
    //   </div>
    //   <div>
    //     <div style="height: 100px;"></div>
    //   </div>
    // </div>
    // Mark ourselves as requiring an additional pass to re-resolve the column
    // tracks for this case.
    if (grid_item->is_parallel_with_root_grid &&
        result.depends_on_block_constraints) {
      grid_item->is_sizing_dependent_on_block_size = true;
      sizing_subtree.SetHasBlockSizeDependentGridItem();
    }

    const auto content_size =
        is_min_content ? result.sizes.min_size : result.sizes.max_size;

    if (grid_item->IsBaselineAligned(track_direction)) {
      CalculateBaselineShim(GetSynthesizedLogicalBaseline(
          *grid_item, content_size, track_direction));
    }
    return content_size + baseline_shim;
  };

  auto MinContentSize = [&]() -> LayoutUnit {
    return MinOrMaxContentSize(/*is_min_content=*/true);
  };
  auto MaxContentSize = [&]() -> LayoutUnit {
    return MinOrMaxContentSize(/*is_min_content=*/false);
  };

  // This function will determine the correct block-size of a grid-item.
  // TODO(ikilpatrick): This should try and skip layout when possible. Notes:
  //  - We'll need to do a full layout for tables.
  //  - We'll need special logic for replaced elements.
  //  - We'll need to respect the aspect-ratio when appropriate.
  auto BlockContributionSize = [&]() -> LayoutUnit {
    DCHECK(!is_parallel_with_track_direction);

    if (grid_item->IsSubgrid()) {
      return ComputeBlockSizeForSubgrid(
          sizing_subtree.SubgridSizingSubtree(*grid_item), *grid_item, space);
    }

    // TODO(ikilpatrick): This check is potentially too broad, i.e. a fixed
    // inline size with no %-padding doesn't need the additional pass.
    if (is_for_columns) {
      grid_item->is_sizing_dependent_on_block_size = true;
      sizing_subtree.SetHasBlockSizeDependentGridItem();
    }

    const LayoutResult* result = nullptr;
    if (space.AvailableSize().inline_size == kIndefiniteSize) {
      // If we are orthogonal grid item, resolving against an indefinite size,
      // set our inline size to our max-content contribution size.
      const auto fallback_space = CreateConstraintSpaceForMeasure(
          subgridded_item, track_direction,
          /*opt_fixed_inline_size=*/MaxContentSize());

      result = LayoutGridItemForMeasure(*grid_item, fallback_space,
                                        sizing_constraint);
    } else {
      result = LayoutGridItemForMeasure(*grid_item, space, sizing_constraint);
    }

    LogicalBoxFragment baseline_fragment(
        grid_item->BaselineWritingDirection(track_direction),
        To<PhysicalBoxFragment>(result->GetPhysicalFragment()));

    if (grid_item->IsBaselineAligned(track_direction)) {
      CalculateBaselineShim(GetLogicalBaseline(
          baseline_fragment, grid_item->parent_grid_font_baseline,
          grid_item->IsLastBaselineSpecified(track_direction)));
    }
    return baseline_fragment.BlockSize() + baseline_shim;
  };

  const auto& track_collection = is_for_columns
                                     ? subgridded_item.Columns(writing_mode)
                                     : subgridded_item.Rows(writing_mode);

  const auto margins = ComputeMarginsFor(
      space, item_style, constraint_space.GetWritingDirection());
  const auto& [begin_set_index, end_set_index] =
      subgridded_item->SetIndices(track_collection.Direction());

  const auto margin_sum =
      (is_for_columns ? margins.InlineSum() : margins.BlockSum()) +
      track_collection.StartExtraMargin(begin_set_index) +
      track_collection.EndExtraMargin(end_set_index);

  LayoutUnit contribution;
  switch (contribution_type) {
    case GridItemContributionType::kForContentBasedMinimums:
    case GridItemContributionType::kForIntrinsicMaximums:
      contribution = is_parallel_with_track_direction ? MinContentSize()
                                                      : BlockContributionSize();
      break;
    case GridItemContributionType::kForIntrinsicMinimums: {
      // See https://drafts.csswg.org/css-grid/#min-size-auto for more details
      // on the special logic applied for intrinsic minimums.
      //
      // Per the spec link above, we apply the automatic min when:
      // - it spans at least one track in that axis whose min track sizing
      // function is auto.
      // - if it spans more than one track in that axis, none of those tracks
      // are flexible.
      const bool special_spanning_criteria =
          !grid_item->IsSpanningAutoMinimumTrack(track_direction) ||
          (grid_item->IsSpanningFlexibleTrack(track_direction) &&
           grid_item->SpanSize(track_direction) > 1);

      auto min_content_contribution = [&]() -> LayoutUnit {
        return is_parallel_with_track_direction ? MinContentSize()
                                                : BlockContributionSize();
      };
      auto max_content_contribution = [&]() -> LayoutUnit {
        return is_parallel_with_track_direction ? MaxContentSize()
                                                : BlockContributionSize();
      };

      auto subgrid_minmax_sizes = [&]() -> MinMaxSizesResult {
        CHECK(grid_item->IsSubgrid());
        const GridSizingSubtree& subgrid_sizing_subtree =
            sizing_subtree.SubgridSizingSubtree(*grid_item);
        if (subgrid_sizing_subtree.LayoutData().IsSubgridWithStandaloneAxis(
                kForColumns)) {
          return To<GridNode>(node).ComputeSubgridMinMaxSizes(
              subgrid_sizing_subtree, space);
        }
        return MinMaxSizesResult();
      };

      bool maybe_clamp = false;
      contribution = CalculateIntrinsicMinimumContribution(
          is_parallel_with_track_direction, special_spanning_criteria,
          min_content_contribution, max_content_contribution,
          subgrid_minmax_sizes, space, grid_item, maybe_clamp);

      if (!maybe_clamp) {
        break;
      }

      // Further clamp the minimum size to less than or equal to the
      // stretch fit into the grid area’s maximum size in that dimension,
      // as represented by the sum of those grid tracks’ max track sizing
      // functions plus any intervening fixed gutters.
      auto spanned_tracks_definite_max_size =
          track_collection.CalculateSetSpanSize(begin_set_index, end_set_index);
      if (spanned_tracks_definite_max_size != kIndefiniteSize) {
        contribution += margin_sum;
        const auto border_padding =
            ComputeBorders(space, node) + ComputePadding(space, item_style);
        const auto border_padding_sum = is_parallel_with_track_direction
                                            ? border_padding.InlineSum()
                                            : border_padding.BlockSum();

        contribution = ClampIntrinsicMinSize(
            contribution,
            /*min_clamp_size=*/margin_sum + baseline_shim + border_padding_sum,
            spanned_tracks_definite_max_size);
        contribution -= margin_sum;
      }
      break;
    }
    case GridItemContributionType::kForMaxContentMinimums:
    case GridItemContributionType::kForMaxContentMaximums:
      contribution = is_parallel_with_track_direction ? MaxContentSize()
                                                      : BlockContributionSize();
      break;
    case GridItemContributionType::kForFreeSpace:
      NOTREACHED() << "`kForFreeSpace` should only be used to distribute extra "
                      "space in maximize tracks and stretch auto tracks steps.";
  }
  return (contribution + margin_sum).ClampNegativeToZero();
}

void GridLayoutAlgorithm::BuildSizingCollection(
    GridTrackSizingDirection track_direction,
    const GridLineResolver& line_resolver,
    GridItems& grid_items,
    GridLayoutData& layout_data,
    SizingConstraint sizing_constraint,
    bool needs_intrinsic_track_size) const {
  uint32_t start_offset = 0;
  if (Node().HasCachedPlacementData()) {
    start_offset = Node().CachedPlacementData().StartOffset(track_direction);
  }

  GridRangeBuilder range_builder(Style(), track_direction,
                                 line_resolver.AutoRepetitions(track_direction),
                                 start_offset);

  bool must_create_baselines = false;
  for (auto& grid_item : grid_items.IncludeSubgriddedItems()) {
    if (grid_item.IsConsideredForSizing(track_direction)) {
      must_create_baselines |= grid_item.IsBaselineSpecified(track_direction);
    }

    if (grid_item.MustCachePlacementIndices(track_direction)) {
      auto& range_indices = grid_item.RangeIndices(track_direction);
      range_builder.EnsureTrackCoverage(grid_item.StartLine(track_direction),
                                        grid_item.SpanSize(track_direction),
                                        &range_indices.begin,
                                        &range_indices.end);
    }
  }

  layout_data.SetTrackCollection(
      bindings::MakeGarbageCollected<GridSizingTrackCollection>(
          range_builder.FinalizeRanges(), track_direction));
  if (must_create_baselines) {
    layout_data.CreateBaselines(track_direction);
  }
}

GridLineResolver GridLayoutAlgorithm::BuildGridLineResolver(
    const GridArea& subgrid_area,
    const GridLineResolver* opt_parent_line_resolver) const {
  const auto& style = Style();
  const auto column_auto_repetitions =
      ComputeAutomaticRepetitions(subgrid_area.columns, kForColumns);
  const auto row_auto_repetitions =
      ComputeAutomaticRepetitions(subgrid_area.rows, kForRows);

  if (opt_parent_line_resolver) {
    return GridLineResolver(style, *opt_parent_line_resolver, subgrid_area,
                            column_auto_repetitions, row_auto_repetitions);
  }
  return GridLineResolver(style, column_auto_repetitions, row_auto_repetitions);
}

// https://drafts.csswg.org/css-grid-2/#auto-repeat
uint32_t GridLayoutAlgorithm::ComputeAutomaticRepetitions(
    const GridSpan& subgrid_span,
    GridTrackSizingDirection track_direction) const {
  const bool is_for_columns = track_direction == kForColumns;

  const auto& style = Style();
  const auto& computed_track_list =
      is_for_columns ? style.GridTemplateColumns() : style.GridTemplateRows();
  const auto& track_list = computed_track_list.track_list;

  if (!track_list.HasAutoRepeater()) {
    return 0;
  }

  // Subgrids compute auto repetitions differently than standalone grids.
  // See https://drafts.csswg.org/css-grid-2/#auto-repeat.
  if (computed_track_list.is_subgrid) {
    if (subgrid_span.IsIndefinite()) {
      // From https://drafts.csswg.org/css-grid-2/#subgrid-listing
      // "If there is no parent grid, ..., the used value is the initial
      // value, 'none', and the grid container is not a subgrid.
      return 0;
    }

    return ComputeAutomaticRepetitionsForSubgrid(subgrid_span.IntegerSpan(),
                                                 track_direction);
  }

  const LayoutUnit gutter_size = GridTrackSizingAlgorithm::CalculateGutterSize(
      style, grid_available_size_, track_direction);

  return CalculateAutomaticRepetitions(
      track_list, gutter_size,
      is_for_columns ? grid_available_size_.inline_size
                     : grid_available_size_.block_size,
      is_for_columns ? grid_min_available_size_.inline_size
                     : grid_min_available_size_.block_size,
      is_for_columns ? grid_max_available_size_.inline_size
                     : grid_max_available_size_.block_size);
}

uint32_t GridLayoutAlgorithm::ComputeAutomaticRepetitionsForSubgrid(
    uint32_t subgrid_span_size,
    GridTrackSizingDirection track_direction) const {
  // "On a subgridded axis, the auto-fill keyword is only valid once per
  // <line-name-list>, and repeats enough times for the name list to match the
  // subgrid’s specified grid span (falling back to 0 if the span is already
  // fulfilled).
  // https://drafts.csswg.org/css-grid-2/#auto-repeat
  const auto& computed_track_list = (track_direction == kForColumns)
                                        ? Style().GridTemplateColumns()
                                        : Style().GridTemplateRows();
  const auto& track_list = computed_track_list.track_list;
  DCHECK(track_list.HasAutoRepeater());

  const uint32_t non_auto_repeat_line_count =
      track_list.NonAutoRepeatLineCount();

  if (non_auto_repeat_line_count > subgrid_span_size) {
    // No more room left for auto repetitions due to the number of non-auto
    // repeat named grid lines (the span is already fulfilled).
    return 0;
  }

  const uint32_t tracks_per_repeat = track_list.AutoRepeatTrackCount();
  if (tracks_per_repeat > subgrid_span_size) {
    // No room left for auto repetitions because each repetition is too large.
    return 0;
  }

  const uint32_t tracks_left_over_for_auto_repeat =
      subgrid_span_size - non_auto_repeat_line_count + 1;
  DCHECK_GT(tracks_per_repeat, 0u);
  return static_cast<uint32_t>(
      std::floor(tracks_left_over_for_auto_repeat / tracks_per_repeat));
}

void GridLayoutAlgorithm::ComputeGridItemBaselines(
    const GridLayoutTree* layout_tree,
    const GridSizingSubtree& sizing_subtree,
    GridTrackSizingDirection track_direction,
    SizingConstraint sizing_constraint,
    BaselineCollectionPhase phase,
    bool is_measure_after_layout) const {
  auto& layout_data = sizing_subtree.LayoutData();

  if (!layout_data.HasBaselines(track_direction)) {
    return;
  }

  auto& track_collection = sizing_subtree.SizingCollection(track_direction);
  const auto writing_mode = GetConstraintSpace().GetWritingMode();

  // The bottom-up phase (`kBaselinesForStandaloneAxes`) accumulates subgrid
  // baselines on top of the values from the previous baseline calculation pass
  // during track sizing, so it must not reset them.
  if (phase != BaselineCollectionPhase::kBaselinesForStandaloneAxes) {
    layout_data.ResetBaselines(track_direction, track_collection.GetSetCount());
  }

  for (auto& grid_item :
       sizing_subtree.GetGridItems().IncludeSubgriddedItems()) {
    if (!grid_item.IsBaselineSpecified(track_direction) ||
        !grid_item.IsConsideredForSizing(track_direction)) {
      continue;
    }

    // The standalone-axes phase only fills in subgrid items and skips all leaf
    // nodes.
    if (phase == BaselineCollectionPhase::kBaselinesForStandaloneAxes &&
        !grid_item.IsSubgrid()) {
      continue;
    }

    GridLayoutSubtree* subgrid_layout_subtree = nullptr;
    if (grid_item.IsSubgrid()) {
      // The standalone-axes phase re-finalizes only the current subtree, so the
      // `layout_tree` passed in here is that subtree with its root at index 0;
      // rebase the subgrid's absolute index to a subtree-relative one.
      const uint32_t subgrid_index =
          phase == BaselineCollectionPhase::kBaselinesForStandaloneAxes
              ? sizing_subtree.LookupSubgridSubtreeIndex(grid_item)
              : sizing_subtree.LookupSubgridIndex(grid_item);
      subgrid_layout_subtree =
          bindings::MakeGarbageCollected<GridLayoutSubtree>(layout_tree,
                                                            subgrid_index);

      if (subgrid_layout_subtree->HasUnresolvedGeometry()) {
        // A subgrid's geometry can only be unresolved during the track-sizing
        // phase; by the standalone-axes and final phases the sizing tree has
        // been finalized, so every subgrid subtree is fully resolved.
        CHECK_EQ(phase, BaselineCollectionPhase::kBaselinesForTrackSizing);
        // Laying out a nested subgrid relies on its layout subtree geometry
        // being fully resolved; otherwise it can't resolve its intrinsic sizes,
        // so its baseline is deferred here. Flag the tree so the bottom-up
        // standalone-axis pass resolves this subgrid's baseline and propagates
        // it up to the ancestors that measure it.
        sizing_subtree.SetHasDeferredSubgridBaseline();
        continue;
      }
    }

    const auto subgridded_item =
        grid_item.is_subgridded_to_parent_grid
            ? sizing_subtree.LookupSubgriddedItemData(grid_item)
            : SubgriddedItemData(grid_item, &sizing_subtree.LayoutData(),
                                 writing_mode);

    // When we are performing track-sizing use the "measure" space (e.g. only
    // sets constraints in one axis). When computing the final baselines use
    // the "layout" space (settings constraints in both axes).
    // This means the space is consistent for the phase we are in.
    const auto space =
        phase == BaselineCollectionPhase::kBaselinesForTrackSizing
            ? CreateConstraintSpaceForMeasure(subgridded_item, track_direction)
            : CreateConstraintSpaceForLayout(subgridded_item,
                                             subgrid_layout_subtree);

    // Skip this item if we aren't able to resolve our inline size.
    if (CalculateInitialFragmentGeometry(space, grid_item.node,
                                         /* break_token */ nullptr)
            .border_box_size.inline_size == kIndefiniteSize) {
      continue;
    }

    const auto* result = LayoutGridItemForMeasure(
        grid_item, space, sizing_constraint, is_measure_after_layout);

    MeasureAndStoreItemBaseline(
        *result, grid_item, subgridded_item, space, track_direction,
        grid_item.parent_grid_font_baseline, writing_mode, layout_data);
  }
}

void GridLayoutAlgorithm::InitializeTrackSizes(
    const GridSizingSubtree& sizing_subtree,
    const SubgriddedItemData& opt_subgrid_data,
    const std::optional<GridTrackSizingDirection>& opt_track_direction) const {
  DCHECK(sizing_subtree.HasValidRootFor(Node()));

  auto& grid_items = sizing_subtree.GetGridItems();
  auto& layout_data = sizing_subtree.LayoutData();
  const ComputedStyle& style = Style();
  const BoxStrut& border_scrollbar_padding = BorderScrollbarPadding();

  auto InitAndCacheTrackSizes = [&](GridTrackSizingDirection track_direction) {
    InitializeTrackCollection(opt_subgrid_data, style, GetConstraintSpace(),
                              border_scrollbar_padding, GetGridAvailableSize(),
                              track_direction, &layout_data);

    if (layout_data.HasSubgriddedAxis(track_direction)) {
      const auto& track_collection = (track_direction == kForColumns)
                                         ? layout_data.Columns()
                                         : layout_data.Rows();
      for (auto& grid_item : grid_items) {
        grid_item.ComputeSetIndices(track_collection);
      }
    } else {
      auto& track_collection = layout_data.SizingCollection(track_direction);
      GridTrackSizingAlgorithm::CacheGridItemsProperties(track_collection,
                                                         &grid_items);

      // If all tracks have a definite size upfront, we can use the current set
      // sizes as the used track sizes (applying alignment, if present).
      if (!track_collection.HasNonDefiniteTrack()) {
        auto first_set_geometry =
            GridTrackSizingAlgorithm::ComputeFirstSetGeometry(
                track_collection, style, grid_available_size_,
                border_scrollbar_padding);

        track_collection.FinalizeSetsGeometry(first_set_geometry.start_offset,
                                              first_set_geometry.gutter_size);
      } else {
        if (opt_subgrid_data) {
          sizing_subtree.SetSubgridHasIndefiniteStandaloneAxis();
        }

        track_collection.CacheInitializedSetsGeometry(
            (track_direction == kForColumns)
                ? border_scrollbar_padding.inline_start
                : border_scrollbar_padding.block_start);
      }

      if (layout_data.HasBaselines(track_direction)) {
        layout_data.ResetBaselines(track_direction,
                                   track_collection.GetSetCount());
      }
    }
  };

  if (opt_track_direction) {
    InitAndCacheTrackSizes(*opt_track_direction);
  } else {
    InitAndCacheTrackSizes(kForColumns);
    InitAndCacheTrackSizes(kForRows);
  }

  InitializeTrackSizesForEachSubgrid(sizing_subtree, *this,
                                     opt_track_direction);
}

void GridLayoutAlgorithm::InitializeTrackSizes(
    GridSizingTree* sizing_tree,
    const std::optional<GridTrackSizingDirection>& opt_track_direction) const {
  InitializeTrackSizes(GridSizingSubtree(sizing_tree),
                       /*opt_subgrid_data=*/kNoSubgriddedItemData,
                       opt_track_direction);
}

namespace {

struct BlockSizeDependentGridItem {
  GridItemIndices row_set_indices;
  LayoutUnit cached_block_size;
};

std::vector<BlockSizeDependentGridItem> BlockSizeDependentGridItems(
    const GridItems& grid_items,
    const GridSizingTrackCollection& track_collection) {
  DCHECK_EQ(track_collection.Direction(), kForRows);

  std::vector<BlockSizeDependentGridItem> dependent_items;
  dependent_items.reserve(grid_items.Size());

  // TODO(ethavar): We need to take into account the block size dependent
  // subgridded items that might change its contribution size in a nested
  // subgrid's standalone axis, but doing so implies a more refined change.
  // We'll revisit this issue in a later patch, in the meantime we simply
  // want to skip over subgridded items to avoid DCHECKs.
  for (const auto& grid_item : grid_items) {
    if (!grid_item.is_sizing_dependent_on_block_size) {
      continue;
    }

    const auto& set_indices = grid_item.SetIndices(kForRows);
    BlockSizeDependentGridItem dependent_item = {
        set_indices, track_collection.CalculateSetSpanSize(set_indices.begin,
                                                           set_indices.end)};
    dependent_items.emplace_back(std::move(dependent_item));
  }
  return dependent_items;
}

bool MayChangeBlockSizeDependentGridItemContributions(
    const std::vector<BlockSizeDependentGridItem>& dependent_items,
    const GridSizingTrackCollection& track_collection) {
  DCHECK_EQ(track_collection.Direction(), kForRows);

  for (const auto& grid_item : dependent_items) {
    const LayoutUnit block_size = track_collection.CalculateSetSpanSize(
        grid_item.row_set_indices.begin, grid_item.row_set_indices.end);

    DCHECK_NE(block_size, kIndefiniteSize);
    if (block_size != grid_item.cached_block_size) {
      return true;
    }
  }
  return false;
}

}  // namespace

void GridLayoutAlgorithm::ComputeUsedTrackSizes(
    const GridSizingSubtree& sizing_subtree,
    GridTrackSizingDirection track_direction,
    SizingConstraint sizing_constraint) const {
  DCHECK(sizing_subtree.HasValidRootFor(Node()));

  const auto& style = Style();
  auto& track_collection =
      sizing_subtree.LayoutData().SizingCollection(track_direction);
  track_collection.BuildSets(style, grid_available_size_);

  AccommodateSubgridExtraMargins(sizing_subtree, track_collection,
                                 track_direction);

  auto& grid_items = sizing_subtree.GetGridItems();
  GridTrackSizingAlgorithm(style, grid_available_size_,
                           grid_min_available_size_, sizing_constraint)
      .ComputeUsedTrackSizes(
          [&](GridItemContributionType contribution_type,
              GridItemData* grid_item) {
            return ContributionSizeForGridItem(
                sizing_subtree, contribution_type, track_direction,
                sizing_constraint, grid_item);
          },
          &track_collection, &grid_items);
}

void GridLayoutAlgorithm::CompleteTrackSizingAlgorithm(
    const GridSizingSubtree& sizing_subtree,
    const SubgriddedItemData& opt_subgrid_data,
    GridTrackSizingDirection track_direction,
    SizingConstraint sizing_constraint,
    bool* opt_needs_additional_pass) const {
  DCHECK(sizing_subtree.HasValidRootFor(Node()));

  auto& layout_data = sizing_subtree.LayoutData();
  const ComputedStyle& style = Style();
  const BoxStrut& border_scrollbar_padding = BorderScrollbarPadding();

  const bool is_for_columns = track_direction == kForColumns;
  const bool has_non_definite_track =
      is_for_columns ? layout_data.Columns().HasNonDefiniteTrack()
                     : layout_data.Rows().HasNonDefiniteTrack();

  if (has_non_definite_track) {
    if (layout_data.HasSubgriddedAxis(track_direction)) {
      // If we don't have a sizing collection for this axis, then we're in a
      // subgrid that must inherit the track collection of its parent grid.
      DCHECK(opt_subgrid_data.IsSubgrid());

      layout_data.SetTrackCollection(CreateSubgridTrackCollection(
          opt_subgrid_data, style, GetConstraintSpace(),
          border_scrollbar_padding, GetGridAvailableSize(), track_direction));
    } else {
      ComputeUsedTrackSizes(sizing_subtree, track_direction, sizing_constraint);

      // After computing row sizes, if we're still trying to determine whether
      // we need to perform and additional pass, check if there is a grid item
      // whose contributions may change with the new available block size.
      const bool needs_to_check_block_size_dependent_grid_items =
          !is_for_columns && opt_needs_additional_pass &&
          !(*opt_needs_additional_pass);

      std::vector<BlockSizeDependentGridItem> block_size_dependent_grid_items;
      auto& track_collection = layout_data.SizingCollection(track_direction);

      if (needs_to_check_block_size_dependent_grid_items) {
        block_size_dependent_grid_items = BlockSizeDependentGridItems(
            sizing_subtree.GetGridItems(), track_collection);
      }

      auto first_set_geometry =
          GridTrackSizingAlgorithm::ComputeFirstSetGeometry(
              track_collection, style, grid_available_size_,
              border_scrollbar_padding);

      track_collection.FinalizeSetsGeometry(first_set_geometry.start_offset,
                                            first_set_geometry.gutter_size);

      if (needs_to_check_block_size_dependent_grid_items) {
        *opt_needs_additional_pass =
            MayChangeBlockSizeDependentGridItemContributions(
                block_size_dependent_grid_items, track_collection);
      }
    }
  }

  CompleteTrackSizingAlgorithmForEachSubgrid(sizing_subtree, *this,
                                             track_direction, sizing_constraint,
                                             opt_needs_additional_pass);
}

void GridLayoutAlgorithm::CompleteTrackSizingAlgorithm(
    GridTrackSizingDirection track_direction,
    SizingConstraint sizing_constraint,
    GridSizingTree* sizing_tree,
    bool* opt_needs_additional_pass) const {
  const auto sizing_subtree = GridSizingSubtree(sizing_tree);

  ValidateMinMaxSizesCache(Node(), sizing_subtree, track_direction);

  if (sizing_tree->HasBaselines()) {
    ComputeBaselineAlignment(sizing_tree->FinalizeTree(), sizing_subtree,
                             /*opt_subgrid_data=*/kNoSubgriddedItemData,
                             track_direction, sizing_constraint);
  }

  CompleteTrackSizingAlgorithm(sizing_subtree,
                               /*opt_subgrid_data=*/kNoSubgriddedItemData,
                               track_direction, sizing_constraint,
                               opt_needs_additional_pass);
}

void GridLayoutAlgorithm::ComputeBaselineAlignment(
    const GridLayoutTree* layout_tree,
    const GridSizingSubtree& sizing_subtree,
    const SubgriddedItemData& opt_subgrid_data,
    const std::optional<GridTrackSizingDirection>& opt_track_direction,
    SizingConstraint sizing_constraint,
    bool is_measure_after_layout) const {
  DCHECK(sizing_subtree.HasValidRootFor(Node()));

  auto& layout_data = sizing_subtree.LayoutData();

  auto ComputeOrRecreateBaselines =
      [&](GridTrackSizingDirection track_direction) {
        if (layout_data.HasSubgriddedAxis(track_direction)) {
          DCHECK(opt_subgrid_data.IsSubgrid());
          // Recreate the subgrid track collection if there are baselines which
          // need to be inherited.
          const auto parent_baseline_direction =
              opt_subgrid_data->RelativeDirectionInSubgrid(track_direction);
          const auto* parent_baselines =
              opt_subgrid_data.ParentLayoutData()->GetBaselines(
                  parent_baseline_direction);
          if (parent_baselines) {
            layout_data.SetBaselines(
                track_direction,
                CreateSubgridBaselines(
                    opt_subgrid_data, Style(), GetConstraintSpace(),
                    BorderScrollbarPadding(), GetGridAvailableSize(),
                    track_direction, *parent_baselines));
          }
        } else {
          ComputeGridItemBaselines(
              layout_tree, sizing_subtree, track_direction, sizing_constraint,
              opt_track_direction.has_value()
                  ? BaselineCollectionPhase::kBaselinesForTrackSizing
                  : BaselineCollectionPhase::kFinalBaselines,
              is_measure_after_layout);
        }
      };

  if (opt_track_direction) {
    ComputeOrRecreateBaselines(*opt_track_direction);
  } else {
    ComputeOrRecreateBaselines(kForColumns);
    ComputeOrRecreateBaselines(kForRows);
  }

  ComputeBaselineAlignmentForEachSubgrid(sizing_subtree, *this, layout_tree,
                                         opt_track_direction, sizing_constraint,
                                         is_measure_after_layout);
}

void GridLayoutAlgorithm::ResolveBaselinesInStandaloneAxes(
    const GridSizingSubtree& sizing_subtree,
    GridSizingTree* sizing_tree,
    SizingConstraint sizing_constraint,
    bool is_measure_after_layout) const {
  ForEachSubgrid(sizing_subtree, *this,
                 [&](const GridLayoutAlgorithm& subgrid_algorithm,
                     const GridSizingSubtree& subgrid_subtree,
                     const SubgriddedItemData& /*subgrid_data*/) {
                   subgrid_algorithm.ResolveBaselinesInStandaloneAxes(
                       subgrid_subtree, sizing_tree, sizing_constraint,
                       is_measure_after_layout);
                 });

  // If both axes are subgridded, this grid inherits all its baselines top-down
  // and has nothing to resolve here.
  auto& layout_data = sizing_subtree.LayoutData();
  if (layout_data.HasSubgriddedAxis(kForColumns) &&
      layout_data.HasSubgriddedAxis(kForRows)) {
    return;
  }

  const GridLayoutTree* layout_tree = sizing_subtree.FinalizeTree();
  for (auto track_direction : {kForColumns, kForRows}) {
    if (!layout_data.HasSubgriddedAxis(track_direction)) {
      ComputeGridItemBaselines(
          layout_tree, sizing_subtree, track_direction, sizing_constraint,
          BaselineCollectionPhase::kBaselinesForStandaloneAxes,
          is_measure_after_layout);
    }
  }
}

void GridLayoutAlgorithm::CompleteFinalBaselineAlignment(
    GridSizingTree* sizing_tree) const {
  ComputeBaselineAlignment(
      sizing_tree->FinalizeTree(), GridSizingSubtree(sizing_tree),
      /*opt_subgrid_data=*/kNoSubgriddedItemData,
      /*opt_track_direction=*/std::nullopt, SizingConstraint::kLayout);
}

LayoutUnit GridLayoutAlgorithm::ComputeSubgridIntrinsicSize(
    const GridSizingSubtree& sizing_subtree,
    GridTrackSizingDirection track_direction,
    SizingConstraint sizing_constraint) const {
  DCHECK(sizing_subtree.HasValidRootFor(Node()));

  ComputeUsedTrackSizes(sizing_subtree, track_direction, sizing_constraint);
  const auto border_scrollbar_padding =
      (track_direction == kForColumns) ? BorderScrollbarPadding().InlineSum()
                                       : BorderScrollbarPadding().BlockSum();

  return border_scrollbar_padding + sizing_subtree.LayoutData()
                                        .SizingCollection(track_direction)
                                        .TotalTrackSize();
}

ConstraintSpace GridLayoutAlgorithm::CreateConstraintSpace(
    LayoutResultCacheSlot cache_slot,
    const GridItemData& grid_item,
    const LogicalSize& containing_grid_area_size,
    const LogicalSize& fixed_available_size,
    const GridLayoutSubtree* opt_layout_subtree,
    bool min_block_size_should_encompass_intrinsic_size,
    std::optional<LayoutUnit> opt_child_block_offset) const {
  const auto& container_constraint_space = GetConstraintSpace();

  ConstraintSpaceBuilder builder(
      container_constraint_space, grid_item.node.Style().GetWritingDirection(),
      /* is_new_fc */ true, /* adjust_inline_size_if_needed */ false);

  builder.SetCacheSlot(cache_slot);
  builder.SetIsPaintedAtomically(true);

  {
    auto available_size = containing_grid_area_size;
    if (fixed_available_size.inline_size != kIndefiniteSize) {
      available_size.inline_size = fixed_available_size.inline_size;
      builder.SetIsFixedInlineSize(true);
    }

    if (fixed_available_size.block_size != kIndefiniteSize) {
      available_size.block_size = fixed_available_size.block_size;
      builder.SetIsFixedBlockSize(true);
    }
    builder.SetAvailableSize(available_size);
  }

  if (opt_layout_subtree) {
    DCHECK(grid_item.IsSubgrid());
    DCHECK(!opt_layout_subtree->HasUnresolvedGeometry());
    builder.SetGridLayoutSubtree(opt_layout_subtree);
  }

  builder.SetPercentageResolutionSize(containing_grid_area_size);
  builder.SetInlineAutoBehavior(grid_item.column_auto_behavior);
  builder.SetBlockAutoBehavior(grid_item.row_auto_behavior);

  // Blink sets the item up for fragmentation here, which mitto does without.
  return builder.ToConstraintSpace();
}

ConstraintSpace GridLayoutAlgorithm::CreateConstraintSpaceForLayout(
    const SubgriddedItemData& subgridded_item,
    const GridLayoutSubtree* opt_layout_subtree,
    LogicalRect* containing_grid_area,
    LayoutUnit unavailable_block_size,
    bool min_block_size_should_encompass_intrinsic_size,
    std::optional<LayoutUnit> opt_child_block_offset,
    std::optional<LayoutUnit> opt_fixed_inline_size) const {
  const auto writing_mode = GetConstraintSpace().GetWritingMode();

  LayoutUnit inline_offset, block_offset;
  LogicalSize containing_grid_area_size = {
      subgridded_item->CalculateAvailableSize(
          subgridded_item.Columns(writing_mode), &inline_offset),
      subgridded_item->CalculateAvailableSize(
          subgridded_item.Rows(writing_mode), &block_offset)};

  if (containing_grid_area) {
    containing_grid_area->offset.inline_offset = inline_offset;
    containing_grid_area->offset.block_offset = block_offset;
    containing_grid_area->size = containing_grid_area_size;
  }

  if (containing_grid_area_size.block_size != kIndefiniteSize) {
    containing_grid_area_size.block_size -= unavailable_block_size;
    DCHECK_GE(containing_grid_area_size.block_size, LayoutUnit());
  }

  auto fixed_available_size = kIndefiniteLogicalSize;

  if (subgridded_item.IsSubgrid()) {
    const auto [fixed_inline_size, fixed_block_size] = ShrinkLogicalSize(
        containing_grid_area_size,
        ComputeMarginsFor(subgridded_item->node.Style(),
                          containing_grid_area_size.inline_size,
                          GetConstraintSpace().GetWritingDirection()));

    fixed_available_size = {
        subgridded_item->has_subgridded_columns ? fixed_inline_size
                                                : kIndefiniteSize,
        subgridded_item->has_subgridded_rows ? fixed_block_size
                                             : kIndefiniteSize};
  }

  return CreateConstraintSpace(
      LayoutResultCacheSlot::kLayout, *subgridded_item,
      containing_grid_area_size, fixed_available_size, opt_layout_subtree,
      min_block_size_should_encompass_intrinsic_size, opt_child_block_offset);
}

ConstraintSpace GridLayoutAlgorithm::CreateConstraintSpaceForMeasure(
    const SubgriddedItemData& subgridded_item,
    GridTrackSizingDirection track_direction,
    std::optional<LayoutUnit> opt_fixed_inline_size) const {
  auto containing_grid_area_size = kIndefiniteLogicalSize;
  const auto writing_mode = GetConstraintSpace().GetWritingMode();

  if (track_direction == kForColumns) {
    containing_grid_area_size.block_size =
        subgridded_item->CalculateAvailableSize(
            subgridded_item.Rows(writing_mode));
  } else {
    containing_grid_area_size.inline_size =
        subgridded_item->CalculateAvailableSize(
            subgridded_item.Columns(writing_mode));
  }

  auto fixed_available_size =
      subgridded_item.IsSubgrid()
          ? ShrinkLogicalSize(
                containing_grid_area_size,
                ComputeMarginsFor(subgridded_item->node.Style(),
                                  containing_grid_area_size.inline_size,
                                  GetConstraintSpace().GetWritingDirection()))
          : kIndefiniteLogicalSize;

  if (opt_fixed_inline_size) {
    const auto item_writing_mode =
        subgridded_item->node.Style().GetWritingMode();
    auto& fixed_size = IsParallelWritingMode(item_writing_mode, writing_mode)
                           ? fixed_available_size.inline_size
                           : fixed_available_size.block_size;

    DCHECK_EQ(fixed_size, kIndefiniteSize);
    fixed_size = *opt_fixed_inline_size;
  }

  return CreateConstraintSpace(LayoutResultCacheSlot::kMeasure,
                               *subgridded_item, containing_grid_area_size,
                               fixed_available_size);
}

void GridLayoutAlgorithm::PlaceGridItems(
    const GridItems& grid_items,
    const GridLayoutSubtree& layout_subtree) {
  // Blink also collects the break values between rows, the items' positions
  // for fragmentation and the geometry of the gaps, which mitto does not use.
  const auto& container_space = GetConstraintSpace();
  const auto* layout_data = layout_subtree.LayoutData();

  GridBaselineAccumulator baseline_accumulator(Style().GetFontBaseline());
  const auto container_writing_direction =
      container_space.GetWritingDirection();
  const auto container_writing_mode = container_space.GetWritingMode();
  auto* next_subgrid_subtree = layout_subtree.FirstChild();

  for (const auto& grid_item : grid_items) {
    GridLayoutSubtree* child_layout_subtree = nullptr;

    if (grid_item.IsSubgrid()) {
      DCHECK(next_subgrid_subtree);
      child_layout_subtree = next_subgrid_subtree;
      next_subgrid_subtree = next_subgrid_subtree->NextSibling();
    }

    LogicalRect containing_grid_area;
    const auto space = CreateConstraintSpaceForLayout(
        SubgriddedItemData(grid_item, layout_data, container_writing_mode),
        child_layout_subtree, &containing_grid_area);

    const auto& item_style = grid_item.node.Style();
    const auto margins = ComputeMarginsFor(
        space, item_style, container_space.GetWritingDirection());

    auto* result = grid_item.node.Layout(space);
    const auto& physical_fragment =
        To<PhysicalBoxFragment>(result->GetPhysicalFragment());
    LogicalBoxFragment fragment(container_writing_direction, physical_fragment);

    LayoutUnit inline_baseline_offset = ComputeBaselineOffset(
        grid_item, *layout_data,
        LogicalBoxFragment(grid_item.BaselineWritingDirection(kForColumns),
                           physical_fragment),
        fragment, grid_item.parent_grid_font_baseline, kForColumns,
        containing_grid_area.size.inline_size);
    LayoutUnit block_baseline_offset = ComputeBaselineOffset(
        grid_item, *layout_data,
        LogicalBoxFragment(grid_item.BaselineWritingDirection(kForRows),
                           physical_fragment),
        fragment, grid_item.parent_grid_font_baseline, kForRows,
        containing_grid_area.size.block_size);

    // Apply the grid-item's alignment (if any).
    containing_grid_area.offset += LogicalOffset(
        AlignmentOffset(containing_grid_area.size.inline_size,
                        fragment.InlineSize(), margins.inline_start,
                        margins.inline_end, inline_baseline_offset,
                        grid_item.Alignment(kForColumns),
                        grid_item.IsOverflowSafe(kForColumns)),
        AlignmentOffset(
            containing_grid_area.size.block_size, fragment.BlockSize(),
            margins.block_start, margins.block_end, block_baseline_offset,
            grid_item.Alignment(kForRows), grid_item.IsOverflowSafe(kForRows)));

    // Grid is special in that %-based offsets resolve against the grid-area.
    // Determine the relative offset here (instead of in the builder). This is
    // safe as grid *also* has special inflow-bounds logic (otherwise this
    // wouldn't work).
    LogicalOffset relative_offset = LogicalOffset();
    if (item_style.GetPosition() == EPosition::kRelative) {
      relative_offset += ComputeRelativeOffsetForBoxFragment(
          physical_fragment, container_writing_direction,
          containing_grid_area.size);
    }

    container_builder_.AddResult(*result, containing_grid_area.offset, margins,
                                 relative_offset);
    baseline_accumulator.Accumulate(grid_item, fragment,
                                    containing_grid_area.offset.block_offset);
  }

  // Propagate the baselines.
  if (layout_data->HasBaselines(kForRows)) {
    baseline_accumulator.AccumulateRows(layout_data->Rows(),
                                        *layout_data->GetBaselines(kForRows));
  }
  if (auto first_baseline = baseline_accumulator.FirstBaseline()) {
    container_builder_.SetFirstBaseline(*first_baseline);
  }
  if (auto last_baseline = baseline_accumulator.LastBaseline()) {
    container_builder_.SetLastBaseline(*last_baseline);
  }
}

void GridLayoutAlgorithm::PlaceOutOfFlowItems(
    const GridLayoutData& layout_data,
    const LayoutUnit block_size,
    HeapValueVector<cppgc::Member<LayoutBox>>& oof_children) {
  DCHECK(!oof_children.empty());

  HeapValueVector<cppgc::Member<LayoutBox>> oofs;
  std::swap(oofs, oof_children);

  const auto& node = Node();
  const auto& container_style = Style();
  const auto& placement_data = node.CachedPlacementData();
  const bool is_absolute_container = node.IsAbsoluteContainer();
  const bool is_fixed_container = node.IsFixedContainer();

  const LogicalSize total_fragment_size = {container_builder_.InlineSize(),
                                           block_size};
  const auto default_containing_block_size =
      ShrinkLogicalSize(total_fragment_size, BorderScrollbarPadding());

  const auto border_scrollbar = Borders() + Scrollbar();
  const LogicalRect padding_box_rect = {
      border_scrollbar.StartOffset(),
      ShrinkLogicalSize(total_fragment_size, border_scrollbar)};

  for (LayoutBox* oof_child : oofs) {
    GridItemData* out_of_flow_item =
        bindings::MakeGarbageCollected<GridItemData>(BlockNode(oof_child),
                                                     container_style);
    DCHECK(out_of_flow_item->IsOutOfFlow());

    std::optional<LogicalRect> containing_block_rect;
    const auto position = out_of_flow_item->node.Style().GetPosition();

    // If the current grid is also the containing-block for the OOF-positioned
    // item, pick up the static-position from the grid-area.
    if ((is_absolute_container && position == EPosition::kAbsolute) ||
        (is_fixed_container && position == EPosition::kFixed)) {
      containing_block_rect.emplace(ComputeOutOfFlowItemContainingRect(
          placement_data, layout_data, container_style, padding_box_rect,
          out_of_flow_item));
    }

    LogicalStaticPosition static_pos;
    static_pos.offset = containing_block_rect
                            ? containing_block_rect->offset
                            : BorderScrollbarPadding().StartOffset();
    const auto containing_block_size = containing_block_rect
                                           ? containing_block_rect->size
                                           : default_containing_block_size;

    AlignmentOffsetForOutOfFlow(out_of_flow_item->Alignment(kForColumns),
                                out_of_flow_item->Alignment(kForRows),
                                containing_block_size, &static_pos);

    // Blink makes the offset relative to the fragment and keeps an item for a
    // later fragment, which mitto, with one fragment, has no need of.
    container_builder_.AddOutOfFlowChildCandidate(out_of_flow_item->node,
                                                  static_pos);
  }
}

void GridLayoutAlgorithm::SetReadingFlowNodes(const GridItems& grid_items) {
  const auto& style = Style();
  const EReadingFlow reading_flow = style.ReadingFlow();
  if (reading_flow != EReadingFlow::kGridRows &&
      reading_flow != EReadingFlow::kGridColumns &&
      reading_flow != EReadingFlow::kGridOrder) {
    return;
  }

  HeapValueVector<cppgc::Member<mitto::Node>> reading_flow_nodes;
  reading_flow_nodes.reserve(grid_items.Size());
  // Add grid item if it is a DOM node
  auto add_item_if_needed = [&](const GridItemData& grid_item) {
    if (mitto::Node* node = grid_item.node.GetDOMNode()) {
      reading_flow_nodes.push_back(node);
    }
  };

  if (reading_flow == EReadingFlow::kGridRows ||
      reading_flow == EReadingFlow::kGridColumns) {
    HeapValueVector<cppgc::Member<const GridItemData>> reordered_grid_items;
    reordered_grid_items.reserve(grid_items.Size());
    for (const auto& grid_item : grid_items) {
      reordered_grid_items.push_back(&grid_item);
    }
    // We reorder grid items by their row/column indices.
    // If reading-flow is grid-rows, we should sort by row, then column.
    // If reading-flow is grid-columns, we should sort by column, then
    // row.
    GridTrackSizingDirection reading_direction_first = kForRows;
    GridTrackSizingDirection reading_direction_second = kForColumns;
    if (reading_flow == EReadingFlow::kGridColumns) {
      reading_direction_first = kForColumns;
      reading_direction_second = kForRows;
    }
    auto compare_grid_items_for_reading_flow =
        [reading_direction_first, reading_direction_second](const auto& lhs,
                                                            const auto& rhs) {
          if (lhs->SetIndices(reading_direction_first).begin ==
              rhs->SetIndices(reading_direction_first).begin) {
            return lhs->SetIndices(reading_direction_second).begin <
                   rhs->SetIndices(reading_direction_second).begin;
          }
          return lhs->SetIndices(reading_direction_first).begin <
                 rhs->SetIndices(reading_direction_first).begin;
        };
    std::stable_sort(reordered_grid_items.begin(), reordered_grid_items.end(),
                     compare_grid_items_for_reading_flow);
    for (const auto& grid_item : reordered_grid_items) {
      add_item_if_needed(*grid_item);
    }
  } else {
    for (const auto& grid_item : grid_items) {
      add_item_if_needed(grid_item);
    }
  }
  container_builder_.SetReadingFlowNodes(std::move(reading_flow_nodes));
}

// static
LogicalRect GridLayoutAlgorithm::ComputeOutOfFlowItemContainingRect(
    const GridPlacementData& placement_data,
    const GridLayoutData& layout_data,
    const ComputedStyle& grid_style,
    const LogicalRect& padding_box_rect,
    GridItemData* item) {
  DCHECK(item && item->IsOutOfFlow());

  item->ComputeOutOfFlowItemPlacement(layout_data.Columns(), placement_data,
                                      grid_style);
  item->ComputeOutOfFlowItemPlacement(layout_data.Rows(), placement_data,
                                      grid_style);

  LogicalRect rect = padding_box_rect;
  {
    const auto& placement = item->column_placement;
    const auto& track_collection = layout_data.Columns();
    if (placement.range_index.begin != kNotFound) {
      DCHECK_NE(placement.offset_in_range.begin, kNotFound);
      rect.ShiftInlineStartEdgeTo(
          TrackStartOffset(track_collection, placement.range_index.begin,
                           placement.offset_in_range.begin));
    }
    if (placement.range_index.end != kNotFound) {
      DCHECK_NE(placement.offset_in_range.end, kNotFound);
      rect.ShiftInlineEndEdgeTo(TrackEndOffset(track_collection,
                                               placement.range_index.end,
                                               placement.offset_in_range.end));
    }
  }

  {
    const auto& placement = item->row_placement;
    const auto& track_collection = layout_data.Rows();
    if (placement.range_index.begin != kNotFound) {
      DCHECK_NE(placement.offset_in_range.begin, kNotFound);
      rect.ShiftBlockStartEdgeTo(
          TrackStartOffset(track_collection, placement.range_index.begin,
                           placement.offset_in_range.begin));
    }
    if (placement.range_index.end != kNotFound) {
      DCHECK_NE(placement.offset_in_range.end, kNotFound);
      rect.ShiftBlockEndEdgeTo(TrackEndOffset(track_collection,
                                              placement.range_index.end,
                                              placement.offset_in_range.end));
    }
  }

  return rect;
}

}  // namespace mitto
