// Copyright 2016 The Chromium Authors
// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/layout/layout_result.h"

#include <utility>

#include "mitto/bindings/script_wrappable.h"
#include "mitto/layout/box_fragment_builder.h"
#include "mitto/layout/casting.h"
#include "mitto/layout/column_spanner_path.h"
#include "mitto/layout/early_break.h"
#include "mitto/layout/fragment_builder.h"
#include "mitto/layout/grid/grid_data.h"
#include "mitto/layout/inline/line_box_fragment_builder.h"
#include "mitto/layout/logical_fragment.h"
#include "mitto/layout/physical_box_fragment.h"

namespace mitto {

LayoutResult::RareData::RareData() = default;
LayoutResult::RareData::RareData(const RareData& other) = default;
LayoutResult::RareData::~RareData() = default;

LayoutResult::BreakData::BreakData() = default;

void LayoutResult::BreakData::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(early_break);
  visitor->Trace(column_spanner_path);
}

LayoutResult::LayoutResult(const LayoutResult& other,
                           const ConstraintSpace& new_space,
                           const MarginStrut& new_end_margin_strut,
                           LayoutUnit bfc_line_offset,
                           std::optional<LayoutUnit> bfc_block_offset,
                           LayoutUnit block_offset_delta)
    : space_(new_space),
      physical_fragment_(other.physical_fragment_),
      grid_layout_data_(other.grid_layout_data_),
      break_data_(other.break_data_),
      rare_data_(other.rare_data_
                     ? std::make_unique<RareData>(*other.rare_data_)
                     : nullptr),
      bfc_line_offset_(bfc_line_offset),
      bfc_block_offset_(bfc_block_offset),
      intrinsic_block_size_(other.intrinsic_block_size_),
      status_(other.status_),
      is_self_collapsing_(other.is_self_collapsing_),
      is_pushed_by_floats_(other.is_pushed_by_floats_),
      adjoining_object_types_(other.adjoining_object_types_),
      is_initial_block_size_indefinite_(
          other.is_initial_block_size_indefinite_),
      has_descendant_that_depends_on_percentage_block_size_(
          other.has_descendant_that_depends_on_percentage_block_size_),
      subtree_modified_margin_strut_(other.subtree_modified_margin_strut_),
      has_orthogonal_fallback_size_descendant_(
          other.has_orthogonal_fallback_size_descendant_),
      break_appeal_(other.break_appeal_),
      initial_break_before_(other.initial_break_before_),
      final_break_after_(other.final_break_after_),
      has_forced_break_(other.has_forced_break_),
      is_empty_spanner_parent_(other.is_empty_spanner_parent_),
      is_block_size_for_fragmentation_clamped_(
          other.is_block_size_for_fragmentation_clamped_),
      should_force_same_fragmentation_flow_(
          other.should_force_same_fragmentation_flow_),
      is_truncated_by_fragmentation_line_(
          other.is_truncated_by_fragmentation_line_) {
  ExclusionSpace new_exclusion_space = MergeExclusionSpaces(
      other, space_.GetExclusionSpace(), bfc_line_offset, block_offset_delta);

  if (new_exclusion_space != space_.GetExclusionSpace()) {
    EnsureRareData().exclusion_space = std::move(new_exclusion_space);
  } else {
    if (rare_data_) {
      rare_data_->exclusion_space.reset();
    }
    space_.GetExclusionSpace().MoveDerivedGeometry(new_exclusion_space);
  }

  if (new_end_margin_strut != MarginStrut() || rare_data_) {
    EnsureRareData().end_margin_strut = new_end_margin_strut;
  }
}

// static
const LayoutResult* LayoutResult::Clone(const LayoutResult& other) {
  auto* const clone = bindings::MakeGarbageCollected<LayoutResult>(
      other, other.space_, other.EndMarginStrut(), other.BfcLineOffset(),
      other.BfcBlockOffset(), /*block_offset_delta=*/LayoutUnit());
  clone->physical_fragment_ = PhysicalBoxFragment::Clone(
      To<PhysicalBoxFragment>(other.GetPhysicalFragment()));
  return clone;
}

LayoutResult::LayoutResult(base::PassKey<FragmentBuilder>,
                           EStatus status,
                           FragmentBuilder* builder)
    : LayoutResult(/*physical_fragment=*/nullptr, status, builder) {
  DCHECK_NE(status, kSuccess)
      << "Use the other constructor for successful layout";
}

