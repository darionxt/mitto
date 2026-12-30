// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
// Copyright (C) 2003, 2006, 2007 Apple Inc. All rights reserved.
//           (C) 2005 Allan Sandfeld Jensen (kde@carewolf.com)
//           (C) 2005, 2006 Samuel Weinig (sam.weinig@gmail.com)
// Copyright (C) 2005, 2006, 2007, 2008, 2009, 2010 Apple Inc.
//               All rights reserved.
// Copyright (C) 2013 Adobe Systems Incorporated. All rights reserved.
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
//
// A box with a width, a height and a place: every box of the tree but the
// inline ones.
//
// It keeps what layout made of it, a LayoutResult for each of its fragments,
// and of those that only measured it a few more. A layout looks there for one
// that still holds, so that a change costs no more than the boxes it reaches.
//
// Upstream: third_party/blink/renderer/core/layout/layout_box.h
// Upstream: third_party/blink/renderer/core/layout/layout_box.cc
// Upstream: third_party/blink/renderer/core/layout/layout_box_hot.cc
// Upstream: third_party/blink/renderer/core/layout/layout_object.h

#ifndef MITTO_LAYOUT_LAYOUT_BOX_H_
#define MITTO_LAYOUT_LAYOUT_BOX_H_

#include <cstddef>
#include <memory>
#include <optional>

#include "base/check.h"
#include "base/check_op.h"
#include "base/containers/span.h"
#include "mitto/dom/heap_vector.h"
#include "mitto/geometry/layout_unit.h"
#include "mitto/geometry/physical_offset.h"
#include "mitto/geometry/physical_size.h"
#include "mitto/layout/geometry/box_strut.h"
#include "mitto/layout/geometry/physical_rect.h"
#include "mitto/layout/geometry/static_position.h"
#include "mitto/layout/layout_box_model_object.h"
#include "mitto/layout/min_max_sizes.h"
#include "mitto/layout/min_max_sizes_cache.h"
#include "mitto/layout/scrollbars.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

class BlockBreakToken;
class ColumnSpannerPath;
class ConstraintSpace;
class EarlyBreak;
class LayoutResult;
class MeasureCache;
class PhysicalBoxFragment;
class ScrollableArea;
enum class LayoutCacheStatus;
struct FragmentGeometry;

// The axes along which a box clips what is in it.
using OverflowClipAxes = unsigned;
inline constexpr OverflowClipAxes kNoOverflowClip = 0;
inline constexpr OverflowClipAxes kOverflowClipX = 1 << 0;
inline constexpr OverflowClipAxes kOverflowClipY = 1 << 1;
inline constexpr OverflowClipAxes kOverflowClipBothAxis =
    kOverflowClipX | kOverflowClipY;

class LayoutBox : public LayoutBoxModelObject {
 public:
  explicit LayoutBox(Node* node);
  ~LayoutBox() override;

  void Trace(cppgc::Visitor* visitor) const override;

  // Whether its writing mode is another one than its parent's.
  bool IsWritingModeRoot() const;

  bool IsFlexItem() const {
    return !IsInline() && !IsOutOfFlowPositioned() && Parent() &&
           Parent()->IsFlexibleBox();
  }
  bool IsGridItem() const { return Parent() && Parent()->IsLayoutGrid(); }

  // Whether reading-flow orders the children of this box, and the order it
  // gives their nodes once the box is laid out.
  bool IsReadingFlowContainer() const;
  base::span<const cppgc::Member<Node>> ReadingFlowNodes() const;

  // An image or a form control: a box with a content of its own that its
  // `display` does not change. A fieldset is none, as it has children.
  bool IsSemiReplaced() const { return HasType(kSemiReplaced); }

  // The box that `display` and `overflow` made. That is this one, but for a
  // fieldset, whose content is in an anonymous box.
  virtual LayoutBox* ContentLayoutBox();

  bool IsValidColumnSpannerInTree() const final;
  // The same with another style of its own, such as the one it had.
  bool IsValidColumnSpannerInTree(const ComputedStyle& style) const;

