// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// What layout makes of a box: its size, borders, padding and scrollbars, its
// baselines, and its children with their places.
//
// Upstream: third_party/blink/renderer/core/layout/physical_box_fragment.h
// Upstream: third_party/blink/renderer/core/layout/physical_box_fragment.cc

#ifndef MITTO_LAYOUT_PHYSICAL_BOX_FRAGMENT_H_
#define MITTO_LAYOUT_PHYSICAL_BOX_FRAGMENT_H_

#include <memory>
#include <optional>

#include "base/check.h"
#include "base/containers/span.h"
#include "base/types/pass_key.h"
#include "mitto/dom/heap_value_vector.h"
#include "mitto/geometry/layout_unit.h"
#include "mitto/geometry/physical_offset.h"
#include "mitto/layout/block_break_token.h"
#include "mitto/layout/casting.h"
#include "mitto/layout/geometry/box_sides.h"
#include "mitto/layout/geometry/box_strut.h"
#include "mitto/layout/geometry/physical_rect.h"
#include "mitto/layout/physical_fragment.h"
#include "mitto/layout/physical_fragment_link.h"
#include "v8/include/cppgc/macros.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

class BoxFragmentBuilder;
class FragmentItems;
class Node;
class TableFragmentData;

class PhysicalBoxFragment final : public PhysicalFragment {
 public:
  // The children of an inline box are placed in the writing mode of its line.
  static const PhysicalBoxFragment* Create(
      BoxFragmentBuilder* builder,
      WritingMode block_or_line_writing_mode);
  // A copy with the same children, but with items of its own.
  static const PhysicalBoxFragment* Clone(const PhysicalBoxFragment& other);

  using PassKey = base::PassKey<PhysicalBoxFragment>;
  PhysicalBoxFragment(PassKey,
                      BoxFragmentBuilder* builder,
                      WritingMode block_or_line_writing_mode);
  PhysicalBoxFragment(PassKey, const PhysicalBoxFragment& other);

  ~PhysicalBoxFragment();

  // Returns the children of |this|.
  //
  // A child may be older than the last fragment of its box, if only the box
  // was laid out again.
  base::span<const PhysicalFragmentLink> Children() const {
    DCHECK(children_valid_);
    return children_.AsSpan();
  }

  // Says that the boxes of the children have been laid out with another result
  // since, so that this fragment's children are not theirs any more.
  void SetChildrenInvalid() const;
  bool ChildrenValid() const { return children_valid_; }

  // The items of the lines of an inline formatting context, if it has lines.
  bool HasItems() const { return !!items_; }
  const FragmentItems* Items() const { return items_.Get(); }
  // The children's nodes in the order that reading-flow gives them. Empty
  // unless the box is a flex or grid container that has one.
  base::span<const cppgc::Member<Node>> ReadingFlowNodes() const {
    return reading_flow_nodes_.AsSpan();
  }
  // Takes the order that `last` has, the fragment that Blink still has where
  // only the Page did a layout.
  void KeepReadingFlowNodes(const PhysicalBoxFragment& last) const;

  std::optional<LayoutUnit> FirstBaseline() const { return first_baseline_; }
  std::optional<LayoutUnit> LastBaseline() const { return last_baseline_; }

  bool UseLastBaselineForInlineBaseline() const {
    return use_last_baseline_for_inline_baseline_;
  }

  // Some block-axis scroll-containers will force baseline synthesis for the
  // inline-block baseline algorithm.
  bool ForceInlineBaselineSynthesis() const;

  // Returns the scrollable-overflow for this fragment.
  PhysicalRect ScrollableOverflow() const {
    return rare_data_ && rare_data_->scrollable_overflow
               ? *rare_data_->scrollable_overflow
               : LocalRect();
  }

  PhysicalBoxStrut Borders() const {
    return rare_data_ ? rare_data_->borders : PhysicalBoxStrut();
  }
  PhysicalBoxStrut Scrollbar() const {
    return rare_data_ ? rare_data_->scrollbar : PhysicalBoxStrut();
  }
  PhysicalBoxStrut Padding() const {
    return rare_data_ ? rare_data_->padding : PhysicalBoxStrut();
  }
  PhysicalBoxStrut Margins() const {
    return rare_data_ ? rare_data_->margins : PhysicalBoxStrut();
  }

