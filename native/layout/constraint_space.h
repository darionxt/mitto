// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// What the box around it gives a box to be laid out: how much room there is,
// what percentages are of, where in the block formatting context it starts and
// what floats are there, and which of its sizes are fixed already.
//
// Upstream: third_party/blink/renderer/core/layout/constraint_space.h
// Upstream: third_party/blink/renderer/core/layout/constraint_space.cc

#ifndef MITTO_LAYOUT_CONSTRAINT_SPACE_H_
#define MITTO_LAYOUT_CONSTRAINT_SPACE_H_

#include <stddef.h>
#include <stdint.h>

#include <optional>
#include <utility>
#include <variant>

#include "base/check_op.h"
#include "base/memory/ref_counted.h"
#include "base/memory/scoped_refptr.h"
#include "mitto/geometry/layout_unit.h"
#include "mitto/layout/break_appeal.h"
#include "mitto/layout/exclusions/exclusion_space.h"
#include "mitto/layout/geometry/bfc_offset.h"
#include "mitto/layout/geometry/box_sides.h"
#include "mitto/layout/geometry/box_strut.h"
#include "mitto/layout/geometry/logical_size.h"
#include "mitto/layout/geometry/margin_strut.h"
#include "mitto/layout/table/table_constraint_space_data.h"
#include "mitto/style/writing_direction_mode.h"

namespace mitto {

class ConstraintSpaceBuilder;

// What a subgrid takes from the grid that holds it: the sizes of its tracks and
// the rest of its GridLayoutSubtree. That is on V8's C++ heap, which nothing
// here knows, so GridLayoutSubtreeHolder in grid/grid_data.h, the only class of
// it, holds it for the space.
class GridLayoutSubtreeHandle
    : public base::RefCounted<GridLayoutSubtreeHandle> {
 public:
  bool operator==(const GridLayoutSubtreeHandle& other) const {
    return Equals(other);
  }

 protected:
  friend class base::RefCounted<GridLayoutSubtreeHandle>;
  virtual ~GridLayoutSubtreeHandle() = default;

  virtual bool Equals(const GridLayoutSubtreeHandle& other) const = 0;
};

enum FragmentationType { kFragmentNone, kFragmentColumn };

// "adjoining" objects (either floats or inline-level OOF-positioned nodes) are
// used to indicate that a particular node might need a relayout once its BFC
// block-offset is resolved. E.g. their position depends on the final BFC
// block-offset being known.
enum AdjoiningObjectTypeValue {
  kAdjoiningNone = 0b000,
  kAdjoiningFloatLeft = 0b001,
  kAdjoiningFloatRight = 0b010,
  kAdjoiningFloatBoth = 0b011,
  kAdjoiningInlineOutOfFlow = 0b100
};
using AdjoiningObjectTypes = int;

// The last baseline algorithm for an inline-blocks are complex. Depending on
// the layout algorithm type it'll select the first (table, flex, grid) or last
// (block-like) as the last baseline.
enum class BaselineAlgorithmType {
  // Compute the baselines normally.
  kDefault,
  // Compute the baseline(s) for when we are within an inline-block context.
  // This will select the first/last baseline as the "last" baseline depending
  // on the layout algorithm.
  kInlineBlock
};

// The behavior of the 'auto' keyword when used with a main-size.
enum class AutoSizeBehavior : uint8_t {
  // We should shrink-to-fit within the available space.
  kFitContent,
  // We should stretch to the available space, but if there is an aspect-ratio
  // with a definite size in the opposite axis, we should transfer the definite
  // size through the aspect-ratio, and be the resulting size. This is a "weak"
  // stretch constraint.
  kStretchImplicit,
  // We should *always* stretch to the available space, even if we have an
  // aspect-ratio. This is a "strong" stretch constraint.
  kStretchExplicit
};

// Some layout algorithms have multiple layout passes. Between passes they
// typically have different results which we need to cache separately for
// performance reasons.
//
// This enum gives the caching logic a hint into which cache "slot" it should
// store a result in.
enum class LayoutResultCacheSlot { kLayout, kMeasure };

// The ConstraintSpace represents a set of constraints and available space
// which a layout algorithm may produce a LogicalFragment within.
class ConstraintSpace final {
 public:
  ConstraintSpace(const ConstraintSpace& other);
  ConstraintSpace(ConstraintSpace&& other);
  ConstraintSpace& operator=(const ConstraintSpace& other) = delete;
  ConstraintSpace& operator=(ConstraintSpace&& other) = delete;
  ~ConstraintSpace();

  // If `this` needs to be modified for a block-in-inline child, creates a clone
  // in `space`, modifies it, and returns it. Otherwise returns `*this`.
  const ConstraintSpace& CloneForBlockInInlineIfNeeded(
      std::optional<ConstraintSpace>& space) const;

  ConstraintSpace CloneWithoutFragmentation() const;

  const ExclusionSpace& GetExclusionSpace() const { return exclusion_space_; }

  TextDirection Direction() const {
    return static_cast<TextDirection>(bitfields_.direction);
  }

  WritingMode GetWritingMode() const {
    return static_cast<WritingMode>(bitfields_.writing_mode);
  }

