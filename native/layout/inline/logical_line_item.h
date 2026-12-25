// Copyright 2018 The Chromium Authors
// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The parts of one line in logical order, before they become fragment items:
// text runs, inline boxes, atomic inlines, floats and out-of-flow boxes.
//
// Upstream: third_party/blink/renderer/core/layout/inline/logical_line_item.h
// Upstream: third_party/blink/renderer/core/layout/inline/logical_line_item.cc

#ifndef MITTO_LAYOUT_INLINE_LOGICAL_LINE_ITEM_H_
#define MITTO_LAYOUT_INLINE_LOGICAL_LINE_ITEM_H_

#include <cstdint>
#include <iosfwd>
#include <string>
#include <utility>

#include "mitto/dom/heap_value_vector.h"
#include "mitto/fonts/font_height.h"
#include "mitto/fonts/shape_result.h"
#include "mitto/layout/geometry/bfc_offset.h"
#include "mitto/layout/geometry/logical_rect.h"
#include "mitto/layout/inline/inline_item.h"
#include "mitto/layout/inline/inline_item_result.h"
#include "mitto/layout/inline/inline_item_text_index.h"
#include "mitto/layout/inline/text_offset_range.h"
#include "mitto/layout/layout_result.h"
#include "mitto/layout/style_variant.h"
#include "mitto/style/writing_direction_mode.h"
#include "mitto/text/text_direction.h"
#include "third_party/icu/source/common/unicode/ubidi.h"
#include "v8/include/cppgc/garbage-collected.h"
#include "v8/include/cppgc/macros.h"
#include "v8/include/cppgc/member.h"

namespace mitto {

class ComputedStyle;
class LayoutObject;
class Node;

// This class represents an item in a line, after line break, but still mutable
// and in the logical coordinate system.
struct LogicalLineItem {
  CPPGC_DISALLOW_NEW();

 public:
  LogicalLineItem();
  // Empty placeholders that hold a block offset and size, e.g. for an inline
  // box.
  LogicalLineItem(LayoutUnit block_offset, LayoutUnit block_size);
  // Empty placeholders that hold a bidi level for its own, e.g. for bidi
  // controls.
  explicit LogicalLineItem(UBiDiLevel bidi_level);
  // Crete from a fragment.
  LogicalLineItem(const LayoutResult* layout_result,
                  const LogicalRect& rect,
                  uint32_t children_count,
                  UBiDiLevel bidi_level);
  // Crete from a fragment that has only the offset, and of `inline_size`.
  LogicalLineItem(const LayoutResult* layout_result,
                  LogicalOffset offset,
                  LayoutUnit inline_size,
                  uint32_t children_count,
                  UBiDiLevel bidi_level);
  // Create from a text item and its result.
  LogicalLineItem(const InlineItem& inline_item,
                  InlineItemResult& item_result,
                  const TextOffsetRange& text_offset,
                  LayoutUnit block_offset,
                  LayoutUnit inline_size,
                  LayoutUnit text_height,
                  UBiDiLevel bidi_level);
  // Create from a text item and its shaped text.
  LogicalLineItem(const InlineItem& inline_item,
                  fonts::SharedShapeResult shape_result,
                  const TextOffsetRange& text_offset,
                  LayoutUnit block_offset,
                  LayoutUnit inline_size,
                  LayoutUnit text_height,
                  UBiDiLevel bidi_level);
  // Create from text of its own, e.g. a hyphen.
  LogicalLineItem(const InlineItem& inline_item,
                  fonts::SharedShapeResult shape_result,
                  std::u16string text_content,
                  LayoutUnit block_offset,
                  LayoutUnit inline_size,
                  LayoutUnit text_height,
                  UBiDiLevel bidi_level);
  // Create from text of its own that belongs to `layout_object`.
  LogicalLineItem(const LayoutObject& layout_object,
                  StyleVariant style_variant,
                  fonts::SharedShapeResult shape_result,
                  std::u16string text_content,
                  const LogicalRect& rect,
                  UBiDiLevel bidi_level);
  // Create a part of `source_item`.
  LogicalLineItem(const LogicalLineItem& source_item,
                  fonts::SharedShapeResult shape_result,
                  const TextOffsetRange& text_offset);
  LogicalLineItem(const LogicalLineItem&);
  LogicalLineItem(LogicalLineItem&&) noexcept;
  LogicalLineItem& operator=(const LogicalLineItem&);
  LogicalLineItem& operator=(LogicalLineItem&&) noexcept;
  ~LogicalLineItem();

