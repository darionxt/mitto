// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
//           (C) 2000 Dirk Mueller (mueller@kde.org)
//           (C) 2004 Allan Sandfeld Jensen (kde@carewolf.com)
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2011 Apple Inc.
//               All rights reserved.
// Copyright (C) 2009 Google Inc. All rights reserved.
// Copyright (C) 2009 Torch Mobile Inc. All rights reserved.
//               (http://www.torchmobile.com/)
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
// One item of what the lines of an inline formatting context hold after
// layout: a line, a text, a text that layout makes, such as a hyphen, or the
// box of an inline box, an atomic inline or a float. The items of a block are
// one flat list, in which a line or an inline box is followed by its
// descendants. The lines of ruby annotations are the last descendants of their
// base's line. Blink's also has the ink overflow, the scale of text-fit, where
// text-emphasis marks are painted and the hit tests, which come with what needs
// them.
//
// Upstream: third_party/blink/renderer/core/layout/inline/fragment_item.h
// Upstream: third_party/blink/renderer/core/layout/inline/fragment_item.cc
// Upstream: third_party/blink/renderer/core/layout/layout_object.cc

#ifndef MITTO_LAYOUT_INLINE_FRAGMENT_ITEM_H_
#define MITTO_LAYOUT_INLINE_FRAGMENT_ITEM_H_

#include <stdint.h>

#include <optional>
#include <ostream>
#include <string>
#include <string_view>
#include <utility>

#include "base/check_op.h"
#include "mitto/fonts/shape_result.h"
#include "mitto/geometry/affine_transform.h"
#include "mitto/geometry/layout_unit.h"
#include "mitto/geometry/physical_offset.h"
#include "mitto/geometry/physical_size.h"
#include "mitto/layout/geometry/physical_rect.h"
#include "mitto/layout/inline/inline_item.h"
#include "mitto/layout/inline/physical_line_box_fragment.h"
#include "mitto/layout/inline/text_offset_range.h"
#include "mitto/layout/style_variant.h"
#include "mitto/style/computed_style_constants.h"
#include "mitto/text/text_direction.h"
#include "ui/gfx/geometry/point_f.h"
#include "ui/gfx/geometry/quad_f.h"
#include "ui/gfx/geometry/rect_f.h"
#include "v8/include/cppgc/garbage-collected.h"
#include "v8/include/cppgc/macros.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

class ComputedStyle;
class FragmentItems;
class InlineBreakToken;
class LayoutObject;
class Node;
class PhysicalBoxFragment;
class StyleFont;
struct LogicalLineItem;

// Where SvgTextLayoutAlgorithm puts a text of a <text>, in the size of the
// screen.
struct SvgFragmentData final : public cppgc::GarbageCollected<SvgFragmentData> {
  SvgFragmentData();

  void Trace(cppgc::Visitor* visitor) const {}

  // Before `angle` turns it, and as wide as `length_adjust_scale` makes it.
  gfx::RectF rect;
  float length_adjust_scale = 1;
  // In degrees.
  float angle = 0;
  // In a <textPath>, how far `angle` moves it across the line from its path.
  float baseline_shift = 0;
  bool in_text_path = false;
};

class FragmentItem final {
  CPPGC_DISALLOW_NEW();

 public:
  enum ItemType {
    kInvalid = 0,
    kText,
    kGeneratedText,
    kLine,
    kBox,
    kMaxValue = kBox
  };

  using LineBoxType = PhysicalLineBoxFragment::LineBoxType;

  // An item of no kind, which only fills the room of a list.
  FragmentItem();
  FragmentItem(LogicalLineItem&& line_item, WritingMode writing_mode);
  // Create a box item.
  FragmentItem(const PhysicalBoxFragment& box,
               TextDirection resolved_direction);
  // Create a line item.
  explicit FragmentItem(const PhysicalLineBoxFragment& line);
  // Create the item of a ruby annotation's line, which is in `base_line` and
  // has no fragment of its own.
  FragmentItem(const PhysicalSize& size,
               const PhysicalLineBoxFragment& base_line);

  FragmentItem(const FragmentItem&);
  FragmentItem(FragmentItem&&);
  FragmentItem& operator=(const FragmentItem&);
  FragmentItem& operator=(FragmentItem&&);
  ~FragmentItem();