  WritingDirectionMode GetWritingDirection() const {
    return {GetWritingMode(), Direction()};
  }

  bool IsOrthogonalWritingModeRoot() const {
    return bitfields_.is_orthogonal_writing_mode_root;
  }

  // The available space size.
  // See: https://drafts.csswg.org/css-sizing/#available
  LogicalSize AvailableSize() const { return available_size_; }

  // The size to use for percentage resolution.
  // See: https://drafts.csswg.org/css-sizing/#percentage-sizing
  LayoutUnit PercentageResolutionInlineSize() const {
    return percentage_size_.inline_size;
  }
  LayoutUnit PercentageResolutionBlockSize() const {
    return percentage_size_.block_size;
  }
  LogicalSize PercentageResolutionSize() const { return percentage_size_; }

  // Returns the percentage resolution size to use with a replaced child.
  // NOTE: This should only be used within inline layout, within a table-cell.
  LayoutUnit ReplacedChildPercentageResolutionBlockSize() const {
    if (rare_data_ &&
        rare_data_->replaced_child_percentage_resolution_block_size !=
            kIndefiniteSize) {
      return rare_data_->replaced_child_percentage_resolution_block_size;
    }
    return PercentageResolutionBlockSize();
  }
  LogicalSize ReplacedChildPercentageResolutionSize() const {
    return {PercentageResolutionInlineSize(),
            ReplacedChildPercentageResolutionBlockSize()};
  }

  // Return the size to use for percentage resolution for margin/padding, on
  // either axis: the inline-size of the containing block.
  LayoutUnit MarginPaddingPercentageResolutionSize() const {
    if (!IsOrthogonalWritingModeRoot()) {
      return PercentageResolutionInlineSize();
    }
    // Since the constraint space has been set up for the writing-mode of the
    // node that is to be laid out, if the node is an orthogonal writing mode
    // root, we need to flip and use the available block-size.
    //
    // There are cases where the inline-size of the containing block is
    // indefinite, e.g. when performing a measure pass whose purpose is to
    // resolve the inline-size of the containing block. In such cases, return
    // zero. Example:
    //
    // <div style="float:left;">
    //   <div style="writing-mode:vertical-rl; padding-left:10%;"></div>
    // </div>
    return PercentageResolutionBlockSize() != kIndefiniteSize
               ? PercentageResolutionBlockSize()
               : LayoutUnit();
  }

  // True if we're using the "fallback" available inline-size. This typically
  // means that we depend on the size of the initial containing block.
  bool UsesOrthogonalFallbackInlineSize() const {
    return rare_data_ && rare_data_->uses_orthogonal_fallback_inline_size;
  }

  // Return the borders which should be used for a table-cell.
  BoxStrut TableCellBorders() const {
    const RareData::TableCellData* const data = GetTableCellData();
    return data ? data->table_cell_borders : BoxStrut();
  }

  size_t TableCellColumnIndex() const {
    const RareData::TableCellData* const data = GetTableCellData();
    return data ? data->table_cell_column_index.value_or(0) : 0;
  }

  // What the table gives its sections and rows, for the layout of either.
  const TableConstraintSpaceData* TableData() const {
    if (!rare_data_) {
      return nullptr;
    }
    if (const auto* const row = rare_data_->Get<RareData::TableRowData>()) {
      return row->table_data.get();
    }
    const auto* const section = rare_data_->Get<RareData::TableSectionData>();
    return section ? section->table_data.get() : nullptr;
  }
  // The row's index in it. Only for the space of a row.
  size_t TableRowIndex() const {
    return rare_data_->Get<RareData::TableRowData>()->row_index;
  }
  // The section's index in it. Only for the space of a section.
  size_t TableSectionIndex() const {
    return rare_data_->Get<RareData::TableSectionData>()->section_index;
  }

  // Return the baseline offset which the table-cell children should align
  // their baseline to.
  std::optional<LayoutUnit> TableCellAlignmentBaseline() const {
    const RareData::TableCellData* const data = GetTableCellData();
    return data ? data->table_cell_alignment_baseline : std::nullopt;
  }

  bool IsTableCellWithCollapsedBorders() const {
    const RareData::TableCellData* const data = GetTableCellData();
    return data && data->has_collapsed_borders;
  }

  // If we're block-fragmented AND the fragmentainer block-size is known, return
  // the total block-size of the fragmentainer that is to be created. This value
  // is inherited by descendant constraint spaces, as long as we don't enter
  // anything monolithic, or establish a nested fragmentation context. Note that
  // the value returned here is the actual size that will be set on the physical
  // fragment representing the fragmentainer, and 0 is an allowed value, even if
  // the fragmentation spec requires us to fit at least 1px of content in each
  // fragmentainer. See the utility function FragmentainerCapacity() for more
  // details.
  LayoutUnit FragmentainerBlockSize() const {
    return rare_data_ ? rare_data_->fragmentainer_block_size : kIndefiniteSize;
  }

  // Return true if we're column-balancing, and are in the initial pass where
  // we're calculating the initial minimal column block-size.
  bool IsInitialColumnBalancingPass() const {
    return BlockFragmentationType() == kFragmentColumn &&
           FragmentainerBlockSize() == kIndefiniteSize;
  }

