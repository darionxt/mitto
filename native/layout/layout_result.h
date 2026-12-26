// Copyright 2017 The Chromium Authors
// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// What laying a node out gives: the fragment, and what the container and the
// cache need to know beside it, such as where the floats are after it and
// which margins are left over.
//
// Upstream: third_party/blink/renderer/core/layout/layout_result.h
// Upstream: third_party/blink/renderer/core/layout/layout_result.cc

#ifndef MITTO_LAYOUT_LAYOUT_RESULT_H_
#define MITTO_LAYOUT_LAYOUT_RESULT_H_

#include <memory>
#include <optional>

#include "base/check_op.h"
#include "base/dcheck_is_on.h"
#include "base/types/pass_key.h"
#include "mitto/geometry/layout_unit.h"
#include "mitto/layout/break_appeal.h"
#include "mitto/layout/constraint_space.h"
#include "mitto/layout/exclusions/exclusion_space.h"
#include "mitto/layout/geometry/bfc_offset.h"
#include "mitto/layout/geometry/box_strut.h"
#include "mitto/layout/geometry/logical_offset.h"
#include "mitto/layout/geometry/margin_strut.h"
#include "mitto/layout/physical_fragment.h"
#include "mitto/style/computed_style_constants.h"
#include "v8/include/cppgc/garbage-collected.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

class BoxFragmentBuilder;
class ColumnSpannerPath;
class EarlyBreak;
class FragmentBuilder;
class GridLayoutData;
class LineBoxFragmentBuilder;
class TableConstraintSpaceData;

// The LayoutResult stores the resulting data from layout. This includes
// geometry information in form of a PhysicalFragment, which is kept around
// for hit testing, etc., as well as additional data which is only
// necessary during layout and stored on this object.
// Layout code should access the PhysicalFragment through the wrappers in
// LogicalFragment et al.
class LayoutResult final : public cppgc::GarbageCollected<LayoutResult> {
 public:
  enum EStatus {
    kSuccess = 0,
    kBfcBlockOffsetResolved = 1,
    kNeedsEarlierBreak = 2,
    kOutOfFragmentainerSpace = 3,
    kNeedsLineClampRelayout = 4,
    kDisableFragmentation = 5,
    kNeedsRelayoutWithNoChildScrollbarChanges = 6,
    kAlgorithmSpecific1 = 7,  // Save bits by using the same value for mutually
                              // exclusive results.
    kNeedsRelayoutWithRowCrossSizeChanges = kAlgorithmSpecific1,
    kNeedsRelayoutAsLastTableBox = kAlgorithmSpecific1,
    kMarginTrimEndDidNotApply = kAlgorithmSpecific1,
    // When adding new values, make sure the bit size of |status_| is large
    // enough to store.
  };

  // Create a copy of LayoutResult with |BfcBlockOffset| replaced by the given
  // parameter. Note, when |bfc_block_offset| is |nullopt|, |BfcBlockOffset| is
  // still replaced with |nullopt|.
  LayoutResult(const LayoutResult& other,
               const ConstraintSpace& new_space,
               const MarginStrut& new_end_margin_strut,
               LayoutUnit bfc_line_offset,
               std::optional<LayoutUnit> bfc_block_offset,
               LayoutUnit block_offset_delta);

  // For the builders. A result whose status is not kSuccess has no fragment.
  LayoutResult(base::PassKey<FragmentBuilder>,
               EStatus status,
               FragmentBuilder* builder);
  LayoutResult(base::PassKey<BoxFragmentBuilder>,
               const PhysicalFragment* physical_fragment,
               BoxFragmentBuilder* builder);
  LayoutResult(base::PassKey<LineBoxFragmentBuilder>,
               const PhysicalFragment* physical_fragment,
               LineBoxFragmentBuilder* builder);

  // A copy whose fragment is one too, for content that repeats.
  static const LayoutResult* Clone(const LayoutResult& other);

  LayoutResult(const LayoutResult&) = delete;
  LayoutResult& operator=(const LayoutResult&) = delete;
  ~LayoutResult();

  const PhysicalFragment& GetPhysicalFragment() const {
    DCHECK(physical_fragment_);
    DCHECK_EQ(kSuccess, Status());
    return *physical_fragment_;
  }

  // See |ConstraintSpace::LinesUntilClamp()|: how many are left after this
  // node.
  std::optional<int> LinesUntilClamp() const {
    return rare_data_ ? rare_data_->lines_until_clamp : std::nullopt;
  }

  // Return true if this is an orthogonal writing-mode root that depends on the
  // size of the initial containing block.
  bool HasOrthogonalFallbackInlineSize() const {
    return space_.UsesOrthogonalFallbackInlineSize();
  }

