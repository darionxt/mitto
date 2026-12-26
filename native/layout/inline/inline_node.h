// Copyright 2016 The Chromium Authors
// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The inline content of a block as the layout algorithms take it: one child,
// which is laid out line by line.
//
// Upstream: third_party/blink/renderer/core/layout/inline/inline_node.h
// Upstream: third_party/blink/renderer/core/layout/inline/inline_node.cc
// Upstream: third_party/blink/renderer/core/layout/inline/inline_layout_algorithm.cc
// Upstream: third_party/blink/renderer/core/layout/inline/inline_item_segment.cc

#ifndef MITTO_LAYOUT_INLINE_INLINE_NODE_H_
#define MITTO_LAYOUT_INLINE_INLINE_NODE_H_

#include "mitto/layout/casting.h"
#include "mitto/layout/layout_block_flow.h"
#include "mitto/layout/layout_input_node.h"
#include "mitto/layout/min_max_sizes.h"
#include "mitto/style/computed_style_constants.h"

namespace mitto {

class ColumnSpannerPath;
namespace fonts {
class Font;
}  // namespace fonts

class BreakToken;
class ConstraintSpace;
class InlineChildLayoutContext;
class InlineItemsBuilder;
class LayoutResult;
class OffsetMapping;
struct InlineItemsData;
struct InlineNodeData;
struct SvgInlineNodeData;

// Represents an anonymous block box to be laid out, that contains consecutive
// inline nodes and their descendants.
class InlineNode : public LayoutInputNode {
 public:
  explicit InlineNode(LayoutBlockFlow* block);
  // Implicit, as a null pointer stands for no node.
  InlineNode(std::nullptr_t) : LayoutInputNode(nullptr) {}

  LayoutBlockFlow* GetLayoutBlockFlow() const {
    return To<LayoutBlockFlow>(box_.Get());
  }

  // Lays out one line. The break token of its fragment is where the next line
  // starts, and null after the last one.
  const LayoutResult* Layout(const ConstraintSpace& space,
                             const BreakToken* break_token,
                             const ColumnSpannerPath* column_spanner_path,
                             InlineChildLayoutContext* context) const;

  // Computes the value of min-content and max-content for this anonymous block
  // box. min-content is the inline size when lines wrap at every break
  // opportunity, and max-content is when lines do not wrap at all.
  MinMaxSizesResult ComputeMinMaxSizes(WritingMode container_writing_mode,
                                       const ConstraintSpace& space,
                                       const MinMaxSizesInput& input) const;

  // There's a special intrinsic size measure quirk for images that are direct
  // children of table cells that have auto inline-size: When measuring
  // intrinsic min/max inline sizes, we pretend that it's not possible to break
  // between images, or between text and images. Note that this only applies
  // when measuring. During actual layout, on the other hand, standard breaking
  // rules are to be followed.
  // See https://quirks.spec.whatwg.org/#the-table-cell-width-calculation-quirk
  bool IsStickyImagesQuirkForContentSize() const;

  // Returns the text content to use for content sizing. This is normally the
  // same as |items_data.text_content|, except when sticky images quirk is
  // needed.
  static std::u16string TextContentForStickyImagesQuirk(
      const InlineItemsData& items_data);

  bool HasFloats() const;
  bool HasRuby() const;
  bool HasTextEmphasis() const;

  // Whether there is nothing in it but floats, positioned boxes and spaces that
  // collapse, so that its children are laid out as the block's own.
  bool IsBlockLevel() const;

  // True if this node can't use the bisection in `ParagraphLineBreaker`, that
  // can be determined by `CollectInlines`. `LineBreaker` checks conditions
  // that can change without `CollectInlines`.
  bool IsBisectLineBreakDisabled() const;
  // True if this node can't use the `ScoreLineBreaker`, that can be
  // determined by `CollectInlines`. Conditions that can change without
  // `CollectInlines` are in `LineBreaker::ShouldDisableScoreLineBreak()`.
  bool IsScoreLineBreakDisabled() const;

  // Whether the lines are laid out otherwise than Chrome's are, as the Runtime
  // has not got all of it yet: ::first-line, text-box-trim, text-fit, and what
  // InlineNodeData::has_stand_in_items has. Then the sizes of the lines, and
  // of the boxes around them, may not be Chrome's.
  bool HasStandInLayout() const;

  const fonts::Font& FontForTab() const;

  // The text and the items of the block, whose glyphs are in them. They are
  // made from the box tree where they are out of date.
  const InlineNodeData& EnsureData() const;

  // The items of the first line, or of the others.
  const InlineItemsData& ItemsData(bool is_first_line) const;
  // Whether the first line has items of its own, as `::first-line` gives it
  // another font.
  bool UseFirstLineStyleItemsData() const;

  // Where the attributes of a <text> and of what is in it put its characters.
  // Only for the block of a <text>.
  const SvgInlineNodeData& SvgNodeData() const;

  // The direction of the block's text, for the bidi algorithm.
  TextDirection BaseDirection() const;
  // True if the text has characters that need bidi reordering.
  bool IsBidiEnabled() const;

  bool CanContainFirstFormattedLine() const {
    return GetLayoutBlockFlow()->CanContainFirstFormattedLine();
  }

  // Prepares the text and the items for layout. Layout(), and what asks for
  // the text's positions, must have called it before.
  void PrepareLayoutIfNeeded() const;

  // The offset mapping of a block that is laid out, or null if it needs
  // layout or its children are not inline. A block of floats has one, as
  // Blink's has.
  static const OffsetMapping* GetOffsetMapping(
      LayoutBlockFlow* layout_block_flow);

 private:
  // Scans the children, and gives their text as one, as the directions and the
  // glyphs of a part depend on what is around it.
  InlineNodeData* CollectInlines() const;
  // The same into `data` alone, with `builder` for its items.
  void CollectInlines(InlineItemsBuilder& builder, InlineNodeData& data) const;
  // Splits the items where the direction of the text changes.
  void SegmentBidiRuns(InlineNodeData& data) const;
  // Cuts the script runs of vertical text in `text-orientation: mixed` where
  // its characters stop standing upright or start again.
  void SegmentFontOrientation(InlineNodeData& data) const;
  // Shapes the text of the items, and adds the space of `text-autospace`. The
  // texts of `text-combine-upright` may take `override_font` instead of their
  // own.
  void ShapeText(InlineNodeData& data,
                 const fonts::Font* override_font = nullptr) const;
  // Chooses the font of the texts of `text-combine-upright`, or the scale that
  // makes them fit an em, once they are shaped.
  void AdjustFontForTextCombineUprightAll(InlineNodeData& data) const;
};

template <>
struct DowncastTraits<InlineNode> {
  static bool AllowFrom(const LayoutInputNode& node) { return node.IsInline(); }
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_INLINE_INLINE_NODE_H_
