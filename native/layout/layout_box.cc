// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
//           (C) 2005 Allan Sandfeld Jensen (kde@carewolf.com)
//           (C) 2005, 2006 Samuel Weinig (sam.weinig@gmail.com)
// Copyright (C) 2005, 2006, 2007, 2008, 2009, 2010 Apple Inc.
//               All rights reserved.
// Copyright (C) 2013 Adobe Systems Incorporated. All rights reserved.
// Copyright (C) 2003, 2006, 2007 Apple Inc. All rights reserved.
// Copyright (C) 2000 Lars Knoll (knoll@kde.org)
//           (C) 2000 Antti Koivisto (koivisto@kde.org)
//           (C) 2000 Dirk Mueller (mueller@kde.org)
//           (C) 2004 Allan Sandfeld Jensen (kde@carewolf.com)
// Copyright (C) 2003, 2004, 2005, 2006, 2007, 2008, 2009, 2012 Apple Inc.
//               All rights reserved.
// Copyright (C) 2009 Google Inc. All rights reserved.
//
// This library is free software; you can redistribute it and/or
// modify it under the terms of the GNU Library General Public
// License as published by the Free Software Foundation; either
// version 2 of the License, or (at your option) any later version.
//
// This library is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
// Library General Public License for more details.
//
// You should have received a copy of the GNU Library General Public License
// along with this library; see the file COPYING.LIB.  If not, write to
// the Free Software Foundation, Inc., 51 Franklin Street, Fifth Floor,
// Boston, MA 02110-1301, USA.
//
// Copyright 2022 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/layout/layout_box.h"

#include "base/check_op.h"
#include "base/notreached.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/dom/box_tree.h"
#include "mitto/dom/display_lock_context.h"
#include "mitto/dom/document.h"
#include "mitto/dom/element.h"
#include "mitto/dom/frame_scrolling.h"
#include "mitto/dom/html_element.h"
#include "mitto/dom/html_input_element.h"
#include "mitto/dom/html_select_element.h"
#include "mitto/dom/html_text_area_element.h"
#include "mitto/dom/input_type.h"
#include "mitto/dom/shadow_element_utils.h"
#include "mitto/layout/block_break_token.h"
#include "mitto/layout/block_node.h"
#include "mitto/layout/break_appeal.h"
#include "mitto/layout/casting.h"
#include "mitto/layout/constraint_space.h"
#include "mitto/layout/disable_layout_side_effects_scope.h"
#include "mitto/layout/exclusions/exclusion_space.h"
#include "mitto/layout/forms/form_control_sizes.h"
#include "mitto/layout/forms/layout_text_control.h"
#include "mitto/layout/fragmentation_utils.h"
#include "mitto/layout/geometry/writing_mode_converter.h"
#include "mitto/layout/inline/fragment_items.h"
#include "mitto/layout/layout_result.h"
#include "mitto/layout/layout_utils.h"
#include "mitto/layout/layout_view.h"
#include "mitto/layout/measure_cache.h"
#include "mitto/layout/physical_box_fragment.h"
#include "mitto/layout/scrollable_area.h"
#include "mitto/layout/snap_coordinator.h"
#include "mitto/layout/table/layout_table_cell.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/computed_style_constants.h"
#include "mitto/style/style_box_types.h"

namespace mitto {

namespace {

// The size that contain-intrinsic-size gives, or else kIndefiniteSize.
LayoutUnit PixelsOf(const StyleIntrinsicLength& intrinsic_length) {
  const std::optional<Length>& length = intrinsic_length.GetLength();
  return length ? LayoutUnit(length->Pixels()) : kIndefiniteSize;
}

// The size of a contained dimension of `box`: with `auto`, the last one that
// its element remembers, while it skips its contents, and else what `length`
// says.
LayoutUnit ContainedSizeOf(const LayoutBox& box,
                           const StyleIntrinsicLength& length,
                           const std::optional<LayoutUnit>& (
                               DisplayLockContext::*last_remembered)() const) {
  // EffectiveContainIntrinsicInlineSize() and its twin: the scope of a view
  // transition remembers its size whatever the length says.
  const bool is_transition_scope =
      box.Style().HasSizeContainmentForViewTransitionScope();
  const Element* const element =
      length.HasAuto() || is_transition_scope ? box.GetElement() : nullptr;
  const DisplayLockContext* const context =
      element ? element->GetDisplayLockContext() : nullptr;
  if (context && (is_transition_scope || HidesContent(*element, box.Style()))) {
    if (const std::optional<LayoutUnit>& size = (context->*last_remembered)()) {
      // It is in CSS pixels, which the zoom takes back to those of layout.
      return LayoutUnit::FromFloatRound(*size * box.Style().EffectiveZoom());
    }
  }
  return PixelsOf(length);
}

// Both parts have the same size.
bool IsThemedCheckboxOrRadio(const ComputedStyle& style) {
  return style.EffectiveAppearance() == AppearanceValue::kCheckbox ||
         style.EffectiveAppearance() == AppearanceValue::kRadio;
}

// Whether a box that is all in one fragment would still be in one where its
// fragmentainer has another size or the box starts elsewhere in it.
bool StaysInFragmentainer(const LayoutResult& cached_result,
                          const ConstraintSpace& new_space,
                          std::optional<LayoutUnit> bfc_block_offset) {
  const ConstraintSpace& old_space =
      cached_result.GetConstraintSpaceForCaching();

  // The fragmentation line has moved. If there was space shortage reported,
  // this value is no longer valid. If the fragment was forced to stay in a
  // fragmentainer (even if it overflowed), BlockSizeForFragmentation() cannot
  // be used for cache testing. And if the fragment was truncated at the
  // fragmentation line, it cannot be re-used either.
  if (cached_result.MinimalSpaceShortage() ||
      cached_result.IsBlockSizeForFragmentationClamped() ||
      cached_result.IsTruncatedByFragmentationLine()) {
    return false;
  }

  const PhysicalBoxFragment& fragment =
      To<PhysicalBoxFragment>(cached_result.GetPhysicalFragment());

  // Fragmentation inside a nested multicol container depends on the amount of
  // remaining space in the outer fragmentation context, so if this has changed,
  // we cannot necessarily re-use it. To keep things simple, just don't re-use a
  // nested fragmentation context root.
  if (fragment.IsFragmentationContextRoot()) {
    return false;
  }

  // Columns behave differently between the initial column balancing pass, and
  // the regular pass, when OOFs are present.
  if (old_space.IsInitialColumnBalancingPass() &&
      fragment.HasOutOfFlowInFragmentainerSubtree()) {
    return false;
  }

  // Returns true if there are any floats added by `cached_result` which will
  // end up crossing the fragmentation line.
  const auto do_floats_cross_fragmentation_line = [&] {
    const ExclusionSpace& exclusion_space = cached_result.GetExclusionSpace();
    return exclusion_space != old_space.GetExclusionSpace() &&
           FragmentainerOffsetAtBfc(new_space) +
                   exclusion_space.ClearanceOffset(EClear::kBoth) >
               new_space.FragmentainerBlockSize();
  };

  if (!bfc_block_offset && cached_result.IsSelfCollapsing()) {
    // Self-collapsing blocks may have floats and OOF descendants. Checking if
    // floats cross the fragmentation line is easy enough (check the exclusion
    // space), but we currently have no way of checking OOF descendants. OOFs
    // are included in BlockSizeForFragmentation() in the initial column
    // balancing pass only, but since we don't know the start offset of this
    // node, there's nothing we can do about it. Give up if this is the case.
    return !old_space.IsInitialColumnBalancingPass() &&
           !do_floats_cross_fragmentation_line();
  }

  // If floats were added inside an inline formatting context, they might
  // extrude (and not included within the block-size for fragmentation
  // calculation below, unlike block formatting contexts).
  if (fragment.IsInlineFormattingContext() &&
      !fragment.IsFormattingContextRoot() &&
      do_floats_cross_fragmentation_line()) {
    return false;
  }

  // Check if we have content which might cross the fragmentation line.
  //
  // NOTE: It's fine to use LayoutResult::BlockSizeForFragmentation() directly
  // here, rather than the helper BlockSizeForFragmentation() in
  // fragmentation_utils.cc, since what the latter does shouldn't matter, since
  // we're not monolithic content (HasBlockFragmentation() is true), and we're
  // not a line box.
  return FragmentainerOffsetAtBfc(new_space) +
             bfc_block_offset.value_or(LayoutUnit()) +
             cached_result.BlockSizeForFragmentation() <=
         new_space.FragmentainerBlockSize();
}

}  // namespace

LayoutBox::LayoutBox(Node* node) : LayoutBoxModelObject(node) {
  AddType(kBox);
  if (!node || !node->IsElementNode()) {
    return;
  }
  const Element& element = *static_cast<const Element*>(node);
  if (!element.IsHTMLElement()) {
    return;
  }
  if (element.LocalName() == u"img" ||
      (static_cast<const HTMLElement&>(element).IsFormControlElement() &&
       element.LocalName() != u"fieldset")) {
    AddType(kSemiReplaced);
  }
}

LayoutBox::~LayoutBox() = default;

LayoutBox* LayoutBox::ContentLayoutBox() {
  return this;
}

void LayoutBox::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(scrollable_area_);
  visitor->Trace(layout_results_);
  visitor->Trace(measure_cache_);
  LayoutBoxModelObject::Trace(visitor);
}

