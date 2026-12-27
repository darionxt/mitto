// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// What layout makes of a box or a line: its size, and in PhysicalBoxFragment
// its children with their places, in physical coordinates. Layout code reads it
// through the classes of logical_box_fragment.h. It is not changed once it is
// made, beside what its container adds to it.
//
// Upstream: third_party/blink/renderer/core/layout/physical_fragment.h
// Upstream: third_party/blink/renderer/core/layout/physical_fragment.cc

#ifndef MITTO_LAYOUT_PHYSICAL_FRAGMENT_H_
#define MITTO_LAYOUT_PHYSICAL_FRAGMENT_H_

#include <stdint.h>

#include "base/check_op.h"
#include "base/containers/span.h"
#include "mitto/dom/heap_value_vector.h"
#include "mitto/geometry/physical_offset.h"
#include "mitto/geometry/physical_size.h"
#include "mitto/layout/break_token.h"
#include "mitto/layout/casting.h"
#include "mitto/layout/geometry/physical_rect.h"
#include "mitto/layout/layout_box.h"
#include "mitto/layout/oof_positioned_node.h"
#include "mitto/layout/style_variant.h"
#include "v8/include/cppgc/garbage-collected.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

class AnchorMap;
class ComputedStyle;
class FragmentBuilder;
class FragmentedOofData;
class Node;

// The PhysicalFragment contains the output geometry from layout. The
// fragment stores all of its information in the physical coordinate system for
// use by hit-testing etc.
//
// The fragment keeps a pointer back to the LayoutObject which generated it.
//
// Layout code should only access geometry information through the
// LogicalFragment wrapper classes which transforms information into the logical
// coordinate system.
class PhysicalFragment : public cppgc::GarbageCollected<PhysicalFragment> {
 public:
  enum FragmentType {
    kFragmentBox = 0,
    kFragmentLineBox = 1,
    // When adding new values, make sure the bit size of |type_| is large
    // enough to store.
  };
  enum BoxType {
    kNormalBox,
    kInlineBox,
    // A multi-column container creates column boxes as its children, which
    // content is flowed into. https://www.w3.org/TR/css-multicol-1/#column-box
    // This is a fragmentainer.
    kColumnBox,
    kAtomicInline,
    kFloating,
    kOutOfFlowPositioned,
    kBlockFlowRoot,
    kRenderedLegend,
    // When adding new values, make sure the bit size of |sub_type_| is large
    // enough to store.

    // Also, add after kMinimumFormattingContextRoot if the box type is a
    // formatting context root, or before otherwise. See
    // IsFormattingContextRoot().
    kMinimumFormattingContextRoot = kAtomicInline
  };

  PhysicalFragment& operator=(const PhysicalFragment&) = delete;

  FragmentType Type() const { return static_cast<FragmentType>(type_); }
  bool IsBox() const { return Type() == FragmentType::kFragmentBox; }
  bool IsLineBox() const { return Type() == FragmentType::kFragmentLineBox; }
  // An outside list marker.
  bool IsListMarker() const {
    return IsCSSBox() && layout_object_->IsLayoutOutsideListMarker();
  }

  // Returns the box type of this fragment.
  BoxType GetBoxType() const {
    DCHECK(IsBox());
    return static_cast<BoxType>(sub_type_);
  }
  // True if this is an inline box; e.g., <span>. Atomic inlines such as
  // replaced elements or inline block are not included.
  bool IsInlineBox() const {
    return IsBox() && GetBoxType() == BoxType::kInlineBox;
  }
  bool IsColumnBox() const {
    return IsBox() && GetBoxType() == BoxType::kColumnBox;
  }
  static bool IsFragmentainerBoxType(BoxType type) {
    return type == BoxType::kColumnBox;
  }
  bool IsFragmentainerBox() const {
    return IsBox() && IsFragmentainerBoxType(GetBoxType());
  }
  bool IsColumnSpanAll() const {
    if (const auto* box = DynamicTo<LayoutBox>(GetLayoutObject()))
      return box->IsColumnSpanAll();
    return false;
  }
  // An atomic inline is represented as a kFragmentBox, such as inline block and
  // replaced elements.
  bool IsAtomicInline() const {
    return IsBox() && GetBoxType() == BoxType::kAtomicInline;
  }
  // True if this box is a block-in-inline, or if this line contains a
  // block-in-inline.
  bool IsBlockInInline() const { return is_block_in_inline_; }

