// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// A box as the layout algorithms take it. Layout() gives the result of laying
// it out in a constraint space, from the box's cache where that still holds,
// and leaves it on the box.
//
// Upstream: third_party/blink/renderer/core/layout/block_node.h
// Upstream: third_party/blink/renderer/core/layout/block_node.cc

#ifndef MITTO_LAYOUT_BLOCK_NODE_H_
#define MITTO_LAYOUT_BLOCK_NODE_H_

#include <optional>

#include "mitto/geometry/physical_size.h"
#include "mitto/layout/casting.h"
#include "mitto/layout/layout_input_node.h"
#include "mitto/layout/min_max_sizes.h"
#include "mitto/style/computed_style_constants.h"

namespace mitto {

class BlockBreakToken;
class ColumnSpannerPath;
class ConstraintSpace;
class EarlyBreak;
class InlineNode;
class LayoutResult;
class PhysicalBoxFragment;
class PhysicalFragment;
enum class BaselineAlgorithmType;
enum class SizeType;

// Represents a node to be laid out.
class BlockNode : public LayoutInputNode {
  friend LayoutInputNode;

 public:
  // No node, which fills the room of a vector.
  BlockNode() : LayoutInputNode(nullptr) {}
  explicit BlockNode(LayoutBox* box) : LayoutInputNode(box, kBlock) {}

  // Implicit, as a null pointer stands for no node.
  BlockNode(std::nullptr_t) : LayoutInputNode(nullptr) {}

  const LayoutResult* Layout(
      const ConstraintSpace& constraint_space,
      const BlockBreakToken* break_token = nullptr,
      const EarlyBreak* early_break = nullptr,
      const ColumnSpannerPath* column_spanner_path = nullptr) const;

  // This method is just for use within the |SimplifiedLayoutAlgorithm|.
  //
  // If layout is dirty, it will perform layout using the previous constraint
  // space used to generate the |LayoutResult|.
  // Otherwise it will simply return the previous layout result generated.
  const LayoutResult* SimplifiedLayout(
      const PhysicalFragment& previous_fragment) const;

  // Lay out a repeatable node (table headers and footers) for each fragment
  // that it is repeated in. The first one is laid out as any node, without
  // block fragmentation, and the others are copies of it.
  //
  // The constraint space says with ShouldRepeat() whether another one follows.
  // Until the last one is there the copies are shallow.
  const LayoutResult* LayoutRepeatableRoot(
      const ConstraintSpace& constraint_space,
      const BlockBreakToken* break_token) const;

  BlockNode NextBlockSibling() const;
  LayoutInputNode NextSibling() const { return NextBlockSibling(); }

  // Computes the value of min-content and max-content for this node's border
  // box.
  // If the underlying layout algorithm's ComputeMinMaxSizes returns
  // no value, this function will synthesize these sizes using Layout with
  // special constraint spaces -- infinite available size for max content, zero
  // available size for min content, and percentage resolution size zero for
  // both.
  // An optional constraint space may be supplied, which will be used to resolve
  // percentage padding on this node, to set up the right min/max size
  // contribution. This is typically desirable for the subtree root of the
  // min/max calculation (e.g. the node that will undergo shrink-to-fit). It is
  // also used to provide provide a sensible available inline size when
  // calculating min/max for orthogonal flows. This constraint space will not be
  // passed on to children. If no constraint space is specified, a zero-sized
  // one will be used.
  // The constraint space is also used to perform layout when this block's
  // writing mode is orthogonal to its parent's, in which case the constraint
  // space is not optional.
  MinMaxSizesResult ComputeMinMaxSizes(WritingMode container_writing_mode,
                                       const SizeType,
                                       const ConstraintSpace&,
                                       const MinMaxSizesInput& input) const;

  LayoutInputNode FirstChild() const;

  // The two children of a fieldset. Without a rendered legend, or for any other
  // node, there is none.
  BlockNode GetRenderedLegend() const;
  BlockNode GetFieldsetContent() const;

  // Returns true if this node should pass its percentage resolution block-size
  // to its children. Typically only quirks-mode, auto block-size, block nodes.
  bool UseParentPercentageResolutionBlockSizeForChildren() const;

  // The ratio of a replaced box, by its style or its content, or an empty size
  // for none.
  LogicalSize GetReplacedAspectRatio() const;

  // Return true if this block node establishes an inline formatting context.
  // This will only be the case if there is actual inline content. Empty nodes
  // or nodes consisting purely of block-level, floats, and/or out-of-flow
  // positioned children will return false.
  bool IsInlineFormattingContextRoot(
      InlineNode* first_child_out = nullptr) const;

  bool IsInlineLevel() const;

  bool IsFrameSet() const { return box_->IsFrameSet(); }
  bool IsInFrameSet() const { return box_->Parent()->IsFrameSet(); }

  bool IsMulticolContainer() const { return box_->IsMulticolContainer(); }

  bool HasNonVisibleOverflow() const { return box_->HasNonVisibleOverflow(); }

  // Return true if overflow in the block direction is clipped. With
  // overflow-[xy]:clip, it is possible with visible overflow along one axis at
  // the same time as we clip it along the other axis.
  bool HasNonVisibleBlockOverflow() const;

  OverflowClipAxes GetOverflowClipAxes() const {
    return box_->GetOverflowClipAxes();
  }

  // Returns true if this node should fill the viewport.
  // This occurs when we are in quirks-mode and we are *not* OOF-positioned,
  // floating, or inline-level.
  //
  // https://quirks.spec.whatwg.org/#the-body-element-fills-the-html-element-quirk
  bool IsQuirkyAndFillsViewport() const;

  // Layout an atomic inline; e.g., inline block.
  const LayoutResult* LayoutAtomicInline(
      const ConstraintSpace& parent_constraint_space,
      const ComputedStyle& parent_style,
      bool use_first_line_style,
      BaselineAlgorithmType baseline_algorithm_type);

  bool ShouldApplyLayoutContainment() const {
    return box_->ShouldApplyLayoutContainment();
  }

  bool ShouldApplyPaintContainment() const {
    return box_->ShouldApplyPaintContainment();
  }

  // Whether it has the height of a line even with nothing in it.
  bool HasLineIfEmpty() const { return box_->HasLineIfEmpty(); }
  LayoutUnit EmptyLineBlockSize(
      const BlockBreakToken* incoming_break_token) const;

  bool operator==(const BlockNode& other) const { return box_ == other.box_; }
  bool operator==(const LayoutInputNode& other) const {
    return other.Type() == kBlock && GetLayoutBox() == other.GetLayoutBox();
  }

 private:
  // Keeps the result on the box, unless side effects are disabled.
  void FinishLayout(const ConstraintSpace&,
                    const BlockBreakToken*,
                    const LayoutResult*) const;

  // Update the layout results vector in LayoutBox with the new result.
  void StoreResultInLayoutBox(const LayoutResult*,
                              const BlockBreakToken*,
                              bool clear_trailing_results = false) const;

  // Sets the margins of the box on a fragment of it, and on a box in a grid
  // what the percentages of its margins and padding are of.
  void UpdateMarginPaddingInfoIfNeeded(const ConstraintSpace&,
                                       const PhysicalFragment& fragment) const;
};

template <>
struct DowncastTraits<BlockNode> {
  static bool AllowFrom(const LayoutInputNode& node) { return node.IsBlock(); }
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_BLOCK_NODE_H_