void LayoutBox::RemovePositionedObjects(const LayoutObject* stay_within) {
  bool has_removed = false;
  for (size_t i = 0; i < PhysicalFragmentCount(); ++i) {
    for (const PhysicalFragmentLink& child :
         GetPhysicalFragment(i)->Children()) {
      LayoutObject* const object = child->IsOutOfFlowPositioned()
                                       ? child->GetMutableLayoutObject()
                                       : nullptr;
      if (!object || (stay_within && (object == stay_within ||
                                      !object->IsDescendantOf(stay_within)))) {
        continue;
      }
      object->SetChildNeedsLayout(kMarkOnlyThis);
      // It is parent blocks job to add positioned child to positioned objects
      // list of its containing block.
      // Parent layout needs to be invalidated to ensure this happens.
      object->MarkParentForSpannerOrOutOfFlowPositionedChange();
      has_removed = true;
    }
  }

  // Invalidate the nearest OOF container to ensure it is marked for layout.
  // Fixed containing blocks are always absolute containing blocks too,
  // so we only need to look for absolute containing blocks.
  if (has_removed) {
    if (LayoutBox* const containing_block =
            ContainingBlockForAbsolutePosition()) {
      containing_block->SetChildNeedsLayout();
    }
  }
}

bool LayoutBox::IsWritingModeRoot() const {
  return !Parent() ||
         Parent()->Style().GetWritingMode() != Style().GetWritingMode();
}

bool LayoutBox::LacksBreaks() const {
  return (IsFlexibleBox() || IsLayoutGrid()) && !IsMonolithicInBlink();
}

bool LayoutBox::IsMonolithicInBlink() const {
  return IsInline() || IsSemiReplaced() || IsLayoutReplaced() ||
         IsLayoutOutsideListMarker() || IsScrollContainer() ||
         (Parent() && IsWritingModeRoot()) || ShouldApplySizeContainment() ||
         IsFrameSet() || Style().HasLineClamp();
}

bool LayoutBox::CreatesNewFormattingContext() const {
  return true;
}

bool LayoutBox::HasLineIfEmpty() const {
  return false;
}

bool LayoutBox::HasTopOverflow() const {
  switch (Style().GetWritingMode()) {
    case WritingMode::kHorizontalTb:
      return false;
    case WritingMode::kSidewaysLr:
      return IsLtr(Style().Direction());
    case WritingMode::kVerticalLr:
    case WritingMode::kVerticalRl:
    case WritingMode::kSidewaysRl:
      return !IsLtr(Style().Direction());
  }
}

bool LayoutBox::HasLeftOverflow() const {
  switch (Style().GetWritingMode()) {
    case WritingMode::kHorizontalTb:
      return !IsLtr(Style().Direction());
    case WritingMode::kVerticalLr:
    case WritingMode::kSidewaysLr:
      return false;
    case WritingMode::kVerticalRl:
    case WritingMode::kSidewaysRl:
      return true;
  }
}

namespace {

// What `get` gives for a fragment of `box`, each side from the fragment that
// has that edge of the box, as FragmentForEdge() finds it: the block-end edge
// is in the last fragment that does not just hold overflowing children, and the
// others are in the first.
template <typename Get>
PhysicalBoxStrut SidesOf(const LayoutBox& box, const Get& get) {
  const size_t count = box.PhysicalFragmentCount();
  if (!count) {
    return PhysicalBoxStrut();
  }
  const PhysicalBoxStrut first = get(*box.GetPhysicalFragment(0));
  for (size_t i = count - 1; i > 0; --i) {
    if (!box.GetPhysicalFragment(i - 1)->GetBreakToken()->IsAtBlockEnd()) {
      const WritingDirectionMode writing_direction =
          box.Style().GetWritingDirection();
      BoxStrut sides = first.ConvertToLogical(writing_direction);
      sides.block_end = get(*box.GetPhysicalFragment(i))
                            .ConvertToLogical(writing_direction)
                            .block_end;
      return sides.ConvertToPhysical(writing_direction);
    }
  }
  return first;
}

}  // namespace

PhysicalBoxStrut LayoutBox::BorderOutsets() const {
  return {LayoutUnit(Style().BorderTopWidth()),
          LayoutUnit(Style().BorderRightWidth()),
          LayoutUnit(Style().BorderBottomWidth()),
          LayoutUnit(Style().BorderLeftWidth())};
}

PhysicalRect LayoutBox::PhysicalPaddingBoxRect() const {
  PhysicalRect rect(PhysicalOffset(), StitchedSize());
  rect.Contract(SidesOf(*this, [](const PhysicalBoxFragment& fragment) {
    return fragment.Borders() + fragment.Scrollbar();
  }));
  // This may be called in a layout, before the box has its new size. A
  // scrollbar may be wider than the padding box, too.
  rect.size.ClampNegativeToZero();
  return rect;
}

PhysicalBoxStrut LayoutBox::PaddingOutsets() const {
  return SidesOf(*this, [](const PhysicalBoxFragment& fragment) {
    return fragment.Padding();
  });
}

bool LayoutBox::HasScrollbarGutter() const {
  const EOverflow overflow = Style().OverflowBlockDirection();
  return !Style().IsScrollbarGutterAuto() && RespectsCSSOverflow() &&
         (overflow == EOverflow::kAuto || overflow == EOverflow::kScroll ||
          overflow == EOverflow::kHidden);
}

PhysicalBoxStrut LayoutBox::ComputeScrollbars() const {
  PhysicalBoxStrut scrollbars;
  if (scrollbars_) {
    const LayoutUnit vertical_width(scrollbars_->VerticalWidth(*this));
    if (Style().ShouldPlaceVerticalScrollbarOnLeft()) {
      scrollbars.left = vertical_width;
    } else {
      scrollbars.right = vertical_width;
    }
    scrollbars.bottom = LayoutUnit(scrollbars_->HorizontalHeight(*this));
  }

  if (HasScrollbarGutter()) {
    // HypotheticalScrollbarThickness(): a box that never scrolls, such as that
    // of an image, has the theme's.
    const LayoutUnit gutter_size(scrollbars_
                                     ? scrollbars_->GutterThickness(*this)
                                     : Scrollbars::Thickness(*this));
    const LayoutUnit other_gutter_size =
        Style().IsScrollbarGutterBothEdges() ? gutter_size : LayoutUnit();
    if (!IsHorizontalWritingMode()) {
      scrollbars.bottom = gutter_size;
      scrollbars.top = other_gutter_size;
    } else if (Style().ShouldPlaceVerticalScrollbarOnLeft()) {
      scrollbars.left = gutter_size;
      scrollbars.right = other_gutter_size;
    } else {
      scrollbars.right = gutter_size;
      scrollbars.left = other_gutter_size;
    }
  }
  return scrollbars;
}