  // Whether no fragmentainer can end inside it: a line, or a box that does not
  // break. A line that is only there for the block in it breaks as the block.
  bool IsMonolithic() const;
  // This fragment is opaque for layout and paint, as if it does not exist and
  // does not paint its backgrounds and borders, but it can have regular
  // children and paint properties such as filters can apply.
  bool IsOpaque() const { return is_opaque_; }
  // Whether it is not painted and adds nothing to its container's overflow, as
  // a cell in a collapsed column, or a box that an ellipsis stands for.
  bool IsHiddenDueToLayout() const;
  // True if this fragment is in-flow in an inline formatting context.
  bool IsInline() const { return IsInlineBox() || IsAtomicInline(); }
  bool IsFloating() const {
    return IsBox() && GetBoxType() == BoxType::kFloating;
  }
  bool IsOutOfFlowPositioned() const {
    return IsBox() && GetBoxType() == BoxType::kOutOfFlowPositioned;
  }
  bool IsFixedPositioned() const {
    return IsCSSBox() && layout_object_->IsFixedPositioned();
  }
  bool IsFloatingOrOutOfFlowPositioned() const {
    return IsFloating() || IsOutOfFlowPositioned();
  }

  // Return true if this fragment corresponds directly to an entry in the CSS
  // box tree [1]. Note that anonymous blocks also exist in the CSS box
  // tree.
  //
  // Returns false otherwise, i.e. if the fragment is generated by the layout
  // engine to contain fragments from CSS boxes (a line or a generated
  // fragmentainer [2], in other words). The main signification of this is
  // whether we can use the LayoutObject associated with this fragment for all
  // purposes.
  //
  // [1] https://www.w3.org/TR/css-display-3/#box-tree
  // [2] https://www.w3.org/TR/css-break-3/#fragmentation-container
  bool IsCSSBox() const { return !IsLineBox() && !IsFragmentainerBox(); }

  bool IsBlockFlow() const;
  // The boxes of a text field's container and of a text control's placeholder.
  bool IsTextControlContainer() const;
  bool IsTextControlPlaceholder() const;
  bool IsAnonymousBlockFlow() const {
    return IsCSSBox() && layout_object_->IsAnonymousBlockFlow();
  }

  bool IsTablePart() const { return is_table_part_; }

  // Return true if this fragment is a container established by a fieldset
  // element. Such a fragment contains an optional rendered legend fragment and
  // an optional fieldset contents wrapper fragment (which holds everything
  // inside the fieldset except the rendered legend).
  bool IsFieldsetContainer() const { return is_fieldset_container_; }
  // Return true if this is the legend child of a fieldset that gets special
  // treatment (i.e. placed over the block-start border).
  bool IsRenderedLegend() const {
    return IsBox() && GetBoxType() == BoxType::kRenderedLegend;
  }

  bool IsTable() const { return IsTablePart() && layout_object_->IsTable(); }

  bool IsTableRow() const {
    return IsTablePart() && layout_object_->IsTableRow();
  }

  bool IsTableSection() const {
    return IsTablePart() && layout_object_->IsTableSection();
  }

  bool IsTableCell() const {
    return IsTablePart() && layout_object_->IsTableCell();
  }

  bool IsFormattingContextRoot() const {
    return IsBox() && GetBoxType() >= BoxType::kMinimumFormattingContextRoot;
  }

  // Returns true if we have a descendant within this formatting context, which
  // is potentially above our block-start edge.
  bool MayHaveDescendantAboveBlockStart() const {
    return may_have_descendant_above_block_start_;
  }

  // Returns the border-box size.
  PhysicalSize Size() const { return size_; }

  // Returns the rect in the local coordinate of this fragment; i.e., offset is
  // (0, 0).
  PhysicalRect LocalRect() const { return {{}, size_}; }