  ItemType Type() const { return static_cast<ItemType>(type_); }

  bool IsText() const { return Type() == kText || Type() == kGeneratedText; }
  bool IsContainer() const { return Type() == kBox || Type() == kLine; }
  bool IsInlineBox() const;
  bool IsAtomicInline() const;
  bool IsBlockInInline() const;
  bool IsFloating() const;
  bool IsEmptyLineBox() const;
  bool IsHiddenDueToLayout() const { return is_hidden_due_to_layout_; }

  // True if this is a text in a <text>.
  bool IsSvgText() const { return svg_data_ != nullptr; }
  // `unscaled_rect` holds the data's rect in the units of the <text>.
  void SetSvgFragmentData(const SvgFragmentData* data,
                          const PhysicalRect& unscaled_rect,
                          bool is_hidden);
  void SetSvgLineLocalRect(const PhysicalRect& unscaled_rect);
  const SvgFragmentData* GetSvgFragmentData() const { return svg_data_.Get(); }

  // True if this is an outside list marker.
  bool IsListMarker() const;
  // True if this is the ellipsis of a line that overflows.
  bool IsEllipsis() const { return mitto::IsEllipsis(GetStyleVariant()); }

  // For content that repeats: gives the item the copy of its box's fragment.
  void ReplaceBoxFragment(const PhysicalBoxFragment& new_fragment) const;

  // The block of a block-in-inline.
  LayoutObject& BlockInInline() const;

  // A sequence number of fragments generated from a |LayoutObject|.
  // For line boxes, please see |kInitialLineFragmentId|.
  uint32_t FragmentId() const {
    DCHECK(Type() != kLine || fragment_id_ >= kInitialLineFragmentId);
    return fragment_id_;
  }
  void SetFragmentId(uint32_t id) const {
    DCHECK(Type() != kLine || id >= kInitialLineFragmentId);
    fragment_id_ = id;
  }
  // The initial fragment id for line boxes, whose ids are apart from those of
  // the block's own fragments, as both are of the block.
  static constexpr uint32_t kInitialLineFragmentId = 0x80000000;

  // Return true if this is the first fragment generated from a node.
  bool IsFirstForNode() const { return !FragmentId(); }

  // Return true if this is the last fragment generated from a node.
  bool IsLastForNode() const {
    // Lines do not support this function.
    DCHECK_NE(Type(), kLine);
    return is_last_for_node_;
  }
  void SetIsLastForNode(bool is_last) const { is_last_for_node_ = is_last; }

  StyleVariant GetStyleVariant() const {
    return static_cast<StyleVariant>(style_variant_);
  }
  bool UsesFirstLineStyle() const {
    return mitto::UsesFirstLineStyle(GetStyleVariant());
  }
  // Returns the style for this fragment.
  //
  // For a line box, this returns the style of the containing block. This
  // mostly represents the style for the line box, except 1) |style.Direction()|
  // maybe incorrect, use |BaseDirection()| instead, and 2) margin/border/
  // padding, background etc. do not apply to the line box.
  const ComputedStyle& Style() const;

  const LayoutObject* GetLayoutObject() const { return layout_object_.Get(); }
  LayoutObject* GetMutableLayoutObject() const {
    return const_cast<LayoutObject*>(layout_object_.Get());
  }
  bool IsLayoutObjectDestroyedOrMoved() const { return !layout_object_; }
  Node* GetNode() const;

  // The difference of the index of the next item of the same object, or 0 if
  // this is its last one.
  uint32_t DeltaToNextForSameLayoutObject() const {
    return delta_to_next_for_same_layout_object_;
  }
  void SetDeltaToNextForSameLayoutObject(uint32_t delta) const;

  // Return the top-left corner of the item, in the physical coordinate system
  // of the box fragment that holds the items.
  const PhysicalRect& RectInContainerFragment() const { return rect_; }
  const PhysicalOffset& OffsetInContainerFragment() const {
    return rect_.offset;
  }
  const PhysicalSize& Size() const { return rect_.size; }
  PhysicalRect LocalRect() const { return {PhysicalOffset(), Size()}; }
  void SetOffset(const PhysicalOffset& offset) { rect_.offset = offset; }