  // Return true if we're block-fragmented and know our fragmentainer
  // block-size.
  bool HasKnownFragmentainerBlockSize() const {
    if (!HasBlockFragmentation() || IsInitialColumnBalancingPass())
      return false;
    // The only case where we allow an unknown fragmentainer block-size is if
    // we're in the initial column balancing pass.
    DCHECK(FragmentainerBlockSize() != kIndefiniteSize);
    return true;
  }

  // Return the border edge block-offset from the block-start of the
  // fragmentainer relative to the block-start of the current block in the
  // current fragmentainer. Note that if the current block starts in a previous
  // fragmentainer, we'll return the block-offset relative to the current
  // fragmentainer.
  LayoutUnit FragmentainerOffset() const {
    if (rare_data_ && HasBlockFragmentation()) {
      return rare_data_->fragmentainer_offset;
    }
    return LayoutUnit();
  }

  // Return true if we're at the start of the fragmentainer. In most cases this
  // will be equal to "FragmentainerOffset() <= LayoutUnit()", but not
  // necessarily for floats, since float margins are unbreakable. If a node is
  // at the start of the fragmentainer, and the node has an untruncated positive
  // block-start margin, FragmentainerOffset() will be greater than zero. This
  // normally means that the node *isn't* at the start of the fragmentainer, but
  // for floats, this should still be considered to be at the start.
  bool IsAtFragmentainerStart() const {
    return rare_data_ && rare_data_->is_at_fragmentainer_start;
  }

  // Return true if the content will be repeated in the next fragmentainer.
  // This is the case when an element is fixed positioned (printing only), or a
  // repeatable table header / footer. Will return false even for repeatable
  // content, if we can tell for sure that this is the last time that the node
  // will repeat.
  bool ShouldRepeat() const { return rare_data_ && rare_data_->should_repeat; }

  // Return true if we're inside repeatable content inside block fragmentation,
  // which is the case when an element is fixed positioned (printing only), or a
  // repeatable table header / footer.
  bool IsInsideRepeatableContent() const {
    return rare_data_ && rare_data_->is_inside_repeatable_content;
  }

  // Return true if this is inside of (and affected by) an ancestor with
  // break-inside:avoid.
  bool IsInsideBreakAvoid() const {
    return rare_data_ && rare_data_->is_inside_break_avoid;
  }

  // Whether the current constraint space is for the newly established
  // Formatting Context.
  bool IsNewFormattingContext() const {
    return bitfields_.is_new_formatting_context;
  }

  // Whether the current node is a table-cell.
  bool IsTableCell() const { return GetTableCellData(); }

  // Whether the table-cell fragment should be hidden (not painted) if it has
  // no children.
  bool HideTableCellIfEmpty() const {
    return rare_data_ && rare_data_->hide_table_cell_if_empty;
  }

  // Whether the fragment produced from layout should be anonymous, (e.g. it
  // may be a column in a multi-column layout). In such cases it shouldn't have
  // any borders or padding.
  bool IsAnonymous() const { return bitfields_.is_anonymous; }

  // Whether to use the ':first-line' style or not.
  // Note, this is not about the first line of the content to layout, but
  // whether the constraint space itself is on the first line, such as when it's
  // an inline block.
  // Also note this is true only when the document has ':first-line' rules.
  bool UseFirstLineStyle() const { return bitfields_.use_first_line_style; }

  // Returns true if an ancestor had clearance past adjoining floats.
  //
  // Typically this can be detected by seeing if a |ForcedBfcBlockOffset| is
  // set. However new formatting contexts may require additional passes (if
  // margins are adjoining or not), and without this extra bit of information
  // can get into a bad state.
  bool AncestorHasClearancePastAdjoiningFloats() const {
    return bitfields_.ancestor_has_clearance_past_adjoining_floats;
  }

  // How the baseline for the fragment should be calculated, see documentation
  // for |BaselineAlgorithmType|.
  BaselineAlgorithmType GetBaselineAlgorithmType() const {
    return static_cast<BaselineAlgorithmType>(
        bitfields_.baseline_algorithm_type);
  }

  // Which cache slot the output layout result should be stored in.
  LayoutResultCacheSlot CacheSlot() const {
    return static_cast<LayoutResultCacheSlot>(bitfields_.cache_slot);
  }

  // Some layout modes “stretch” their children to a fixed size (e.g. flex,
  // grid). These flags represented whether a layout needs to produce a
  // fragment that satisfies a fixed constraint in the inline and block
  // direction respectively.
  //
  // If these flags are true, the AvailableSize() is interpreted as the fixed
  // border-box size of this box in the respective dimension.
  bool IsFixedInlineSize() const { return bitfields_.is_fixed_inline_size; }

  bool IsFixedBlockSize() const { return bitfields_.is_fixed_block_size; }