  // Return true if there's an orthogonal writing-mode root descendant inside
  // that depends on the size of the initial containing block.
  bool HasOrthogonalFallbackSizeDescendant() const {
    return has_orthogonal_fallback_size_descendant_;
  }

  const ExclusionSpace& GetExclusionSpace() const {
    return rare_data_ && rare_data_->exclusion_space
               ? *rare_data_->exclusion_space
               : space_.GetExclusionSpace();
  }

  EStatus Status() const { return static_cast<EStatus>(status_); }

  LayoutUnit BfcLineOffset() const { return bfc_line_offset_; }

  // The BFC block-offset is where this fragment was positioned within the BFC.
  // If it is not set, this fragment may be placed anywhere within the BFC.
  const std::optional<LayoutUnit>& BfcBlockOffset() const {
    return bfc_block_offset_;
  }

  // The BFC block-offset where a line-box has been placed. Will be nullopt if
  // it isn't a line-box, or an empty line-box.
  //
  // This can be different to |BfcBlockOffset| for floats which didn't fit
  // within the available space the line-box was positioned within.
  std::optional<LayoutUnit> LineBoxBfcBlockOffset() const;

  MarginStrut EndMarginStrut() const {
    return rare_data_ ? rare_data_->end_margin_strut : MarginStrut();
  }

  // Get the intrinsic block-size of the fragment (i.e. the block-size the
  // fragment would get if no block-size constraints were applied). This is not
  // supported (and should not be needed) if the node fragmented.
  LayoutUnit IntrinsicBlockSize() const {
#if DCHECK_IS_ON()
    AssertSoleBoxFragment();
#endif
    return intrinsic_block_size_;
  }

  // Return the adjustment baked into the fragment's block-offset that's caused
  // by ruby annotations.
  LayoutUnit AnnotationBlockOffsetAdjustment() const {
    return rare_data_ ? rare_data_->annotation_block_offset_adjustment
                      : LayoutUnit();
  }

  // How much the annotations of a line overflow from it at the block-end side.
  // This never is negative.
  LayoutUnit AnnotationOverflow() const {
    return rare_data_ ? rare_data_->annotation_overflow : LayoutUnit();
  }

  // The amount of available space for block-start side annotations of the
  // next box.
  // This never is negative.
  LayoutUnit BlockEndAnnotationSpace() const {
    return rare_data_ ? rare_data_->block_end_annotation_space : LayoutUnit();
  }

  // Where the next line starts at the earliest, after a <br> that clears the
  // floats.
  std::optional<LayoutUnit> ClearanceAfterLine() const {
    return rare_data_ ? rare_data_->clearance_after_line : std::nullopt;
  }

  bool IsSelfCollapsing() const { return is_self_collapsing_; }

  // Return true if this is a new formatting context that was pushed down by
  // floats.
  bool IsPushedByFloats() const { return is_pushed_by_floats_; }

  // Returns the types of preceding adjoining objects.
  // See |ConstraintSpace::AdjoiningObjectTypes|.
  //
  // Adjoining floats should be treated differently when calculating clearance
  // on a block with adjoining block-start margin (in such cases we will know
  // up front that the block will need clearance, since, if it doesn't, the
  // float will be pulled along with the block, and the block will fail to
  // clear).
  AdjoiningObjectTypes GetAdjoiningObjectTypes() const {
    return adjoining_object_types_;
  }

  // Returns true if the initial (pre-layout) block-size of this fragment was
  // indefinite. (e.g. it has "height: auto").
  bool IsInitialBlockSizeIndefinite() const {
    return is_initial_block_size_indefinite_;
  }

  // Returns true if there is a descendant that depends on percentage
  // resolution block-size changes.
  // Some layout modes (flex-items, table-cells) have more complex child
  // percentage sizing behaviour (typically when their parent layout forces a
  // block-size on them).
  bool HasDescendantThatDependsOnPercentageBlockSize() const {
    return has_descendant_that_depends_on_percentage_block_size_;
  }

  // Returns true if this subtree modified the incoming margin-strut (i.e.
  // appended a non-zero margin).
  bool SubtreeModifiedMarginStrut() const {
    return subtree_modified_margin_strut_;
  }

  // Get the path to the column spanner (if any) that interrupted column layout.
  const ColumnSpannerPath* GetColumnSpannerPath() const {
    return break_data_ ? break_data_->column_spanner_path.Get() : nullptr;
  }

  // True if this result is the parent of a column spanner and is empty (i.e.
  // has no children). This is used to determine whether the column spanner
  // margins should collapse. Note that |is_empty_spanner_parent| may be false
  // even if this column spanner parent is actually empty. This can happen in
  // the case where the spanner parent has no children but has not broken
  // previously - in which case, we shouldn't collapse the spanner margins since
  // we do not want to collapse margins with a column spanner outside of this
  // parent.
  bool IsEmptySpannerParent() const { return is_empty_spanner_parent_; }