LayoutResult::LayoutResult(base::PassKey<BoxFragmentBuilder>,
                           const PhysicalFragment* physical_fragment,
                           BoxFragmentBuilder* builder)
    : LayoutResult(physical_fragment, kSuccess, builder) {
  is_initial_block_size_indefinite_ =
      builder->is_initial_block_size_indefinite_;
  intrinsic_block_size_ = builder->intrinsic_block_size_;
  grid_layout_data_ = builder->grid_layout_data_;

  if (builder->column_spanner_path_) {
    EnsureBreakData().column_spanner_path = builder->column_spanner_path_;
    is_empty_spanner_parent_ = builder->is_empty_spanner_parent_;
  }
  should_force_same_fragmentation_flow_ =
      builder->should_force_same_fragmentation_flow_;
  is_truncated_by_fragmentation_line_ =
      builder->is_truncated_by_fragmentation_line_;

  if (space_.HasBlockFragmentation()) {
    EnsureBreakData().block_size_for_fragmentation =
        builder->block_size_for_fragmentation_;
    is_block_size_for_fragmentation_clamped_ =
        builder->is_block_size_for_fragmentation_clamped_;
    has_forced_break_ = builder->has_forced_break_;
  }

  if (space_.ShouldPropagateChildBreakValues() &&
      !physical_fragment->ShouldApplyLayoutContainment()) {
    initial_break_before_ = static_cast<unsigned>(
        builder->initial_break_before_.value_or(EBreakBetween::kAuto));
    final_break_after_ = static_cast<unsigned>(builder->previous_break_after_);
  }
}

LayoutResult::LayoutResult(base::PassKey<LineBoxFragmentBuilder>,
                           const PhysicalFragment* physical_fragment,
                           LineBoxFragmentBuilder* builder)
    : LayoutResult(physical_fragment, kSuccess, builder) {
  DCHECK_EQ(builder->bfc_block_offset_.has_value(),
            builder->line_box_bfc_block_offset_.has_value());
  if (builder->bfc_block_offset_ != builder->line_box_bfc_block_offset_) {
    EnsureRareData().line_box_bfc_block_offset =
        builder->line_box_bfc_block_offset_;
  }
  if (builder->annotation_block_offset_adjustment_) {
    EnsureRareData().annotation_block_offset_adjustment =
        builder->annotation_block_offset_adjustment_;
  }
  if (builder->annotation_overflow_ > LayoutUnit()) {
    EnsureRareData().annotation_overflow = builder->annotation_overflow_;
  }
  if (builder->clearance_after_line_) {
    EnsureRareData().clearance_after_line = builder->clearance_after_line_;
  }
}

LayoutResult::LayoutResult(const PhysicalFragment* physical_fragment,
                           EStatus status,
                           FragmentBuilder* builder)
    : space_(builder->space_),
      physical_fragment_(physical_fragment),
      bfc_line_offset_(builder->bfc_line_offset_),
      bfc_block_offset_(builder->bfc_block_offset_),
      status_(status),
      is_self_collapsing_(builder->is_self_collapsing_),
      is_pushed_by_floats_(builder->is_pushed_by_floats_),
      adjoining_object_types_(builder->adjoining_object_types_),
      has_descendant_that_depends_on_percentage_block_size_(
          builder->has_descendant_that_depends_on_percentage_block_size_),
      subtree_modified_margin_strut_(builder->subtree_modified_margin_strut_),
      has_orthogonal_fallback_size_descendant_(
          builder->has_orthogonal_fallback_size_descendant_),
      break_appeal_(builder->break_appeal_) {
#if DCHECK_IS_ON()
  if (is_self_collapsing_ && physical_fragment_) {
    // A new formatting-context shouldn't be self-collapsing.
    DCHECK(!physical_fragment_->IsFormattingContextRoot());

    // Self-collapsing children must have a block-size of zero.
    LogicalFragment fragment(physical_fragment_->Style().GetWritingDirection(),
                             *physical_fragment_);
    DCHECK_EQ(LayoutUnit(), fragment.BlockSize());
  }
#endif

  if (builder->end_margin_strut_ != MarginStrut()) {
    EnsureRareData().end_margin_strut = builder->end_margin_strut_;
  }
  if (builder->block_end_annotation_space_) {
    EnsureRareData().block_end_annotation_space =
        builder->block_end_annotation_space_;
  }
  if (builder->exclusion_space_ != space_.GetExclusionSpace()) {
    EnsureRareData().exclusion_space = std::move(builder->exclusion_space_);
  } else {
    space_.GetExclusionSpace().MoveDerivedGeometry(builder->exclusion_space_);
  }
  if (builder->lines_until_clamp_) {
    EnsureRareData().lines_until_clamp = builder->lines_until_clamp_;
  }

  // For column balancing only one of `tallest_unbreakable_block_size_` or
  // `minimal_space_shortage_` are calculated. The former for the initial pass,
  // and the latter for all subsequent (column-stretch-) passes.
  if (builder->tallest_unbreakable_block_size_ >= LayoutUnit()) {
    EnsureBreakData().tallest_unbreakable_block_size =
        builder->tallest_unbreakable_block_size_;
  } else if (builder->minimal_space_shortage_ != kIndefiniteSize) {
    EnsureBreakData().minimal_space_shortage = builder->minimal_space_shortage_;
  }

  // If we produced a fragment that we didn't break inside, provide the best
  // early possible breakpoint that we found inside. This early breakpoint will
  // be propagated to the container for further consideration. If we didn't
  // produce a fragment, on the other hand, it means that we're going to
  // re-layout now, and break at the early breakpoint (i.e. the status is
  // kNeedsEarlierBreak).
  if (builder->early_break_ &&
      (!physical_fragment_ || !physical_fragment_->GetBreakToken())) {
    EnsureBreakData().early_break = builder->early_break_;
  }
}