  // The constraint space can have any of the combinations:
  // (1) !IsFixedBlockSize && !IsInitialBlockSizeIndefinite -- default
  // (2) !IsFixedBlockSize && IsInitialBlockSizeIndefinite -- Treat your height
  //     as indefinite when calculating your intrinsic block size.
  // (3) IsFixedBlockSize && !IsInitialBlockSizeIndefinite -- You must be this
  //     size and your children can resolve % block size against it.
  // (4) IsFixedBlockSize && IsInitialBlockSizeIndefinite -- You must be this
  //     size but your children *cannot* resolve % block size against it.
  //
  // The layout machinery (CalculateChildPercentageSize,
  // CalculateInitialFragmentGeometry, etc) handles all this, so individual
  // layout implementations don't need to do anything special UNLESS they let
  // specified block sizes influence the value passed to
  // SetIntrinsicBlock(intrinsic_block_size). If that happens, they need to
  // explicitly handle case 2 above.
  bool IsInitialBlockSizeIndefinite() const {
    return bitfields_.is_initial_block_size_indefinite;
  }

  // Returns the behavior of an 'auto' inline/block main-size.
  AutoSizeBehavior InlineAutoBehavior() const {
    return static_cast<AutoSizeBehavior>(bitfields_.inline_auto_behavior);
  }
  AutoSizeBehavior BlockAutoBehavior() const {
    return static_cast<AutoSizeBehavior>(bitfields_.block_auto_behavior);
  }
  bool IsInlineAutoBehaviorStretch() const {
    return InlineAutoBehavior() != AutoSizeBehavior::kFitContent;
  }
  bool IsBlockAutoBehaviorStretch() const {
    return BlockAutoBehavior() != AutoSizeBehavior::kFitContent;
  }

  // If this is a child of a table-cell.
  bool IsTableCellChild() const { return bitfields_.is_table_cell_child; }

  // If we should apply the restricted block-size behavior. See where this is
  // set within |BlockLayoutAlgorithm| for the conditions when this applies.
  bool IsRestrictedBlockSizeTableCellChild() const {
    return bitfields_.is_restricted_block_size_table_cell_child;
  }

  bool IsPaintedAtomically() const { return bitfields_.is_painted_atomically; }

  // Whether the fragment is not painted and adds nothing to the overflow of its
  // container, though it keeps its size and place, as a cell in a collapsed
  // column does.
  bool IsHiddenDueToLayout() const {
    return bitfields_.is_hidden_due_to_layout;
  }

  // If specified a layout should produce a Fragment which fragments at the
  // blockSize if possible.
  FragmentationType BlockFragmentationType() const {
    return rare_data_ ? static_cast<FragmentationType>(
                            rare_data_->block_direction_fragmentation_type)
                      : kFragmentNone;
  }

  // Return true if this constraint space participates in a fragmentation
  // context.
  bool HasBlockFragmentation() const {
    return BlockFragmentationType() != kFragmentNone;
  }

  // Return true if the node actually participates in block fragmentation, that
  // was disabled due to clipped overflow.
  bool IsBlockFragmentationForcedOff() const {
    return rare_data_ && rare_data_->is_block_fragmentation_forced_off;
  }

  // Return true if we're not allowed to break until we have placed some
  // content. This will prevent last-resort breaks when there's no container
  // separation, and we'll instead overflow the fragmentainer.
  bool RequiresContentBeforeBreaking() const {
    return rare_data_ && rare_data_->requires_content_before_breaking;
  }

  // Return true if there's an ancestor multicol container with balanced
  // columns that we might affect.
  bool IsInsideBalancedColumns() const {
    return rare_data_ && rare_data_->is_inside_balanced_columns;
  }

  // Return true if forced breaks inside should be ignored. This is needed by
  // out-of-flow positioned elements during column balancing.
  bool ShouldIgnoreForcedBreaks() const {
    return rare_data_ && rare_data_->should_ignore_forced_breaks;
  }

  // Return true if we're participating in the same block formatting context as
  // the one established by the nearest ancestor multicol container.
  bool IsInColumnBfc() const {
    return rare_data_ && rare_data_->is_in_column_bfc;
  }

  // True if there's a preceding break in the current fragmentainer (typically a
  // break in a parallel flow, or we wouldn't attempt to keep laying out).
  bool IsPastBreak() const { return rare_data_ && rare_data_->is_past_break; }

  // Return true if we would be at least our intrinsic block-size.
  //
  // During fragmentation we may have a stretch block-size (or similar) set,
  // which is determined without considering fragmentation. Without this flag
  // we may have content overflow which doesn't match web developers
  // expectations.
  // Grid (for example) will set this flag, and expand the row with this item in
  // order to accommodate the overflow.
  bool MinBlockSizeShouldEncompassIntrinsicSize() const {
    return rare_data_ &&
           rare_data_->min_block_size_should_encompass_intrinsic_size;
  }

  // Return the minimum break appeal allowed. This is used by multicol nested
  // inside another fragmentation context, if we're at a column row when there's
  // already content progress in the outer fragmentainer. The idea is that we
  // might avoid imperfect breaks, if we push content to the next column row in
  // the next outer fragmentainer (where there might be more space). In this
  // mode we'll set a high break appeal before the first child inside a resumed
  // container, so that any subsequent imperfect break will be weighed against
  // this. When a minimum is set, the code needs to guarantee that there will be
  // a column further ahead (in the next outer fragmentainer) where any break
  // appeal will be allowed (as usual), or we might get stuck in an infinite
  // loop, pushing the same content ahead of us, while creating columns with
  // nothing in them.
  BreakAppeal MinBreakAppeal() const {
    return rare_data_ ? static_cast<BreakAppeal>(rare_data_->min_break_appeal)
                      : kBreakAppealLastResort;
  }