  StyleVariant GetStyleVariant() const { return style_variant_; }
  bool UsesFirstLineStyle() const {
    return mitto::UsesFirstLineStyle(GetStyleVariant());
  }

  // Returns the style for this fragment.
  //
  // For a line box, this returns the style of the containing block. This mostly
  // represents the style for the line box, except 1) |style.Direction()| maybe
  // incorrect, use |BaseDirection()| instead, and 2) margin/border/padding,
  // background etc. do not apply to the line box.
  const ComputedStyle& Style() const {
    return UsesFirstLineStyle() ? layout_object_->FirstLineStyleRef()
                                : layout_object_->Style();
  }

  const Document& GetDocument() const {
    DCHECK(layout_object_);
    return layout_object_->GetDocument();
  }
  Node* GetNode() const {
    return IsCSSBox() ? layout_object_->GetNode() : nullptr;
  }

  // True if overflow != 'visible', except for certain boxes that do not allow
  // overflow clip; i.e., AllowOverflowClip() returns false.
  bool HasNonVisibleOverflow() const {
    return IsCSSBox() && layout_object_->HasNonVisibleOverflow();
  }

  OverflowClipAxes GetOverflowClipAxes() const {
    if (!IsCSSBox()) {
      return kNoOverflowClip;
    }
    const auto* const box = DynamicTo<LayoutBox>(layout_object_.Get());
    return box ? box->GetOverflowClipAxes() : kNoOverflowClip;
  }

  // Whether `overflow-clip-margin` moves the edge that it clips at.
  bool ShouldApplyOverflowClipMargin() const {
    const auto* const box = DynamicTo<LayoutBox>(GetLayoutObject());
    return box && box->ShouldApplyOverflowClipMargin();
  }

  bool HasNonVisibleBlockOverflow() const {
    OverflowClipAxes clip_axes = GetOverflowClipAxes();
    if (Style().IsHorizontalWritingMode()) {
      return clip_axes & kOverflowClipY;
    }
    return clip_axes & kOverflowClipX;
  }

  // True if this is considered a scroll-container. See
  // ComputedStyle::IsScrollContainer() for details.
  bool IsScrollContainer() const {
    return IsCSSBox() && layout_object_->IsScrollContainer();
  }

  bool ShouldApplyLayoutContainment() const {
    return IsCSSBox() && layout_object_->ShouldApplyLayoutContainment();
  }

  // Null for a line box, whose |layout_object_| is its containing block, and
  // for a fragmentainer.
  const LayoutObject* GetLayoutObject() const {
    return IsCSSBox() ? layout_object_.Get() : nullptr;
  }
  // The same for layout, which keeps on the object what a fragment says of it.
  LayoutObject* GetMutableLayoutObject() const {
    return IsCSSBox() ? layout_object_.Get() : nullptr;
  }
  // Similar to |GetLayoutObject|, but returns the |LayoutObject| of its
  // container for |!IsCSSBox()| fragments instead of |nullptr|.
  const LayoutObject* GetSelfOrContainerLayoutObject() const {
    return layout_object_.Get();
  }

  // |PhysicalFragment| may live longer than the corresponding |LayoutObject|.
  // Though |PhysicalFragment| is immutable, |layout_object_| is cleared to
  // |nullptr| when it was destroyed to avoid reading destroyed objects.
  bool IsLayoutObjectDestroyedOrMoved() const { return !layout_object_; }
  void LayoutObjectWillBeDestroyed() const {
    const_cast<PhysicalFragment*>(this)->layout_object_ = nullptr;
  }

  // Checks that the box is still one that the fragment can be of.
  void CheckType() const;

  const BreakToken* GetBreakToken() const { return break_token_.Get(); }

  // Returns true if we have any adjoining-object descendants (floats, or
  // inline-level OOF-positioned objects).
  bool HasAdjoiningObjectDescendants() const {
    return has_adjoining_object_descendants_;
  }

  // Returns true if we aren't able to re-use this fragment if the
  // |ConstraintSpace::PercentageResolutionBlockSize| changes.
  bool DependsOnPercentageBlockSize() const {
    return depends_on_percentage_block_size_;
  }