BoxStrut LayoutBox::ComputeLogicalScrollbars() const {
  return ComputeScrollbars().ConvertToLogical(Style().GetWritingDirection());
}

bool LayoutBox::IsFixedToView() const {
  return IsFixedPositioned() && ContainingBlock() == View();
}

ScrollableArea& LayoutBox::EnsureScrollableArea() {
  DCHECK(IsScrollContainer());
  if (!scrollable_area_) {
    scrollable_area_ = bindings::MakeGarbageCollected<ScrollableArea>(*this);
  }
  return *scrollable_area_;
}

void LayoutBox::DisposeScrollableArea() {
  if (scrollable_area_) {
    scrollable_area_->Dispose();
    scrollable_area_ = nullptr;
  }
}

OverflowClipAxes LayoutBox::GetOverflowClipAxes() const {
  if (ShouldApplyPaintContainment()) {
    return kOverflowClipBothAxis;
  }
  if (!RespectsCSSOverflow() || !HasNonVisibleOverflow()) {
    return kNoOverflowClip;
  }
  if (IsScrollContainer()) {
    return kOverflowClipBothAxis;
  }
  return (Style().OverflowX() == EOverflow::kVisible ? kNoOverflowClip
                                                     : kOverflowClipX) |
         (Style().OverflowY() == EOverflow::kVisible ? kNoOverflowClip
                                                     : kOverflowClipY);
}

bool LayoutBox::ShouldApplyOverflowClipMargin() const {
  // A scroll container clips at its padding box.
  if (IsScrollContainer()) {
    return false;
  }
  const std::optional<StyleOverflowClipMargin>& margin =
      Style().OverflowClipMargin();
  if (!margin || (margin->GetReferenceBox() ==
                      StyleOverflowClipMargin::ReferenceBox::kPaddingBox &&
                  margin->GetMargin() == 0)) {
    return false;
  }

  // A replaced element clips with any `overflow` but `visible`.
  const EOverflow overflow_x = Style().OverflowX();
  const EOverflow overflow_y = Style().OverflowY();
  const bool is_overflow_clip =
      IsLayoutReplaced()
          ? overflow_x != EOverflow::kVisible &&
                overflow_y != EOverflow::kVisible
          : overflow_x == EOverflow::kClip && overflow_y == EOverflow::kClip;
  return (is_overflow_clip || ShouldApplyPaintContainment()) &&
         RespectsCSSOverflow();
}

bool LayoutBox::ChildLayoutBlockedByDisplayLock() const {
  // DisplayLockContext::ShouldForceUnlock(): a cell of a table counts, though
  // its size cannot be contained.
  const ComputedStyle& style = Style();
  return (style.ContentVisibility() == EContentVisibility::kHidden ||
          style.SkipsContents()) &&
         (!style.IsDisplayTableType() ||
          style.Display() == EDisplay::kTableCell) &&
         style.Display() != EDisplay::kRubyText &&
         !ChildPaintBlockedByDisplayLock();
}

LayoutUnit LayoutBox::OverrideIntrinsicContentInlineSize() const {
  // We only override a size contained dimension.
  return ShouldApplyInlineSizeContainment()
             ? ContainedSizeOf(*this, Style().ContainIntrinsicInlineSize(),
                               &DisplayLockContext::LastRememberedInlineSize)
             : kIndefiniteSize;
}

LayoutUnit LayoutBox::OverrideIntrinsicContentBlockSize() const {
  return ShouldApplyBlockSizeContainment()
             ? ContainedSizeOf(*this, Style().ContainIntrinsicBlockSize(),
                               &DisplayLockContext::LastRememberedBlockSize)
             : kIndefiniteSize;
}

LayoutUnit LayoutBox::DefaultIntrinsicContentInlineSize() const {
  const Element* const element = GetElement();
  if (!element) {
    return kIndefiniteSize;
  }
  // ComputedStyle::ApplyControlFixedSize(): a Page fills in no form.
  const bool apply_fixed_size = Style().FieldSizing() == EFieldSizing::kFixed;
  if (element->HasHTMLTagName(u"select")) {
    const auto& select = static_cast<const HTMLSelectElement&>(*element);
    return select.UsesMenuList() && apply_fixed_size &&
                   !select.SupportsBaseAppearance(Style().EffectiveAppearance())
               ? MenuListIntrinsicInlineSize(select, *this)
               : kIndefiniteSize;
  }
  if (element->HasHTMLTagName(u"input")) {
    const auto& input = static_cast<const HTMLInputElement&>(*element);
    if (IsTextField() && apply_fixed_size) {
      return TextFieldIntrinsicInlineSize(input, *this);
    }
    const InputType::Type type = input.GetInputType().type();
    if (type == InputType::Type::kFile && apply_fixed_size) {
      return FileUploadControlIntrinsicInlineSize(input, *this);
    }
    if (type == InputType::Type::kRange) {
      return SliderIntrinsicInlineSize(*this);
    }
    return IsThemedCheckboxOrRadio(Style())
               ? CheckboxIntrinsicSize(*this).inline_size
               : kIndefiniteSize;
  }
  if (IsTextArea() && apply_fixed_size) {
    return TextAreaIntrinsicInlineSize(
        static_cast<const HTMLTextAreaElement&>(*element), *this);
  }
  return IsSliderContainer(*element) ? SliderIntrinsicInlineSize(*this)
                                     : kIndefiniteSize;
}

LayoutUnit LayoutBox::DefaultIntrinsicContentBlockSize(
    bool children_have_geometry) const {
  if (IsThemedCheckboxOrRadio(Style())) {
    return CheckboxIntrinsicSize(*this).block_size;
  }
  if (Style().FieldSizing() != EFieldSizing::kFixed) {
    return kIndefiniteSize;
  }
  if (const Element* const element = GetElement();
      element && element->HasHTMLTagName(u"select")) {
    const auto& select = static_cast<const HTMLSelectElement&>(*element);
    if (select.SupportsBaseAppearance(Style().EffectiveAppearance())) {
      return kIndefiniteSize;
    }
    if (select.UsesMenuList()) {
      return MenuListIntrinsicBlockSize(*this);
    }
    return children_have_geometry
               ? ListBoxItemBlockSize(select, *this) * select.ListBoxSize() -
                     ComputeLogicalScrollbars().BlockSum()
               : kIndefiniteSize;
  }
  if (IsTextField()) {
    return TextFieldIntrinsicBlockSize(
        *static_cast<const HTMLInputElement*>(GetNode()), *this);
  }
  if (IsTextArea()) {
    return TextAreaIntrinsicBlockSize(
        *static_cast<const HTMLTextAreaElement*>(GetNode()), *this);
  }
  return kIndefiniteSize;
}

PhysicalOffset LayoutBox::PhysicalLocation() const {
  return location_;
}

PhysicalSize LayoutBox::StitchedSize() const {
  if (!has_valid_size_) {
    size_ = ComputeSize();
    has_valid_size_ = true;
  }
  return size_;
}

