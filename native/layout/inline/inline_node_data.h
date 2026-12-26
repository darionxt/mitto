// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// What a block that holds lines keeps of its inline content: one text, whose
// white space has collapsed, and the items that it is made of.
//
// Upstream: third_party/blink/renderer/core/layout/inline/inline_items_data.h
// Upstream: third_party/blink/renderer/core/layout/inline/inline_items_data.cc
// Upstream: third_party/blink/renderer/core/layout/inline/inline_node_data.h
// Upstream: third_party/blink/renderer/core/layout/inline/inline_node_data.cc

#ifndef MITTO_LAYOUT_INLINE_INLINE_NODE_DATA_H_
#define MITTO_LAYOUT_INLINE_INLINE_NODE_DATA_H_

#include <string>
#include <vector>

#include "mitto/fonts/run_segmenter.h"
#include "mitto/layout/inline/inline_item.h"
#include "mitto/layout/inline/inline_item_text_index.h"
#include "mitto/text/text_direction.h"
#include "v8/include/cppgc/garbage-collected.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

class OffsetMapping;
struct SvgInlineNodeData;

struct InlineItemsData : public cppgc::GarbageCollected<InlineItemsData> {
 public:
  InlineItemsData();
  InlineItemsData(const InlineItemsData&) = delete;
  InlineItemsData& operator=(const InlineItemsData&) = delete;
  virtual ~InlineItemsData();

  virtual void Trace(cppgc::Visitor* visitor) const;

#if DCHECK_IS_ON()
  void CheckConsistency() const;
#endif

  bool IsValidOffset(uint32_t index, uint32_t offset) const {
    return index < items.size() && items[index]->IsValidOffset(offset);
  }
  bool IsValidOffset(const InlineItemTextIndex& index) const {
    return IsValidOffset(index.item_index, index.text_offset);
  }
  void AssertOffset(uint32_t index, uint32_t offset) const {
    items[index]->AssertOffset(offset);
  }
  void AssertOffset(const InlineItemTextIndex& index) const {
    AssertOffset(index.item_index, index.text_offset);
  }

  // The open tags among the `size` items from `start_index` that are not
  // closed there.
  using OpenTagItems = std::vector<const InlineItem*>;
  void GetOpenTagItems(uint32_t start_index,
                       uint32_t size,
                       OpenTagItems* open_items) const;

  InlineItemTextIndex End() const {
    return {static_cast<uint32_t>(items.size()),
            static_cast<uint32_t>(text_content.size())};
  }

  // Text content for all inline items represented by a single InlineNode.
  std::u16string text_content;
  // Whether each character of the text is of Latin-1, where Blink's String of
  // it keeps a byte for each: String::Is8Bit().
  bool text_content_is_8bit = true;
  InlineItems items;

  // The runs of one script in the text, for a HarfBuzzShaper, as a line that
  // ends in the middle of an item shapes a part of it again.
  std::vector<fonts::RunSegmenter::Range> segments;

  // The DOM to text content offset mapping of this inline node.
  cppgc::Member<const OffsetMapping> offset_mapping;
};

struct InlineNodeData final : public InlineItemsData {
 public:
  InlineNodeData();
  ~InlineNodeData() override;

  void Trace(cppgc::Visitor* visitor) const override;

  // Whether the text is not all of Latin-1, where the characters that stand for
  // boxes do not count.
  bool has_non_latin1_characters = false;

  // Whether some of the text may read from the right to the left, and the
  // direction of the block's text.
  bool is_bidi_enabled = false;
  TextDirection base_direction = TextDirection::kLtr;

  bool has_floats = false;
  bool has_out_of_flow_positioned = false;

  // The node contains <ruby>.
  bool has_ruby = false;
  // The node contains `text-emphasis`.
  bool has_text_emphasis = false;

  // We use this flag to determine if we have *only* floats, and OOF-positioned
  // children. If so we consider them block-level, and run the
  // |BlockLayoutAlgorithm| instead of the |InlineLayoutAlgorithm|. This is
  // done to pick up block-level static-position behaviour.
  bool is_block_level = false;

  // Whether the items hold what `ParagraphLineBreaker`, or `ScoreLineBreaker`,
  // can't break; see `InlineNode::IsBisectLineBreakDisabled()` and
  // `InlineNode::IsScoreLineBreakDisabled()`.
  bool is_bisect_line_break_disabled = false;
  bool is_score_line_break_disabled = false;

  // Whether the items hold what the lines are not laid out as Chrome's are for
  // yet: text to combine that is not in a LayoutTextCombine, hyphens: auto, or
  // a ruby base with a decorating line on the side of its annotations. A change
  // in their styles collects the items again.
  bool has_stand_in_items = false;

  // Where the attributes of a <text> and of what is in it put its characters,
  // or null for any other block.
  cppgc::Member<SvgInlineNodeData> svg_node_data;
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_INLINE_INLINE_NODE_DATA_H_
