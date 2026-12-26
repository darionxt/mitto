// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/layout/flex/flex_layout_algorithm.h"

#include <algorithm>
#include <optional>
#include <ranges>
#include <utility>
#include <vector>

#include "base/check.h"
#include "base/check_op.h"
#include "base/containers/span.h"
#include "base/memory/stack_allocated.h"
#include "base/notreached.h"
#include "base/types/optional_util.h"
#include "mitto/dom/node.h"
#include "mitto/fonts/font_baseline.h"
#include "mitto/layout/baseline_utils.h"
#include "mitto/layout/casting.h"
#include "mitto/layout/constraint_space_builder.h"
#include "mitto/layout/disable_layout_side_effects_scope.h"
#include "mitto/layout/flex/flex_child_iterator.h"
#include "mitto/layout/flex/flex_line_breaker.h"
#include "mitto/layout/flex/line_flexer.h"
#include "mitto/layout/geometry/box_strut.h"
#include "mitto/layout/geometry/layout_unit_diffuser.h"
#include "mitto/layout/geometry/static_position.h"
#include "mitto/layout/layout_box.h"
#include "mitto/layout/layout_input_node.h"
#include "mitto/layout/length_utils.h"
#include "mitto/layout/logical_box_fragment.h"
#include "mitto/layout/physical_box_fragment.h"
#include "mitto/layout/replaced_size_utils.h"
#include "mitto/layout/space_utils.h"
#include "mitto/layout/table/table_node.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/length.h"
#include "mitto/style/writing_direction_mode.h"
#include "mitto/style/writing_mode_utils.h"

namespace mitto {

namespace {

template <typename Value>
class PhysicalToFlex {
  STACK_ALLOCATED();

 public:
  PhysicalToFlex(WritingDirectionMode writing_direction,
                 bool is_column,
                 Value top,
                 Value right,
                 Value bottom,
                 Value left)
      : logical_(writing_direction, top, right, bottom, left),
        is_column_(is_column) {}

  Value MainStart() const {
    return is_column_ ? logical_.BlockStart() : logical_.InlineStart();
  }
  Value MainEnd() const {
    return is_column_ ? logical_.BlockEnd() : logical_.InlineEnd();
  }
  Value CrossStart() const {
    return is_column_ ? logical_.InlineStart() : logical_.BlockStart();
  }
  Value CrossEnd() const {
    return is_column_ ? logical_.InlineEnd() : logical_.BlockEnd();
  }

 private:
  PhysicalToLogical<Value> logical_;
  bool is_column_;
};

class BaselineAccumulator {
  STACK_ALLOCATED();

 public:
  explicit BaselineAccumulator(const ComputedStyle& style)
      : font_baseline_(style.GetFontBaseline()) {}

  void AccumulateItem(const LogicalBoxFragment& fragment,
                      const LayoutUnit block_offset,
                      bool is_first_line,
                      bool is_last_line) {
    if (is_first_line) {
      if (!first_fallback_baseline_) {
        first_fallback_baseline_ =
            block_offset + fragment.FirstBaselineOrSynthesize(font_baseline_);
      }
    }

    if (is_last_line) {
      last_fallback_baseline_ =
          block_offset + fragment.LastBaselineOrSynthesize(font_baseline_);
    }
  }

  void AccumulateLine(const FlexLine& line,
                      bool is_first_line,
                      bool is_last_line) {
    if (is_first_line) {
      if (line.major_baseline != LayoutUnit::Min()) {
        first_major_baseline_ = line.cross_axis_offset + line.major_baseline;
      }
      if (line.minor_baseline != LayoutUnit::Min()) {
        first_minor_baseline_ =
            line.cross_axis_offset + line.line_cross_size - line.minor_baseline;
      }
    }

    if (is_last_line) {
      if (line.major_baseline != LayoutUnit::Min()) {
        last_major_baseline_ = line.cross_axis_offset + line.major_baseline;
      }
      if (line.minor_baseline != LayoutUnit::Min()) {
        last_minor_baseline_ =
            line.cross_axis_offset + line.line_cross_size - line.minor_baseline;
      }
    }
  }

  std::optional<LayoutUnit> FirstBaseline() const {
    if (first_major_baseline_) {
      return *first_major_baseline_;
    }
    if (first_minor_baseline_) {
      return *first_minor_baseline_;
    }
    return first_fallback_baseline_;
  }
  std::optional<LayoutUnit> LastBaseline() const {
    if (last_minor_baseline_) {
      return *last_minor_baseline_;
    }
    if (last_major_baseline_) {
      return *last_major_baseline_;
    }
    return last_fallback_baseline_;
  }

 private:
  FontBaseline font_baseline_;

  std::optional<LayoutUnit> first_major_baseline_;
  std::optional<LayoutUnit> first_minor_baseline_;
  std::optional<LayoutUnit> first_fallback_baseline_;