PhysicalSize LayoutBox::ComputeSize() const {
  if (layout_results_.empty()) {
    return PhysicalSize();
  }
  const PhysicalFragment& first_fragment =
      layout_results_[0]->GetPhysicalFragment();
  if (layout_results_.size() == 1u) {
    return first_fragment.Size();
  }

  const WritingModeConverter converter(
      first_fragment.Style().GetWritingDirection());
  const BlockBreakToken* previous_break_token = nullptr;
  LogicalSize size;
  for (size_t i = 0; i < layout_results_.size(); ++i) {
    const PhysicalBoxFragment& fragment = *GetPhysicalFragment(i);
    const LogicalSize fragment_size = converter.ToLogical(fragment.Size());
    if (fragment.IsFirstForNode()) {
      // Inline-size will only be set at the first fragment. Subsequent
      // fragments may have different inline-size (either because fragmentainer
      // inline-size is variable, or e.g. because available inline-size is
      // affected by floats).
      size = fragment_size;
    } else {
      DCHECK(previous_break_token);
      size.block_size =
          fragment_size.block_size + previous_break_token->ConsumedBlockSize();
    }
    previous_break_token = fragment.GetBreakToken();
    // Continue in order to update logical height, unless this fragment is
    // past the block-end of the generating node (happens with overflow) or is a
    // repeated one.
    if (!previous_break_token || previous_break_token->IsRepeated() ||
        previous_break_token->IsAtBlockEnd()) {
      break;
    }
  }
  return converter.ToPhysical(size);
}

LayoutBox* LayoutBox::LocationContainer() const {
  // The box of a <text> has no location in one, as its lines are in the
  // coordinates of SVG.
  if (IsSVGChild()) {
    return nullptr;
  }
  LayoutObject* container = Container();
  while (container && !container->IsBox()) {
    container = container->Container();
  }
  return To<LayoutBox>(container);
}

const PhysicalBoxFragment* LayoutBox::GetPhysicalFragment(size_t index) const {
  return &To<PhysicalBoxFragment>(
      layout_results_[index]->GetPhysicalFragment());
}

bool LayoutBox::IsReadingFlowContainer() const {
  switch (Style().ReadingFlow()) {
    case EReadingFlow::kNormal:
      return false;
    case EReadingFlow::kFlexVisual:
    case EReadingFlow::kFlexFlow:
      return IsFlexibleBox();
    case EReadingFlow::kGridRows:
    case EReadingFlow::kGridColumns:
    case EReadingFlow::kGridOrder:
      return IsLayoutGrid();
    case EReadingFlow::kSourceOrder:
      return IsLayoutBlock() || IsFlexibleBox() || IsLayoutGrid();
  }
  return false;
}

base::span<const cppgc::Member<Node>> LayoutBox::ReadingFlowNodes() const {
  if (!PhysicalFragmentCount()) {
    return {};
  }
  return GetPhysicalFragment(0)->ReadingFlowNodes();
}

void LayoutBox::AddMeasureLayoutResult(const LayoutResult* result) {
  // Ensure the given result is valid for the measure cache.
  if (result->Status() != LayoutResult::kSuccess ||
      result->GetConstraintSpaceForCaching().CacheSlot() !=
          LayoutResultCacheSlot::kMeasure) {
    return;
  }
  DCHECK(
      To<PhysicalBoxFragment>(result->GetPhysicalFragment()).IsOnlyForNode());

  if (!measure_cache_) {
    measure_cache_ = bindings::MakeGarbageCollected<MeasureCache>();
  }
  // Clear out old measure results if we need non-simplifed layout.
  if (NeedsLayout() && !NeedsSimplifiedLayoutOnly()) {
    measure_cache_->Clear();
  }
  measure_cache_->Add(result);
}

void LayoutBox::SetCachedLayoutResult(const LayoutResult* result,
                                      size_t index) {
  if (result->GetConstraintSpaceForCaching().CacheSlot() ==
      LayoutResultCacheSlot::kMeasure) {
    DCHECK_EQ(index, 0u);
    // We don't early return here, when setting the "measure" result we also
    // set the "layout" result.
    AddMeasureLayoutResult(result);
    if (const auto* const cell = DynamicTo<LayoutTableCell>(this)) {
      cell->InvalidateLayoutResultCacheAfterMeasure();
    }
  } else if (measure_cache_ && NeedsLayout() && !NeedsSimplifiedLayoutOnly()) {
    // We have a "layout" result, and we may need to clear the old "measure"
    // result if we needed non-simplified layout.
    measure_cache_->Clear();
  }

  // If we're about to cache a layout result that is different than the measure
  // result, mark the measure result's fragment as no longer having valid
  // children. It can still be used to query information about this box's
  // fragment from the measure pass, but children might be out of sync with the
  // latest version of the tree.
  if (measure_cache_) {
    measure_cache_->SetFragmentChildrenInvalid(result);
  }

  SetLayoutResult(result, index);
}

void LayoutBox::SetLayoutResult(const LayoutResult* result, size_t index) {
  DCHECK_EQ(result->Status(), LayoutResult::kSuccess);
  // The results are particularly critical when side effects are disabled.
  DCHECK(!DisableLayoutSideEffectsScope::IsDisabled());
  DCHECK_LE(index, layout_results_.size());

  if (result->HasOrthogonalFallbackSizeDescendant() && View()) {
    initial_containing_block_resizes_ = View()->InitialContainingBlockResizes();
  }

  has_valid_size_ = false;
  const auto& box_fragment =
      To<PhysicalBoxFragment>(result->GetPhysicalFragment());
  if (index == layout_results_.size()) {
    AppendLayoutResult(result);
    if (!box_fragment.GetBreakToken()) {
      FinalizeLayoutResults();
    }
    return;
  }

  // If we have reached the end, remove surplus results from previous layout.
  // Also do so after a break that a spanner caused and in an inner multicol
  // container, so that positioned boxes don't try to access old fragments.
  if (layout_results_.size() > index + 1 &&
      (!box_fragment.GetBreakToken() ||
       box_fragment.GetBreakToken()->IsCausedByColumnSpanner() ||
       box_fragment.IsFragmentationContextRoot())) {
    // Before forgetting any old fragments and their items, we need to clear
    // associations.
    if (box_fragment.IsInlineFormattingContext()) {
      FragmentItems::ClearAssociatedFragments(this);
    }
    ShrinkLayoutResults(index + 1);
  }

  const LayoutResult* const old_result = layout_results_[index];
  if (old_result == result) {
    return;
  }
  const bool got_new_fragment =
      &old_result->GetPhysicalFragment() != &box_fragment;
  if (got_new_fragment && HasFragmentItems()) {
    FragmentItems::ClearAssociatedFragments(this);
  }
  layout_results_.set(index, result);
  if (got_new_fragment && !box_fragment.GetBreakToken()) {
    DCHECK_EQ(index, layout_results_.size() - 1);
    FinalizeLayoutResults();
  }
}

void LayoutBox::AppendLayoutResult(const LayoutResult* result) {
  DCHECK(!DisableLayoutSideEffectsScope::IsDisabled());
  has_valid_size_ = false;
  layout_results_.push_back(result);
}

bool LayoutBox::MayHaveFragmentItems() const {
  // When the tree is not clean, `ChildrenInline()` is not reliable.
  return (ChildrenInline() || NeedsLayout()) && !layout_results_.empty() &&
         GetPhysicalFragment(0)->IsInlineFormattingContext();
}

bool LayoutBox::HasFragmentItems() const {
  if (!MayHaveFragmentItems()) {
    return false;
  }
  for (size_t index = 0; index < layout_results_.size(); ++index) {
    if (GetPhysicalFragment(index)->HasItems()) {
      return true;
    }
  }
  return false;
}

void LayoutBox::FinalizeLayoutResults() {
  DCHECK(!layout_results_.empty());
  DCHECK(!layout_results_.back()->GetPhysicalFragment().GetBreakToken());
  if (HasFragmentItems()) {
    FragmentItems::FinalizeAfterLayout(*this);
  }
}

bool LayoutBox::HasInlineFragments() const {
  return first_fragment_item_index_ != 0u;
}

uint32_t LayoutBox::FirstInlineFragmentItemIndex() const {
  return first_fragment_item_index_;
}

