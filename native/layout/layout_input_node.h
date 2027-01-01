// Copyright 2016 The Chromium Authors
// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// What a layout algorithm works on: a box of the tree together with whether it
// is about the box itself, as a BlockNode, or about the inline content in it,
// as an InlineNode.
//
// Upstream: third_party/blink/renderer/core/layout/layout_input_node.h
// Upstream: third_party/blink/renderer/core/layout/layout_input_node.cc

#ifndef MITTO_LAYOUT_LAYOUT_INPUT_NODE_H_
#define MITTO_LAYOUT_LAYOUT_INPUT_NODE_H_

#include <stddef.h>

#include <optional>

#include "mitto/geometry/layout_unit.h"
#include "mitto/geometry/physical_size.h"
#include "mitto/layout/geometry/axis.h"
#include "mitto/layout/geometry/logical_size.h"
#include "mitto/layout/layout_box.h"
#include "v8/include/cppgc/macros.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

class BlockNode;
class ComputedStyle;
class Document;
class Node;

// The input to the min/max inline size calculation algorithm for child nodes.
// Child nodes within the same formatting context need to know which floats are
// beside them.
struct MinMaxSizesInput {
  LayoutUnit float_left_inline_size;
  LayoutUnit float_right_inline_size;

  // Available inline size. This is referred only when shrink-to-fit mode is
  // enabled.
  LayoutUnit constrained_inline_size = LayoutUnit::Max();

  static MinMaxSizesInput Unconstrained() { return MinMaxSizesInput(); }
  static MinMaxSizesInput Constrained(LayoutUnit inline_size) {
    MinMaxSizesInput input;
    input.constrained_inline_size = inline_size;
    return input;
  }

 private:
  MinMaxSizesInput() = default;
};

// Represents the input to a layout algorithm for a given node. The layout
// engine should use the style, node type to determine which type of layout
// algorithm to use to produce fragments for this node.
class LayoutInputNode {
  CPPGC_DISALLOW_NEW();

 public:
  enum LayoutInputNodeType {
    kBlock,
    kInline
    // When adding new values, ensure type_ below has enough bits.
  };

  static LayoutInputNode Create(LayoutBox* box, LayoutInputNodeType type) {
    // This function should create an instance of the subclass. This works
    // because subclasses are not virtual and do not add fields.
    return LayoutInputNode(box, type);
  }

  // Implicit, as a null pointer stands for no node.
  LayoutInputNode(std::nullptr_t) : type_(kBlock) {}

  LayoutInputNodeType Type() const {
    return static_cast<LayoutInputNodeType>(type_);
  }
  bool IsInline() const { return type_ == kInline; }
  bool IsBlock() const { return type_ == kBlock; }

  bool IsBlockFlow() const { return IsBlock() && box_->IsLayoutBlockFlow(); }
  bool IsBlockInInline() const { return box_->IsBlockInInline(); }
  bool IsColumnSpanAll() const { return IsBlock() && box_->IsColumnSpanAll(); }
  bool IsFloating() const { return IsBlock() && box_->IsFloating(); }
  bool IsOutOfFlowPositioned() const {
    return IsBlock() && box_->IsOutOfFlowPositioned();
  }
  bool IsFloatingOrOutOfFlowPositioned() const {
    return IsFloating() || IsOutOfFlowPositioned();
  }
  bool IsReplaced() const { return box_->IsLayoutReplaced(); }
  bool IsSemiReplaced() const { return box_->IsSemiReplaced(); }
  bool IsAbsoluteContainer() const {
    return box_->CanContainAbsolutePositionObjects();
  }
  bool IsFixedContainer() const {
    return box_->CanContainFixedPositionObjects();
  }
  bool IsBody() const { return IsBlock() && box_->IsBody(); }
  bool IsView() const { return IsBlock() && box_->IsLayoutView(); }
  bool IsDocumentElement() const { return box_->IsDocumentElement(); }
  bool IsFlexItem() const { return IsBlock() && box_->IsFlexItem(); }
  bool IsFlexibleBox() const { return IsBlock() && box_->IsFlexibleBox(); }
  bool IsGrid() const { return IsBlock() && box_->IsLayoutGrid(); }
  bool IsTextArea() const { return box_->IsTextArea(); }
  bool IsTextControl() const { return box_->IsTextControl(); }
  bool IsTextControlPlaceholder() const;
  bool IsFieldsetContainer() const { return IsBlock() && box_->IsFieldset(); }
  // Return true if this is the legend child of a fieldset that gets special
  // treatment (i.e. placed over the block-start border).
  bool IsRenderedLegend() const {
    return IsBlock() && box_->IsRenderedLegend();
  }

  bool IsListItem() const { return IsBlock() && box_->IsLayoutListItem(); }
  // Returns the list marker if |this.IsListItem()| with an outside list marker
  // that layout gets to. Otherwise a null block node.
  BlockNode ListMarkerBlockNodeIfListItem() const;
  bool IsListMarker() const {
    return IsBlock() && box_->IsLayoutOutsideListMarker();
  }
  bool ListMarkerOccupiesWholeLine() const;

  bool IsTable() const { return IsBlock() && box_->IsTable(); }
  bool IsTableCaption() const { return IsBlock() && box_->IsTableCaption(); }
  bool IsTextCombine() const { return box_->IsLayoutTextCombine(); }
  bool IsSvgText() const { return box_ && box_->IsSVGText(); }
  bool IsTableSection() const { return IsBlock() && box_->IsTableSection(); }
  bool IsTableRow() const { return IsBlock() && box_->IsTableRow(); }
  bool IsTableCell() const { return IsBlock() && box_->IsTableCell(); }

