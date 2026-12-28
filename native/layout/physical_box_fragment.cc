// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/layout/physical_box_fragment.h"

#include "base/check_op.h"
#include "base/dcheck_is_on.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/dom/node.h"
#include "mitto/layout/anchor_map.h"
#include "mitto/layout/block_node.h"
#include "mitto/layout/box_fragment_builder.h"
#include "mitto/layout/casting.h"
#include "mitto/layout/geometry/writing_mode_converter.h"
#include "mitto/layout/inline/fragment_items.h"
#include "mitto/layout/inline/fragment_items_builder.h"
#include "mitto/layout/layout_box.h"
#include "mitto/layout/scrollable_overflow_calculator.h"
#include "mitto/layout/table/table_fragment_data.h"
#include "mitto/style/computed_style.h"
#include "mitto/text/text_direction.h"

namespace mitto {

// static
const PhysicalBoxFragment* PhysicalBoxFragment::Create(
    BoxFragmentBuilder* builder,
    WritingMode block_or_line_writing_mode) {
#if DCHECK_IS_ON()
  if (builder->needs_inflow_bounds_explicitly_set_ && builder->node_ &&
      builder->node_.IsScrollContainer() &&
      !builder->IsFragmentainerBoxType()) {
    DCHECK(builder->is_inflow_bounds_explicitly_set_);
  }
  if (builder->needs_may_have_descendant_above_block_start_explicitly_set_) {
    DCHECK(builder->is_may_have_descendant_above_block_start_explicitly_set_);
  }
#endif
  return bindings::MakeGarbageCollected<PhysicalBoxFragment>(
      PassKey(), builder, block_or_line_writing_mode);
}

PhysicalBoxFragment::PhysicalBoxFragment(PassKey,
                                         BoxFragmentBuilder* builder,
                                         WritingMode block_or_line_writing_mode)
    : PhysicalFragment(builder, kFragmentBox, builder->GetBoxType()),
      is_inline_formatting_context_(builder->is_inline_formatting_context_),
      is_first_for_node_(builder->is_first_for_node_),
      is_fragmentation_context_root_(builder->is_fragmentation_context_root_),
      is_monolithic_(builder->is_monolithic_),
      has_moved_children_(builder->has_moved_children_),
      use_last_baseline_for_inline_baseline_(
          builder->use_last_baseline_for_inline_baseline_),
      sides_to_include_(builder->sides_to_include_, builder->GetWritingMode()) {
  DCHECK(layout_object_->IsBoxModelObject());
  DCHECK(!builder->break_token_ || builder->break_token_->IsBlockType());
  is_table_part_ = builder->is_table_part_;
  is_fieldset_container_ = builder->is_fieldset_container_;

  const WritingModeConverter converter(
      {block_or_line_writing_mode, builder->Direction()}, Size());
  children_.reserve(builder->children_.size());
  for (const LogicalFragmentLink& child : builder->children_) {
    children_.push_back(
        {child.fragment,
         converter.ToPhysical(child.offset, child.fragment->Size())});
  }
  // Blink's simplified layout gives none, so a layout that Blink does not do,
  // such as for another outline, neither loses nor restores them.
  const auto* const box = DynamicTo<LayoutBox>(layout_object_.Get());
  if (box && box->NeedsLayoutButNotInBlink() && box->PhysicalFragmentCount()) {
    for (const auto& node : box->ReadingFlowNodes()) {
      reading_flow_nodes_.push_back(node);
    }
  } else {
    reading_flow_nodes_ = builder->reading_flow_nodes_;
  }
  table_fragment_data_ = builder->table_fragment_data_;

  if (FragmentItemsBuilder* items_builder = builder->ItemsBuilder();
      items_builder && items_builder->Size()) {
    DCHECK_EQ(items_builder->GetWritingMode(), block_or_line_writing_mode);
    DCHECK_EQ(items_builder->Direction(), builder->Direction());
    items_ = items_builder->ToFragmentItems(size_);
  }

  const auto writing_direction = builder->GetWritingDirection();
  const PhysicalBoxStrut borders =
      builder->ApplicableBorders().ConvertToPhysical(writing_direction);
  const PhysicalBoxStrut scrollbar =
      builder->ApplicableScrollbar().ConvertToPhysical(writing_direction);
  const PhysicalBoxStrut padding =
      builder->ApplicablePadding().ConvertToPhysical(writing_direction);
  if (!borders.IsZero() || !scrollbar.IsZero() || !padding.IsZero()) {
    RareData& rare_data = EnsureRareData();
    rare_data.borders = borders;
    rare_data.scrollbar = scrollbar;
    rare_data.padding = padding;
  }
  if (builder->inflow_bounds_) {
    EnsureRareData().inflow_bounds =
        WritingModeConverter(writing_direction, Size())
            .ToPhysical(*builder->inflow_bounds_);
  }

  if (builder->node_ && !builder->node_.IsReplaced()) {
    SetScrollableOverflow();
  }

  if (!layout_object_->ShouldApplyLayoutContainment() ||
      layout_object_->IsTableCell()) {
    first_baseline_ = builder->first_baseline_;
    last_baseline_ = builder->last_baseline_;
  }
}

// static
const PhysicalBoxFragment* PhysicalBoxFragment::Clone(
    const PhysicalBoxFragment& other) {
  return bindings::MakeGarbageCollected<PhysicalBoxFragment>(PassKey(), other);
}

PhysicalBoxFragment::PhysicalBoxFragment(PassKey,
                                         const PhysicalBoxFragment& other)
    : PhysicalFragment(other),
      is_inline_formatting_context_(other.is_inline_formatting_context_),
      is_first_for_node_(other.is_first_for_node_),
      is_fragmentation_context_root_(other.is_fragmentation_context_root_),
      is_monolithic_(other.is_monolithic_),
      has_moved_children_(other.has_moved_children_),
      use_last_baseline_for_inline_baseline_(
          other.use_last_baseline_for_inline_baseline_),
      sides_to_include_(other.sides_to_include_),
      first_baseline_(other.first_baseline_),
      last_baseline_(other.last_baseline_),
      rare_data_(other.rare_data_
                     ? std::make_unique<RareData>(*other.rare_data_)
                     : nullptr),
      children_(other.children_),
      items_(other.items_
                 ? bindings::MakeGarbageCollected<FragmentItems>(*other.items_)
                 : nullptr),
      reading_flow_nodes_(other.reading_flow_nodes_),
      table_fragment_data_(other.table_fragment_data_),
      fragmentainer_(other.fragmentainer_) {
  DCHECK(other.children_valid_);
}

PhysicalBoxFragment::~PhysicalBoxFragment() = default;

void PhysicalBoxFragment::MutableForCloning::ClearPropagatedOOFs() {
  // The anchors stay.
  fragment_.oof_positioned_descendants_.clear();
  fragment_.fragmented_oof_data_ = nullptr;
}

void PhysicalBoxFragment::SetChildrenInvalid() const {
  if (!children_valid_) {
    return;
  }
  // The children are let go, as they may keep a whole old tree alive. Their
  // links stay, as HasDescendantsForTablePart() still has to know of them.
  for (PhysicalFragmentLink& child :
       const_cast<PhysicalBoxFragment*>(this)->children_) {
    child.fragment = nullptr;
  }
  children_valid_ = false;
}

bool PhysicalBoxFragment::ForceInlineBaselineSynthesis() const {
  return use_last_baseline_for_inline_baseline_ && IsScrollContainer() &&
         Style().IsOverflowValueScrollableBlock() &&
         !Style().ShouldIgnoreOverflowPropertyForInlineBlockBaseline();
}

PhysicalRect PhysicalBoxFragment::ContentRect() const {
  PhysicalRect rect(PhysicalOffset(), Size());
  rect.Contract(Borders() + Padding());
  DCHECK_GE(rect.size.width, LayoutUnit());
  DCHECK_GE(rect.size.height, LayoutUnit());
  return rect;
}

PhysicalBoxStrut PhysicalBoxFragment::OverflowClipMarginOutsets() const {
  DCHECK(ShouldApplyOverflowClipMargin());
  const StyleOverflowClipMargin& clip_margin = *Style().OverflowClipMargin();

  // First inset the border box to the reference box.
  PhysicalBoxStrut outsets;
  switch (clip_margin.GetReferenceBox()) {
    case StyleOverflowClipMargin::ReferenceBox::kBorderBox:
      break;
    case StyleOverflowClipMargin::ReferenceBox::kPaddingBox:
      outsets -= Borders();
      break;
    case StyleOverflowClipMargin::ReferenceBox::kContentBox:
      outsets -= Borders();
      outsets -= Padding();
      break;
  }

  // Now expand the rect based on the given margin.
  outsets += PhysicalBoxStrut(LayoutUnit(clip_margin.GetMargin()));
  outsets.TruncateSides(SidesToInclude());
  return outsets;
}

void PhysicalBoxFragment::SetMarginsFromContainer(
    const PhysicalBoxStrut& margins) const {
  const_cast<PhysicalBoxFragment*>(this)->EnsureRareData().margins = margins;
}

PhysicalOffset PhysicalBoxFragment::OffsetFromOwnerLayoutBox() const {
  const auto* const owner_box = DynamicTo<LayoutBox>(GetLayoutObject());
  if (!owner_box || owner_box->PhysicalFragmentCount() <= 1) {
    return PhysicalOffset();
  }
  // When LTR, compute the offset from the first fragment. The first fragment is
  // at the left top of the |LayoutBox| regardless of the writing mode. When
  // RTL, compute the offset from the last fragment.
  const size_t index = IsLtr(owner_box->ContainingBlock()->Style().Direction())
                           ? 0
                           : owner_box->PhysicalFragmentCount() - 1;
  return OffsetFromRootFragmentationContext() -
         owner_box->GetPhysicalFragment(index)
             ->OffsetFromRootFragmentationContext();
}

void PhysicalBoxFragment::SetPlaceInFragmentationContext(
    PhysicalOffset offset,
    const PhysicalBoxFragment* fragmentainer,
    bool is_in_whole_box) const {
  auto& fragment = const_cast<PhysicalBoxFragment&>(*this);
  if (offset != PaintOffsetInFragmentationContext()) {
    fragment.EnsureRareData().paint_offset_in_fragmentation_context = offset;
  }
  if (!is_in_whole_box && offset != OffsetFromRootFragmentationContext()) {
    fragment.EnsureRareData().offset_from_root_fragmentation_context = offset;
  }
  fragment.fragmentainer_ = fragmentainer;
}

void PhysicalBoxFragment::MergeOutOfFlow(
    const PhysicalBoxFragment& placeholder_column) const {
  DCHECK(IsFragmentainerBox());
  DCHECK(placeholder_column.IsFragmentainerBox());
  auto& fragment = const_cast<PhysicalBoxFragment&>(*this);

  // Copy all child fragments.
  for (const PhysicalFragmentLink& child : placeholder_column.Children()) {
    DCHECK(child.fragment->IsOutOfFlowPositioned());
    fragment.children_.push_back(child);
    fragment.has_out_of_flow_fragment_child_ = true;
  }

  if (!GetBreakToken()) {
    fragment.break_token_ = placeholder_column.GetBreakToken();
  }

  // Copy over any additional anchors.
  if (const AnchorMap* const anchors = placeholder_column.GetAnchorMap()) {
    auto* const anchor_map = bindings::MakeGarbageCollected<AnchorMap>();
    if (GetAnchorMap()) {
      anchor_map->Merge(*GetAnchorMap());
    }
    anchor_map->Merge(*anchors);
    fragment.anchor_map_ = anchor_map;
  }

  UpdateScrollableOverflow();
}

void PhysicalBoxFragment::AddColumn(const PhysicalBoxFragment& column,
                                    LogicalOffset offset) const {
  // We should only end up here when updating a nested multicol container that
  // has already being laid out, to add new fragmentainers to hold OOFs.
  DCHECK(IsFragmentationContextRoot());
  DCHECK(column.IsFragmentainerBox());
  const WritingModeConverter converter(Style().GetWritingDirection(), Size());
  const_cast<PhysicalBoxFragment*>(this)->children_.push_back(
      {&column, converter.ToPhysical(offset, column.Size())});
}

void PhysicalBoxFragment::UpdateScrollableOverflow() const {
  const_cast<PhysicalBoxFragment*>(this)->SetScrollableOverflow();
}

#if DCHECK_IS_ON()
void PhysicalBoxFragment::CheckSameForSimplifiedLayout(
    const PhysicalBoxFragment& other) const {
  DCHECK_EQ(layout_object_, other.layout_object_);
  // A fieldset loses the room that it has made for a legend higher than its
  // `height` until it is laid out as a whole, as Blink's does.
  DCHECK(size_ == other.size_ || is_fieldset_container_);

  // "simplified" layout doesn't work within a fragmentation context.
  DCHECK(!break_token_ && !other.break_token_);

  DCHECK_EQ(type_, other.type_);
  DCHECK_EQ(sub_type_, other.sub_type_);
  DCHECK(style_variant_ == other.style_variant_);
  DCHECK_EQ(is_block_in_inline_, other.is_block_in_inline_);
  DCHECK_EQ(has_adjoining_object_descendants_,
            other.has_adjoining_object_descendants_);
  DCHECK_EQ(may_have_descendant_above_block_start_,
            other.may_have_descendant_above_block_start_);

  // `depends_on_percentage_block_size_` can change within out-of-flow
  // simplified layout (a different position-try rule can be selected).
  if (!IsOutOfFlowPositioned()) {
    DCHECK_EQ(depends_on_percentage_block_size_,
              other.depends_on_percentage_block_size_);
  }

  DCHECK_EQ(is_hidden_due_to_layout_, other.is_hidden_due_to_layout_);
  DCHECK_EQ(is_table_part_, other.is_table_part_);
  DCHECK_EQ(is_fieldset_container_, other.is_fieldset_container_);
  DCHECK_EQ(is_inline_formatting_context_, other.is_inline_formatting_context_);
  DCHECK_EQ(is_fragmentation_context_root_,
            other.is_fragmentation_context_root_);
  DCHECK(sides_to_include_ == other.sides_to_include_);

  // The oof_positioned_descendants_ vector can change during "simplified"
  // layout. This occurs when an OOF-descendant changes from "fixed" to
  // "absolute" (or visa versa) changing its containing block.

  DCHECK(FirstBaseline() == other.FirstBaseline());
  DCHECK(LastBaseline() == other.LastBaseline());
  DCHECK(Borders() == other.Borders());
  DCHECK(Padding() == other.Padding());
  // NOTE: The |InflowBounds| can change if scrollbars are added/removed.
}
#endif

void PhysicalBoxFragment::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(children_);
  visitor->Trace(items_);
  visitor->Trace(reading_flow_nodes_);
  visitor->Trace(table_fragment_data_);
  visitor->Trace(fragmentainer_);
  PhysicalFragment::Trace(visitor);
}

void PhysicalBoxFragment::SetScrollableOverflow() {
  // That of a multicol container, for a column.
  ScrollableOverflowCalculator calculator(
      BlockNode(To<LayoutBox>(layout_object_.Get())),
      /*is_css_box=*/IsCSSBox(), Borders(), Scrollbar(), Padding(), Size());
  if (items_) {
    calculator.AddItems(GetLayoutObject(), items_->Items());
  }
  for (const PhysicalFragmentLink& child : children_) {
    if (const auto* const box_fragment =
            DynamicTo<PhysicalBoxFragment>(child.fragment.Get())) {
      calculator.AddChild(*box_fragment, child.offset);
    }
  }
  if (table_fragment_data_ && table_fragment_data_->HasCollapsedBorders()) {
    calculator.AddTableSelfRect();
  }
  const PhysicalRect scrollable_overflow = calculator.Result(InflowBounds());
  if (scrollable_overflow != ScrollableOverflow()) {
    EnsureRareData().scrollable_overflow = scrollable_overflow;
  }
}

PhysicalBoxFragment::RareData& PhysicalBoxFragment::EnsureRareData() {
  if (!rare_data_) {
    rare_data_ = std::make_unique<RareData>();
  }
  return *rare_data_;
}

}  // namespace mitto
