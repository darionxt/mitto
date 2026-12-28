// Copyright 2016 The Chromium Authors
// Copyright 2023 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Copyright (C) 2014 Google Inc. All rights reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions are
// met:
//
//     * Redistributions of source code must retain the above copyright
// notice, this list of conditions and the following disclaimer.
//     * Redistributions in binary form must reproduce the above
// copyright notice, this list of conditions and the following disclaimer
// in the documentation and/or other materials provided with the
// distribution.
//     * Neither the name of Google Inc. nor the names of its
// contributors may be used to endorse or promote products derived from
// this software without specific prior written permission.
//
// THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS
// "AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT
// LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR
// A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT
// OWNER OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL,
// SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT
// LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE,
// DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
// THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
//
// Makes the text and the items of a block from its inline children.
//
// Blink collects the children a second time where something asks for the
// OffsetMapping of the text. Here the one pass makes it too.
//
// Upstream: third_party/blink/renderer/core/layout/inline/inline_items_builder.h
// Upstream: third_party/blink/renderer/core/layout/inline/inline_items_builder.cc
// Upstream: third_party/blink/renderer/core/layout/inline/transformed_string.h
// Upstream: third_party/blink/renderer/core/layout/inline/transformed_string.cc
// Upstream: third_party/blink/renderer/platform/text/character.h

#ifndef MITTO_LAYOUT_INLINE_INLINE_ITEMS_BUILDER_H_
#define MITTO_LAYOUT_INLINE_INLINE_ITEMS_BUILDER_H_

#include <stddef.h>
#include <stdint.h>

#include <string>
#include <string_view>
#include <vector>

#include "mitto/dom/heap_value_vector.h"
#include "mitto/fonts/font_height.h"
#include "mitto/layout/inline/inline_item.h"
#include "mitto/layout/inline/offset_mapping_builder.h"
#include "mitto/layout/svg/svg_inline_node_data.h"
#include "v8/include/cppgc/macros.h"
#include "v8/include/cppgc/member.h"

namespace mitto {

class ComputedStyle;
class LayoutCounter;
class LayoutInline;
class LayoutObject;
class LayoutText;
struct InlineNodeData;

// InlineItemsBuilder builds a string and a list of InlineItem from inlines.
//
// When appending, spaces are collapsed according to CSS Text, The white space
// processing rules
// https://drafts.csswg.org/css-text-3/#white-space-rules
//
// By calling EnterInline/ExitInline, it inserts bidirectional control
// characters as defined in:
// https://drafts.csswg.org/css-writing-modes-3/#bidi-control-codes-injection-table
class InlineItemsBuilder {
  CPPGC_STACK_ALLOCATED();

 public:
  // Create a builder that appends items to |items|. Those of the texts of
  // `text-combine-upright` make no line breaks and no chances of one.
  explicit InlineItemsBuilder(InlineItems& items);
  InlineItemsBuilder(InlineItems& items, bool is_text_combine);
  // The same for the block of a <text>, whose text is cut into chunks at
  // `chunk_offsets`, or for null into none. The chunks keep their order, as if
  // each was a paragraph for the bidi algorithm.
  InlineItemsBuilder(
      InlineItems& items,
      const HeapValueVector<SvgTextChunkOffsets>* svg_chunk_offsets);
  InlineItemsBuilder(const InlineItemsBuilder&) = delete;
  InlineItemsBuilder& operator=(const InlineItemsBuilder&) = delete;
  ~InlineItemsBuilder();

  void AppendText(LayoutText& layout_text);

  // Append a unicode "object replacement character" for an atomic inline,
  // signaling the presence of a non-text object to the unicode bidi algorithm.
  void AppendAtomicInline(LayoutObject& layout_object);
  void AppendBlockInInline(LayoutObject& layout_object);

  // Append floats and positioned objects in the same way as atomic inlines.
  // Because these objects need positions, they will be handled in
  // InlineLayoutAlgorithm.
  void AppendFloating(LayoutObject& layout_object);
  void AppendOutOfFlowPositioned(LayoutObject& layout_object);
  // Appends an outside list marker, whose place is not in the line.
  void AppendListMarker(LayoutObject& layout_object);

  void EnterBlock(const ComputedStyle& style);
  void ExitBlock();
  void EnterInline(LayoutInline& layout_inline);
  void ExitInline(LayoutInline& layout_inline);

  // Set collected inline items data to |data|. Can be called once.
  void DidFinishCollectInlines(InlineNodeData& data);

 private:
  class TransformedString;

  struct BidiContext {
    // The inline box that it is for, or null for the block. Only compared.
    cppgc::UntracedMember<const LayoutObject> layout_object;
    char16_t enter;
    char16_t exit;
  };

  // Keep track of inline boxes to compute ShouldCreateBoxFragment.
  struct BoxInfo {
    size_t item_index;
    FontHeight text_metrics;
  };

  InlineItemsBuilder(
      InlineItems& items,
      bool is_text_combine,
      bool is_svg_text,
      const HeapValueVector<SvgTextChunkOffsets>* svg_chunk_offsets);