void LayoutBox::ClearFirstInlineFragmentItemIndex() {
  CHECK(IsInInlineFormattingContext());
  first_fragment_item_index_ = 0u;
}

void LayoutBox::SetFirstInlineFragmentItemIndex(uint32_t index) {
  CHECK(IsInInlineFormattingContext());
  DCHECK_NE(index, 0u);
  first_fragment_item_index_ = index;
}

void LayoutBox::ShrinkLayoutResults(size_t results_to_keep) {
  DCHECK(!DisableLayoutSideEffectsScope::IsDisabled());
  DCHECK_GE(layout_results_.size(), results_to_keep);
  has_valid_size_ = false;
  while (layout_results_.size() > results_to_keep) {
    layout_results_.pop_back();
  }
}

const LayoutResult* LayoutBox::GetCachedLayoutResult(
    const BlockBreakToken* break_token) const {
  const size_t index = FragmentIndex(break_token);
  if (index >= layout_results_.size()) {
    return nullptr;
  }
  const LayoutResult* const result = layout_results_[index];
  DCHECK(!result->GetPhysicalFragment().IsLayoutObjectDestroyedOrMoved() ||
         BeingDestroyed());
  return result;
}

const LayoutResult* LayoutBox::GetSingleCachedLayoutResult() const {
  DCHECK_LE(layout_results_.size(), 1u);
  return GetCachedLayoutResult(nullptr);
}

const LayoutResult* LayoutBox::GetCachedMeasureResult(
    const ConstraintSpace& space,
    std::optional<FragmentGeometry>* fragment_geometry) const {
  if (!measure_cache_) {
    return nullptr;
  }
  // If we've already had an actual layout pass, and the node fragmented, we
  // cannot reliably re-use the measure result. What we want to avoid here is
  // simplified layout inside a measure-result, as that would descend into a
  // fragment subtree generated by actual (fragmented) layout, which is
  // invalid. But it seems safer to stop such attempts here, so that we don't
  // hand out results that may cause problems if we end up with simplified
  // layout inside.
  if (!layout_results_.empty() && GetPhysicalFragment(0)->GetBreakToken()) {
    return nullptr;
  }
  return measure_cache_->Find(BlockNode(const_cast<LayoutBox*>(this)), space,
                              fragment_geometry);
}

bool LayoutBox::IsInAnotherSpaceSince(const LayoutResult& last_result) {
  if (layout_results_.empty()) {
    return true;
  }
  // PaintLayerScrollableArea::UpdateAfterOverflowRecalc() has the box laid out
  // for a scrollbar that comes or goes, whatever made it do so.
  if (GetPhysicalFragment(0)->Scrollbar() !=
      To<PhysicalBoxFragment>(last_result.GetPhysicalFragment()).Scrollbar()) {
    return true;
  }
  // As CachedLayoutResult() compares the two for a box that needs no layout.
  std::optional<FragmentGeometry> fragment_geometry;
  return CalculateSizeBasedLayoutCacheStatus(
             BlockNode(this), /*break_token=*/nullptr, last_result,
             layout_results_[0]->GetConstraintSpaceForCaching(),
             &fragment_geometry) != LayoutCacheStatus::kHit;
}