  // In some cases, we may want to calculate the intial-break-before and
  // final-break-after values for a node outside of the normal fragmentation
  // pass. For example, the break values of flex/grid items in a row are
  // propagated to the row itself. Calculating the intial-break-before and
  // final-break-after for these items can be used to determine the break
  // appeal of a row before the full fragmentation layout pass is performed.
  bool ShouldPropagateChildBreakValues() const {
    return rare_data_ && rare_data_->propagate_child_break_values;
  }

  // Return true if the block size of the table-cell should be considered
  // restricted (e.g. height of the cell or its table is non-auto).
  bool IsRestrictedBlockSizeTableCell() const {
    return rare_data_ && rare_data_->is_restricted_block_size_table_cell;
  }

  // The amount of available space for block-start side annotation.
  // For the first box, this is the padding-block-start value of the container.
  // Otherwise, this comes from LayoutResult::BlockEndAnnotationSpace().
  // If the value is negative, it's block-end annotation overflow of the
  // previous box.
  LayoutUnit BlockStartAnnotationSpace() const {
    return rare_data_ ? rare_data_->block_start_annotation_space : LayoutUnit();
  }
  // Returns true if the layout object (and its descendants) have any ruby
  // annotations or text-emphasis marks.
  bool ContainsAnnotations() const { return bitfields_.contains_annotations; }

  LayoutUnit PreviousSiblingBlockEndAnnotationSpace() const {
    const RareData::BlockData* const data = GetBlockData();
    return data ? data->previous_sibling_block_end_annotation_space
                : LayoutUnit();
  }

  MarginStrut GetMarginStrut() const {
    const RareData::BlockData* const data = GetBlockData();
    return data ? data->margin_strut : MarginStrut();
  }

  // The BfcOffset is where the MarginStrut is placed within the block
  // formatting context.
  //
  // The current layout or a descendant layout may "resolve" the BFC offset,
  // i.e. decide where the current fragment should be placed within the BFC.
  //
  // This is done by:
  //   bfc_block_offset =
  //     space.GetBfcOffset().block_offset + space.GetMarginStrut().Sum();
  //
  // The BFC offset can get "resolved" in many circumstances (including, but
  // not limited to):
  //   - block_start border or padding in the current layout.
  //   - Text content, atomic inlines, (see LineBreaker).
  //   - The current layout having a block_size.
  //   - Clearance before a child.
  BfcOffset GetBfcOffset() const { return bfc_offset_; }

  // If present, and the current layout hasn't resolved its BFC block-offset
  // yet (see BfcOffset), the layout should position all of its floats at this
  // offset.
  //
  // This value is present if:
  //   - An ancestor had clearance past adjoining floats. In this case this
  //     value is calculated ahead of time.
  //   - A second layout pass is required as there were adjoining-floats
  //     within the tree, and an arbitrary sibling determined their BFC
  //     block-offset.
  //
  // This value should be propagated to child layouts if the current layout
  // hasn't resolved its BFC offset yet.
  std::optional<LayoutUnit> ForcedBfcBlockOffset() const {
    const RareData::BlockData* const data = GetBlockData();
    return data ? data->forced_bfc_block_offset : std::nullopt;
  }

  // If present, this is a hint as to where place any adjoining objects. This
  // isn't necessarily the final position, just where they ended up in a
  // previous layout pass.
  std::optional<LayoutUnit> OptimisticBfcBlockOffset() const {
    const RareData::BlockData* const data = GetBlockData();
    return data ? data->optimistic_bfc_block_offset : std::nullopt;
  }

  // The "expected" BFC block-offset is:
  //  - The |ForcedBfcBlockOffset| if set.
  //  - The |OptimisticBfcBlockOffset| if set.
  //  - Otherwise the |BfcOffset|.
  //
  // This represents where any adjoining-objects should be placed (potentially
  // optimistically)
  LayoutUnit ExpectedBfcBlockOffset() const {
    // A short-circuit optimization (must equivalent to below).
    if (!rare_data_) {
      DCHECK(!ForcedBfcBlockOffset());
      DCHECK(!OptimisticBfcBlockOffset());
      return bfc_offset_.block_offset;
    }

    return ForcedBfcBlockOffset().value_or(
        OptimisticBfcBlockOffset().value_or(GetBfcOffset().block_offset));
  }

  // Returns the types of preceding adjoining objects.
  // See |AdjoiningObjectTypes|.
  //
  // Adjoining floats are positioned at their correct position if the
  // |ForcedBfcBlockOffset()| is known.
  //
  // Adjoining floats should be treated differently when calculating clearance
  // on a block with adjoining block-start margin (in such cases we will know
  // up front that the block will need clearance, since, if it doesn't, the
  // float will be pulled along with the block, and the block will fail to
  // clear).
  AdjoiningObjectTypes GetAdjoiningObjectTypes() const {
    return bitfields_.adjoining_object_types;
  }