  // Section with empty rows is considered empty.
  bool IsEmptyTableSection() const;

  bool IsTableCol() const {
    return Style().Display() == EDisplay::kTableColumn;
  }
  bool IsTableColgroup() const {
    return Style().Display() == EDisplay::kTableColumnGroup;
  }

  size_t TableColumnSpan() const;
  size_t TableCellColspan() const;
  // It may reach past the end of the section.
  size_t TableCellRowspan() const;

  bool IsButtonOrInputButton() const { return box_->IsButtonOrInputButton(); }
  // Whether it is the box of an <input type=range>.
  bool IsSlider() const;
  // Whether it is the box of such an element's thumb.
  bool IsSliderThumb() const;

  bool IsAnonymous() const { return box_->IsAnonymous(); }
  bool IsAnonymousBlockFlow() const { return box_->IsAnonymousBlockFlow(); }

  // If the node is a quirky container for margin collapsing, see:
  // https://html.spec.whatwg.org/C/#margin-collapsing-quirks
  // NOTE: The spec appears to only somewhat match reality.
  bool IsQuirkyContainer() const;

  bool IsHorizontalWritingMode() const {
    return box_->IsHorizontalWritingMode();
  }
  bool IsHorizontalTypographicMode() const {
    return box_->IsHorizontalTypographicMode();
  }

  // Whether the static position of a box that it is stands for nothing, as the
  // box is in the top layer.
  bool IsInTopLayer() const { return box_->IsInTopLayer(); }

  bool MayContainAnchor() const { return box_->MayContainAnchor(); }

  // Return true if this node is monolithic for block fragmentation.
  bool IsMonolithic() const {
    // Lines are always monolithic. We cannot block-fragment inside them.
    if (IsInline())
      return true;
    return box_->IsMonolithic();
  }

  bool IsScrollContainer() const {
    return IsBlock() && box_->IsScrollContainer();
  }

  bool CreatesNewFormattingContext() const {
    return IsBlock() && box_->CreatesNewFormattingContext();
  }

  // Returns the next sibling.
  LayoutInputNode NextSibling() const;

  Document& GetDocument() const { return box_->GetDocument(); }

  Node* GetDOMNode() const { return box_->GetNode(); }

  PhysicalSize InitialContainingBlockSize() const;

  // Returns the LayoutObject which is associated with this node.
  LayoutBox* GetLayoutBox() const { return box_.Get(); }

  const ComputedStyle& Style() const { return box_->Style(); }
  const ComputedStyle& FirstLineStyle() const;

  bool HasTopOverflow() const { return box_->HasTopOverflow(); }
  bool HasLeftOverflow() const { return box_->HasLeftOverflow(); }

  bool ShouldApplySizeContainment() const {
    return box_->ShouldApplySizeContainment();
  }
  // Return true if we should apply at least inline-size containment
  // (i.e. "contain" is "size" or "inline-size").
  bool ShouldApplyInlineSizeContainment() const {
    return box_->ShouldApplyInlineSizeContainment();
  }
  // Return true if we should apply at least block-size containment
  // (i.e. "contain" is "size" or "block-size").
  bool ShouldApplyBlockSizeContainment() const {
    return box_->ShouldApplyBlockSizeContainment();
  }

  // Whether the box is one that @container asks for its size.
  bool CanMatchSizeContainerQueries() const;

  LogicalAxes ContainedAxes() const {
    LogicalAxes axes = kLogicalAxesNone;
    if (ShouldApplyInlineSizeContainment())
      axes |= kLogicalAxesInline;
    if (ShouldApplyBlockSizeContainment())
      axes |= kLogicalAxesBlock;
    return axes;
  }

  // CSS intrinsic sizing getters.
  // https://drafts.csswg.org/css-sizing-4/#intrinsic-size-override
  // Note that this returns kIndefiniteSize if the override was not specified.
  LayoutUnit OverrideIntrinsicContentInlineSize() const {
    return box_->OverrideIntrinsicContentInlineSize();
  }
  LayoutUnit OverrideIntrinsicContentBlockSize() const {
    return box_->OverrideIntrinsicContentBlockSize();
  }

  // Return the default intrinsic size of a form control, or kIndefiniteSize.
  LayoutUnit DefaultIntrinsicContentInlineSize() const {
    return box_->DefaultIntrinsicContentInlineSize();
  }
  LayoutUnit DefaultIntrinsicContentBlockSize(
      bool children_have_geometry) const {
    return box_->DefaultIntrinsicContentBlockSize(children_have_geometry);
  }

  // The natural size of a replaced box, or nullopt for a direction in which its
  // content has none.
  void IntrinsicSize(std::optional<LayoutUnit>* computed_inline_size,
                     std::optional<LayoutUnit>* computed_block_size) const;

  bool ChildLayoutBlockedByDisplayLock() const {
    return box_->ChildLayoutBlockedByDisplayLock();
  }

  explicit operator bool() const { return box_ != nullptr; }

  bool operator==(const LayoutInputNode& other) const {
    return box_ == other.box_ && type_ == other.type_;
  }

  void Trace(cppgc::Visitor* visitor) const { visitor->Trace(box_); }

 protected:
  // What size containment and `contain-intrinsic-size` make of that.
  void GetOverrideIntrinsicSize(
      std::optional<LayoutUnit>* computed_inline_size,
      std::optional<LayoutUnit>* computed_block_size) const;

  LayoutInputNode(LayoutBox* box, LayoutInputNodeType type)
      : box_(box), type_(type) {}

  cppgc::Member<LayoutBox> box_;

  unsigned type_ : 1;  // LayoutInputNodeType
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_LAYOUT_INPUT_NODE_H_