const LayoutResult* LayoutBox::CachedLayoutResult(
    const ConstraintSpace& new_space,
    const BlockBreakToken* break_token,
    const EarlyBreak* early_break,
    const ColumnSpannerPath* column_spanner_path,
    std::optional<FragmentGeometry>* initial_fragment_geometry,
    LayoutCacheStatus* out_cache_status) {
  *out_cache_status = LayoutCacheStatus::kNeedsLayout;

  if (SelfNeedsFullLayout() || ShouldSkipLayoutCache() || early_break) {
    return nullptr;
  }

  const bool use_layout_cache_slot =
      new_space.CacheSlot() == LayoutResultCacheSlot::kLayout &&
      !layout_results_.empty();
  const LayoutResult* const cached_layout_result =
      use_layout_cache_slot
          ? GetCachedLayoutResult(break_token)
          : GetCachedMeasureResult(new_space, initial_fragment_geometry);
  if (!cached_layout_result) {
    return nullptr;
  }
  DCHECK_EQ(cached_layout_result->Status(), LayoutResult::kSuccess);

  const PhysicalBoxFragment& physical_fragment =
      To<PhysicalBoxFragment>(cached_layout_result->GetPhysicalFragment());

  // Repeated content has copies of its fragments, which a hit would not make.
  if ((physical_fragment.GetBreakToken() &&
       physical_fragment.GetBreakToken()->IsRepeated()) ||
      (break_token && break_token->IsRepeated())) {
    return nullptr;
  }

  // Set our initial temporary cache status to "hit".
  LayoutCacheStatus cache_status = LayoutCacheStatus::kHit;
  if (NeedsSimplifiedLayoutOnly()) {
    cache_status = LayoutCacheStatus::kNeedsSimplifiedLayout;
  } else if (!ChildLayoutBlockedByDisplayLock() && ChildNeedsFullLayout()) {
    // If the display-lock blocked child layout, then we don't clear child needs
    // layout bits. However, we can still use the cached result, since we will
    // re-layout when unlocking.
    return nullptr;
  }

  LayoutCacheStatus size_cache_status = LayoutCacheStatus::kHit;
  if (use_layout_cache_slot) {
    size_cache_status = CalculateSizeBasedLayoutCacheStatus(
        BlockNode(this), break_token, *cached_layout_result, new_space,
        initial_fragment_geometry);
  }

  // If our size may change (or we know a descendants size may change), we miss
  // the cache.
  if (size_cache_status == LayoutCacheStatus::kNeedsLayout) {
    return nullptr;
  }

  if (cached_layout_result->HasOrthogonalFallbackSizeDescendant() && View() &&
      View()->AffectedByResizedInitialContainingBlock(*this)) {
    // There's an orthogonal writing-mode root somewhere inside that depends on
    // the size of the initial containing block, and the initial containing
    // block size is changing.
    return nullptr;
  }

  // Update our temporary cache status, if the size cache check indicated we
  // might need simplified layout.
  if (size_cache_status == LayoutCacheStatus::kNeedsSimplifiedLayout) {
    cache_status = LayoutCacheStatus::kNeedsSimplifiedLayout;
  }

  if (cache_status == LayoutCacheStatus::kNeedsSimplifiedLayout) {
    // If we need simplified layout, but the cached fragment's children are not
    // valid (see comment in `SetCachedLayoutResult`), don't return the
    // fragment, since it will be used to iteration the invalid children when
    // running simplified layout.
    if (!physical_fragment.ChildrenValid()) {
      return nullptr;
    }

    // Only allow simplified layout for non-replaced boxes.
    if (IsLayoutReplaced()) {
      return nullptr;
    }

    // Simplified layout requires children to have a cached layout result. If
    // the current box has no cached layout result, its children might not,
    // either.
    if (!use_layout_cache_slot && !GetCachedLayoutResult(break_token)) {
      return nullptr;
    }
  }

  // Break appeal may have been reduced because the fragment crosses the
  // fragmentation line, to send a strong signal to break before it instead. If
  // we actually ended up breaking before it, this break appeal may no longer be
  // valid, since there could be more room in the next fragmentainer. Miss the
  // cache.
  if (break_token && break_token->IsBreakBefore() &&
      cached_layout_result->GetBreakAppeal() < kBreakAppealPerfect) {
    return nullptr;
  }

  std::optional<LayoutUnit> bfc_block_offset =
      cached_layout_result->BfcBlockOffset();
  LayoutUnit block_offset_delta;
  MarginStrut end_margin_strut = cached_layout_result->EndMarginStrut();
  const bool is_fragmented = IsBreakInside(break_token) ||
                             physical_fragment.GetBreakToken() ||
                             PhysicalFragmentCount() > 1;

  const ConstraintSpace& old_space =
      cached_layout_result->GetConstraintSpaceForCaching();

  // Check the BFC offset. Even if they don't match, there're some cases we can
  // still reuse the fragment.
  const bool are_bfc_offsets_equal =
      new_space.GetBfcOffset() == old_space.GetBfcOffset() &&
      new_space.ExpectedBfcBlockOffset() ==
          old_space.ExpectedBfcBlockOffset() &&
      new_space.ForcedBfcBlockOffset() == old_space.ForcedBfcBlockOffset();
  const bool is_margin_strut_equal =
      new_space.GetMarginStrut() == old_space.GetMarginStrut();
  const bool is_exclusion_space_equal =
      new_space.GetExclusionSpace() == old_space.GetExclusionSpace();
  const bool is_clearance_offset_equal =
      new_space.ClearanceOffset() == old_space.ClearanceOffset();

  // If a node *doesn't* establish a new formatting context it may be affected
  // by floats, or clearance.
  // If anything has changed prior to us (different exclusion space, etc), we
  // need to perform a series of additional checks if we can still reuse this
  // layout result.
  if (!physical_fragment.IsFormattingContextRoot() &&
      (!are_bfc_offsets_equal || !is_exclusion_space_equal ||
       !is_margin_strut_equal || !is_clearance_offset_equal)) {
    DCHECK(!CreatesNewFormattingContext());

    // If we have a different BFC offset, or exclusion space we can't perform
    // "simplified" layout.
    // This may occur if our %-block-size has changed (allowing "simplified"
    // layout), and we've been pushed down in the BFC coordinate space by a
    // sibling.
    // The "simplified" layout algorithm doesn't have the required logic to
    // shift any added exclusions within the output exclusion space.
    if (cache_status == LayoutCacheStatus::kNeedsSimplifiedLayout) {
      return nullptr;
    }

    if (!MaySkipLayoutWithinBlockFormattingContext(
            *cached_layout_result, new_space, &bfc_block_offset,
            &block_offset_delta, &end_margin_strut)) {
      return nullptr;
    }
  }

  if (new_space.HasBlockFragmentation()) [[unlikely]] {
    DCHECK(old_space.HasBlockFragmentation());

    // Sometimes we perform simplified layout on a block-flow which is just
    // growing in block-size. When fragmentation is present we can't hit the
    // cache for these cases as we may grow past the fragmentation line.
    if (cache_status != LayoutCacheStatus::kHit) {
      return nullptr;
    }

    // Miss the cache if we have nested multicol containers inside that also
    // have OOF descendants. OOFs in nested multicol containers are handled in a
    // special way during layout: When we have returned to the outermost
    // fragmentation context root, we'll go through the nested multicol
    // containers and lay out the OOFs inside. If we do that after having hit
    // the cache (and thus kept the fragment with the OOF), we'd end up with
    // extraneous OOF fragments.
    //
    // Any fragmented out-of-flow positioned items will be placed once we reach
    // the fragmentation context root rather than the containing block, so we
    // should miss the cache in this case to ensure that such OOF descendants
    // are laid out correctly.
    if (physical_fragment.HasNestedMulticolsWithOOFs() ||
        physical_fragment.HasOutOfFlowFragmentChild()) {
      return nullptr;
    }

    if (column_spanner_path || cached_layout_result->GetColumnSpannerPath()) {
      return nullptr;
    }

    // If the node didn't break into multiple fragments, we might be able to
    // re-use the result. If the fragmentainer block-size has changed, or if
    // the fragment's block-offset within the fragmentainer has changed, we
    // need to check if the node will still fit as one fragment. If we cannot
    // be sure that this is the case, we need to miss the cache.
    if ((new_space.FragmentainerBlockSize() !=
             old_space.FragmentainerBlockSize() ||
         new_space.FragmentainerOffset() != old_space.FragmentainerOffset()) &&
        (is_fragmented || !StaysInFragmentainer(*cached_layout_result,
                                                new_space, bfc_block_offset))) {
      return nullptr;
    }
  }

  if (is_fragmented) {
    // The final exclusion space is a processed version of the old one when
    // hitting the cache. One thing we don't support is copying the
    // fragmentation bits over correctly. Simplified layout doesn't support
    // fragmented nodes either.
    if (cached_layout_result->GetExclusionSpace().HasFragmentainerBreak() ||
        cache_status == LayoutCacheStatus::kNeedsSimplifiedLayout) {
      return nullptr;
    }
  }

  // We've performed all of the cache checks at this point. If we need
  // "simplified" layout then abort now.
  *out_cache_status = cache_status;
  if (cache_status == LayoutCacheStatus::kNeedsSimplifiedLayout) {
    return cached_layout_result;
  }

  physical_fragment.CheckType();

  // The data of a table can be large, and its rows share it. A row that is
  // reused takes the one that the others have now, so the old one can go.
  if (IsTableRow()) {
    cached_layout_result->ReplaceTableRowData(*new_space.TableData(),
                                              new_space.TableRowIndex());
  }

  // We can safely reuse this result if our BFC and "input" exclusion spaces
  // were equal.
  if (are_bfc_offsets_equal && is_exclusion_space_equal &&
      is_margin_strut_equal) {
    // In order not to rebuild the internal derived-geometry "cache" of float
    // data, we need to move this to the new "output" exclusion space.
    cached_layout_result->GetExclusionSpace().MoveAndUpdateDerivedGeometry(
        new_space.GetExclusionSpace());
    return cached_layout_result;
  }

  return bindings::MakeGarbageCollected<LayoutResult>(
      *cached_layout_result, new_space, end_margin_strut,
      new_space.GetBfcOffset().line_offset, bfc_block_offset,
      block_offset_delta);
}

void LayoutBox::UpdateAfterLayout() {
  SetScrollableOverflowFromLayoutResults();
  if (scrollbars_ && scrollbars_->UpdateAfterLayout(*this)) {
    SetIntrinsicLogicalWidthsDirty();
  }
  // Layer()->UpdateScrollingAfterLayout().
  if (IsScrollContainer() && GetDocument().MayHaveScrollInitialTarget()) {
    snap_coordinator::ApplyScrollInitialTarget(*this);
  }
  if (IsLayoutView()) {
    if (FrameScrolling* const frame_scrolling =
            GetDocument().ExistingFrameScrolling()) {
      frame_scrolling->RestoreHiddenViewport(To<LayoutView>(*this));
    }
  }
  ClearNeedsLayout();
}

void LayoutBox::SetScrollableOverflowFromLayoutResults() {
  scrollable_overflow_.reset();
  if (IsLayoutReplaced()) {
    return;
  }
  const PhysicalRect scrollable_overflow =
      ComputeScrollableOverflowFromFragments();
  if (!scrollable_overflow.IsEmpty() &&
      !PhysicalPaddingBoxRect().Contains(scrollable_overflow)) {
    scrollable_overflow_ = scrollable_overflow;
  }
}