  // Return true if there were any earlier floats that may affect the current
  // layout.
  bool HasFloats() const { return !GetExclusionSpace().IsEmpty(); }

  bool HasClearanceOffset() const {
    return ClearanceOffset() != LayoutUnit::Min();
  }
  LayoutUnit ClearanceOffset() const {
    const RareData::BlockData* const data = GetBlockData();
    return data ? data->clearance_offset : LayoutUnit::Min();
  }

  // Return true if the BFC block-offset has been increased by the presence of
  // floats (e.g. clearance).
  bool IsPushedByFloats() const {
    return rare_data_ && rare_data_->is_pushed_by_floats;
  }

  // How many lines a box that clamps its lines may still show, or no value
  // where no ancestor does. It is zero or less past the last of them.
  std::optional<int> LinesUntilClamp() const {
    const RareData::BlockData* const data = GetBlockData();
    return data ? data->lines_until_clamp : std::nullopt;
  }

  // Return true if `text-box-trim:trim-start` is in effect at the beginning of
  // a node.
  bool ShouldTextBoxTrimNodeStart() const {
    return rare_data_ && rare_data_->should_text_box_trim_node_start;
  }
  // Return true if `text-box-trim:trim-end` is in effect at the end of a node.
  bool ShouldTextBoxTrimNodeEnd() const {
    return rare_data_ && rare_data_->should_text_box_trim_node_end;
  }
  // Return true if `text-box-trim:trim-start` is in effect at the beginning of
  // a fragmentainer.
  bool ShouldTextBoxTrimFragmentainerStart() const {
    return rare_data_ && rare_data_->should_text_box_trim_fragmentainer_start;
  }
  // Return true if `text-box-trim:trim-end` is in effect at the end of a
  // fragmentainer.
  bool ShouldTextBoxTrimFragmentainerEnd() const {
    return rare_data_ && rare_data_->should_text_box_trim_fragmentainer_end;
  }
  // Return true if the last line before clamp which is a descendant of a node
  // should trim to the end.
  bool ShouldTextBoxTrimInsideWhenLineClamp() const {
    return rare_data_ &&
           rare_data_->should_text_box_trim_inside_when_line_clamp;
  }

  // Apply `text-box-trim` to the block-end even if there are following content.
  bool ShouldForceTextBoxTrimEnd() const {
    return rare_data_ && rare_data_->should_force_text_box_trim_end;
  }

  // Trim trailing block-end margin, also margins on trailing self-collapsing
  // children.
  bool ShouldForceMarginTrimEnd() const {
    return rare_data_ && rare_data_->should_force_margin_trim_end;
  }

  // GetGridLayoutSubtreeOf() in grid/grid_data.h gives the subtree in it.
  const GridLayoutSubtreeHandle* GetGridLayoutSubtree() const {
    return rare_data_ ? rare_data_->grid_layout_subtree.get() : nullptr;
  }

  LogicalBoxSides IgnoreMarginsForStretch() const {
    return LogicalBoxSides(bitfields_.ignore_margins_for_stretch_inline_start,
                           bitfields_.ignore_margins_for_stretch_inline_end,
                           bitfields_.ignore_margins_for_stretch_block_start,
                           bitfields_.ignore_margins_for_stretch_block_end);
  }

  // Return true if the two constraint spaces are similar enough that it *may*
  // be possible to skip re-layout. If true is returned, the caller is expected
  // to verify that any constraint space size (available size, percentage size,
  // and so on) and BFC offset changes won't require re-layout, before skipping.
  bool MaySkipLayout(const ConstraintSpace& other) const {
    if (!bitfields_.MaySkipLayout(other.bitfields_))
      return false;

    if (!rare_data_ && !other.rare_data_) {
      return true;
    }

    const RareData initial;
    return (rare_data_ ? *rare_data_ : initial)
        .MaySkipLayout(other.rare_data_ ? *other.rare_data_ : initial);
  }

  // Returns true if the size constraints (stretch-block-size,
  // fixed-inline-size) are equal.
  bool AreInlineSizeConstraintsEqual(const ConstraintSpace& other) const {
    return bitfields_.AreInlineSizeConstraintsEqual(other.bitfields_);
  }
  bool AreBlockSizeConstraintsEqual(const ConstraintSpace& other) const {
    if (!bitfields_.AreBlockSizeConstraintsEqual(other.bitfields_))
      return false;
    if (!rare_data_ && !other.rare_data_) {
      return true;
    }
    return TableCellAlignmentBaseline() == other.TableCellAlignmentBaseline() &&
           MinBlockSizeShouldEncompassIntrinsicSize() ==
               other.MinBlockSizeShouldEncompassIntrinsicSize();
  }

  bool AreSizesEqual(const ConstraintSpace& other) const {
    return available_size_ == other.available_size_ &&
           percentage_size_ == other.percentage_size_;
  }

  // Gives the space of a row, which a cached result keeps, the data of the
  // table's new layout, where the row may have another index.
  void ReplaceTableRowData(const TableConstraintSpaceData& table_data,
                           size_t row_index);

 private:
  friend class ConstraintSpaceBuilder;