  // Whether no break may be in it.
  bool IsMonolithic() const { return LacksBreaks() || IsMonolithicInBlink(); }
  // Whether Blink breaks it, but its layout algorithm here knows no breaks. If
  // it would have to, SetHasStandInLayout() says so.
  bool LacksBreaks() const;

  virtual bool CreatesNewFormattingContext() const;

  // Whether a box that is empty has the height of a line.
  virtual bool HasLineIfEmpty() const;

  // Whether content may overflow the box at its top or its left, rather than
  // at the other side, which is where it can be scrolled to.
  virtual bool HasTopOverflow() const;
  virtual bool HasLeftOverflow() const;

  virtual OverflowClipAxes GetOverflowClipAxes() const;
  // Whether `overflow-clip-margin` moves the edge that it clips at.
  bool ShouldApplyOverflowClipMargin() const;

  // Whether `content-visibility` keeps its children from being laid out, as no
  // read has opened them (BoxTree::OpenHiddenContentAround()).
  bool ChildLayoutBlockedByDisplayLock() const;

  // The size of its content that `contain-intrinsic-size` gives it along an
  // axis where it has size containment, or else kIndefiniteSize.
  LayoutUnit OverrideIntrinsicContentInlineSize() const;
  LayoutUnit OverrideIntrinsicContentBlockSize() const;
  // The size of its content that a form control has whatever is in it, or else
  // kIndefiniteSize.
  LayoutUnit DefaultIntrinsicContentInlineSize() const;
  // A list box has one only once its children are laid out, which
  // `children_have_geometry` says.
  LayoutUnit DefaultIntrinsicContentBlockSize(
      bool children_have_geometry) const;

  // The place and the size, as the last layout left them.

  // The size of the border box. Where it is in fragments, their block-sizes
  // are added up.
  virtual PhysicalSize StitchedSize() const;
  // The box that PhysicalLocation() is relative to.
  LayoutBox* LocationContainer() const;
  virtual PhysicalOffset PhysicalLocation() const;
  // Whether it stays where it is as the page scrolls.
  bool IsFixedToView() const;
  void SetLocation(const PhysicalOffset& location) {
    if (location == location_) {
      return;
    }
    location_ = location;
    // LocationChanged(): the layout of another box may have moved this one.
    SetShouldCheckLayoutForShifts();
  }

  // The fragment items of an atomic inline or a float in a line.
  bool HasInlineFragments() const final;
  uint32_t FirstInlineFragmentItemIndex() const final;
  void ClearFirstInlineFragmentItemIndex() final;
  void SetFirstInlineFragmentItemIndex(uint32_t) final;

  // Where an out-of-flow positioned box would be if it were in the flow, in
  // its parent, as the last layout of that found it.
  const LogicalStaticPosition& GetStaticPosition() const {
    return static_position_;
  }
  void SetStaticPosition(const LogicalStaticPosition& static_position) {
    static_position_ = static_position;
  }

  // What the percentages of a box in a grid are of, which its last layout with
  // a margin or a padding found: the inline size of its area. It stays when the
  // box loses both, as in Blink.
  LayoutUnit OverrideContainingBlockContentLogicalWidth() const {
    return *override_containing_block_content_logical_width_;
  }
  bool HasOverrideContainingBlockContentLogicalWidth() const {
    return override_containing_block_content_logical_width_.has_value();
  }
  void SetOverrideContainingBlockContentLogicalWidth(LayoutUnit logical_width) {
    DCHECK_GE(logical_width, LayoutUnit(-1));
    override_containing_block_content_logical_width_ = logical_width;
  }

  virtual PhysicalBoxStrut BorderOutsets() const;
  // The padding box, less the scrollbars, as the last layout left it.
  PhysicalRect PhysicalPaddingBoxRect() const;
  // The padding that layout gave it.
  PhysicalBoxStrut PaddingOutsets() const;
  // That, or what of the content goes beyond it and can be scrolled to, if
  // something does.
  PhysicalRect ScrollableOverflowRect() const {
    return scrollable_overflow_ ? *scrollable_overflow_
                                : PhysicalPaddingBoxRect();
  }
  bool HasScrollableOverflow() const {
    return scrollable_overflow_.has_value();
  }