  // The functions down to ScaledFont() are for SVG text, or take any item as it
  // is. In the units of the <text>, what holds the text with the ink of its
  // glyphs, or without it where LacksInkBounds().
  gfx::RectF ObjectBoundingBox() const;
  // Whether a glyph is of a font that does not tell where its ink is.
  bool LacksInkBounds() const;
  // Where the ink of a text's glyphs is along the line, from its baseline, or
  // nullopt where one is of a font that does not tell it.
  std::optional<gfx::RectF> ComputeInkBounds() const;
  // In the same units, the place of the text without the ink.
  gfx::QuadF SvgUnscaledQuad() const;
  // Maps a point of the container to one before the text is turned.
  PhysicalOffset MapPointInContainer(const PhysicalOffset& point) const;
  // Whether a glyph of SVG is turned in its box.
  bool HasSvgTransformForBoundingBox() const {
    return svg_data_ && svg_data_->angle != 0;
  }
  // An offset along the line in what the ShapeResult counts in.
  float ScaleInlineOffset(LayoutUnit inline_offset) const;
  // Whether `position`, in the units of the <text>, is in the text.
  bool InclusiveContains(const gfx::PointF& position) const;
  // The transform of the glyphs, and that of the box, which `lengthAdjust` has
  // made as wide as it is already.
  AffineTransform BuildSvgTransformForPaint() const;
  AffineTransform BuildSvgTransformForBoundingBox() const;
  // How much larger than its style's the font of the text is, and the font.
  float SvgScalingFactor() const;
  const StyleFont& ScaledFont() const;

  // Count of following items that are descendants of this item in the box
  // tree, including this item. 1 means this is a box (box or line box) without
  // children. 0 if this item type cannot have children.
  uint32_t DescendantsCount() const {
    if (IsContainer()) {
      return descendants_count_;
    }
    return 0;
  }
  bool HasChildren() const { return DescendantsCount() > 1; }
  void SetDescendantsCount(uint32_t count) {
    DCHECK(IsContainer());
    descendants_count_ = count;
  }

  // Returns |PhysicalBoxFragment| if one is associated with this item.
  const PhysicalBoxFragment* BoxFragment() const;

  // The fragment of a line, or null for that of a ruby annotation.
  const PhysicalLineBoxFragment* LineBoxFragment() const;

  // Returns |InlineBreakToken| associated with this line, for line items, or
  // null for that of a ruby annotation. Calling this function for other types
  // is not allowed.
  const InlineBreakToken* GetInlineBreakToken() const;

  LineBoxType GetLineBoxType() const {
    DCHECK_EQ(Type(), kLine);
    return static_cast<LineBoxType>(sub_type_);
  }
  bool IsRubyAnnotationLine() const {
    return Type() == kLine && GetLineBoxType() == LineBoxType::kRubyLineBox;
  }

  bool IsHorizontal() const {
    return IsHorizontalWritingMode(GetWritingMode());
  }
  WritingMode GetWritingMode() const;

  // Functions for |TextItem| and |GeneratedTextItem|.
  TextItemType TextType() const {
    DCHECK(IsText());
    return static_cast<TextItemType>(sub_type_);
  }

  // True if this is a forced line break.
  bool IsLineBreak() const {
    return TextType() == TextItemType::kForcedLineBreak;
  }

  // True if this is not for painting; i.e., a forced line break, a tabulation,
  // or a soft-wrap opportunity.
  bool IsFlowControl() const {
    return IsLineBreak() || TextType() == TextItemType::kFlowControl;
  }

  // A text that layout makes, which is in no text node.
  bool IsLayoutGeneratedText() const { return Type() == kGeneratedText; }

  // Returns true if the text is generated (from, e.g., list marker,
  // pseudo-element, ...) instead of from a DOM text node.
  //  * CSS content         kText
  //  * ellipsis            kGeneratedText
  //  * first-letter-part   kText
  //  * list marker         kGeneratedText
  //  * soft hyphen         kGeneratedText
  bool IsStyleGeneratedText() const;
  bool IsGeneratedText() const;

  // True if this item is a formatting context root, such as an inline-block.
  bool IsFormattingContextRoot() const;

  const fonts::ShapeResult* TextShapeResult() const;
  TextOffsetRange TextOffset() const;
  uint32_t StartOffset() const { return TextOffset().start; }
  uint32_t EndOffset() const { return TextOffset().end; }
  uint32_t TextLength() const { return TextOffset().Length(); }