  std::optional<LayoutUnit> last_major_baseline_;
  std::optional<LayoutUnit> last_minor_baseline_;
  std::optional<LayoutUnit> last_fallback_baseline_;
};

LayoutUnit RowGap(const ComputedStyle& style,
                  LogicalSize percentage_resolution_size) {
  return ResolveRowGapLength(style, percentage_resolution_size.block_size)
      .value_or(LayoutUnit());
}

LayoutUnit ColumnGap(const ComputedStyle& style,
                     LogicalSize percentage_resolution_size) {
  return ResolveColumnGapLength(style, percentage_resolution_size.inline_size)
      .value_or(LayoutUnit());
}

// The number of items of a line, unsigned and of 32 bits as Blink's, which
// divides sizes by it.
uint32_t CountOf(const std::vector<uint32_t>& item_indices) {
  return static_cast<uint32_t>(item_indices.size());
}

}  // anonymous namespace

FlexLayoutAlgorithm::FlexLayoutAlgorithm(const LayoutAlgorithmParams& params)
    : LayoutAlgorithm(params),
      is_webkit_box_(Style().IsDeprecatedFlexbox()),
      is_column_(Style().ResolvedIsColumnFlexDirection()),
      is_wrap_reverse_(Style().ResolvedIsFlexWrapReverse()),
      is_reverse_direction_(Style().ResolvedIsReverseFlexDirection()),
      is_multi_line_(!Style().ResolvedIsFlexNowrap()),
      is_horizontal_flow_(Style().IsHorizontalWritingMode() ? !is_column_
                                                            : is_column_),
      is_cross_size_definite_(IsContainerCrossSizeDefinite()),
      balance_min_line_count_(Style().ResolvedFlexLineCount()),
      child_percentage_size_(
          CalculateChildPercentageSize(GetConstraintSpace(),
                                       Node(),
                                       ChildAvailableSize())),
      gap_between_items_(is_column_
                             ? RowGap(Style(), child_percentage_size_)
                             : ColumnGap(Style(), child_percentage_size_)),
      gap_between_lines_(is_column_ ? ColumnGap(Style(), child_percentage_size_)
                                    : RowGap(Style(), child_percentage_size_)) {
}

void FlexLayoutAlgorithm::SetupRelayoutData(const FlexLayoutAlgorithm& previous,
                                            RelayoutType relayout_type) {
  LayoutAlgorithm::SetupRelayoutData(previous, relayout_type);

  if (relayout_type == kRelayoutIgnoringChildScrollbarChanges) {
    ignore_child_scrollbar_changes_ = true;
  } else {
    ignore_child_scrollbar_changes_ = previous.ignore_child_scrollbar_changes_;
  }
}

StyleContentAlignmentData FlexLayoutAlgorithm::ResolvedJustifyContent() const {
  if (is_webkit_box_) {
    const EBoxPack box_pack = Style().BoxPack();
    const ContentPosition position = ([&]() {
      switch (box_pack) {
        case EBoxPack::kCenter:
          return ContentPosition::kCenter;
        case EBoxPack::kJustify:
        case EBoxPack::kStart:
          return ContentPosition::kFlowStart;
        case EBoxPack::kEnd:
          return ContentPosition::kFlowEnd;
      }
    })();
    const ContentDistributionType distribution =
        box_pack == EBoxPack::kJustify ? ContentDistributionType::kSpaceBetween
                                       : ContentDistributionType::kDefault;
    return StyleContentAlignmentData(position, distribution,
                                     OverflowAlignment::kDefault);
  }

  const auto writing_direction = GetConstraintSpace().GetWritingDirection();
  const StyleContentAlignmentData& justify_content = Style().JustifyContent();

  // Coerce 'left'/'right' to their logical variants.
  ContentPosition position = justify_content.GetUsedPosition();
  if (position == ContentPosition::kLeft ||
      position == ContentPosition::kRight) {
    if (is_column_) {
      if (writing_direction.IsHorizontal()) {
        // The main-axis is in the top-down direction, fallback to start.
        position = ContentPosition::kStart;
      } else {
        LogicalToPhysical physical(
            writing_direction, ContentPosition::kStart, ContentPosition::kEnd,
            ContentPosition::kStart, ContentPosition::kEnd);
        position = position == ContentPosition::kLeft ? physical.Left()
                                                      : physical.Right();
      }
    } else {
      position =
          ((position == ContentPosition::kLeft) == writing_direction.IsLtr())
              ? ContentPosition::kStart
              : ContentPosition::kEnd;
    }
  }

  return StyleContentAlignmentData(position, justify_content.Distribution(),
                                   justify_content.Overflow());
}

ItemPosition FlexLayoutAlgorithm::ResolvedAlignSelf(
    const ComputedStyle& child_style,
    bool is_out_of_flow) const {
  // Any auto-margins coerce the alignment to 'flex-start'.
  if (!is_out_of_flow) {
    if (is_horizontal_flow_) {
      if (child_style.MarginTop().IsAuto() ||
          child_style.MarginBottom().IsAuto()) {
        return ItemPosition::kFlowStart;
      }
    } else {
      if (child_style.MarginLeft().IsAuto() ||
          child_style.MarginRight().IsAuto()) {
        return ItemPosition::kFlowStart;
      }
    }
  }

  // '-webkit-box' has a relatively simple alignment mapping (no need to coerce
  // 'self-start', etc).
  if (is_webkit_box_) {
    switch (Style().BoxAlign()) {
      case EBoxAlignment::kBaseline:
        return ItemPosition::kBaseline;
      case EBoxAlignment::kCenter:
        return ItemPosition::kCenter;
      case EBoxAlignment::kStretch:
        return ItemPosition::kStretch;
      case EBoxAlignment::kStart:
        return ItemPosition::kFlowStart;
      case EBoxAlignment::kEnd:
        return ItemPosition::kFlowEnd;
    }
  }

  ItemPosition align =
      child_style
          .ResolvedAlignSelf(
              {ItemPosition::kStretch, OverflowAlignment::kDefault}, &Style())
          .GetUsedPosition();
  DCHECK_NE(align, ItemPosition::kAuto);
  DCHECK_NE(align, ItemPosition::kNormal);
  DCHECK_NE(align, ItemPosition::kLeft) << "left, right are only for justify";
  DCHECK_NE(align, ItemPosition::kRight) << "left, right are only for justify";

  if (align == ItemPosition::kStart) {
    return ItemPosition::kFlowStart;
  }
  if (align == ItemPosition::kEnd) {
    return ItemPosition::kFlowEnd;
  }

  LogicalToLogical<ItemPosition> logical(
      child_style.GetWritingDirection(),
      GetConstraintSpace().GetWritingDirection(), ItemPosition::kFlowStart,
      ItemPosition::kFlowEnd, ItemPosition::kFlowStart, ItemPosition::kFlowEnd);
  if (align == ItemPosition::kSelfStart) {
    return is_column_ ? logical.InlineStart() : logical.BlockStart();
  }
  if (align == ItemPosition::kSelfEnd) {
    return is_column_ ? logical.InlineEnd() : logical.BlockEnd();
  }

  if (is_wrap_reverse_) {
    if (align == ItemPosition::kFlowStart) {
      align = ItemPosition::kFlowEnd;
    } else if (align == ItemPosition::kFlowEnd) {
      align = ItemPosition::kFlowStart;
    }
  }

  return align;
}

LayoutUnit FlexLayoutAlgorithm::MainAxisContentExtent(
    LayoutUnit sum_hypothetical_main_size) const {
  if (is_column_) {
    const LayoutUnit border_scrollbar_padding =
        BorderScrollbarPadding().BlockSum();

    // Ensure the intrinsic-size include the border/scrollbar/padding.
    const LayoutUnit intrinsic_size =
        sum_hypothetical_main_size == kIndefiniteSize
            ? kIndefiniteSize
            : sum_hypothetical_main_size + border_scrollbar_padding;

    // First attempt to resolve the block-size using the (potentially
    // indefinite) intrinsic-size.
    const LayoutUnit block_size = ComputeBlockSizeForFragment(
        GetConstraintSpace(), Node(), BorderPadding(), intrinsic_size,
        container_builder_.InlineSize());
    if (block_size != kIndefiniteSize) {
      return (block_size - border_scrollbar_padding).ClampNegativeToZero();
    }

    // The block-size was indefinite, use the max block-size instead.
    const LayoutUnit max_block_size =
        ComputeInitialMinMaxBlockSizes(GetConstraintSpace(), Node(),
                                       BorderPadding())
            .max_size;
    if (max_block_size != LayoutUnit::Max()) {
      return (max_block_size - border_scrollbar_padding).ClampNegativeToZero();
    }

    return LayoutUnit::Max();
  }

  return ChildAvailableSize().inline_size;
}

LayoutUnit FlexLayoutAlgorithm::BaselineAscent(
    const FlexItem& item,
    const PhysicalBoxFragment& fragment) const {
  LogicalBoxFragment baseline_fragment(item.baseline_writing_direction,
                                       fragment);

  const bool is_last_baseline = item.alignment == ItemPosition::kLastBaseline;
  const auto font_baseline = Style().GetFontBaseline();
  LayoutUnit baseline =
      is_last_baseline
          ? baseline_fragment.LastBaselineOrSynthesize(font_baseline)
          : baseline_fragment.FirstBaselineOrSynthesize(font_baseline);
  if (is_wrap_reverse_ != is_last_baseline) {
    baseline = baseline_fragment.BlockSize() - baseline;
  }

  const PhysicalToFlex margins(
      GetConstraintSpace().GetWritingDirection(), is_column_,
      item.initial_margins.top, item.initial_margins.right,
      item.initial_margins.bottom, item.initial_margins.left);
  return item.baseline_group == BaselineGroup::kMajor
             ? margins.CrossStart() + baseline
             : margins.CrossEnd() + baseline;
}

LayoutUnit FlexLayoutAlgorithm::SynthesizedBaselineAscent(
    const FlexItem& item,
    const LayoutUnit block_size) const {
  const bool is_last_baseline = item.alignment == ItemPosition::kLastBaseline;
  const auto font_baseline = Style().GetFontBaseline();

  LayoutUnit baseline = LogicalBoxFragment::SynthesizedBaseline(
      font_baseline, item.baseline_writing_direction.IsFlippedLines(),
      block_size);
  if (is_wrap_reverse_ != is_last_baseline) {
    baseline = block_size - baseline;
  }

  const PhysicalToFlex margins(
      GetConstraintSpace().GetWritingDirection(), is_column_,
      item.initial_margins.top, item.initial_margins.right,
      item.initial_margins.bottom, item.initial_margins.left);
  return item.baseline_group == BaselineGroup::kMajor
             ? margins.CrossStart() + baseline
             : margins.CrossEnd() + baseline;
}

bool FlexLayoutAlgorithm::ShouldApplyAutoMinSize(const BlockNode& child) const {
  // webkit-box treats min-size: auto as 0.
  if (is_webkit_box_) {
    return false;
  }
  if (child.ShouldApplySizeContainment()) {
    return false;
  }
  // Note that the spec uses "scroll container", but it's resolved to just look
  // at the computed value of overflow not being scrollable, see:
  // https://github.com/w3c/csswg-drafts/issues/7714#issuecomment-1879319762
  const auto& child_style = child.Style();
  if (is_horizontal_flow_ ? child_style.IsOverflowValueScrollableX()
                          : child_style.IsOverflowValueScrollableY()) {
    return false;
  }
  const Length& min =
      is_horizontal_flow_ ? child_style.MinWidth() : child_style.MinHeight();
  return min.HasAuto();
}

namespace {

enum AxisEdge { kStart, kCenter, kEnd };

// Maps the resolved justify-content value to a static-position edge.
AxisEdge MainAxisStaticPositionEdge(
    const StyleContentAlignmentData& justify_content,
    bool is_reverse_direction) {
  const ContentPosition content_position =
      justify_content.GetComputedPosition();
  DCHECK_NE(content_position, ContentPosition::kLeft);
  DCHECK_NE(content_position, ContentPosition::kRight);
  DCHECK_NE(content_position, ContentPosition::kFlexStart);
  DCHECK_NE(content_position, ContentPosition::kFlexEnd);
  if (content_position == ContentPosition::kFlowEnd) {
    return is_reverse_direction ? AxisEdge::kStart : AxisEdge::kEnd;
  }

  if (content_position == ContentPosition::kCenter ||
      justify_content.Distribution() == ContentDistributionType::kSpaceAround ||
      justify_content.Distribution() == ContentDistributionType::kSpaceEvenly) {
    return AxisEdge::kCenter;
  }

  if (content_position == ContentPosition::kStart) {
    return AxisEdge::kStart;
  }
  if (content_position == ContentPosition::kEnd) {
    return AxisEdge::kEnd;
  }

  return is_reverse_direction ? AxisEdge::kEnd : AxisEdge::kStart;
}

// Maps the resolved alignment value to a static-position edge.
AxisEdge CrossAxisStaticPositionEdge(const ItemPosition alignment,
                                     bool is_wrap_reverse) {
  // `ResolvedAlignSelf` accounts for 'wrap-reverse' for 'flow-start' and
  // 'flow-end', but not 'stretch'. For static positioning, 'stretch' should
  // behave like 'flow-start'.
  if (is_wrap_reverse && alignment == ItemPosition::kStretch) {
    return AxisEdge::kEnd;
  }

  if (alignment == ItemPosition::kFlowEnd ||
      alignment == ItemPosition::kLastBaseline) {
    return AxisEdge::kEnd;
  }

  if (alignment == ItemPosition::kCenter) {
    return AxisEdge::kCenter;
  }

  return AxisEdge::kStart;
}

}  // namespace

void FlexLayoutAlgorithm::HandleOutOfFlowPositionedItems(
    HeapValueVector<cppgc::Member<LayoutBox>>& oof_children) {
  if (oof_children.empty()) {
    return;
  }

  using InlineEdge = LogicalStaticPosition::InlineEdge;
  using BlockEdge = LogicalStaticPosition::BlockEdge;
  using LogicalAlignmentDirection =
      LogicalStaticPosition::LogicalAlignmentDirection;

  BoxStrut border_scrollbar_padding = BorderScrollbarPadding();
  border_scrollbar_padding.block_start =
      container_builder_.OriginalBorderScrollbarPaddingBlockStart();

  LogicalSize total_fragment_size = {container_builder_.InlineSize(),
                                     total_block_size_};
  total_fragment_size =
      ShrinkLogicalSize(total_fragment_size, border_scrollbar_padding);

  const StyleContentAlignmentData justify_content = ResolvedJustifyContent();
  const AxisEdge main_axis_edge =
      MainAxisStaticPositionEdge(justify_content, is_reverse_direction_);

  for (LayoutBox* oof_child : oof_children) {
    BlockNode child(oof_child);

    const ItemPosition position =
        ResolvedAlignSelf(child.Style(), /* is_out_of_flow */ true);
    AxisEdge cross_axis_edge =
        CrossAxisStaticPositionEdge(position, is_wrap_reverse_);

    AxisEdge inline_axis_edge = is_column_ ? cross_axis_edge : main_axis_edge;
    AxisEdge block_axis_edge = is_column_ ? main_axis_edge : cross_axis_edge;

    LogicalStaticPosition static_pos;
    static_pos.offset = border_scrollbar_padding.StartOffset();

    // Determine the static-position based off the axis-edge.
    if (block_axis_edge == AxisEdge::kStart) {
      static_pos.block_edge = BlockEdge::kBlockStart;
    } else if (block_axis_edge == AxisEdge::kCenter) {
      static_pos.block_edge = BlockEdge::kBlockCenter;
      static_pos.offset.block_offset += total_fragment_size.block_size / 2;
    } else {
      static_pos.block_edge = BlockEdge::kBlockEnd;
      static_pos.offset.block_offset += total_fragment_size.block_size;
    }

    if (inline_axis_edge == AxisEdge::kStart) {
      static_pos.inline_edge = InlineEdge::kInlineStart;
    } else if (inline_axis_edge == AxisEdge::kCenter) {
      static_pos.inline_edge = InlineEdge::kInlineCenter;
      static_pos.offset.inline_offset += total_fragment_size.inline_size / 2;
    } else {
      static_pos.inline_edge = InlineEdge::kInlineEnd;
      static_pos.offset.inline_offset += total_fragment_size.inline_size;
    }

    static_pos.align_self_direction = is_column_
                                          ? LogicalAlignmentDirection::kInline
                                          : LogicalAlignmentDirection::kBlock;

    container_builder_.AddOutOfFlowChildCandidate(child, static_pos);
  }
  oof_children.clear();
}

void FlexLayoutAlgorithm::SetReadingFlowNodes(
    const FlexLineVector& flex_lines) {
  const auto& style = Style();
  const EReadingFlow reading_flow = style.ReadingFlow();
  if (reading_flow != EReadingFlow::kFlexVisual &&
      reading_flow != EReadingFlow::kFlexFlow) {
    return;
  }
  HeapValueVector<cppgc::Member<mitto::Node>> reading_flow_nodes;
  reading_flow_nodes.reserve(flex_items_.size());
  // Add flex item if it is a DOM node
  auto add_item_if_needed = [&](const uint32_t item_index) {
    if (mitto::Node* node = flex_items_[item_index].block_node.GetDOMNode()) {
      reading_flow_nodes.push_back(node);
    }
  };
  // Given CSS reading-flow, flex-flow, flex-direction; read values
  // in correct order.
  auto add_flex_items = [&](const FlexLine& line) {
    if (reading_flow == EReadingFlow::kFlexFlow && is_reverse_direction_) {
      for (const uint32_t item_index : std::views::reverse(line.item_indices)) {
        add_item_if_needed(item_index);
      }
    } else {
      for (const uint32_t item_index : line.item_indices) {
        add_item_if_needed(item_index);
      }
    }
  };
  if (reading_flow == EReadingFlow::kFlexFlow && is_wrap_reverse_) {
    for (const auto& line : std::views::reverse(flex_lines)) {
      add_flex_items(line);
    }
  } else {
    for (const auto& line : flex_lines) {
      add_flex_items(line);
    }
  }
  container_builder_.SetReadingFlowNodes(std::move(reading_flow_nodes));
}

bool FlexLayoutAlgorithm::IsContainerCrossSizeDefinite() const {
  // A column flexbox's cross axis is an inline size, so is definite.
  if (is_column_) {
    return true;
  }

  return ChildAvailableSize().block_size != kIndefiniteSize;
}

ConstraintSpace FlexLayoutAlgorithm::BuildSpaceForIntrinsicInlineSize(
    const BlockNode& child,
    ItemPosition alignment) const {
  MinMaxConstraintSpaceBuilder builder(GetConstraintSpace(), Style(), child,
                                       /* is_new_fc */ true);
  builder.SetAvailableBlockSize(ChildAvailableSize().block_size);
  builder.SetPercentageResolutionBlockSize(child_percentage_size_.block_size);
  if (!is_column_ && !is_multi_line_ && alignment == ItemPosition::kStretch) {
    builder.SetBlockAutoBehavior(AutoSizeBehavior::kStretchExplicit);
  }
  return builder.ToConstraintSpace();
}

ConstraintSpace FlexLayoutAlgorithm::BuildSpaceForFlexBasis(
    const BlockNode& flex_item) const {
  ConstraintSpaceBuilder space_builder(GetConstraintSpace(),
                                       flex_item.Style().GetWritingDirection(),
                                       /* is_new_fc */ true);
  SetOrthogonalFallbackInlineSizeIfNeeded(Style(), flex_item, &space_builder);

  // This space is only used for resolving lengths, not for layout. We only
  // need the available and percentage sizes.
  space_builder.SetAvailableSize(ChildAvailableSize());
  space_builder.SetPercentageResolutionSize(child_percentage_size_);
  return space_builder.ToConstraintSpace();
}

const ConstraintSpace FlexLayoutAlgorithm::BuildSpaceForLayout(
    const BlockNode& node,
    ItemPosition alignment,
    bool is_initial_block_size_indefinite,
    std::optional<LayoutUnit> override_inline_size,
    std::optional<LayoutUnit> main_axis_final_size,
    std::optional<LayoutUnit> line_cross_size) const {
  ConstraintSpaceBuilder builder(GetConstraintSpace(),
                                 node.Style().GetWritingDirection(),
                                 /* is_new_fc */ true);
  SetOrthogonalFallbackInlineSizeIfNeeded(Style(), node, &builder);
  builder.SetIsPaintedAtomically(true);

  // Until we have a line cross-size, everything is a measure pass.
  if (!line_cross_size) {
    builder.SetCacheSlot(LayoutResultCacheSlot::kMeasure);
  }

  LogicalSize available_size = ChildAvailableSize();
  LogicalSize percentage_size = child_percentage_size_;

  // If we are balancing with a minimum line-count, divide the cross-axis
  // available-space if definite.
  if (balance_min_line_count_) {
    const LayoutUnit gap_size =
        (*balance_min_line_count_ - 1) * gap_between_lines_;
    if (is_column_) {
      if (available_size.inline_size != kIndefiniteSize) {
        available_size.inline_size =
            (available_size.inline_size - gap_size) / *balance_min_line_count_;
      }
    } else {
      if (available_size.block_size != kIndefiniteSize) {
        available_size.block_size =
            (available_size.block_size - gap_size) / *balance_min_line_count_;
      }
    }
  }

  if (is_column_) {
    if (override_inline_size) {
      DCHECK(!line_cross_size)
          << "We only override inline size when we are calculating intrinsic "
             "width of multiline column flexboxes, and we don't do any "
             "stretching during the intrinsic width calculation.";
      available_size.inline_size = *override_inline_size;
      builder.SetIsFixedInlineSize(true);
    } else if (line_cross_size) {
      available_size.inline_size = *line_cross_size;
    }
    if (main_axis_final_size) {
      available_size.block_size = *main_axis_final_size;
      builder.SetIsFixedBlockSize(true);
    }
  } else {
    DCHECK(!override_inline_size);
    if (line_cross_size) {
      available_size.block_size = *line_cross_size;
    }
    if (main_axis_final_size) {
      available_size.inline_size = *main_axis_final_size;
      builder.SetIsFixedInlineSize(true);
    }
  }

  // We guard against an indefinite cross-axis size as if we are an orthogonal
  // item, the fallback-size may be definite.
  const bool is_cross_size_definite =
      (!is_multi_line_ && is_cross_size_definite_) || line_cross_size;
  if (is_cross_size_definite && alignment == ItemPosition::kStretch) {
    if (is_column_) {
      builder.SetInlineAutoBehavior(AutoSizeBehavior::kStretchExplicit);
    } else {
      builder.SetBlockAutoBehavior(AutoSizeBehavior::kStretchExplicit);
    }
  }

  if (is_initial_block_size_indefinite) {
    DCHECK(is_column_);
    builder.SetIsInitialBlockSizeIndefinite(true);

    // When measuring for column layout set our extrinsic constraints to
    // indefinite.
    // This isn't explicitly required (e.g. all tests will pass without this),
    // however it makes the measure cache more efficient.
    if (!main_axis_final_size) {
      available_size.block_size = kIndefiniteSize;
      percentage_size.block_size = kIndefiniteSize;
    }
  }

  builder.SetAvailableSize(available_size);
  builder.SetPercentageResolutionSize(percentage_size);
  return builder.ToConstraintSpace();
}

void FlexLayoutAlgorithm::ConstructAndAppendFlexItems(
    Phase phase,
    HeapValueVector<cppgc::Member<LayoutBox>>* oof_children) {
  uint32_t item_index = 0;
  FlexChildIterator iterator(Node());
  flex_items_.reserve(iterator.size());

  for (BlockNode child = iterator.NextChild(); child;
       child = iterator.NextChild()) {
    if (child.IsOutOfFlowPositioned()) {
      if (phase == Phase::kLayout) {
        DCHECK(oof_children);
        oof_children->push_back(child.GetLayoutBox());
      }
      continue;
    }

    const ComputedStyle& child_style = child.Style();
    const float flex_grow = child_style.ResolvedFlexGrow(Style());
    const float flex_shrink = child_style.ResolvedFlexShrink(Style());
    const ItemPosition alignment = ResolvedAlignSelf(child_style);

    std::optional<LayoutUnit> max_content_contribution;
    if (phase == Phase::kColumnWrapIntrinsicSize) {
      auto space = BuildSpaceForIntrinsicInlineSize(child, alignment);
      MinMaxSizesResult child_contributions =
          ComputeMinAndMaxContentContribution(
              Style(), child, space, MinMaxSizesInput::Unconstrained());
      max_content_contribution = child_contributions.sizes.max_size;
      BoxStrut child_margins = ComputeMarginsFor(
          space, child.Style(), GetConstraintSpace().GetWritingDirection());
      child_contributions.sizes += child_margins.InlineSum();

      largest_min_content_contribution_ =
          std::max(child_contributions.sizes.min_size,
                   largest_min_content_contribution_);
    }

    const auto child_writing_mode = child_style.GetWritingMode();
    const bool is_main_axis_inline_axis =
        IsHorizontalWritingMode(child_writing_mode) == is_horizontal_flow_;

    ConstraintSpace flex_basis_space = BuildSpaceForFlexBasis(child);

    PhysicalBoxStrut physical_child_margins =
        ComputePhysicalMargins(flex_basis_space, child_style);

    BoxStrut border_padding_in_child_writing_mode =
        ComputeBorders(flex_basis_space, child) +
        ComputePadding(flex_basis_space, child_style);

    PhysicalBoxStrut physical_border_padding(
        border_padding_in_child_writing_mode.ConvertToPhysical(
            child_style.GetWritingDirection()));

    const uint8_t main_axis_auto_margin_count =
        is_horizontal_flow_ ? child_style.MarginLeft().IsAuto() +
                                  child_style.MarginRight().IsAuto()
                            : child_style.MarginTop().IsAuto() +
                                  child_style.MarginBottom().IsAuto();
    const LayoutUnit main_axis_border_padding =
        is_horizontal_flow_ ? physical_border_padding.HorizontalSum()
                            : physical_border_padding.VerticalSum();
    const auto child_space =
        BuildSpaceForLayout(child, alignment,
                            /* is_initial_block_size_indefinite */ is_column_ &&
                                !is_main_axis_inline_axis,
                            max_content_contribution);

    bool depends_on_min_max_sizes = false;
    auto MinMaxSizesFunc = [&](SizeType type) -> MinMaxSizesResult {
      depends_on_min_max_sizes = true;
      // We want the child's intrinsic inline sizes in its writing mode, so
      // pass child's writing mode as the first parameter, which is nominally
      // |container_writing_mode|.
      return child.ComputeMinMaxSizes(child_writing_mode, type, child_space,
                                      MinMaxSizesInput::Unconstrained());
    };

    auto InlineSizeFunc = [&]() -> LayoutUnit {
      return CalculateInitialFragmentGeometry(child_space, child,
                                              /* break_token */ nullptr)
          .border_box_size.inline_size;
    };

    const LayoutResult* layout_result = nullptr;
    auto BlockSizeFunc = [&](SizeType type) -> LayoutUnit {
      // This function mirrors the logic within `BlockNode::ComputeMinMaxSizes`.

      // Don't apply any special aspect-ratio treatment for replaced elements.
      if (child.IsReplaced()) {
        return ComputeReplacedSize(child, child_space,
                                   border_padding_in_child_writing_mode,
                                   ReplacedSizeMode::kIgnoreBlockLengths)
            .block_size;
      }

      const bool has_aspect_ratio = !child_style.AspectRatio().IsAuto();
      if (has_aspect_ratio && type == SizeType::kContent) {
        const LayoutUnit inline_size = InlineSizeFunc();
        if (inline_size != kIndefiniteSize) {
          return BlockSizeFromAspectRatio(border_padding_in_child_writing_mode,
                                          LogicalAspectRatio(child_style),
                                          child_style.BoxSizingForAspectRatio(),
                                          inline_size);
        }
      }

      // We may be able to avoid layout if we have size-containment, or a
      // default size.
      LayoutUnit intrinsic_size = CalculateIntrinsicBlockSizeIgnoringChildren(
          child, border_padding_in_child_writing_mode +
                     ComputeScrollbarsForNonAnonymous(child));

      if (intrinsic_size == kIndefiniteSize) {
        if (!layout_result) {
          std::optional<DisableLayoutSideEffectsScope> disable_side_effects;
          if (phase != Phase::kLayout && !child.GetLayoutBox()->NeedsLayout()) {
            disable_side_effects.emplace();
          }
          layout_result = child.Layout(child_space);
          DCHECK(layout_result);
        }
        intrinsic_size = layout_result->IntrinsicBlockSize();
      }

      // Constrain the intrinsic-size by the transferred min/max constraints.
      if (has_aspect_ratio) {
        const MinMaxSizes inline_min_max = ComputeMinMaxInlineSizes(
            flex_basis_space, child, border_padding_in_child_writing_mode,
            /* auto_min_length */ nullptr, MinMaxSizesFunc,
            TransferredSizesMode::kIgnore);
        const MinMaxSizes min_max = ComputeTransferredMinMaxBlockSizes(
            LogicalAspectRatio(child_style), inline_min_max,
            border_padding_in_child_writing_mode,
            child_style.BoxSizingForAspectRatio());
        return min_max.ClampSizeToMinAndMax(intrinsic_size);
      }

      return intrinsic_size;
    };

    const Length& flex_basis = child_style.FlexBasis();
    if (is_column_ && flex_basis.MayHavePercentDependence()) {
      has_column_percent_flex_basis_ = true;
    }

    // This bool is set to true while calculating the base size, the flex-basis
    // is "content" based (e.g. dependent on the child's content).
    bool is_used_flex_basis_indefinite = false;

    // An auto value for flex-basis says to defer to width or height.
    // Those might in turn have an auto value.  And in either case the
    // value might be calc-size(auto, ...).  Because of this, we might
    // need to handle resolving the length in the main axis twice.
    auto resolve_main_length = [&](const Length& used_flex_basis_length,
                                   const Length* auto_length) -> LayoutUnit {
      if (is_main_axis_inline_axis) {
        const LayoutUnit inline_size = ResolveMainInlineLength(
            flex_basis_space, child_style, border_padding_in_child_writing_mode,
            [&](SizeType type) -> MinMaxSizesResult {
              is_used_flex_basis_indefinite = true;
              return MinMaxSizesFunc(type);
            },
            used_flex_basis_length, auto_length);

        if (inline_size != kIndefiniteSize) {
          return inline_size;
        }

        // We weren't able to resolve the length (i.e. we were a unresolvable
        // %-age or similar), fallback to the max-content size.
        is_used_flex_basis_indefinite = true;
        return MinMaxSizesFunc(SizeType::kContent).sizes.max_size;
      }

      return ResolveMainBlockLength(
          flex_basis_space, child_style, border_padding_in_child_writing_mode,
          used_flex_basis_length, auto_length, [&](SizeType type) {
            is_used_flex_basis_indefinite = true;
            return BlockSizeFunc(type);
          });
    };

    // Negative if the margins of a table's captions are, and are larger.
    LayoutUnit captions_block_size;
    const LayoutUnit base_border_size = ([&]() -> LayoutUnit {
      std::optional<Length> auto_flex_basis_length;

      if (flex_basis.HasAuto()) {
        const Length& specified_length_in_main_axis =
            is_horizontal_flow_ ? child_style.Width() : child_style.Height();

        // 'auto' for items within a -webkit-box resolve as 'fit-content'.
        const Length& auto_size_length =
            (is_webkit_box_ &&
             (Style().BoxOrient() == EBoxOrient::kHorizontal ||
              Style().BoxAlign() != EBoxAlignment::kStretch))
                ? Length::FitContent()
                : Length::MaxContent();

        LayoutUnit auto_flex_basis_size = resolve_main_length(
            specified_length_in_main_axis, &auto_size_length);
        if (child_style.BoxSizing() == EBoxSizing::kContentBox) {
          auto_flex_basis_size -= main_axis_border_padding;
        }
        DCHECK_GE(auto_flex_basis_size, LayoutUnit());
        auto_flex_basis_length = Length::Fixed(auto_flex_basis_size.ToDouble());
      }

      LayoutUnit main_size = resolve_main_length(
          flex_basis, base::OptionalToPtr(auto_flex_basis_length));

      // Add the caption block-size only to sizes that are not content-based.
      if (!is_main_axis_inline_axis && !is_used_flex_basis_indefinite) {
        // 1. A table interprets forced block-size as the block-size of its
        //    captions and rows.
        // 2. The specified block-size of a table only applies to its rows.
        // 3. If the block-size resolved, add the caption block-size so that
        //    the forced block-size works correctly.
        if (const auto* const table_child = DynamicTo<TableNode>(&child)) {
          captions_block_size =
              table_child->ComputeCaptionBlockSize(flex_basis_space);
          main_size += captions_block_size;
        }
      }

      return main_size;
    })();

    // Spec calls this "flex base size"
    // https://www.w3.org/TR/css-flexbox-1/#algo-main-item
    // Blink's FlexibleBoxAlgorithm expects it to be content + scrollbar widths,
    // but no padding or border.
    // Blink checks this for every item. Captions that take away from the size
    // of their table break it, and Chrome's release builds, which have no such
    // checks, go on with the smaller size.
    DCHECK(base_border_size >= main_axis_border_padding ||
           captions_block_size < LayoutUnit());
    const LayoutUnit base_content_size =
        base_border_size - main_axis_border_padding;

    std::optional<Length> auto_min_length;
    if (ShouldApplyAutoMinSize(child)) {
      const LayoutUnit specified_size_suggestion = ([&]() -> LayoutUnit {
        const Length& specified_length_in_main_axis =
            is_horizontal_flow_ ? child_style.Width() : child_style.Height();
        if (specified_length_in_main_axis.HasAuto()) {
          return LayoutUnit::Max();
        }
        const LayoutUnit resolved_size =
            is_main_axis_inline_axis
                ? ResolveMainInlineLength(
                      flex_basis_space, child_style,
                      border_padding_in_child_writing_mode, MinMaxSizesFunc,
                      specified_length_in_main_axis, /* auto_length */ nullptr)
                : ResolveMainBlockLength(flex_basis_space, child_style,
                                         border_padding_in_child_writing_mode,
                                         specified_length_in_main_axis,
                                         /* auto_length */ nullptr,
                                         BlockSizeFunc);

        // Coerce an indefinite size to LayoutUnit::Max().
        return resolved_size == kIndefiniteSize ? LayoutUnit::Max()
                                                : resolved_size;
      })();

      const LayoutUnit content_size_suggestion = ([&]() -> LayoutUnit {
        const Length& min_length_in_main_axis = is_horizontal_flow_
                                                    ? child_style.MinWidth()
                                                    : child_style.MinHeight();

        // This is an extremely subtle optimization.
        //
        // If our specified-size suggestion is smaller than our base-size, then
        // we can skip determining the content-size in certain scenarios.
        //
        // Below we always take the min of the specified-size, and the
        // content-size. This means that we'll only ever use the auto min-size
        // if the flex-item has to *shrink*.
        //
        // We can't use this optimization with calc-size() as something like:
        // "min-height: calc-size(auto, size * 2)" may result in the min-size
        // being greater than the specified-size.
        //
        // We'll never shrink a flex-item under the conditions specified below.
        if (min_length_in_main_axis.IsAuto() &&
            specified_size_suggestion <= base_border_size) {
          // If flex-shrink is zero we can't shrink.
          if (flex_shrink == 0.f) {
            return LayoutUnit::Max();
          }

          // Determine if our main-axis content-size is definite. We can't
          // apply this optimization if its indefinite, as a calc-size() on the
          // flexbox may cause items to shrink.
          const LayoutUnit main_axis_content_size = MainAxisContentExtent();
          if (main_axis_content_size != LayoutUnit::Max()) {
            const LayoutUnit main_axis_margins =
                is_horizontal_flow_ ? physical_child_margins.HorizontalSum()
                                    : physical_child_margins.VerticalSum();

            // If our margin-size is smaller than the (definite) main-axis
            // content-size we can't shrink if:
            //  - We are a wrapping flexbox.
            //  - We are a single flex-item.
            // E.g. we are the only flex-item on a line.
            //
            // NOTE: This optimization could potentially expanded to determine
            // if there is any (positive) free-space on a line, however this
            // would mean an additional pass of the items, and re-computing a
            // bunch of objects needed. It likely isn't worth it.
            if (specified_size_suggestion + main_axis_margins <=
                main_axis_content_size) {
              if (is_multi_line_) {
                return LayoutUnit::Max();
              }
              if (iterator.size() == 1u) {
                return LayoutUnit::Max();
              }
            }
          }
        }

        const LayoutUnit content_size =
            is_main_axis_inline_axis
                ? MinMaxSizesFunc(SizeType::kContent).sizes.min_size
                : BlockSizeFunc(SizeType::kContent);

        // For non-replaced elements with an aspect-ratio ensure the size
        // provided by the aspect-ratio encompasses the min-intrinsic size.
        if (!child.IsReplaced() && !child_style.AspectRatio().IsAuto()) {
          return std::max(
              content_size,
              is_main_axis_inline_axis
                  ? MinMaxSizesFunc(SizeType::kIntrinsic).sizes.min_size
                  : BlockSizeFunc(SizeType::kIntrinsic));
        }

        return content_size;
      })();
      DCHECK_GE(content_size_suggestion, main_axis_border_padding);

      LayoutUnit auto_min_size =
          std::min(specified_size_suggestion, content_size_suggestion);
      if (child_style.BoxSizing() == EBoxSizing::kContentBox) {
        auto_min_size -= main_axis_border_padding;
      }
      DCHECK_GE(auto_min_size, LayoutUnit());
      auto_min_length = Length::Fixed(auto_min_size.ToDouble());
    }

    MinMaxSizes min_max_sizes_in_main_axis_direction =
        is_main_axis_inline_axis
            ? ComputeMinMaxInlineSizes(
                  flex_basis_space, child, border_padding_in_child_writing_mode,
                  base::OptionalToPtr(auto_min_length), MinMaxSizesFunc,
                  TransferredSizesMode::kIgnore)
            : ComputeMinMaxBlockSizes(
                  flex_basis_space, child, border_padding_in_child_writing_mode,
                  base::OptionalToPtr(auto_min_length), BlockSizeFunc);

    min_max_sizes_in_main_axis_direction -= main_axis_border_padding;
    DCHECK_GE(min_max_sizes_in_main_axis_direction.min_size, LayoutUnit());
    DCHECK_GE(min_max_sizes_in_main_axis_direction.max_size, LayoutUnit());

    const BoxStrut initial_scrollbars = ComputeScrollbarsForNonAnonymous(child);

    auto AspectRatioProvidesBlockMainSize = [&]() -> bool {
      if (is_main_axis_inline_axis) {
        return false;
      }
      if (child.IsReplaced()) {
        return false;
      }
      return !child_style.AspectRatio().IsAuto() &&
             InlineSizeFunc() != kIndefiniteSize;
    };

    // For flex-items whose main-axis is the block-axis we treat the initial
    // block-size as indefinite if:
    //  - The flex container has an indefinite main-size.
    //  - The used flex-basis is indefinite.
    //  - The aspect-ratio doesn't provide the main-size.
    //
    // See: // https://drafts.csswg.org/css-flexbox/#definite-sizes
    const bool is_initial_block_size_indefinite =
        is_column_ && !is_main_axis_inline_axis &&
        ChildAvailableSize().block_size == kIndefiniteSize &&
        is_used_flex_basis_indefinite && !AspectRatioProvidesBlockMainSize();

    const auto container_writing_direction =
        GetConstraintSpace().GetWritingDirection();
    const auto baseline_writing_mode = DetermineBaselineWritingMode(
        container_writing_direction, child_writing_mode,
        /* is_parallel_context */ !is_column_);
    const auto baseline_group = DetermineBaselineGroup(
        container_writing_direction, baseline_writing_mode,
        /* is_parallel_context */ !is_column_,
        /* is_last_baseline */ alignment == ItemPosition::kLastBaseline,
        /* is_flipped */ is_wrap_reverse_);

    flex_items_.emplace_back(
        child, item_index++, flex_grow, flex_shrink, base_content_size,
        min_max_sizes_in_main_axis_direction, main_axis_border_padding,
        max_content_contribution, physical_child_margins, initial_scrollbars,
        main_axis_auto_margin_count, alignment, baseline_writing_mode,
        baseline_group, is_initial_block_size_indefinite,
        is_used_flex_basis_indefinite, depends_on_min_max_sizes,
        is_horizontal_flow_);
  }
}

const LayoutResult* FlexLayoutAlgorithm::Layout() {
  auto* result = LayoutInternal();
  switch (result->Status()) {
    case LayoutResult::kNeedsRelayoutWithNoChildScrollbarChanges:
      DCHECK(!ignore_child_scrollbar_changes_);
      return Relayout<FlexLayoutAlgorithm>(
          kRelayoutIgnoringChildScrollbarChanges);
    default:
      return result;
  }
}

const LayoutResult* FlexLayoutAlgorithm::LayoutInternal() {
  // For the layout that ignores the items' scrollbar changes, Blink freezes
  // the scrollbars of every box, as a guard it says is not strictly needed.
  // A freeze here starts from a box with scrollbars of its own, which a
  // flexible box need not have, so none is made: the items' scrollbars may
  // still change in that layout, which runs once and is then taken as it is.
  FlexLineVector flex_lines;
  HeapValueVector<cppgc::Member<LayoutBox>> oof_children;
  LayoutUnit total_intrinsic_block_size;

  PlaceFlexItems(Phase::kLayout, &flex_lines, &oof_children,
                 &total_intrinsic_block_size);

  total_block_size_ = ComputeBlockSizeForFragment(
      GetConstraintSpace(), Node(), BorderPadding(), total_intrinsic_block_size,
      container_builder_.InlineSize());

  ApplyReversals(&flex_lines);

  LayoutResult::EStatus status = GiveItemsFinalPositionAndSize(&flex_lines);
  if (status != LayoutResult::kSuccess) {
    return container_builder_.Abort(status);
  }

  container_builder_.SetIntrinsicBlockSize(total_intrinsic_block_size);
  container_builder_.SetFragmentsTotalBlockSize(total_block_size_);

  if (has_column_percent_flex_basis_) {
    container_builder_.SetHasDescendantThatDependsOnPercentageBlockSize(true);
  }

  SetReadingFlowNodes(flex_lines);
  HandleOutOfFlowPositionedItems(oof_children);

  container_builder_.HandleOofsAndSpecialDescendants();

  return container_builder_.ToBoxFragment();
}

void FlexLayoutAlgorithm::PlaceFlexItems(
    Phase phase,
    FlexLineVector* flex_lines,
    HeapValueVector<cppgc::Member<LayoutBox>>* oof_children,
    LayoutUnit* total_intrinsic_block_size_out) {
  DCHECK(oof_children || phase != Phase::kLayout);
  ConstructAndAppendFlexItems(phase, oof_children);

  const LayoutUnit line_break_size = MainAxisContentExtent();
  const FlexLineBreakerResult result = BreakFlexItemsIntoLines(
      flex_items_.AsSpan(), line_break_size, gap_between_items_, is_multi_line_,
      balance_min_line_count_);

  // For column flexboxes we can now determine the intrinsic block-size, which
  // we use to flex all the lines to.
  const LayoutUnit main_axis_inner_size =
      MainAxisContentExtent(result.max_sum_hypothetical_main_size);

  // If we are a single line, and have a definite cross-size, the line
  // cross-size will be the container cross-size.
  const std::optional<LayoutUnit> definite_line_cross_size =
      ([&]() -> std::optional<LayoutUnit> {
        if (is_multi_line_) {
          return std::nullopt;
        }
        const LayoutUnit cross_available_size =
            is_column_ ? ChildAvailableSize().inline_size
                       : ChildAvailableSize().block_size;
        if (cross_available_size == kIndefiniteSize) {
          return std::nullopt;
        }
        const auto& style = Style();
        if (!is_column_) {
          // Treat the block-size as indefinite if we need to apply the
          // automatic-minimum size for aspect-ratio.
          // https://drafts.csswg.org/css-sizing-4/#aspect-ratio-minimum
          if (!style.AspectRatio().IsAuto() &&
              !style.IsOverflowValueScrollableBlock() &&
              style.LogicalMinHeight().HasAuto()) {
            return std::nullopt;
          }
          // Similarly if we have a content-based min/max block-size treat it
          // as indefinite.
          // NOTE: This behaviour isn't in the specification.
          // https://github.com/w3c/csswg-drafts/issues/12123
          if (style.LogicalMinHeight().HasContentOrIntrinsic() ||
              style.LogicalMaxHeight().HasContentOrIntrinsic()) {
            return std::nullopt;
          }
        }

        return cross_available_size;
      })();

  base::span<FlexItem> items = flex_items_.AsSpan();
  LayoutUnit sum_line_cross_size;

  flex_lines->reserve(result.flex_lines.size());
  for (const auto& line : result.flex_lines) {
    // Flex the items.
    const auto line_items = items.take_first(line.count);
    LineFlexer(line_items, main_axis_inner_size,
               line.sum_hypothetical_main_size, gap_between_items_)
        .Run();

    std::vector<uint32_t> item_indices;
    item_indices.reserve(line.count);

    LayoutUnit main_axis_free_space =
        main_axis_inner_size - (line.count - 1u) * gap_between_items_;
    LayoutUnit line_cross_size;
    LayoutUnit max_major_ascent = LayoutUnit::Min();
    LayoutUnit max_minor_ascent = LayoutUnit::Min();
    LayoutUnit max_major_descent = LayoutUnit::Min();
    LayoutUnit max_minor_descent = LayoutUnit::Min();
    unsigned main_axis_auto_margin_count = 0;

    for (const FlexItem& flex_item : line_items) {
      item_indices.push_back(flex_item.item_index);
      main_axis_free_space -= flex_item.FlexedMarginBoxSize();
      main_axis_auto_margin_count += flex_item.main_axis_auto_margin_count;

      const bool has_baseline_alignment =
          flex_item.alignment == ItemPosition::kBaseline ||
          flex_item.alignment == ItemPosition::kLastBaseline;

      // If we don't need to compute the line cross-size or don't have anything
      // baseline aligned - we can skip the rest of this loop.
      if (!has_baseline_alignment && definite_line_cross_size) {
        continue;
      }

      const BlockNode& node = flex_item.block_node;
      const ConstraintSpace space = BuildSpaceForLayout(
          node, flex_item.alignment, flex_item.is_initial_block_size_indefinite,
          flex_item.max_content_contribution, flex_item.FlexedBorderBoxSize());

      const LayoutResult* layout_result = nullptr;

      const LayoutUnit cross_axis_size = ([&]() {
        const auto& item_style = node.Style();
        const BoxStrut border_padding =
            ComputeBorders(space, node) + ComputePadding(space, item_style);
        const bool is_main_axis_inline_axis =
            IsHorizontalWritingMode(item_style.GetWritingMode()) ==
            is_horizontal_flow_;

        if (node.IsReplaced()) {
          const LogicalSize replaced_size =
              ComputeReplacedSize(node, space, border_padding);
          return is_main_axis_inline_axis ? replaced_size.block_size
                                          : replaced_size.inline_size;
        }

        if (!is_main_axis_inline_axis) {
          return ComputeInlineSizeForFragment(space, node, border_padding);
        }

        if (phase == Phase::kColumnWrapIntrinsicSize) {
          return *flex_item.max_content_contribution;
        }

        std::optional<DisableLayoutSideEffectsScope> disable_side_effects;
        if (phase != Phase::kLayout && !node.GetLayoutBox()->NeedsLayout()) {
          disable_side_effects.emplace();
        }
        layout_result = node.Layout(space);
        const PhysicalSize size = layout_result->GetPhysicalFragment().Size();
        return is_horizontal_flow_ ? size.height : size.width;
      })();

      // Calculate the size used to determine the line cross-axis size.
      //
      // Typically this is just the cross-axis size, however if we are baseline
      // aligned we need to track the baseline(s) max ascent/descent, and use
      // the "baseline" size instead.
      LayoutUnit cross_axis_margin_size =
          cross_axis_size + flex_item.CrossAxisMarginExtent();

      if (has_baseline_alignment) {
        // When computing `cross_axis_size` we'll run layout when the
        // flex-item's cross-size is its block-size, and we'll have a
        // layout-result here to pull the baseline from. In all other
        // cases we can avoid layout and just synthesize the baseline.
        const LayoutUnit ascent =
            layout_result
                ? BaselineAscent(flex_item,
                                 To<PhysicalBoxFragment>(
                                     layout_result->GetPhysicalFragment()))
                : SynthesizedBaselineAscent(flex_item, cross_axis_size);
        const LayoutUnit descent = cross_axis_margin_size - ascent;
        if (flex_item.baseline_group == BaselineGroup::kMajor) {
          max_major_ascent = std::max(max_major_ascent, ascent);
          max_major_descent = std::max(max_major_descent, descent);
          cross_axis_margin_size = max_major_ascent + max_major_descent;
        } else {
          max_minor_ascent = std::max(max_minor_ascent, ascent);
          max_minor_descent = std::max(max_minor_descent, descent);
          cross_axis_margin_size = max_minor_ascent + max_minor_descent;
        }
      }
      line_cross_size = std::max(line_cross_size, cross_axis_margin_size);
    }

    // Ensure that we use the definite line cross-line if available.
    line_cross_size = definite_line_cross_size.value_or(line_cross_size);

    flex_lines->emplace_back(std::move(item_indices), main_axis_free_space,
                             line_cross_size, max_major_ascent,
                             max_minor_ascent, main_axis_auto_margin_count);

    sum_line_cross_size += line_cross_size;
  }

  // Determine the intrinsic block-size if within the layout-pass.
  if (total_intrinsic_block_size_out) {
    *total_intrinsic_block_size_out = ([&]() {
      LayoutUnit size = BorderScrollbarPadding().BlockSum();
      if (!flex_lines->empty()) {
        if (is_column_) {
          // Take the largest hypothetical main-size.
          size += result.max_sum_hypothetical_main_size;
        } else {
          // Take the sum of all the line cross-sizes (and the gaps between
          // them).
          size += sum_line_cross_size;
          size += (static_cast<uint32_t>(flex_lines->size()) - 1) *
                  gap_between_lines_;
        }
      } else if (Node().HasLineIfEmpty()) {
        size += Node().EmptyLineBlockSize(GetBreakToken());
      }

      return ClampIntrinsicBlockSize(GetConstraintSpace(), Node(),
                                     GetBreakToken(), BorderScrollbarPadding(),
                                     size);
    })();
  }
}

void FlexLayoutAlgorithm::ApplyReversals(FlexLineVector* flex_lines) {
  if (is_wrap_reverse_) {
    std::ranges::reverse(*flex_lines);
  }

  if (is_reverse_direction_) {
    for (auto& flex_line : *flex_lines) {
      std::ranges::reverse(flex_line.item_indices);
    }
  }
}

namespace {

LayoutUnit InitialContentPositionOffset(const StyleContentAlignmentData& data,
                                        LayoutUnit free_space,
                                        unsigned number_of_items,
                                        bool is_reverse) {
  switch (data.Distribution()) {
    case ContentDistributionType::kDefault:
      break;
    case ContentDistributionType::kSpaceBetween:
      if (free_space > LayoutUnit() && number_of_items > 1) {
        return LayoutUnit();
      }
      // Fallback to 'flex-start'.
      return is_reverse ? free_space : LayoutUnit();
    case ContentDistributionType::kSpaceAround:
      if (free_space > LayoutUnit() && number_of_items) {
        return free_space / (2 * number_of_items);
      }
      // Fallback to 'safe center'.
      return (free_space / 2).ClampNegativeToZero();
    case ContentDistributionType::kSpaceEvenly:
      if (free_space > LayoutUnit() && number_of_items) {
        return free_space / (number_of_items + 1);
      }
      // Fallback to 'safe center'.
      return (free_space / 2).ClampNegativeToZero();
    case ContentDistributionType::kStretch:
      // Fallback to 'flex-start'.
      return is_reverse ? free_space : LayoutUnit();
  }

  if (free_space <= LayoutUnit() &&
      data.Overflow() == OverflowAlignment::kSafe) {
    return LayoutUnit();
  }

  switch (data.GetUsedPosition()) {
    case ContentPosition::kCenter:
      return free_space / 2;
    case ContentPosition::kStart:
      return LayoutUnit();
    case ContentPosition::kEnd:
      return free_space;
    case ContentPosition::kFlowEnd:
      return is_reverse ? LayoutUnit() : free_space;
    case ContentPosition::kFlowStart:
    case ContentPosition::kNormal:
    case ContentPosition::kBaseline:
    case ContentPosition::kLastBaseline:
      return is_reverse ? free_space : LayoutUnit();
    case ContentPosition::kLeft:
    case ContentPosition::kRight:
    case ContentPosition::kFlexStart:
    case ContentPosition::kFlexEnd:
      NOTREACHED();
  }
}

LayoutUnitDiffuser ContentDistributionSpace(
    const StyleContentAlignmentData& data,
    LayoutUnit free_space,
    unsigned number_of_items) {
  if (free_space <= LayoutUnit() || number_of_items <= 1) {
    return LayoutUnitDiffuser();
  }
  switch (data.Distribution()) {
    case ContentDistributionType::kDefault:
    case ContentDistributionType::kStretch:
      return LayoutUnitDiffuser();
    case ContentDistributionType::kSpaceBetween:
      return LayoutUnitDiffuser(free_space, number_of_items - 1);
    case ContentDistributionType::kSpaceEvenly:
      return LayoutUnitDiffuser(free_space, number_of_items + 1);
    case ContentDistributionType::kSpaceAround:
      return LayoutUnitDiffuser(free_space, number_of_items);
  }
}

}  // namespace

LayoutResult::EStatus FlexLayoutAlgorithm::GiveItemsFinalPositionAndSize(
    FlexLineVector* flex_lines) {
  // Nothing to do if we don't have any flex-lines.
  if (flex_lines->empty()) {
    return LayoutResult::kSuccess;
  }

  const auto& style = Style();
  const WritingDirectionMode writing_direction =
      GetConstraintSpace().GetWritingDirection();

  const StyleContentAlignmentData justify_content = ResolvedJustifyContent();
  const StyleContentAlignmentData align_content = style.AlignContent();

  // Determine the cross-axis free-space.
  const uint32_t num_lines = static_cast<uint32_t>(flex_lines->size());
  const LayoutUnit cross_axis_content_size =
      (is_column_ ? (container_builder_.InlineSize() -
                     BorderScrollbarPadding().InlineSum())
                  : (total_block_size_ - BorderScrollbarPadding().BlockSum()))
          .ClampNegativeToZero();
  LayoutUnit cross_axis_free_space = cross_axis_content_size;
  for (const FlexLine& line : *flex_lines) {
    cross_axis_free_space -= line.line_cross_size;
  }
  cross_axis_free_space -= (num_lines - 1) * gap_between_lines_;

  const bool is_align_content_stretch =
      align_content.Distribution() == ContentDistributionType::kStretch ||
      (align_content.GetComputedPosition() == ContentPosition::kNormal &&
       align_content.Distribution() == ContentDistributionType::kDefault);
  if (!is_multi_line_) {
    // A single line flexbox will always be the cross-axis content-size.
    flex_lines->back().line_cross_size = cross_axis_content_size;
    cross_axis_free_space = LayoutUnit();
  } else if (cross_axis_free_space >= LayoutUnit() &&
             is_align_content_stretch) {
    // Stretch lines in a multi-line flexbox to the available free-space.
    LayoutUnitDiffuser extra(cross_axis_free_space, num_lines);
    for (FlexLine& line : *flex_lines) {
      line.line_cross_size += extra.Next();
    }
    cross_axis_free_space = LayoutUnit();
  }

  LayoutUnitDiffuser space_between_lines =
      ContentDistributionSpace(align_content, cross_axis_free_space, num_lines);

  LayoutUnit line_cross_axis_offset =
      (is_column_ ? BorderScrollbarPadding().inline_start
                  : BorderScrollbarPadding().block_start) +
      InitialContentPositionOffset(align_content, cross_axis_free_space,
                                   num_lines, is_wrap_reverse_);

  BaselineAccumulator baseline_accumulator(style);
  LayoutResult::EStatus status = LayoutResult::kSuccess;

  for (size_t flex_line_idx = 0; flex_line_idx < flex_lines->size();
       ++flex_line_idx) {
    FlexLine& flex_line = (*flex_lines)[flex_line_idx];
    flex_line.cross_axis_offset = line_cross_axis_offset;

    bool is_first_line = flex_line_idx == 0;
    bool is_last_line = flex_line_idx == flex_lines->size() - 1;
    if (!is_column_) {
      baseline_accumulator.AccumulateLine(flex_line, is_first_line,
                                          is_last_line);
    }

    const bool should_apply_main_axis_auto_margin =
        flex_line.main_axis_auto_margin_count &&
        flex_line.main_axis_free_space > LayoutUnit();

    const LayoutUnit main_axis_free_space =
        should_apply_main_axis_auto_margin ? LayoutUnit()
                                           : flex_line.main_axis_free_space;
    LayoutUnitDiffuser main_axis_auto_margin =
        should_apply_main_axis_auto_margin
            ? LayoutUnitDiffuser(flex_line.main_axis_free_space,
                                 flex_line.main_axis_auto_margin_count)
            : LayoutUnitDiffuser();

    const uint32_t line_items_size = CountOf(flex_line.item_indices);
    LayoutUnitDiffuser space_between_items = ContentDistributionSpace(
        justify_content, main_axis_free_space, line_items_size);

    LayoutUnit main_axis_offset =
        (is_column_ ? BorderScrollbarPadding().block_start
                    : BorderScrollbarPadding().inline_start) +
        InitialContentPositionOffset(justify_content, main_axis_free_space,
                                     line_items_size, is_reverse_direction_);

    for (uint32_t item_index : flex_line.item_indices) {
      const FlexItem& item = flex_items_[item_index];

      const ConstraintSpace child_space = BuildSpaceForLayout(
          item.block_node, item.alignment,
          item.is_initial_block_size_indefinite,
          /* override_inline_size */ std::nullopt, item.FlexedBorderBoxSize(),
          flex_line.line_cross_size);
      const LayoutResult* layout_result = item.block_node.Layout(child_space);

      const auto& item_style = item.block_node.Style();

      const auto& physical_fragment =
          To<PhysicalBoxFragment>(layout_result->GetPhysicalFragment());
      const LogicalBoxFragment fragment(writing_direction, physical_fragment);
      const LayoutUnit cross_axis_size =
          is_column_ ? fragment.InlineSize() : fragment.BlockSize();

      PhysicalBoxStrut physical_margins = item.initial_margins;
      const PhysicalToFlex<LayoutUnit&> margin(
          writing_direction, is_column_, physical_margins.top,
          physical_margins.right, physical_margins.bottom,
          physical_margins.left);

      const LayoutUnit cross_axis_space = flex_line.line_cross_size -
                                          margin.CrossStart() -
                                          cross_axis_size - margin.CrossEnd();

      // Apply any auto margins.
      {
        const PhysicalToFlex is_margin_auto(writing_direction, is_column_,
                                            item_style.MarginTop().IsAuto(),
                                            item_style.MarginRight().IsAuto(),
                                            item_style.MarginBottom().IsAuto(),
                                            item_style.MarginLeft().IsAuto());

        // Cross-axis margins are handled in the typical way.
        const LayoutUnit margin_space = cross_axis_space.ClampNegativeToZero();
        if (is_margin_auto.CrossStart() && is_margin_auto.CrossEnd()) {
          margin.CrossStart() = margin_space / 2;
          margin.CrossEnd() = margin_space / 2;
        } else if (is_margin_auto.CrossStart()) {
          margin.CrossStart() = margin_space;
        } else if (is_margin_auto.CrossEnd()) {
          margin.CrossEnd() = margin_space;
        }

        // Main-axis margins are distributed to evenly across the whole line.
        if (is_margin_auto.MainStart()) {
          margin.MainStart() = main_axis_auto_margin.Next();
        }
        if (is_margin_auto.MainEnd()) {
          margin.MainEnd() = main_axis_auto_margin.Next();
        }
      }

      // Determine the cross-axis offset based on the item alignment.
      const LayoutUnit cross_axis_offset = ([&]() {
        const bool is_safe =
            !is_webkit_box_ &&
            item_style
                    .ResolvedAlignSelf(
                        {ItemPosition::kStretch, OverflowAlignment::kDefault},
                        &Style())
                    .Overflow() == OverflowAlignment::kSafe;
        const LayoutUnit space =
            is_safe ? cross_axis_space.ClampNegativeToZero() : cross_axis_space;

        LayoutUnit offset;
        switch (item.alignment) {
          case ItemPosition::kCenter:
            offset = space / 2;
            break;
          case ItemPosition::kFlowStart:
            break;
          case ItemPosition::kFlowEnd:
            offset = space;
            break;
          case ItemPosition::kStretch:
            offset = is_wrap_reverse_ ? space : LayoutUnit();
            break;
          case ItemPosition::kBaseline:
          case ItemPosition::kLastBaseline: {
            const bool is_major = item.baseline_group == BaselineGroup::kMajor;
            const LayoutUnit ascent = BaselineAscent(item, physical_fragment);
            const LayoutUnit max_ascent =
                is_major ? flex_line.major_baseline : flex_line.minor_baseline;
            const LayoutUnit baseline_delta = max_ascent - ascent;
            offset = is_major ? baseline_delta : space - baseline_delta;
            break;
          }
          default:
            NOTREACHED() << "All other values shouldn't be possible.";
        }

        return line_cross_axis_offset + offset + margin.CrossStart();
      })();

      main_axis_offset += margin.MainStart();

      const LogicalOffset offset =
          is_column_ ? LogicalOffset(cross_axis_offset, main_axis_offset)
                     : LogicalOffset(main_axis_offset, cross_axis_offset);

      main_axis_offset += item.FlexedBorderBoxSize() + margin.MainEnd() +
                          space_between_items.Next() + gap_between_items_;

      const BoxStrut logical_margins =
          physical_margins.ConvertToLogical(writing_direction);

      container_builder_.AddResult(*layout_result, offset, logical_margins);
      baseline_accumulator.AccumulateItem(fragment, offset.block_offset,
                                          is_first_line, is_last_line);

      if (PropagateFlexItemInfo(item) ==
          LayoutResult::kNeedsRelayoutWithNoChildScrollbarChanges) {
        status = LayoutResult::kNeedsRelayoutWithNoChildScrollbarChanges;
      }
    }

    line_cross_axis_offset += flex_line.line_cross_size +
                              space_between_lines.Next() + gap_between_lines_;
  }

  if (auto first_baseline = baseline_accumulator.FirstBaseline()) {
    container_builder_.SetFirstBaseline(*first_baseline);
  }
  if (auto last_baseline = baseline_accumulator.LastBaseline()) {
    container_builder_.SetLastBaseline(*last_baseline);
  }

  // TODO(crbug.com/1131352): Avoid control-specific handling.
  if (Node().IsSlider()) {
    container_builder_.ClearBaselines();
  }

  // Signal if we need to relayout with new child scrollbar information.
  return status;
}

LayoutResult::EStatus FlexLayoutAlgorithm::PropagateFlexItemInfo(
    const FlexItem& flex_item) {
  LayoutResult::EStatus status = LayoutResult::kSuccess;

  // Detect if the flex-item had its scrollbar state change. If so we need
  // to relayout as the input to the flex algorithm is incorrect.
  //
  // Blink checks that they stayed the same in the layout that ignores their
  // changes, as it froze them. They are not frozen here (see
  // LayoutInternal), so there is nothing to check.
  if (!ignore_child_scrollbar_changes_) {
    if (flex_item.initial_scrollbars !=
        ComputeScrollbarsForNonAnonymous(flex_item.block_node)) {
      status = LayoutResult::kNeedsRelayoutWithNoChildScrollbarChanges;
    }

    // The flex-item scrollbars may not have changed, but an descendant's
    // scrollbars might have causing the min/max sizes to be incorrect.
    if (flex_item.depends_on_min_max_sizes &&
        flex_item.block_node.GetLayoutBox()->IntrinsicLogicalWidthsDirty()) {
      status = LayoutResult::kNeedsRelayoutWithNoChildScrollbarChanges;
    }
  }
  return status;
}

MinMaxSizesResult
FlexLayoutAlgorithm::ComputeMinMaxSizeOfMultilineColumnContainer() {
  MinMaxSizes min_max_sizes;
  // The algorithm for determining the max-content width of a column-wrap
  // container is simply: Run layout on the container but give the items an
  // overridden available size, equal to the largest max-content width of any
  // item, when they are laid out. The container's max-content width is then
  // the farthest outer inline-end point of all the items.
  FlexLineVector flex_lines;
  PlaceFlexItems(Phase::kColumnWrapIntrinsicSize, &flex_lines);
  min_max_sizes.min_size = largest_min_content_contribution_;
  if (!flex_lines.empty()) {
    for (const auto& line : flex_lines) {
      min_max_sizes.max_size += line.line_cross_size;
    }
    min_max_sizes.max_size +=
        (static_cast<uint32_t>(flex_lines.size()) - 1) * gap_between_lines_;
  }

  DCHECK_GE(min_max_sizes.min_size, 0);
  DCHECK_LE(min_max_sizes.min_size, min_max_sizes.max_size);

  min_max_sizes += BorderScrollbarPadding().InlineSum();

  // This always depends on block constraints because if block constraints
  // change, this flexbox could get a different number of columns.
  return {min_max_sizes, /* depends_on_block_constraints */ true};
}

MinMaxSizesResult FlexLayoutAlgorithm::ComputeMinMaxSizeOfRowContainer(
    const MinMaxSizesInput& input) {
  DCHECK(!is_column_);
  MinMaxSizes container_sizes;
  bool depends_on_block_constraints = false;

  // The intrinsic sizing algorithm uses lots of geometry and values from each
  // item (e.g. flex base size, used minimum and maximum sizes including
  // automatic minimum sizing), so re-use |ConstructAndAppendFlexItems| from the
  // layout algorithm, which calculates all that.
  // TODO(dgrogan): As an optimization, We can drop the call to
  // ComputeMinMaxSizes in |ConstructAndAppendFlexItems| during this phase if
  // the flex basis is not definite.
  ConstructAndAppendFlexItems(Phase::kRowIntrinsicSize);

  // Run the line-breaker if we are in a shrink-to-fit context or if we have
  // "flex-wrap: balance" to ensure correct wrapping during intrinsic size
  // calculation.
  base::span<FlexItem> items = flex_items_.AsSpan();
  std::optional<LayoutUnit> line_break_size;
  if (is_multi_line_ && Style().IsInShrinkToFitSubtree() &&
      input.constrained_inline_size != LayoutUnit::Max()) {
    line_break_size = input.constrained_inline_size;
  } else if (balance_min_line_count_) {
    line_break_size = LayoutUnit::Max();
  }

  const FlexLineBreakerResult result =
      line_break_size
          ? BreakFlexItemsIntoLines(items, *line_break_size, gap_between_items_,
                                    is_multi_line_, balance_min_line_count_)
          : FlexLineBreakerResult{
                {InitialFlexLine(static_cast<uint32_t>(flex_items_.size()),
                                 LayoutUnit())},
                LayoutUnit()};

  LayoutUnit largest_outer_min_content_contribution;
  for (const auto& line : result.flex_lines) {
    const auto line_items = items.take_first(line.count);

    MinMaxSizes line_sizes;
    for (const FlexItem& item : line_items) {
      const BlockNode& child = item.block_node;

      const ConstraintSpace space =
          BuildSpaceForIntrinsicInlineSize(child, item.alignment);
      const MinMaxSizesResult min_max_content_contributions =
          ComputeMinAndMaxContentContribution(
              Style(), child, space, MinMaxSizesInput::Unconstrained());
      depends_on_block_constraints |=
          min_max_content_contributions.depends_on_block_constraints;

      const LayoutUnit flex_base_size_border_box =
          item.base_content_size + item.main_axis_border_padding;
      const LayoutUnit hypothetical_main_size_border_box =
          item.hypothetical_content_size + item.main_axis_border_padding;

      const LayoutUnit main_axis_margins =
          is_horizontal_flow_ ? item.initial_margins.HorizontalSum()
                              : item.initial_margins.VerticalSum();

      MinMaxSizes item_final_contribution;
      if (is_multi_line_) {
        largest_outer_min_content_contribution = std::max(
            largest_outer_min_content_contribution,
            min_max_content_contributions.sizes.min_size + main_axis_margins);
      } else {
        const LayoutUnit min_contribution =
            min_max_content_contributions.sizes.min_size;

        // Note: |cant_move| is not actually necessary to pass the compat cases
        // that have broke in the past, but it does restrict the new algorithm
        // to a smaller set of scenarios where the old algorithm was
        // egregiously wrong. If this version of the algorithm IS web
        // compatible, we can then try removing the cant_move requirement.
        const bool cant_move = (min_contribution > flex_base_size_border_box &&
                                item.flex_grow == 0.f) ||
                               (min_contribution < flex_base_size_border_box &&
                                item.flex_shrink == 0.f);
        // Note: We could further restrict the new algorithm to only apply to
        // items that have both a fixed flex basis AND do not use automatic
        // minimum sizing AND whose min and max properties do not depend on the
        // item's content (e.g. fit-content, max-content etc). But last time we
        // enabled this algorithm there were no bugs filed, so hopefully those
        // further restrictions are not necessary. If we have compat problems
        // this iteration, we can see if any would be fixed by employing such
        // restrictions.
        if (cant_move && !item.is_used_flex_basis_indefinite) {
          item_final_contribution.min_size = hypothetical_main_size_border_box;
        } else {
          item_final_contribution.min_size = min_contribution;
        }
      }

      const LayoutUnit max_contribution =
          min_max_content_contributions.sizes.max_size;
      const bool cant_move = (max_contribution > flex_base_size_border_box &&
                              item.flex_grow == 0.f) ||
                             (max_contribution < flex_base_size_border_box &&
                              item.flex_shrink == 0.f);
      if (cant_move && !item.is_used_flex_basis_indefinite) {
        item_final_contribution.max_size = hypothetical_main_size_border_box;
      } else {
        item_final_contribution.max_size = max_contribution;
      }

      line_sizes += item_final_contribution;
      line_sizes += main_axis_margins;
    }

    line_sizes +=
        line.count ? (line.count - 1u) * gap_between_items_ : LayoutUnit();

    container_sizes.Encompass(line_sizes);
  }

  // For a wrapping flexbox, assume each item is on its own line.
  if (is_multi_line_) {
    container_sizes.min_size = largest_outer_min_content_contribution;
  }

  // Handle potential weirdness caused by items' negative margins.
#if DCHECK_IS_ON()
  if (container_sizes.max_size < container_sizes.min_size) {
    DCHECK(is_multi_line_)
        << " multiline row containers might have max < min due to negative "
           "margins, but singleline containers cannot.";
  }
#endif
  container_sizes.max_size =
      std::max(container_sizes.max_size, container_sizes.min_size);
  container_sizes.Encompass(LayoutUnit());

  container_sizes += BorderScrollbarPadding().InlineSum();
  return MinMaxSizesResult(container_sizes, depends_on_block_constraints);
}

MinMaxSizesResult FlexLayoutAlgorithm::ComputeMinMaxSizes(
    const MinMaxSizesInput& input) {
  if (auto result = CalculateMinMaxSizesIgnoringChildren(
          Node(), BorderScrollbarPadding())) {
    return *result;
  }

  if (!is_column_) {
    return ComputeMinMaxSizeOfRowContainer(input);
  }

  if (is_multi_line_) {
    return ComputeMinMaxSizeOfMultilineColumnContainer();
  }

  // Calculate for non-wrappable column items. Although the
  // ComputeMinMaxSizeOfMultilineColumnContainer() machinery would be fully
  // capable of handling this scenario as well, we have a fast-path for
  // performance reasons. See crrev.com/c/7661041
  MinMaxSizes sizes;
  bool depends_on_block_constraints = false;

  FlexChildIterator iterator(Node());
  for (BlockNode child = iterator.NextChild(); child;
       child = iterator.NextChild()) {
    if (child.IsOutOfFlowPositioned()) {
      continue;
    }

    const ConstraintSpace space = BuildSpaceForIntrinsicInlineSize(
        child, ResolvedAlignSelf(child.Style()));
    MinMaxSizesResult child_result = ComputeMinAndMaxContentContribution(
        Style(), child, space, MinMaxSizesInput::Unconstrained());
    BoxStrut child_margins = ComputeMarginsFor(
        space, child.Style(), GetConstraintSpace().GetWritingDirection());
    child_result.sizes += child_margins.InlineSum();

    depends_on_block_constraints |= child_result.depends_on_block_constraints;
    sizes.min_size = std::max(sizes.min_size, child_result.sizes.min_size);
    sizes.max_size = std::max(sizes.max_size, child_result.sizes.max_size);
  }
  sizes.max_size = std::max(sizes.max_size, sizes.min_size);

  // Due to negative margins, it is possible that we calculated a negative
  // intrinsic width. Make sure that we never return a negative width.
  sizes.Encompass(LayoutUnit());
  sizes += BorderScrollbarPadding().InlineSum();
  return MinMaxSizesResult(sizes, depends_on_block_constraints);
}

}  // namespace mitto