  // How far the edge that `overflow-clip-margin` clips at is outside of the
  // border box, on the sides that the fragment has.
  PhysicalBoxStrut OverflowClipMarginOutsets() const;

  PhysicalOffset ContentOffset() const {
    return Borders().Offset() + Padding().Offset();
  }
  PhysicalRect ContentRect() const;

  // Returns the bounds of any inflow children for this fragment (specifically
  // no out-of-flow positioned objects). This will return |std::nullopt| if:
  //  - The fragment is *not* a scroll container.
  //  - The scroll container contains no inflow children.
  // This is normally the union of all inflow children's border-box rects
  // (without relative positioning applied), however for grid layout it is the
  // size and position of the grid instead.
  // This is used for scrollable overflow calculations.
  std::optional<PhysicalRect> InflowBounds() const {
    return rare_data_ ? rare_data_->inflow_bounds : std::nullopt;
  }

  // Return true if this is either a container that establishes an inline
  // formatting context, or if it's non-atomic inline content participating in
  // one. Empty blocks don't establish an inline formatting context.
  //
  // The return value from this method is undefined and irrelevant if the object
  // establishes a different type of formatting context than block/inline, such
  // as table or flexbox.
  bool IsInlineFormattingContext() const {
    return is_inline_formatting_context_;
  }

  // The sides that have a border and padding, which a box that is broken has
  // on some of its fragments alone.
  PhysicalBoxSides SidesToInclude() const { return sides_to_include_; }

  const BlockBreakToken* GetBreakToken() const {
    return To<BlockBreakToken>(PhysicalFragment::GetBreakToken());
  }

  // Return true if this is the first fragment generated from a node.
  bool IsFirstForNode() const { return is_first_for_node_; }

  // Return true if this is the only fragment generated from a node.
  bool IsOnlyForNode() const { return IsFirstForNode() && !GetBreakToken(); }

  // Whether it lays its content out in fragmentainers of its own, as a multicol
  // container does.
  bool IsFragmentationContextRoot() const {
    return is_fragmentation_context_root_;
  }

  // Where the fragment is in the outermost fragmentation context around it.
  // BlockNode sets it once all of that context is laid out. As in Blink, a box
  // that stays whole has none, so the rects of a repeated header or footer are
  // all where its first one is.
  PhysicalOffset OffsetFromRootFragmentationContext() const {
    return rare_data_ ? rare_data_->offset_from_root_fragmentation_context
                      : PhysicalOffset();
  }
  // Where the fragment is from the box that it is of: from the first one in a
  // containing block of LTR, and from the last one in one of RTL.
  PhysicalOffset OffsetFromOwnerLayoutBox() const;

  // Where the fragment is painted in that context: what Blink's
  // PrePaintTreeWalk finds. Unlike the above, it is also that of a box that
  // stays whole and of what is in one that is repeated.
  PhysicalOffset PaintOffsetInFragmentationContext() const {
    return rare_data_ ? rare_data_->paint_offset_in_fragmentation_context
                      : PhysicalOffset();
  }
  // The innermost column that holds the fragment, or null outside of columns
  // and in a box that does not break, whose own fragment has it, unless that is
  // repeated.
  const PhysicalBoxFragment* Fragmentainer() const {
    return fragmentainer_.Get();
  }
  void SetPlaceInFragmentationContext(PhysicalOffset offset,
                                      const PhysicalBoxFragment* fragmentainer,
                                      bool is_in_whole_box) const;

  // See PhysicalFragment::IsMonolithic().
  bool IsMonolithic() const { return is_monolithic_; }

  // Returns true if we've called moved children in the block or inline
  // direction (for alignment). See:
  // `BoxFragmentBuilder::MoveChildrenInDirection`.
  bool HasMovedChildren() const { return has_moved_children_; }