  static LogicalLineItem OutOfFlowPositioned(
      const InlineItem& inline_item,
      WritingDirectionMode container_writing_direction);
  static LogicalLineItem PositionedFloat(
      const InlineItem& inline_item,
      const InlineItemResult::OptionalPositionedFloat& positioned_float);
  static LogicalLineItem UnpositionedFloat(const InlineItem& inline_item,
                                           InlineItemTextIndex item_index);

  bool IsItemType(InlineItem::InlineItemType type) const {
    return inline_item && inline_item->Type() == type;
  }
  bool IsNotItemType(InlineItem::InlineItemType type) const {
    return inline_item && inline_item->Type() != type;
  }

  bool IsFloating() const {
    return layout_result && layout_result->GetPhysicalFragment().IsFloating();
  }
  bool IsAtomicInline() const {
    return layout_result &&
           layout_result->GetPhysicalFragment().IsAtomicInline();
  }
  bool IsInlineBox() const {
    return layout_result && layout_result->GetPhysicalFragment().IsInlineBox();
  }
  bool HasInFlowFragment() const {
    return IsNotItemType(InlineItem::kRubyLinePlaceholder) ||
           (layout_result &&
            !layout_result->GetPhysicalFragment().IsFloating());
  }
  bool HasInFlowOrFloatingFragment() const {
    return IsNotItemType(InlineItem::kRubyLinePlaceholder) || layout_result ||
           layout_object;
  }
  bool HasOutOfFlowFragment() const { return out_of_flow_positioned_box; }
  bool HasFragment() const {
    return HasInFlowOrFloatingFragment() || HasOutOfFlowFragment();
  }
  bool IsControl() const { return IsItemType(InlineItem::kControl); }
  // True if this item can create a FragmentItem.
  bool CanCreateFragmentItem() const { return HasInFlowOrFloatingFragment(); }
  bool HasBidiLevel() const { return bidi_level != 0xff; }
  bool IsPlaceholder() const { return !HasFragment() && !HasBidiLevel(); }
  bool IsOpaqueToBidiReordering() const;
  bool IsRubyLinePlaceholder() const {
    return IsItemType(InlineItem::kRubyLinePlaceholder);
  }

  const LogicalOffset& Offset() const { return rect.offset; }
  LayoutUnit InlineOffset() const { return rect.offset.inline_offset; }
  LayoutUnit BlockOffset() const { return rect.offset.block_offset; }
  LayoutUnit BlockEndOffset() const { return rect.BlockEndOffset(); }
  const LogicalSize& Size() const { return rect.size; }
  LogicalSize MarginSize() const { return {inline_size, Size().block_size}; }
  const PhysicalFragment* GetPhysicalFragment() const {
    if (layout_result) {
      return &layout_result->GetPhysicalFragment();
    }
    return nullptr;
  }
  const LayoutObject* GetLayoutObject() const;
  LayoutObject* GetMutableLayoutObject() const;
  const Node* GetNode() const;
  const ComputedStyle* Style() const;

  uint32_t StartOffset() const { return text_offset.start; }
  uint32_t EndOffset() const { return text_offset.end; }

  TextDirection ResolvedDirection() const {
    // Inline boxes are not leaves that they don't have directions.
    DCHECK(HasBidiLevel() || IsInlineBox());
    return HasBidiLevel() ? text::DirectionFromLevel(bidi_level)
                          : TextDirection::kLtr;
  }

  void Trace(cppgc::Visitor*) const;

  cppgc::Member<const InlineItem> inline_item;
  fonts::SharedShapeResult shape_result;
  TextOffsetRange text_offset;

  // Data to create a text fragment from.
  std::u16string text_content;

  // Data to create a box fragment from.
  cppgc::Member<const LayoutResult> layout_result;
  cppgc::Member<const LayoutObject> layout_object;
  StyleVariant style_variant = StyleVariant::kStandard;
  cppgc::Member<LayoutObject> out_of_flow_positioned_box;
  cppgc::Member<LayoutObject> unpositioned_float;