PhysicalRect LayoutBox::ComputeScrollableOverflowFromFragments() const {
  const WritingMode writing_mode = Style().GetWritingMode();
  std::optional<PhysicalRect> scrollable_overflow;
  LayoutUnit consumed_block_size;
  LayoutUnit fragment_width_sum;

  // Iterate over all the fragments and unite their individual
  // scrollable-overflow to determine the final scrollable-overflow.
  for (size_t i = 0; i < PhysicalFragmentCount(); ++i) {
    const PhysicalBoxFragment& fragment = *GetPhysicalFragment(i);
    // In order to correctly unite the overflow, we need to shift an individual
    // fragment's scrollable-overflow by previously consumed block-size so far.
    PhysicalOffset offset_adjust;
    switch (writing_mode) {
      case WritingMode::kHorizontalTb:
        offset_adjust = {LayoutUnit(), consumed_block_size};
        break;
      case WritingMode::kVerticalRl:
      case WritingMode::kSidewaysRl:
        // For flipped-blocks writing-modes, we build the total overflow rect
        // from right-to-left (adding with negative offsets). At the end we
        // need to make the origin relative to the LHS, so we add the total
        // fragment width.
        fragment_width_sum += fragment.Size().width;
        offset_adjust = {-fragment.Size().width - consumed_block_size,
                         LayoutUnit()};
        break;
      case WritingMode::kVerticalLr:
      case WritingMode::kSidewaysLr:
        offset_adjust = {consumed_block_size, LayoutUnit()};
        break;
    }

    PhysicalRect fragment_scrollable_overflow = fragment.ScrollableOverflow();
    fragment_scrollable_overflow.offset += offset_adjust;

    // If we are the first fragment just set the scrollable-overflow.
    if (!scrollable_overflow) {
      scrollable_overflow = fragment_scrollable_overflow;
    } else {
      scrollable_overflow->UniteEvenIfEmpty(fragment_scrollable_overflow);
    }

    if (const BlockBreakToken* const break_token = fragment.GetBreakToken()) {
      // The overflow is that of the fragments under the first repeated root.
      if (break_token->IsRepeated()) {
        break;
      }
      consumed_block_size = break_token->ConsumedBlockSize();
    }
  }

  if (!scrollable_overflow) {
    return PhysicalRect();
  }
  if (IsFlippedBlocksWritingMode(writing_mode)) {
    scrollable_overflow->offset.left += fragment_width_sum;
  }
  return *scrollable_overflow;
}

std::optional<MinMaxSizesResult> LayoutBox::CachedIntrinsicLogicalWidths(
    LayoutUnit initial_block_size) const {
  DCHECK(!IntrinsicLogicalWidthsDirty());
  if (initial_block_size == kIndefiniteSize) {
    if (indefinite_intrinsic_logical_widths_dirty_) {
      return std::nullopt;
    }
    return CachedIndefiniteIntrinsicLogicalWidths();
  }
  if (!min_max_sizes_cache_ || definite_intrinsic_logical_widths_dirty_) {
    return std::nullopt;
  }
  return min_max_sizes_cache_->Find(initial_block_size);
}

void LayoutBox::SetIntrinsicLogicalWidths(LayoutUnit initial_block_size,
                                          const MinMaxSizesResult& result) {
  // Write to the "indefinite" cache slot if:
  //  - If the initial block-size is indefinite.
  //  - If we don't have any children which depend on the initial block-size
  //    (it can change and we wouldn't give a different answer).
  if (initial_block_size == kIndefiniteSize ||
      !result.depends_on_block_constraints) {
    intrinsic_logical_widths_ = result.sizes;
    intrinsic_logical_widths_depends_on_block_constraints_ =
        result.depends_on_block_constraints;
    indefinite_intrinsic_logical_widths_dirty_ = false;
  } else {
    if (!min_max_sizes_cache_) {
      min_max_sizes_cache_ = std::make_unique<MinMaxSizesCache>();
    } else if (definite_intrinsic_logical_widths_dirty_) {
      min_max_sizes_cache_->Clear();
    }
    min_max_sizes_cache_->Add(result.sizes, initial_block_size,
                              result.depends_on_block_constraints);
    definite_intrinsic_logical_widths_dirty_ = false;
  }
  ClearIntrinsicLogicalWidthsDirty();
}

void LayoutBox::SetIntrinsicLogicalWidthsDirty(MarkingBehavior mark_parents) {
  intrinsic_logical_widths_depends_on_block_constraints_ = true;
  indefinite_intrinsic_logical_widths_dirty_ = true;
  definite_intrinsic_logical_widths_dirty_ = true;
  LayoutBoxModelObject::SetIntrinsicLogicalWidthsDirty(mark_parents);
}

LayoutBox* LayoutBox::CreateAnonymousBoxWithSameTypeAs(
    const LayoutObject* parent) const {
  NOTREACHED();
}

void LayoutBox::StyleWillChange(const ComputedStyle* old_style,
                                const ComputedStyle& new_style) {
  // With another position, the box may have another container, and then the
  // old one needs a layout too.
  if (old_style && Parent() &&
      old_style->GetPosition() != new_style.GetPosition()) {
    MarkContainerChainForLayout();
  }
  did_prevent_spanner_descendants_ = old_style && IsInsideMulticol() &&
                                     ShouldPreventColumnSpannerDescendants();
  LayoutBoxModelObject::StyleWillChange(old_style, new_style);
}

void LayoutBox::StyleDidChange(const ComputedStyle* old_style,
                               const ComputedStyle& new_style) {
  LayoutBoxModelObject::StyleDidChange(old_style, new_style);

  // If our zoom factor changes and we have a defined scrollLeft/Top, we need to
  // adjust that value into the new zoomed coordinate space.  Note that the new
  // scroll offset may be outside the normal min/max range of the scrollable
  // area, which is weird but OK, because the next layout clamps it.
  if (scrollable_area_ && old_style &&
      old_style->EffectiveZoom() != new_style.EffectiveZoom()) {
    // We use GetScrollOffset() rather than ScrollPosition(), because scroll
    // offset is the distance from the beginning of flow for the box, which is
    // the dimension we want to preserve.
    ScrollOffset offset = scrollable_area_->GetScrollOffset();
    if (!offset.IsZero()) {
      offset.Scale(new_style.EffectiveZoom() / old_style->EffectiveZoom());
      scrollable_area_->SetScrollOffsetUnconditionally(offset);
    }
  }

  UpdateGridPositionAfterStyleChange(old_style);
  if (!old_style) {
    return;
  }
  UpdateScrollSnapMappingAfterStyleChange(*old_style);
  const bool should_prevent_now =
      IsInsideMulticol() && ShouldPreventColumnSpannerDescendants();
  if (did_prevent_spanner_descendants_ != should_prevent_now) {
    // Certain styles (transforms, formatting context roots, etc.) prevent
    // column spanners inside. If such styles have now been set, we need to
    // turn now-invalid spanners into regular block-level elements that
    // participate in the fragmentation context. If such styles have now been
    // removed, we need to turn regular block-level elements into now-valid
    // spanners. See https://drafts.csswg.org/css-multicol-1/#spanning-columns
    MarkColumnSpannerCandidatesForLayoutIfNeeded();
  }
  if (IsValidColumnSpannerInTree(*old_style) !=
      IsValidColumnSpannerInTree(new_style)) {
    MarkParentForSpannerOrOutOfFlowPositionedChange();
  }
}

void LayoutBox::UpdateScrollSnapMappingAfterStyleChange(
    const ComputedStyle& old_style) {
  // A box whose styles have not said so yet has no part in a snap.
  if (!GetDocument().MayScrollSnap()) {
    return;
  }
  const ComputedStyle& style = Style();
  // Each of these is part of what a snap container or a snap area is. Blink has
  // a layout find the areas again for another scroll-snap-align, where the walk
  // here needs none.
  if (old_style.GetScrollSnapType() != style.GetScrollSnapType() ||
      old_style.ScrollPaddingBottom() != style.ScrollPaddingBottom() ||
      old_style.ScrollPaddingLeft() != style.ScrollPaddingLeft() ||
      old_style.ScrollPaddingTop() != style.ScrollPaddingTop() ||
      old_style.ScrollPaddingRight() != style.ScrollPaddingRight() ||
      old_style.GetScrollSnapAlign() != style.GetScrollSnapAlign() ||
      old_style.ScrollSnapStop() != style.ScrollSnapStop() ||
      old_style.ScrollMarginBottom() != style.ScrollMarginBottom() ||
      old_style.ScrollMarginLeft() != style.ScrollMarginLeft() ||
      old_style.ScrollMarginTop() != style.ScrollMarginTop() ||
      old_style.ScrollMarginRight() != style.ScrollMarginRight() ||
      old_style.Transform() != style.Transform()) {
    GetDocument().EnsureFrameScrolling().SetNeedsSnapUpdate();
  }
}

