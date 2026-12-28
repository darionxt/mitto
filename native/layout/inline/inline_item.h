// Copyright 2017 The Chromium Authors
// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// A piece of a block's inline content: a stretch of its text with one style and
// one direction, the start or the end of an inline box, or a box among the
// text. The items of a block are in the order of its box tree.
//
// Upstream: third_party/blink/renderer/core/layout/inline/inline_item.h
// Upstream: third_party/blink/renderer/core/layout/inline/inline_item.cc
// Upstream: third_party/blink/renderer/core/layout/inline/text_item_type.h

#ifndef MITTO_LAYOUT_INLINE_INLINE_ITEM_H_
#define MITTO_LAYOUT_INLINE_INLINE_ITEM_H_

#include <stdint.h>

#include <string_view>
#include <utility>

#include "base/check.h"
#include "base/check_op.h"
#include "mitto/dom/heap_vector.h"
#include "mitto/fonts/shape_result.h"
#include "mitto/layout/layout_object.h"
#include "mitto/layout/style_variant.h"
#include "mitto/text/text_direction.h"
#include "third_party/icu/source/common/unicode/ubidi.h"
#include "v8/include/cppgc/garbage-collected.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

class InlineItem;
class StyleFont;

using InlineItems = HeapVector<InlineItem>;

enum class TextItemType : uint8_t {
  // Text of the box tree, whether of a text node or of a pseudo-element.
  kNormal,
  // Forced line break, either from <br> element or preserved new line
  // characters.
  kForcedLineBreak,
  // Flow controls are not to be painted. In particular, a tabulation
  // character and a soft-wrap opportunity.
  kFlowControl,
  // A symbol that a ::marker or a counter() draws in place of its characters.
  kSymbolMarker,
  // Text that layout makes, such as a hyphen. Only fragment items have it.
  kLayoutGenerated,
};

class InlineItem final : public cppgc::GarbageCollected<InlineItem> {
 public:
  enum InlineItemType : uint8_t {
    kText,
    kControl,
    kAtomicInline,
    kBlockInInline,
    kOpenTag,
    kCloseTag,
    kFloating,
    kOutOfFlowPositioned,
    kListMarker,
    kBidiControl,
    // The base of a ruby text and the text itself are between these two.
    kOpenRubyColumn,
    kCloseRubyColumn,
    // kRubyLinePlaceholder items are added to the beginning and the end of
    // ruby-base and ruby-text sub-lines. They are helpful to avoid no-item
    // lines and to add spaces around a sub-line.
    kRubyLinePlaceholder,
  };

  enum CollapseType : uint8_t {
    // No collapsible spaces.
    kNotCollapsible,
    // This item is opaque to whitespace collapsing.
    kOpaqueToCollapsing,
    // This item ends with collapsible spaces.
    kCollapsible,
    // Collapsible spaces at the end of this item were collapsed.
    kCollapsed,
  };

  InlineItem(InlineItemType type,
             uint32_t start,
             uint32_t end,
             LayoutObject* layout_object);
  InlineItem(const InlineItem&);
  InlineItem& operator=(const InlineItem&) = delete;
  ~InlineItem();

  void Trace(cppgc::Visitor* visitor) const;

  InlineItemType Type() const { return type_; }

  TextItemType TextType() const { return text_type_; }
  bool IsForcedLineBreak() const {
    return TextType() == TextItemType::kForcedLineBreak;
  }
  bool IsSymbolMarker() const {
    return TextType() == TextItemType::kSymbolMarker;
  }
  void SetTextType(TextItemType text_type) { text_type_ = text_type; }
  bool IsFloatingOrOutOfFlowPositioned() const {
    return Type() == kFloating || Type() == kOutOfFlowPositioned;
  }
  bool IsOpaqueForTextProcessing() const {
    return !Length() || IsFloatingOrOutOfFlowPositioned();
  }

  // The index in `InlineItems`. The value is valid only after `UpdateIndex()`
  // was run.
  uint32_t Index() const { return index_; }
  static void UpdateIndex(InlineItems& items);

  // The glyphs of a text, or null before it is shaped.
  const fonts::SharedShapeResult& TextShapeResult() const {
    return shape_result_;
  }
  void SetShapeResult(fonts::SharedShapeResult shape_result) {
    shape_result_ = std::move(shape_result);
  }

  // If this item is "empty" for the purpose of empty block calculation.
  // Note: for block-in-inlines, this can't be determined until this is laid
  // out. This function always return |false| for the case.
  // Blink gives the items of a first line with a style of its own the
  // first-line variant, which no style here makes yet.
  StyleVariant GetStyleVariant() const { return StyleVariant::kStandard; }
  bool IsEmptyItem() const { return is_empty_item_; }
  void SetIsEmptyItem(bool value) { is_empty_item_ = value; }

  // If this item is either a float or OOF-positioned node. If an inline
  // formatting-context *only* contains these types of nodes we consider it
  // block-level, and run the |BlockLayoutAlgorithm| instead of the
  // |InlineLayoutAlgorithm|.
  bool IsBlockLevel() const { return is_block_level_; }
  void SetIsBlockLevel(bool value) { is_block_level_ = value; }