  // The offset of the unpositioned float.
  InlineItemTextIndex item_index;

  // The offset of the border box, in the line's logical coordinate system.
  LogicalRect rect;
  BfcOffset bfc_offset;
  // The inline size of the margin box.
  LayoutUnit inline_size;
  LayoutUnit margin_line_left;
  // The index of `box_data_list_`, used in `CreateBoxFragments()`.
  uint32_t box_data_index = 0;
  // For an inline box, shows the number of descendant items.
  uint32_t children_count = 0;
  // The bidi level of this item, or 0xff for a placeholder.
  UBiDiLevel bidi_level = 0xff;
  // The current text direction for out-of-flow positioned items.
  WritingDirectionMode container_writing_direction =
      WritingDirectionMode(WritingMode::kHorizontalTb, TextDirection::kLtr);

  // Whether an item that has trailing spaces only.
  bool has_only_bidi_trailing_spaces = false;
  // Whether an inline box has a non-empty start: borders, padding or margin.
  bool has_non_empty_inline_box_start = false;
  // Whether `line-clamp` hides this item.
  bool is_hidden_due_to_layout = false;

  // How far the ruby annotations over and under a text with `text-emphasis`
  // reach from it, which its marks go outside of.
  FontHeight annotation_metrics;
};

std::ostream& operator<<(std::ostream& stream, const LogicalLineItem& item);

// A vector of the items of one line, and the methods that move them.
class LogicalLineItems final
    : public cppgc::GarbageCollected<LogicalLineItems> {
 public:
  LogicalLineItems();
  LogicalLineItems(const LogicalLineItems&) = delete;
  LogicalLineItems& operator=(const LogicalLineItems&) = delete;
  ~LogicalLineItems();

  LogicalLineItem& operator[](uint32_t i) { return children_[i]; }
  const LogicalLineItem& operator[](uint32_t i) const { return children_[i]; }

  uint32_t size() const { return static_cast<uint32_t>(children_.size()); }
  void clear() { children_.clear(); }
  bool IsEmpty() const { return children_.empty(); }
  void ReserveInitialCapacity(uint32_t capacity) {
    children_.reserve(capacity);
  }
  void Shrink(uint32_t size) { children_.resize(size); }

  base::span<LogicalLineItem> AsSpan() { return children_.AsSpan(); }
  base::span<const LogicalLineItem> AsSpan() const {
    return children_.AsSpan();
  }
  auto begin() { return children_.begin(); }
  auto end() { return children_.end(); }
  auto begin() const { return children_.begin(); }
  auto end() const { return children_.end(); }

  // Returns the first/last in-flow child, or nullptr.
  LogicalLineItem* FirstInFlowChild();
  LogicalLineItem* LastInFlowChild();

  // Returns the layout result of the block in inline, if any.
  const LayoutResult* BlockInInlineLayoutResult() const;

  // Add a child. Accepts all constructor arguments for |LogicalLineItem|.
  template <class... Args>
  void AddChild(Args&&... args) {
    children_.emplace_back(std::forward<Args>(args)...);
  }
  void InsertChild(uint32_t index, LogicalLineItem&& item);
  void InsertChild(uint32_t index,
                   const LayoutResult* layout_result,
                   const LogicalRect& rect,
                   uint32_t children_count);

  void MoveInInlineDirection(LayoutUnit);
  void MoveInInlineDirection(LayoutUnit, uint32_t start, uint32_t end);
  void MoveInBlockDirection(LayoutUnit);
  void MoveInBlockDirection(LayoutUnit, uint32_t start, uint32_t end);

  // Whether the floats and out-of-flow boxes of this line were propagated to
  // the container.
  void SetPropagated() { was_propagated_ = true; }
  bool WasPropagated() const { return was_propagated_; }

  void Trace(cppgc::Visitor*) const;

 private:
  void WillInsertChild(uint32_t index);

  HeapValueVector<LogicalLineItem> children_;
  bool was_propagated_ = false;
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_INLINE_LOGICAL_LINE_ITEM_H_