  // This struct defines all of the inputs to layout which we consider rare.
  // Primarily this is:
  //  - Percentage resolution sizes which differ from the available size or
  //    aren't indefinite.
  //  - The margin strut.
  //  - Anything to do with floats (the exclusion space, clearance offset, etc).
  //  - Anything to do with fragmentation.
  //
  // Most spaces have none of it, and copies of a space share it.
  struct RareData {
    // An inflow block which doesn't establish a new FC.
    struct BlockData {
      bool MaySkipLayout(const BlockData& other) const {
        return lines_until_clamp == other.lines_until_clamp &&
               previous_sibling_block_end_annotation_space ==
                   other.previous_sibling_block_end_annotation_space;
      }

      MarginStrut margin_strut;
      std::optional<LayoutUnit> optimistic_bfc_block_offset;
      std::optional<LayoutUnit> forced_bfc_block_offset;
      LayoutUnit clearance_offset = LayoutUnit::Min();
      LayoutUnit previous_sibling_block_end_annotation_space;
      std::optional<int> lines_until_clamp;
    };

    // A table-cell (display: table-cell).
    struct TableCellData {
      bool MaySkipLayout(const TableCellData& other) const {
        // NOTE: We don't compare |table_cell_alignment_baseline| as it is
        // still possible to hit the cache if this differs.
        return table_cell_borders == other.table_cell_borders &&
               table_cell_column_index == other.table_cell_column_index &&
               has_collapsed_borders == other.has_collapsed_borders;
      }

      BoxStrut table_cell_borders;
      std::optional<size_t> table_cell_column_index;
      std::optional<LayoutUnit> table_cell_alignment_baseline;
      bool has_collapsed_borders = false;
    };

    // A table-row (display: table-row).
    struct TableRowData {
      bool MaySkipLayout(const TableRowData& other) const {
        return table_data->IsTableSpecificDataEqual(*other.table_data) &&
               table_data->MaySkipRowLayout(*other.table_data, row_index,
                                            other.row_index);
      }

      scoped_refptr<const TableConstraintSpaceData> table_data;
      size_t row_index = 0;
    };

    // A table-section (display: table-row-group and its kin).
    struct TableSectionData {
      bool MaySkipLayout(const TableSectionData& other) const {
        return table_data->IsTableSpecificDataEqual(*other.table_data) &&
               table_data->MaySkipSectionLayout(
                   *other.table_data, section_index, other.section_index);
      }

      scoped_refptr<const TableConstraintSpaceData> table_data;
      size_t section_index = 0;
    };

    // Whether what `other` has that a box may depend on is the same. Offsets
    // and block sizes are for the caller to look at.
    bool MaySkipLayout(const RareData& other) const;

    // The data of the kind of box the space is for, made if the space has none.
    // A space has data of one kind only.
    template <typename Data>
    Data& Ensure() {
      DCHECK(std::holds_alternative<std::monostate>(data) ||
             std::holds_alternative<Data>(data));
      if (!std::holds_alternative<Data>(data)) {
        data.template emplace<Data>();
      }
      return std::get<Data>(data);
    }
    template <typename Data>
    const Data* Get() const {
      return std::get_if<Data>(&data);
    }

    std::variant<std::monostate,
                 BlockData,
                 TableCellData,
                 TableRowData,
                 TableSectionData>
        data;

    LayoutUnit block_start_annotation_space;
    LayoutUnit replaced_child_percentage_resolution_block_size =
        kIndefiniteSize;
    LayoutUnit fragmentainer_block_size = kIndefiniteSize;
    LayoutUnit fragmentainer_offset;
    scoped_refptr<const GridLayoutSubtreeHandle> grid_layout_subtree;

    bool is_pushed_by_floats : 1 = false;
    bool is_restricted_block_size_table_cell : 1 = false;
    bool hide_table_cell_if_empty : 1 = false;
    unsigned block_direction_fragmentation_type : 2 =
        static_cast<unsigned>(kFragmentNone);
    bool is_block_fragmentation_forced_off : 1 = false;
    bool requires_content_before_breaking : 1 = false;
    bool is_inside_balanced_columns : 1 = false;
    bool should_ignore_forced_breaks : 1 = false;
    bool is_in_column_bfc : 1 = false;
    bool is_past_break : 1 = false;
    bool min_block_size_should_encompass_intrinsic_size : 1 = false;
    bool uses_orthogonal_fallback_inline_size : 1 = false;
    unsigned min_break_appeal : kBreakAppealBitsNeeded =
        static_cast<unsigned>(kBreakAppealLastResort);
    bool propagate_child_break_values : 1 = false;
    bool is_at_fragmentainer_start : 1 = false;
    bool should_repeat : 1 = false;
    bool is_inside_repeatable_content : 1 = false;
    bool is_inside_break_avoid : 1 = false;
    bool should_text_box_trim_node_start : 1 = false;
    bool should_text_box_trim_node_end : 1 = false;
    bool should_text_box_trim_fragmentainer_start : 1 = false;
    bool should_text_box_trim_fragmentainer_end : 1 = false;
    bool should_force_text_box_trim_end : 1 = false;
    bool should_text_box_trim_inside_when_line_clamp : 1 = false;
    bool should_force_margin_trim_end : 1 = false;
  };