bool LayoutBox::IsValidColumnSpannerInTree() const {
  return IsValidColumnSpannerInTree(Style());
}

bool LayoutBox::IsValidColumnSpannerInTree(const ComputedStyle& style) const {
  // This may look like a spanner, but if we're inside something unbreakable or
  // something that establishes a new formatting context, it's not to be treated
  // as one.
  return Parent() && IsInsideMulticol() && IsSelfValidColumnSpanner(style) &&
         DoesAncestryAllowColumnSpanner();
}

bool LayoutBox::IsSelfValidColumnSpanner(const ComputedStyle& style) const {
  // Note that this function may be called in many circumstances, such as before
  // it is inserted into the tree, and even as part of calculating the
  // containing block. Be careful.
  //
  // The spec says that column-span only applies to in-flow block-level
  // elements.
  return style.GetColumnSpan() == EColumnSpan::kAll &&
         !ShouldBeHandledAsInline(style) && !ShouldBeHandledAsFloating(style) &&
         ToPositionedState(style.GetPosition()) != kIsOutOfFlowPositioned;
}

bool LayoutBox::DoesAncestryAllowColumnSpanner() const {
  DCHECK(IsInsideMulticol());
  for (const LayoutBox* ancestor = Parent()->EnclosingBox(); ancestor;
       ancestor = ancestor->ContainingBlock()) {
    if (ancestor->IsMulticolContainer()) {
      return true;
    }
    if (ancestor->ShouldPreventColumnSpannerDescendants()) {
      return false;
    }
  }
  return false;
}

bool LayoutBox::ShouldPreventColumnSpannerDescendants() const {
  if (IsSelfValidColumnSpanner(Style())) {
    // No spanners inside spanners in the same multicol context.
    return true;
  }
  // Needs to be in a block-flow container, and not e.g. a table.
  //
  // Make sure that there's nothing about this ancestor that prevents a box
  // from becoming a column spanner. We require the ancestor to participate in
  // the block formatting context established by the multicol container
  // (i.e. that there are no formatting contexts in-between). Transforms are
  // also forbidden, since they insist on being in the containing block chain
  // for everything inside, which will easily conflict with a spanners's need to
  // have the multicol container as its direct containing block.
  return !IsLayoutBlockFlow() || IsMonolithic() ||
         CreatesNewFormattingContext() || CanContainFixedPositionObjects();
}

void LayoutBox::MarkColumnSpannerCandidatesForLayoutIfNeeded() {
  // This function examines relevant descendants, and its ancestry, but not
  // itself.
  DCHECK(IsInsideMulticol());
  if (!Parent() || IsMulticolContainer() || IsSelfValidColumnSpanner(Style())) {
    return;
  }

  // First check if we really are inside multicol, and that nothing on the way
  // prevents descendants from becoming spanners.
  if (!DoesAncestryAllowColumnSpanner()) {
    return;
  }

  // Look for spanner descendants, and mark them for layout.
  for (LayoutObject* descendant = NextInPreOrder(this); descendant;) {
    if (auto* const box = DynamicTo<LayoutBox>(descendant)) {
      const bool is_candidate = box->IsSelfValidColumnSpanner(box->Style());
      if (is_candidate) {
        box->MarkParentForSpannerOrOutOfFlowPositionedChange();
      }
      if (is_candidate || box->ShouldPreventColumnSpannerDescendants()) {
        descendant = descendant->NextInPreOrderAfterChildren(this);
        continue;
      }
    }
    descendant = descendant->NextInPreOrder(this);
  }
}

namespace {

bool GridStyleChanged(const ComputedStyle* old_style,
                      const ComputedStyle& current_style) {
  return old_style->GridColumnStart() != current_style.GridColumnStart() ||
         old_style->GridColumnEnd() != current_style.GridColumnEnd() ||
         old_style->GridRowStart() != current_style.GridRowStart() ||
         old_style->GridRowEnd() != current_style.GridRowEnd() ||
         old_style->Order() != current_style.Order() ||
         old_style->HasOutOfFlowPosition() !=
             current_style.HasOutOfFlowPosition();
}

bool AlignmentChanged(const ComputedStyle* old_style,
                      const ComputedStyle& current_style) {
  return old_style->AlignSelf() != current_style.AlignSelf() ||
         old_style->JustifySelf() != current_style.JustifySelf();
}

}  // namespace

void LayoutBox::UpdateGridPositionAfterStyleChange(
    const ComputedStyle* old_style) {
  if (!old_style) {
    return;
  }

  LayoutObject* parent = Parent();
  const bool was_out_of_flow = old_style->HasOutOfFlowPosition();
  const bool is_out_of_flow = Style().HasOutOfFlowPosition();

  LayoutBox* containing_block = ContainingBlock();
  if ((containing_block && containing_block->IsLayoutGrid()) &&
      GridStyleChanged(old_style, Style())) {
    // Out-of-flow items do not impact grid placement.
    if (!was_out_of_flow || !is_out_of_flow) {
      containing_block->SetGridPlacementDirty(true);
    }

    // For out-of-flow elements with grid container as containing block, we
    // need to run the entire algorithm to place and size them correctly. As a
    // result, we trigger a full layout.
    if (is_out_of_flow) {
      containing_block->SetNeedsLayout(kMarkContainerChain);
    }
  }

  // GridNG computes static positions for out-of-flow elements at layout time,
  // with alignment offsets baked in. So if alignment changes, we need to
  // schedule a layout.
  if (is_out_of_flow && parent && AlignmentChanged(old_style, Style())) {
    parent->SetNeedsLayout(kMarkContainerChain);
  }
}

void LayoutBox::UpdateFromStyle() {
  LayoutBoxModelObject::UpdateFromStyle();
  SetFloating(ShouldBeHandledAsFloating(Style()));
  SetHasNonVisibleOverflow((!Style().IsOverflowVisibleAlongBothAxes() ||
                            ShouldApplyPaintContainment()) &&
                           RespectsCSSOverflow());
  if (!IsScrollContainer()) {
    // Not one that has long been none, as many a box is.
    const bool may_have_queried_state = scrollbars_ || !EverHadLayout();
    scrollbars_.reset();
    DisposeScrollableArea();
    if (FrameScrolling* const frame_scrolling =
            may_have_queried_state && GetNode()
                ? GetDocument().ExistingFrameScrolling()
                : nullptr) {
      frame_scrolling->ForgetQueriedStateOf(*GetNode());
    }
    return;
  }
  if (!scrollbars_) {
    scrollbars_ = std::make_unique<Scrollbars>();
  }
  scrollbars_->UpdateAfterStyleChange(*this);
  if (!scrollable_area_ && ScrollableArea::HasSavedOffset(*this)) {
    EnsureScrollableArea();
  }
}

void LayoutBox::WillBeDestroyed() {
  DisposeScrollableArea();
  // Element::DetachLayoutTree().
  if (Element* const element = GetElement()) {
    element->RemoveAnchorPositionScrollData();
  }
  // A fragment of an ancestor may outlive the box, and is not to lead to it.
  if (measure_cache_) {
    measure_cache_->LayoutObjectWillBeDestroyed();
  }
  for (size_t i = 0; i < layout_results_.size(); ++i) {
    layout_results_[i]->GetPhysicalFragment().LayoutObjectWillBeDestroyed();
  }
  LayoutBoxModelObject::WillBeDestroyed();
}

bool LayoutBox::ShouldBeHandledAsFloating(const ComputedStyle& style) const {
  return style.IsFloating() &&
         ToPositionedState(style.GetPosition()) != kIsOutOfFlowPositioned &&
         !style.IsInsideDisplayIgnoringFloatingChildren();
}

}  // namespace mitto