  void AppendText(const TransformedString& string, LayoutText& layout_text);
  // Appends the symbols of `counters()`, each apart from the text between them.
  void AppendSymbolsOfCounter(LayoutCounter& counter);
  // Says that the last item is a symbol.
  void SetIsSymbolMarker();
  // Returns whether `layout_text` has chunks. It appends nothing if not.
  bool AppendTextChunks(const TransformedString& string,
                        LayoutText& layout_text);
  void AppendTransformedString(const TransformedString& string);
  void AppendCollapseWhitespace(const TransformedString& string,
                                LayoutText& layout_text);
  void AppendPreserveWhitespace(const TransformedString& string,
                                LayoutText& layout_text);
  void AppendPreserveNewline(const TransformedString& string,
                             LayoutText& layout_text);

  uint32_t TextLength() const;

  // Adds an item for the text from `start` on.
  InlineItem& AppendItem(InlineItem::InlineItemType type,
                         uint32_t start,
                         LayoutObject* layout_object);
  InlineItem& AppendTextItem(
      const TransformedString& string,
      LayoutText& layout_text,
      InlineItem::InlineItemType type = InlineItem::kText);
  // Empty text items are not needed for the layout purposes, but all
  // LayoutObject must be captured in InlineItemsData to maintain states of
  // LayoutObject in this inline formatting context.
  void AppendEmptyTextItem(LayoutText& layout_text);

  // Append a character.
  // Currently this function is for adding control characters such as
  // objectReplacementCharacter, and does not support all space collapsing logic
  // as AppendText() does.
  InlineItem& Append(InlineItem::InlineItemType type,
                     char16_t character,
                     LayoutObject* layout_object);
  // Append a character.
  // The character is opaque to space collapsing; i.e., spaces before this
  // character and after this character can collapse as if this character does
  // not exist.
  InlineItem& AppendOpaque(InlineItem::InlineItemType type,
                           char16_t character,
                           LayoutObject* layout_object);
  // Append a non-character item that is opaque to space collapsing.
  void AppendOpaque(InlineItem::InlineItemType type,
                    LayoutObject* layout_object);

  void AppendForcedBreakCollapseWhitespace(LayoutText& layout_text);
  void AppendForcedBreak(LayoutText& layout_text);

  // Append a break opportunity; e.g., <wbr> element.
  InlineItem& AppendBreakOpportunity(LayoutText& layout_text);
  // Same as AppendBreakOpportunity, but mark the item as
  // IsGeneratedForLineBreak().
  void AppendGeneratedBreakOpportunity(LayoutText& layout_text);
  // Returns where the text goes on after `start`.
  uint32_t InsertBreakOpportunityAfterLeadingPreservedSpaces(
      const TransformedString& string,
      LayoutText& layout_text,
      uint32_t start);

  // Find the last item to compute collapsing with. Opaque items such as
  // open/close or bidi controls are ignored.
  // Returns nullptr if there were no previous items.
  InlineItem* LastItemToCollapseWith() const;
  void MoveItemsAfter(const InlineItem& item, int32_t delta);
  // Whether a newline goes away as a whole that is before `after` and at the
  // end of the first `length` characters of the text.
  bool ShouldRemoveNewline(size_t length, std::u16string_view after) const;

  void RemoveTrailingCollapsibleSpaceIfExists();
  void RemoveTrailingCollapsibleSpace(InlineItem& item);
  void RestoreTrailingCollapsibleSpaceIfRemoved();

  // Append a Bidi control character, for LTR or RTL depends on the style.
  void EnterBidiContext(const LayoutObject* layout_object,
                        const ComputedStyle& style,
                        char16_t ltr_enter,
                        char16_t rtl_enter,
                        char16_t exit);
  void EnterBidiContext(const LayoutObject* layout_object,
                        char16_t enter,
                        char16_t exit);
  void ExitBidiContexts(const LayoutObject* layout_object);
  // Starts another chunk of a <text> in the middle of `layout_text`.
  void ExitAndEnterSvgTextChunk(LayoutText& layout_text);

  void OpenRubyColumn(LayoutObject* ruby, const ComputedStyle& style);
  void CloseRubyColumn(LayoutObject* ruby);

  void PushBox(const InlineItem& open_tag);
  void PopBox();

  InlineItems& items_;
  std::u16string text_;
  // Is updated whenever |text_| is modified or a white space is collapsed.
  OffsetMappingBuilder mapping_builder_;

  std::vector<BoxInfo> boxes_;
  std::vector<BidiContext> bidi_context_;

  // How many ruby boxes and ruby texts it is in. No line breaks in them.
  uint32_t ruby_nesting_level_ = 0;
  bool has_bidi_controls_ = false;
  bool has_floats_ = false;
  bool has_out_of_flow_positioned_ = false;
  bool has_ruby_ = false;
  bool has_text_emphasis_ = false;
  bool is_block_level_ = true;
  const bool is_text_combine_;
  const bool is_svg_text_;
  const HeapValueVector<SvgTextChunkOffsets>* const svg_chunk_offsets_;
  bool is_bisect_line_break_disabled_ = false;
  bool is_score_line_break_disabled_ = false;
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_INLINE_INLINE_ITEMS_BUILDER_H_