  // Marks the positioned boxes that the last layout placed in this one, or of
  // those only the ones inside `stay_within`, for one that places them
  // elsewhere.
  void RemovePositionedObjects(const LayoutObject* stay_within);

  // The scrollbars.

  // Null for a box that is no scroll container.
  const Scrollbars* GetScrollbars() const { return scrollbars_.get(); }
  Scrollbars* GetScrollbars() { return scrollbars_.get(); }
  // The room that they take on each side of it, or that `scrollbar-gutter`
  // keeps for them.
  PhysicalBoxStrut ComputeScrollbars() const;
  // Whether that keeps room for the scrollbar along the block axis.
  bool HasScrollbarGutter() const;
  BoxStrut ComputeLogicalScrollbars() const;

  // The scroll container's scrolled state, or null for one that nothing has
  // scrolled yet, whose offset is 0.
  ScrollableArea* GetScrollableArea() const { return scrollable_area_.Get(); }
  // Only for a scroll container.
  ScrollableArea& EnsureScrollableArea();
  // Ends the state, which the element keeps the offset of for its next box, or
  // forgets if it leaves the document.
  void DisposeScrollableArea();

  // The results of its last layout, in the order of its fragments.

  size_t PhysicalFragmentCount() const { return layout_results_.size(); }
  const PhysicalBoxFragment* GetPhysicalFragment(size_t index) const;
  const LayoutResult* GetLayoutResult(size_t index) const {
    return layout_results_[index];
  }

  // Whether the fragments may hold the items of lines, and whether they do.
  bool MayHaveFragmentItems() const;
  bool HasFragmentItems() const;

  // Keeps a result that only measured the box, and leaves the others.
  void AddMeasureLayoutResult(const LayoutResult* result);
  // Keeps the result of a box that is in one fragment. One of a measuring
  // layout goes into the cache of those as well.
  void SetCachedLayoutResult(const LayoutResult* result, size_t index);
  // Keeps the result of the fragment `index`, and drops those behind it that
  // an earlier layout left where it is the last.
  void SetLayoutResult(const LayoutResult* result, size_t index);
  // The same for the results of repeated content, which are copied one after
  // the other. FinalizeLayoutResults() has to follow the last.
  void AppendLayoutResult(const LayoutResult* result);
  void ShrinkLayoutResults(size_t results_to_keep);
  // Tells the objects of the lines' items which items are theirs once the last
  // fragment is there.
  void FinalizeLayoutResults();

  // The last result for the fragment that `break_token` starts, whether or not
  // it still holds.
  const LayoutResult* GetCachedLayoutResult(
      const BlockBreakToken* break_token) const;
  // The same for a box that is in one fragment.
  const LayoutResult* GetSingleCachedLayoutResult() const;
  // A measuring one that holds in `space`.
  const LayoutResult* GetCachedMeasureResult(
      const ConstraintSpace& space,
      std::optional<FragmentGeometry>* fragment_geometry) const;

  // Looks for a result that a layout in `new_space` would give again, and says
  // in `out_cache_status` what of a layout is left to do with the one that it
  // returns. Fills `initial_fragment_geometry` where it had to compute it.
  const LayoutResult* CachedLayoutResult(
      const ConstraintSpace& new_space,
      const BlockBreakToken* break_token,
      const EarlyBreak* early_break,
      const ColumnSpannerPath* column_spanner_path,
      std::optional<FragmentGeometry>* initial_fragment_geometry,
      LayoutCacheStatus* out_cache_status);

  // Whether the box would have been laid out since `last_result` even if
  // nothing in it had changed, as its size may be another in the space that it
  // has now, or its scrollbars take another part of that.
  bool IsInAnotherSpaceSince(const LayoutResult& last_result);

  // What is left to do on the box once its last fragment is there.
  void UpdateAfterLayout();

  // The min-content and max-content sizes of its border box, which depend on
  // the block-size that it starts with where a child's do.