  struct SharedRareData final : public base::RefCounted<SharedRareData>,
                                public RareData {
    SharedRareData();
    SharedRareData(const SharedRareData& other);

   private:
    friend class base::RefCounted<SharedRareData>;
    ~SharedRareData();
  };

  // This struct simply allows us easily copy, compare, and initialize all the
  // bitfields without having to explicitly copy, compare, and initialize each
  // one (see the outer class constructors, and assignment operators).
  struct Bitfields {
   public:
    explicit Bitfields(WritingDirectionMode writing_direction);
    Bitfields(const Bitfields& other);

    bool MaySkipLayout(const Bitfields& other) const {
      return adjoining_object_types == other.adjoining_object_types &&
             writing_mode == other.writing_mode &&
             direction == other.direction &&
             is_anonymous == other.is_anonymous &&
             is_new_formatting_context == other.is_new_formatting_context &&
             is_orthogonal_writing_mode_root ==
                 other.is_orthogonal_writing_mode_root &&
             is_painted_atomically == other.is_painted_atomically &&
             is_hidden_due_to_layout == other.is_hidden_due_to_layout &&
             use_first_line_style == other.use_first_line_style &&
             ancestor_has_clearance_past_adjoining_floats ==
                 other.ancestor_has_clearance_past_adjoining_floats &&
             contains_annotations == other.contains_annotations &&
             ignore_margins_for_stretch_inline_start ==
                 other.ignore_margins_for_stretch_inline_start &&
             ignore_margins_for_stretch_inline_end ==
                 other.ignore_margins_for_stretch_inline_end &&
             ignore_margins_for_stretch_block_start ==
                 other.ignore_margins_for_stretch_block_start &&
             ignore_margins_for_stretch_block_end ==
                 other.ignore_margins_for_stretch_block_end &&
             baseline_algorithm_type == other.baseline_algorithm_type;
    }

    bool AreInlineSizeConstraintsEqual(const Bitfields& other) const {
      return inline_auto_behavior == other.inline_auto_behavior &&
             is_fixed_inline_size == other.is_fixed_inline_size;
    }
    bool AreBlockSizeConstraintsEqual(const Bitfields& other) const {
      return block_auto_behavior == other.block_auto_behavior &&
             is_fixed_block_size == other.is_fixed_block_size &&
             is_initial_block_size_indefinite ==
                 other.is_initial_block_size_indefinite &&
             is_table_cell_child == other.is_table_cell_child &&
             is_restricted_block_size_table_cell_child ==
                 other.is_restricted_block_size_table_cell_child;
    }

    unsigned adjoining_object_types : 3 =
        static_cast<unsigned>(AdjoiningObjectTypeValue::kAdjoiningNone);
    unsigned writing_mode : 3;
    unsigned direction : 1;

    unsigned is_anonymous : 1 = false;
    unsigned is_new_formatting_context : 1 = false;
    unsigned is_orthogonal_writing_mode_root : 1 = false;

    unsigned is_painted_atomically : 1 = false;
    unsigned is_hidden_due_to_layout : 1 = false;
    unsigned use_first_line_style : 1 = false;
    unsigned ancestor_has_clearance_past_adjoining_floats : 1 = false;

    unsigned contains_annotations : 1 = false;

    unsigned ignore_margins_for_stretch_inline_start : 1 = false;
    unsigned ignore_margins_for_stretch_inline_end : 1 = false;
    unsigned ignore_margins_for_stretch_block_start : 1 = false;
    unsigned ignore_margins_for_stretch_block_end : 1 = false;

    unsigned baseline_algorithm_type : 1 =
        static_cast<unsigned>(BaselineAlgorithmType::kDefault);

    unsigned cache_slot : 1 =
        static_cast<unsigned>(LayoutResultCacheSlot::kLayout);

    // Size constraints.
    unsigned inline_auto_behavior : 2 =
        static_cast<unsigned>(AutoSizeBehavior::kFitContent);
    unsigned block_auto_behavior : 2 =
        static_cast<unsigned>(AutoSizeBehavior::kFitContent);
    unsigned is_fixed_inline_size : 1 = false;
    unsigned is_fixed_block_size : 1 = false;
    unsigned is_initial_block_size_indefinite : 1 = false;
    unsigned is_table_cell_child : 1 = false;
    unsigned is_restricted_block_size_table_cell_child : 1 = false;
  };

  explicit ConstraintSpace(WritingDirectionMode writing_direction);

  const RareData::BlockData* GetBlockData() const {
    return rare_data_ ? rare_data_->Get<RareData::BlockData>() : nullptr;
  }
  const RareData::TableCellData* GetTableCellData() const {
    return rare_data_ ? rare_data_->Get<RareData::TableCellData>() : nullptr;
  }

  LogicalSize available_size_;
  LogicalSize percentage_size_;
  BfcOffset bfc_offset_;

  ExclusionSpace exclusion_space_;
  scoped_refptr<const SharedRareData> rare_data_;
  Bitfields bitfields_;
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_CONSTRAINT_SPACE_H_