  uint32_t StartOffset() const { return start_offset_; }
  uint32_t EndOffset() const { return end_offset_; }
  uint32_t Length() const { return end_offset_ - start_offset_; }

  bool IsValidOffset(uint32_t offset) const {
    return (offset >= start_offset_ && offset < end_offset_) ||
           (start_offset_ == end_offset_ && offset == start_offset_);
  }

  TextDirection Direction() const {
    return text::DirectionFromLevel(BidiLevel());
  }
  UBiDiLevel BidiLevel() const { return bidi_level_; }

  // Null for what no box made, such as the controls that a block's
  // `unicode-bidi` asks for.
  LayoutObject* GetLayoutObject() const { return layout_object_.Get(); }

  // Any modification to the offset will invalidate the shape result.
  void SetOffset(uint32_t start, uint32_t end) {
    DCHECK_GE(end, start);
    start_offset_ = start;
    end_offset_ = end;
    shape_result_ = nullptr;
  }
  void SetEndOffset(uint32_t end_offset) {
    SetOffset(start_offset_, end_offset);
  }

  bool ShouldCreateBoxFragment() const;

  // Whether its box is an image, as Blink's LayoutImage is.
  bool IsImage() const;
  bool IsTextCombine() const {
    return GetLayoutObject() && GetLayoutObject()->IsLayoutTextCombine();
  }

  void AssertOffset(uint32_t offset) const { DCHECK(IsValidOffset(offset)); }

  // Use the |ComputedStyle| in |LayoutObject|, because not all style changes
  // re-run |CollectInlines()|.
  const ComputedStyle& Style() const {
    DCHECK(layout_object_);
    return layout_object_->Style();
  }
  // The font of the style, or for a text in SVG the one of its size on the
  // screen, which the lines measure it by.
  const StyleFont& FontWithSvgScaling() const;

  // Get or set the whitespace collapse type at the end of this item.
  CollapseType EndCollapseType() const { return end_collapse_type_; }
  void SetEndCollapseType(CollapseType type, bool is_newline = false) {
    // |kText| can set any types.
    DCHECK(Type() == kText ||
           // |kControl| and |kBlockInInline| are always |kCollapsible|.
           ((Type() == kControl || Type() == kBlockInInline) &&
            type == kCollapsible) ||
           // Other types are |kOpaqueToCollapsing|.
           type == kOpaqueToCollapsing);
    end_collapse_type_ = type;
    is_end_collapsible_newline_ = is_newline;
  }
  bool IsCollapsibleSpaceOnly() const {
    return Type() == kText && end_collapse_type_ == kCollapsible &&
           Length() == 1;
  }
  // Whether the end collapsible space run contains a newline.
  // Valid only when kCollapsible or kCollapsed.
  bool IsEndCollapsibleNewline() const { return is_end_collapsible_newline_; }

  // True if this item was generated (not in DOM).
  // InlineItemsBuilder may generate break opportunitites to express the
  // context that are lost during the whitespace collapsing. This item is used
  // during the line breaking and layout, but is not supposed to generate
  // fragments.
  bool IsGeneratedForLineBreak() const { return is_generated_for_line_break_; }
  void SetIsGeneratedForLineBreak() { is_generated_for_line_break_ = true; }

  // Splits the item at `index` into two at the `offset` into the text, so that
  // they can read in different directions.
  static void Split(InlineItems& items, size_t index, uint32_t offset);

  // Sets the level of the items from `index` on up to `end_offset`, which may
  // be in the middle of one, and gives the index of the item after them.
  // `num_out_of_flow` is how many floats and positioned boxes are among them.
  static size_t SetBidiLevel(InlineItems& items,
                             size_t index,
                             uint32_t end_offset,
                             UBiDiLevel level,
                             size_t num_out_of_flow = 0);

#if DCHECK_IS_ON()
  void CheckTextType(std::u16string_view text_content) const;
#endif

 private:
  void ComputeBoxProperties();

  void SetBidiLevel(UBiDiLevel level) {
    // The glyphs depend on the direction.
    if (text::DirectionFromLevel(level) != Direction()) {
      shape_result_ = nullptr;
    }
    bidi_level_ = level;
  }

  uint32_t start_offset_;
  uint32_t end_offset_;
  fonts::SharedShapeResult shape_result_;
  const cppgc::Member<LayoutObject> layout_object_;
  uint32_t index_ = 0;

  const InlineItemType type_;
  TextItemType text_type_ = TextItemType::kNormal;
  CollapseType end_collapse_type_ = kNotCollapsible;
  UBiDiLevel bidi_level_ = UBIDI_LTR;
  bool is_empty_item_ = false;
  bool is_block_level_ = false;
  bool is_end_collapsible_newline_ = false;
  bool is_generated_for_line_break_ = false;
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_INLINE_INLINE_ITEM_H_