  // Whether the box is an anchor: by `anchor-name`, or because some box has it
  // as its implicit one.
  bool IsExplicitAnchor() const { return IsCSSBox() && Style().AnchorName(); }
  bool IsImplicitAnchor() const;
  // The anchors in it, or null for none.
  const AnchorMap* GetAnchorMap() const { return anchor_map_.Get(); }
  bool HasAnchorsToPropagate() const {
    return GetAnchorMap() || IsExplicitAnchor() || IsImplicitAnchor();
  }

  // Whether a positioned box in it goes by an anchor whose transform, or that
  // of something around the anchor, an animation has.
  bool HasRunningAnchorTransformAnimation() const {
    return has_running_anchor_transform_animation_;
  }

  bool HasOutOfFlowPositionedDescendants() const {
    return !oof_positioned_descendants_.empty();
  }

  // The positioned boxes in it whose containing block is further out.
  base::span<const PhysicalOofPositionedNode> OutOfFlowPositionedDescendants()
      const {
    return oof_positioned_descendants_.AsSpan();
  }

  // The positioned boxes that wait for the root of the fragmentation context
  // that the fragment is in, and the multicol containers in it that have such
  // boxes. Null for none of both.
  const FragmentedOofData* GetFragmentedOofData() const {
    return fragmented_oof_data_.Get();
  }
  bool HasNestedMulticolsWithOOFs() const;

  // Whether the container has to take over positioned boxes or anchors.
  bool NeedsOOFPositionedInfoPropagation() const {
    return HasOutOfFlowPositionedDescendants() || GetAnchorMap() ||
           GetFragmentedOofData();
  }

  // Whether a positioned box is a child of the fragment, which then is a
  // fragmentainer.
  bool HasOutOfFlowFragmentChild() const {
    return has_out_of_flow_fragment_child_;
  }

  // Whether there are positioned boxes in it that their fragmentation context
  // root lays out. False for a fragmentainer.
  bool HasOutOfFlowInFragmentainerSubtree() const {
    return has_out_of_flow_in_fragmentainer_subtree_;
  }

  virtual void Trace(cppgc::Visitor* visitor) const;

 protected:
  PhysicalFragment(FragmentBuilder* builder,
                   FragmentType type,
                   unsigned sub_type);
  // For content that repeats.
  PhysicalFragment(const PhysicalFragment& other);
  // Not virtual, as the heap destroys an object as the class it was made as.
  ~PhysicalFragment() = default;

  static bool DependsOnPercentageBlockSize(const FragmentBuilder& builder);

  cppgc::Member<LayoutObject> layout_object_;
  PhysicalSize size_;

  // Unsigned, as Blink has it: a bit-field of an enum is signed in the Windows
  // ABI, where kFragmentLineBox would read back as -1.
  const uint8_t type_ : 1;      // FragmentType
  const uint8_t sub_type_ : 4;  // BoxType, or LineBoxType
  const StyleVariant style_variant_ : 2;

  const bool has_adjoining_object_descendants_ : 1;
  const bool depends_on_percentage_block_size_ : 1;
  mutable bool children_valid_ : 1 = true;
  const bool is_block_in_inline_ : 1;
  const bool is_opaque_ : 1;
  const bool is_hidden_due_to_layout_ : 1;
  const bool may_have_descendant_above_block_start_ : 1;
  bool is_table_part_ : 1 = false;
  bool is_fieldset_container_ : 1 = false;
  bool has_out_of_flow_fragment_child_ : 1;
  const bool has_out_of_flow_in_fragmentainer_subtree_ : 1;
  const bool has_running_anchor_transform_animation_ : 1;

  cppgc::Member<const BreakToken> break_token_;
  cppgc::Member<const AnchorMap> anchor_map_;
  HeapValueVector<PhysicalOofPositionedNode> oof_positioned_descendants_;
  cppgc::Member<const FragmentedOofData> fragmented_oof_data_;
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_PHYSICAL_FRAGMENT_H_