  // Returns the text of this item: of its part of the block's text if it is a
  // text, its own if layout makes it.
  std::u16string_view Text(const FragmentItems& items) const;
  std::u16string_view GeneratedText() const {
    DCHECK_EQ(Type(), kGeneratedText);
    return generated_text_;
  }

  // Compute the inline position from text offset, in logical coordinate
  // relative to this fragment.
  LayoutUnit CaretInlinePositionForOffset(std::u16string_view text,
                                          unsigned offset) const;
  // Compute line-relative coordinates for given offsets, this is not
  // flow-relative:
  // https://drafts.csswg.org/css-writing-modes-3/#line-directions
  std::pair<LayoutUnit, LayoutUnit> LineLeftAndRightForOffsets(
      std::u16string_view text,
      unsigned start_offset,
      unsigned end_offset) const;

  // The layout box of text in (start, end) range in local coordinate.
  // Start and end offsets must be between StartOffset() and EndOffset().
  PhysicalRect LocalRect(std::u16string_view text,
                         unsigned start_offset,
                         unsigned end_offset) const;

  // The base direction of line. Also known as the paragraph direction. This
  // may be different from the direction of the container box when first-line
  // style is used, or when 'unicode-bidi: plaintext' is used.
  // Note: This is valid only for |LineItem|.
  TextDirection BaseDirection() const;

  // The resolved direction of the text or the atomic inline. Valid only for
  // those.
  TextDirection ResolvedDirection() const;

  // Whether a change of the box tree made this item out of date.
  bool IsDirty() const { return is_dirty_; }
  void SetDirty() const { is_dirty_ = true; }

  void Trace(cppgc::Visitor* visitor) const;

 private:
  // Create a text item.
  FragmentItem(const InlineItem& inline_item,
               fonts::SharedShapeResult shape_result,
               const TextOffsetRange& text_offset,
               const PhysicalSize& size,
               bool is_hidden_due_to_layout);
  // Create a text item that layout makes.
  FragmentItem(const LayoutObject& layout_object,
               TextItemType text_type,
               StyleVariant style_variant,
               TextDirection direction,
               fonts::SharedShapeResult shape_result,
               std::u16string text_content,
               const PhysicalSize& size,
               bool is_hidden_due_to_layout);

  AffineTransform BuildSvgTransformForLengthAdjust() const;
  AffineTransform BuildSvgTransformForTextPath(
      const AffineTransform& length_adjust) const;
  // How long the text is that has no glyphs.
  LayoutUnit FlowControlInlineSize() const;

  // A text's and a generated text's: the shaped part, the part of the block's
  // text, and the text that layout makes.
  fonts::SharedShapeResult shape_result_;
  TextOffsetRange text_offset_;
  std::u16string generated_text_;
  // Null for any but the text of a <text>.
  cppgc::Member<const SvgFragmentData> svg_data_;

  // A line's or a box's: its fragment, and how many items it and its
  // descendants are.
  cppgc::Member<const PhysicalFragment> fragment_;
  uint32_t descendants_count_ = 0;

  PhysicalRect rect_;

  cppgc::Member<const LayoutObject> layout_object_;

  // Item index delta to the next item for the same |LayoutObject|.
  mutable uint32_t delta_to_next_for_same_layout_object_ = 0;

  // Note: We should not add |bidi_level_| because it is used only for layout.
  mutable uint32_t fragment_id_ = 0;

  unsigned type_ : 3 = kInvalid;    // ItemType
  unsigned sub_type_ : 3 = 0;       // TextItemType or LineBoxType
  unsigned style_variant_ : 2 = 0;  // StyleVariant
  unsigned is_hidden_due_to_layout_ : 1 = 0;
  unsigned text_direction_ : 1 = 0;  // TextDirection.
  mutable unsigned is_dirty_ : 1 = 0;
  mutable unsigned is_last_for_node_ : 1 = 1;
};

std::ostream& operator<<(std::ostream&, const FragmentItem&);
std::ostream& operator<<(std::ostream&, const FragmentItem*);

}  // namespace mitto

#endif  // MITTO_LAYOUT_INLINE_FRAGMENT_ITEM_H_