  // The best place inside to break, if there was no break inside.
  const EarlyBreak* GetEarlyBreak() const {
    return break_data_ ? break_data_->early_break.Get() : nullptr;
  }

  std::optional<LayoutUnit> MinimalSpaceShortage() const {
    if (!break_data_ ||
        break_data_->minimal_space_shortage == kIndefiniteSize) {
      return std::nullopt;
    }
    return break_data_->minimal_space_shortage;
  }

  LayoutUnit TallestUnbreakableBlockSize() const {
    return break_data_ ? break_data_->tallest_unbreakable_block_size
                       : LayoutUnit();
  }

  // Return the block-size that this fragment will take up inside a
  // fragmentation context. This will include overflow from descendants (if it
  // is visible and supposed to affect block fragmentation), and also
  // out-of-flow positioned descendants (in the initial balancing pass), but not
  // relative offsets. kIndefiniteSize will be returned if block fragmentation
  // wasn't performed on the node (e.g. monolithic content such as line boxes,
  // or if the node isn't inside a fragmentation context at all).
  LayoutUnit BlockSizeForFragmentation() const {
    return break_data_ ? break_data_->block_size_for_fragmentation
                       : kIndefiniteSize;
  }

  // Return true if the block-size for fragmentation (see
  // BlockSizeForFragmentation()) got clamped. If this is the case, we cannot
  // use BlockSizeForFragmentation() for cache testing.
  bool IsBlockSizeForFragmentationClamped() const {
    return is_block_size_for_fragmentation_clamped_;
  }

  // Return true if this generating node must stay within the same fragmentation
  // flow as the parent (and not establish a parallel fragmentation flow), even
  // if it has content that overflows into the next fragmentainer.
  bool ShouldForceSameFragmentationFlow() const {
    return should_force_same_fragmentation_flow_;
  }

  // Return the (lowest) appeal among any unforced breaks inside the resulting
  // fragment (or kBreakAppealPerfect if there are no such breaks).
  //
  // A higher value is better. Violating breaking rules decreases appeal. Forced
  // breaks always have perfect appeal.
  //
  // If a node breaks, the resulting fragment usually carries an outgoing break
  // token, but this isn't necessarily the case if the break happened inside an
  // inner fragmentation context. The block-size of an inner multicol is
  // constrained by the available block-size in the outer fragmentation
  // context. This may cause suboptimal column breaks inside. The entire inner
  // multicol container may fit in the outer fragmentation context, but we may
  // also need to consider the inner column breaks (in an inner fragmentation
  // context). If there are any suboptimal breaks, we may want to push the
  // entire multicol container to the next outer fragmentainer, if it's likely
  // that we'll avoid suboptimal column breaks inside that way.
  BreakAppeal GetBreakAppeal() const {
    return static_cast<BreakAppeal>(break_appeal_);
  }

  // The break-before value on the first child needs to be propagated to the
  // container, in search of a valid class A break point.
  EBreakBetween InitialBreakBefore() const {
    return static_cast<EBreakBetween>(initial_break_before_);
  }

  // The break-after value on the last child needs to be propagated to the
  // container, in search of a valid class A break point.
  EBreakBetween FinalBreakAfter() const {
    return static_cast<EBreakBetween>(final_break_after_);
  }

  // Return true if the fragment broke because a forced break before a child.
  bool HasForcedBreak() const { return has_forced_break_; }

  // Returns true if the fragment got truncated because it reached the
  // fragmentation line. This typically means that we cannot re-use (cache-hit)
  // this fragment if the fragmentation line moves.
  bool IsTruncatedByFragmentationLine() const {
    return is_truncated_by_fragmentation_line_;
  }

  // Returns the space which generated this object for caching purposes.
  const ConstraintSpace& GetConstraintSpaceForCaching() const { return space_; }

  // For the result of a row that a new layout of its table reuses.
  void ReplaceTableRowData(const TableConstraintSpaceData& table_data,
                           size_t row_index) const;

  // The tracks of a grid, for its subgrids and for getComputedStyle().
  const GridLayoutData* GetGridLayoutData() const {
    return grid_layout_data_.Get();
  }

  // For an absolutely positioned or fixed box, what its container worked out
  // for it: its offset in the container's border box, in the container's
  // writing direction, and the absolutized insets, which are not necessarily
  // those of the box. The container sets them, also on a result that comes from
  // the cache.
  LogicalOffset OutOfFlowPositionedOffset() const {
    return rare_data_ ? rare_data_->oof_positioned_offset : LogicalOffset();
  }
  BoxStrut OutOfFlowInsetsForGetComputedStyle() const {
    return rare_data_ ? rare_data_->oof_insets_for_get_computed_style
                      : BoxStrut();
  }
  void SetOutOfFlowPosition(
      const LogicalOffset& offset,
      const BoxStrut& insets_for_get_computed_style) const;

#if DCHECK_IS_ON()
  // Checks that a result that simplified layout gave is the one that a whole
  // layout would have given.
  void CheckSameForSimplifiedLayout(const LayoutResult& other) const;
#endif

