// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// What a line takes of an item: a part of its text with the glyphs of that
// part, or a box laid out, a float placed, the edges of an inline box.
//
// Upstream: third_party/blink/renderer/core/layout/inline/inline_item_result.h
// Upstream: third_party/blink/renderer/core/layout/inline/inline_item_result.cc

#ifndef MITTO_LAYOUT_INLINE_INLINE_ITEM_RESULT_H_
#define MITTO_LAYOUT_INLINE_INLINE_ITEM_RESULT_H_

#include <stdint.h>

#include "base/check.h"
#include "mitto/dom/heap_value_vector.h"
#include "mitto/fonts/shape_result.h"
#include "mitto/geometry/layout_unit.h"
#include "mitto/layout/exclusions/exclusion_space.h"
#include "mitto/layout/geometry/box_strut.h"
#include "mitto/layout/inline/hyphen_result.h"
#include "mitto/layout/inline/inline_item.h"
#include "mitto/layout/inline/inline_item_text_index.h"
#include "mitto/layout/inline/text_offset_range.h"
#include "mitto/layout/positioned_float.h"
#include "v8/include/cppgc/macros.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

class LayoutResult;
struct InlineItemResultRubyColumn;

// The result of measuring InlineItem.
//
// This is a transient context object only while building line boxes.
// Produced while determining the line break points, but these data are needed
// to create line boxes.
//
// InlineItemResult may represent a portion of InlineItem. When a text item
// spans a line break, it has two InlineItemResults: the part before the break
// on the first line, and the rest on the next.
struct InlineItemResult {
  CPPGC_DISALLOW_NEW();

  // A float that has a place, or not yet.
  class OptionalPositionedFloat {
    CPPGC_DISALLOW_NEW();

   public:
    OptionalPositionedFloat& operator=(PositionedFloat value) {
      has_value_ = true;
      value_ = value;
      return *this;
    }

    explicit operator bool() const { return has_value_; }

    PositionedFloat* operator->() {
      DCHECK(has_value_);
      return &value_;
    }
    const PositionedFloat* operator->() const {
      return const_cast<OptionalPositionedFloat*>(this)->operator->();
    }

    const PositionedFloat& operator*() const { return *operator->(); }

    void Trace(cppgc::Visitor* visitor) const { visitor->Trace(value_); }

   private:
    bool has_value_ = false;
    PositionedFloat value_;
  };

 public:
  InlineItemResult();
  InlineItemResult(const InlineItem& item,
                   uint32_t index,
                   const TextOffsetRange& text_offset,
                   bool break_anywhere_if_overflow,
                   bool should_create_line_box,
                   bool has_unpositioned_floats);
  InlineItemResult(const InlineItemResult&);
  InlineItemResult& operator=(const InlineItemResult&);
  ~InlineItemResult();

  const TextOffsetRange& TextOffset() const { return text_offset; }
  uint32_t StartOffset() const { return text_offset.start; }
  uint32_t EndOffset() const { return text_offset.end; }
  uint32_t Length() const { return text_offset.Length(); }

  InlineItemTextIndex Start() const { return {item_index, StartOffset()}; }
  InlineItemTextIndex End() const { return {item_index, EndOffset()}; }

  // Returns true if this item is a text item that has no characters.
  bool IsEmptyText() const {
    return !Length() && item->Type() == InlineItem::kText;
  }

  // Return `true` if the InlineItem type is kOpenRubyColumn and this contains
  // data for the base and annotation lines.
  bool IsRubyColumn() const { return !!ruby_column; }

  void ShapeHyphen();

  void Trace(cppgc::Visitor* visitor) const;

#if DCHECK_IS_ON()
  void CheckConsistency(bool allow_null_shape_result = false) const;
#endif

  // The InlineItem and its index.
  cppgc::Member<const InlineItem> item;
  uint32_t item_index = 0;

  // The range of text content for this item.
  TextOffsetRange text_offset;

  // Inline size of this item.
  LayoutUnit inline_size;

  // Spacing before this item, such as the space that text-spacing-trim does
  // not trim.
  LayoutUnit spacing_before;

  // Pending inline-end overhang amount for RubyColumn.
  // This is committed if a following item meets conditions.
  LayoutUnit pending_end_overhang;

  // The glyphs of the text, if this is a text item.
  fonts::SharedShapeResult shape_result;

  // Hyphen character and its |ShapeResult|.
  // Use |is_hyphenated| to determine whether this item is hyphenated or not.
  // This field may be set even when this item is not hyphenated.
  HyphenResult hyphen;

  // The layout result of an atomic inline, or a block in an inline.
  cppgc::Member<const LayoutResult> layout_result;

  // Data for kOpenRubyColumn type. This member is null for other types.
  cppgc::Member<InlineItemResultRubyColumn> ruby_column;

  // The place of a float, once it has one.
  OptionalPositionedFloat positioned_float;
  // The exclusion space before the float was placed, so that the line can go
  // back to it.
  ExclusionSpace exclusion_space_before_position_float;

  // Margins, borders, and padding for open tags.
  // Margins are set for atomic inlines too.
  LineBoxStrut margins;
  LineBoxStrut borders;
  LineBoxStrut padding;

  // Inside of this may be breakable. False means there are no break
  // opportunities, or has CSS properties that prohibit breaking.
  // Used only during line breaking.
  bool may_break_inside = false;

  // Lines can break after this item. Set for all items.
  // Used only during line breaking.
  bool can_break_after = false;

  // True if this item contains only trailing spaces.
  // Trailing spaces are measured differently that they are split from other
  // text items.
  bool has_only_pre_wrap_trailing_spaces = false;

  // True if this item contains only bidi trailing spaces.
  bool has_only_bidi_trailing_spaces = false;

  // The previous value of |break_anywhere_if_overflow| in the measure phase.
  bool break_anywhere_if_overflow = false;

  // 'text-indent' or margins etc. make it non-empty. Even when it is empty, a
  // line box is created for it, as for an inline box with borders.
  bool should_create_line_box = false;

  // Whether the line has floats that have no place yet.
  bool has_unpositioned_floats = false;

  // True if this item ends with a hyphen.
  bool is_hyphenated = false;
};

// Represents a set of InlineItemResult that form a line box.
using InlineItemResults = HeapValueVector<InlineItemResult>;

}  // namespace mitto

#endif  // MITTO_LAYOUT_INLINE_INLINE_ITEM_RESULT_H_