  bool HasDescendantsForTablePart() const {
    DCHECK(IsTablePart() || IsTableCell());
    return !children_.empty() || NeedsOOFPositionedInfoPropagation();
  }

  // Null for what is no table.
  const TableFragmentData* GetTableFragmentData() const {
    return table_fragment_data_.Get();
  }

  // The margins belong to the container, which says what they came to once it
  // has laid the box out, so they are set on a fragment that exists.
  void SetMarginsFromContainer(const PhysicalBoxStrut& margins) const;

  // The positioned boxes in columns are laid out when the columns are there
  // already, and these put them in.
  //
  // Takes over what the positioned boxes of a column came to, from a temporary
  // column that has nothing else.
  void MergeOutOfFlow(const PhysicalBoxFragment& placeholder_column) const;
  // Adds a column that has nothing but positioned boxes to an inner multicol
  // container. UpdateScrollableOverflow() has to follow.
  void AddColumn(const PhysicalBoxFragment& column, LogicalOffset offset) const;
  void UpdateScrollableOverflow() const;

  // What layout changes in the fragments of content that repeats, all of which
  // but the first are copies.
  class MutableForCloning {
    CPPGC_STACK_ALLOCATED();

   public:
    void ClearIsFirstForNode() { fragment_.is_first_for_node_ = false; }
    void ClearPropagatedOOFs();
    void SetBreakToken(const BlockBreakToken* token) {
      fragment_.break_token_ = token;
    }
    HeapValueVector<PhysicalFragmentLink>& Children() const {
      DCHECK(fragment_.children_valid_);
      return fragment_.children_;
    }

   private:
    friend class PhysicalBoxFragment;
    explicit MutableForCloning(const PhysicalBoxFragment& fragment)
        : fragment_(const_cast<PhysicalBoxFragment&>(fragment)) {}

    PhysicalBoxFragment& fragment_;
  };
  MutableForCloning GetMutableForCloning() const {
    return MutableForCloning(*this);
  }

#if DCHECK_IS_ON()
  // Checks that a fragment that simplified layout made is the one that a whole
  // layout would have made.
  void CheckSameForSimplifiedLayout(const PhysicalBoxFragment& other) const;
#endif

  void Trace(cppgc::Visitor* visitor) const override;

 private:
  // What most boxes have none of.
  struct RareData {
    PhysicalBoxStrut borders;
    PhysicalBoxStrut scrollbar;
    PhysicalBoxStrut padding;
    PhysicalBoxStrut margins;
    // Absent if it is the fragment's own rectangle.
    std::optional<PhysicalRect> scrollable_overflow;
    std::optional<PhysicalRect> inflow_bounds;
    PhysicalOffset offset_from_root_fragmentation_context;
    PhysicalOffset paint_offset_in_fragmentation_context;
  };

  RareData& EnsureRareData();

  // From the children.
  void SetScrollableOverflow();

  const bool is_inline_formatting_context_ : 1;
  bool is_first_for_node_ : 1;
  const bool is_fragmentation_context_root_ : 1;
  const bool is_monolithic_ : 1;
  const bool has_moved_children_ : 1;
  const bool use_last_baseline_for_inline_baseline_ : 1;
  const PhysicalBoxSides sides_to_include_;

  std::optional<LayoutUnit> first_baseline_;
  std::optional<LayoutUnit> last_baseline_;
  std::unique_ptr<RareData> rare_data_;
  HeapValueVector<PhysicalFragmentLink> children_;
  cppgc::Member<const FragmentItems> items_;
  HeapValueVector<cppgc::Member<Node>> reading_flow_nodes_;
  cppgc::Member<const TableFragmentData> table_fragment_data_;
  cppgc::Member<const PhysicalBoxFragment> fragmentainer_;
};

template <>
struct DowncastTraits<PhysicalBoxFragment> {
  static bool AllowFrom(const PhysicalFragment& fragment) {
    return fragment.IsBox();
  }
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_PHYSICAL_BOX_FRAGMENT_H_