  void Trace(cppgc::Visitor* visitor) const;

 private:
  // What most results have none of.
  struct RareData {
    RareData();
    RareData(const RareData& other);
    ~RareData();

    MarginStrut end_margin_strut;
    // Absent if it is the one of the constraint space.
    std::optional<ExclusionSpace> exclusion_space;
    std::optional<int> lines_until_clamp;
    std::optional<LayoutUnit> line_box_bfc_block_offset;
    std::optional<LayoutUnit> clearance_after_line;
    LogicalOffset oof_positioned_offset;
    BoxStrut oof_insets_for_get_computed_style;
    LayoutUnit annotation_block_offset_adjustment;
    LayoutUnit annotation_overflow;
    LayoutUnit block_end_annotation_space;
  };

  // What only a result from inside a fragmentation context has. Blink keeps it
  // in its rare data, which is on its heap.
  class BreakData final : public cppgc::GarbageCollected<BreakData> {
   public:
    BreakData();

    void Trace(cppgc::Visitor* visitor) const;

    cppgc::Member<const EarlyBreak> early_break;
    cppgc::Member<const ColumnSpannerPath> column_spanner_path;

    // For column balancing: The tallest piece of content that should not be
    // broken (such as lines, break-inside:avoid blocks, and so on). Only set in
    // the initial column balancing layout pass, when we have no clue what the
    // column block-size is going to be.
    LayoutUnit tallest_unbreakable_block_size;

    // For column balancing: At every column boundary we'll record space
    // shortage, and store the smallest one here. If the columns couldn't fit
    // all the content, and we're allowed to stretch columns further, we'll
    // perform another pass with the column block-size increased by this
    // amount. Only set in subsequent column balancing passes, when we have set
    // a tentative column block-size.
    LayoutUnit minimal_space_shortage = kIndefiniteSize;

    LayoutUnit block_size_for_fragmentation = kIndefiniteSize;
  };

  // Sets up what every builder has.
  LayoutResult(const PhysicalFragment* physical_fragment,
               EStatus status,
               FragmentBuilder* builder);

  static ExclusionSpace MergeExclusionSpaces(
      const LayoutResult& other,
      const ExclusionSpace& new_input_exclusion_space,
      LayoutUnit bfc_line_offset,
      LayoutUnit block_offset_delta);

  RareData& EnsureRareData() const;
  BreakData& EnsureBreakData();

#if DCHECK_IS_ON()
  void AssertSoleBoxFragment() const;
#endif

  mutable ConstraintSpace space_;
  cppgc::Member<const PhysicalFragment> physical_fragment_;
  // Blink keeps it in its rare data, which is on its heap. This rare data is
  // not, so the result traces it itself.
  cppgc::Member<const GridLayoutData> grid_layout_data_;
  // Shared with the copies of the result, as nothing changes it after the
  // result was made.
  cppgc::Member<BreakData> break_data_;
  mutable std::unique_ptr<RareData> rare_data_;
  const LayoutUnit bfc_line_offset_;
  const std::optional<LayoutUnit> bfc_block_offset_;
  LayoutUnit intrinsic_block_size_;

  // Unsigned, as Blink has them: a bit-field of an enum or of int is signed in
  // the Windows ABI.
  const unsigned status_ : 4;  // EStatus
  const bool is_self_collapsing_ : 1;
  const bool is_pushed_by_floats_ : 1;
  const unsigned adjoining_object_types_ : 3;  // AdjoiningObjectTypes
  bool is_initial_block_size_indefinite_ : 1 = false;
  const bool has_descendant_that_depends_on_percentage_block_size_ : 1;
  const bool subtree_modified_margin_strut_ : 1;
  const bool has_orthogonal_fallback_size_descendant_ : 1;
  const unsigned break_appeal_ : kBreakAppealBitsNeeded;  // BreakAppeal
  // The enum has its values in the order of CSS's keywords, so auto is not 0.
  unsigned initial_break_before_ : 4 =
      static_cast<unsigned>(EBreakBetween::kAuto);
  unsigned final_break_after_ : 4 = static_cast<unsigned>(EBreakBetween::kAuto);
  bool has_forced_break_ : 1 = false;
  bool is_empty_spanner_parent_ : 1 = false;
  bool is_block_size_for_fragmentation_clamped_ : 1 = false;
  bool should_force_same_fragmentation_flow_ : 1 = false;
  bool is_truncated_by_fragmentation_line_ : 1 = false;
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_LAYOUT_RESULT_H_