  // The ones that hold for any block-size, where none does.
  MinMaxSizesResult CachedIndefiniteIntrinsicLogicalWidths() const {
    DCHECK(!IntrinsicLogicalWidthsDirty());
    return {intrinsic_logical_widths_,
            intrinsic_logical_widths_depends_on_block_constraints_};
  }
  std::optional<MinMaxSizesResult> CachedIntrinsicLogicalWidths(
      LayoutUnit initial_block_size) const;
  void SetIntrinsicLogicalWidths(LayoutUnit initial_block_size,
                                 const MinMaxSizesResult& result);
  bool IntrinsicLogicalWidthsDependsOnBlockConstraints() const {
    return intrinsic_logical_widths_depends_on_block_constraints_;
  }

  // Forgets them, and the same of its containers as `mark_parents` says.
  void SetIntrinsicLogicalWidthsDirty(
      MarkingBehavior mark_parents = kMarkContainerChain) override;

  // A new anonymous box of its class in one of `parent`'s style. Only for the
  // classes that may be anonymous.
  virtual LayoutBox* CreateAnonymousBoxWithSameTypeAs(
      const LayoutObject* parent) const;

 protected:
  void StyleWillChange(const ComputedStyle* old_style,
                       const ComputedStyle& new_style) override;
  void StyleDidChange(const ComputedStyle* old_style,
                      const ComputedStyle& new_style) override;
  void UpdateFromStyle() override;
  void WillBeDestroyed() override;
  virtual bool ShouldBeHandledAsFloating(const ComputedStyle& style) const;

 private:
  friend class LayoutView;

  bool IsMonolithicInBlink() const;

  // Whether it would be a column spanner in an ancestry that allows one: a
  // block-level box in the flow with `column-span: all`.
  bool IsSelfValidColumnSpanner(const ComputedStyle& style) const;
  // Whether nothing between it and the multicol container keeps a box in it
  // from being a column spanner.
  bool DoesAncestryAllowColumnSpanner() const;
  // Whether it keeps the boxes in it from being one.
  bool ShouldPreventColumnSpannerDescendants() const;
  // Marks the boxes in it that are to become column spanners, or none any
  // more, as it has just changed whether it allows them.
  void MarkColumnSpannerCandidatesForLayoutIfNeeded();

  // Marks the grid that contains it where a change of its style can move it.
  void UpdateGridPositionAfterStyleChange(const ComputedStyle* old_style);
  void UpdateScrollSnapMappingAfterStyleChange(const ComputedStyle& old_style);

  void SetScrollableOverflowFromLayoutResults();
  PhysicalRect ComputeScrollableOverflowFromFragments() const;

  PhysicalSize ComputeSize() const;

  PhysicalOffset location_;
  LogicalStaticPosition static_position_;
  std::optional<LayoutUnit> override_containing_block_content_logical_width_;
  uint32_t first_fragment_item_index_ = 0u;
  mutable PhysicalSize size_;
  mutable bool has_valid_size_ = false;
  // Between StyleWillChange() and StyleDidChange(): whether the old style kept
  // the boxes in it from being column spanners.
  bool did_prevent_spanner_descendants_ = false;

  std::optional<PhysicalRect> scrollable_overflow_;
  std::unique_ptr<Scrollbars> scrollbars_;
  cppgc::Member<ScrollableArea> scrollable_area_;

  HeapVector<const LayoutResult> layout_results_;
  cppgc::Member<MeasureCache> measure_cache_;

  bool intrinsic_logical_widths_depends_on_block_constraints_ = true;
  // Which of the two below is out of date: the sizes for an indefinite
  // block-size, or those for a definite one.
  bool indefinite_intrinsic_logical_widths_dirty_ = true;
  bool definite_intrinsic_logical_widths_dirty_ = true;
  MinMaxSizes intrinsic_logical_widths_;
  std::unique_ptr<MinMaxSizesCache> min_max_sizes_cache_;

  // The view's InitialContainingBlockResizes() at its last layout, where that
  // depended on the size of the initial containing block.
  unsigned initial_containing_block_resizes_ = 0;
};

template <>
struct DowncastTraits<LayoutBox> {
  static bool AllowFrom(const LayoutObject& object) { return object.IsBox(); }
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_LAYOUT_BOX_H_