LayoutResult::~LayoutResult() = default;

std::optional<LayoutUnit> LayoutResult::LineBoxBfcBlockOffset() const {
  if (Status() != kSuccess || !GetPhysicalFragment().IsLineBox()) {
    return std::nullopt;
  }
  if (rare_data_ && rare_data_->line_box_bfc_block_offset) {
    return rare_data_->line_box_bfc_block_offset;
  }
  return BfcBlockOffset();
}

ExclusionSpace LayoutResult::MergeExclusionSpaces(
    const LayoutResult& other,
    const ExclusionSpace& new_input_exclusion_space,
    LayoutUnit bfc_line_offset,
    LayoutUnit block_offset_delta) {
  BfcDelta offset_delta = {bfc_line_offset - other.BfcLineOffset(),
                           block_offset_delta};

  return ExclusionSpace::MergeExclusionSpaces(
      /* old_output */ other.GetExclusionSpace(),
      /* old_input */ other.space_.GetExclusionSpace(),
      /* new_input */ new_input_exclusion_space, offset_delta);
}

void LayoutResult::SetOutOfFlowPosition(
    const LogicalOffset& offset,
    const BoxStrut& insets_for_get_computed_style) const {
  RareData& rare_data = EnsureRareData();
  rare_data.oof_positioned_offset = offset;
  rare_data.oof_insets_for_get_computed_style = insets_for_get_computed_style;
}

void LayoutResult::ReplaceTableRowData(
    const TableConstraintSpaceData& table_data,
    size_t row_index) const {
  space_.ReplaceTableRowData(table_data, row_index);
}

LayoutResult::RareData& LayoutResult::EnsureRareData() const {
  if (!rare_data_) {
    rare_data_ = std::make_unique<RareData>();
  }
  return *rare_data_;
}

LayoutResult::BreakData& LayoutResult::EnsureBreakData() {
  if (!break_data_) {
    break_data_ = bindings::MakeGarbageCollected<BreakData>();
  }
  return *break_data_;
}

#if DCHECK_IS_ON()
void LayoutResult::CheckSameForSimplifiedLayout(
    const LayoutResult& other) const {
  To<PhysicalBoxFragment>(*physical_fragment_)
      .CheckSameForSimplifiedLayout(
          To<PhysicalBoxFragment>(*other.physical_fragment_));

  DCHECK(LinesUntilClamp() == other.LinesUntilClamp());
  GetExclusionSpace().CheckSameForSimplifiedLayout(other.GetExclusionSpace());

  // We ignore |BfcBlockOffset|, and |BfcLineOffset| as "simplified" layout
  // will move the layout result if required.

  // We ignore the |intrinsic_block_size_| as if a scrollbar gets added/removed
  // this may change (even if the size of the fragment remains the same).

  DCHECK(EndMarginStrut() == other.EndMarginStrut());
  DCHECK_EQ(is_self_collapsing_, other.is_self_collapsing_);
  DCHECK_EQ(is_pushed_by_floats_, other.is_pushed_by_floats_);
  DCHECK_EQ(adjoining_object_types_, other.adjoining_object_types_);
  DCHECK_EQ(subtree_modified_margin_strut_,
            other.subtree_modified_margin_strut_);
  DCHECK_EQ(has_descendant_that_depends_on_percentage_block_size_,
            other.has_descendant_that_depends_on_percentage_block_size_);
  DCHECK_EQ(status_, other.status_);
}

void LayoutResult::AssertSoleBoxFragment() const {
  DCHECK(physical_fragment_->IsBox());
  DCHECK(To<PhysicalBoxFragment>(GetPhysicalFragment()).IsFirstForNode());
  DCHECK(!physical_fragment_->GetBreakToken());
}
#endif

void LayoutResult::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(physical_fragment_);
  visitor->Trace(grid_layout_data_);
  visitor->Trace(break_data_);
}

}  // namespace mitto
