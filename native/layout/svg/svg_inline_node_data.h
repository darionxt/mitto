// Copyright 2021 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/layout/svg/svg_inline_node_data.h

#ifndef MITTO_LAYOUT_SVG_SVG_INLINE_NODE_DATA_H_
#define MITTO_LAYOUT_SVG_SVG_INLINE_NODE_DATA_H_

#include <stdint.h>

#include <vector>

#include "mitto/dom/heap_value_vector.h"
#include "mitto/layout/svg/svg_character_data.h"
#include "v8/include/cppgc/garbage-collected.h"
#include "v8/include/cppgc/macros.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

class LayoutObject;
class LayoutText;

// The addressable characters from `start_index` to `end_index`, both of them in
// it, of a box whose element has a textLength, or of a <textPath>'s.
struct SvgTextContentRange {
  CPPGC_DISALLOW_NEW();

 public:
  void Trace(cppgc::Visitor* visitor) const;

  cppgc::Member<const LayoutObject> layout_object;
  uint32_t start_index = 0;
  uint32_t end_index = 0;
};

// Where in a text the characters are that start a chunk. The offsets are those
// of its transformed text.
struct SvgTextChunkOffsets {
  CPPGC_DISALLOW_NEW();

 public:
  SvgTextChunkOffsets();
  explicit SvgTextChunkOffsets(const LayoutText* text);
  SvgTextChunkOffsets(const SvgTextChunkOffsets&);
  SvgTextChunkOffsets& operator=(const SvgTextChunkOffsets&);
  ~SvgTextChunkOffsets();

  void Trace(cppgc::Visitor* visitor) const;

  cppgc::Member<const LayoutText> layout_text;
  std::vector<uint32_t> offsets;
};

// SVG-specific data stored in InlineNodeData.
struct SvgInlineNodeData final
    : public cppgc::GarbageCollected<SvgInlineNodeData> {
 public:
  SvgInlineNodeData();
  SvgInlineNodeData(const SvgInlineNodeData&) = delete;
  SvgInlineNodeData& operator=(const SvgInlineNodeData&) = delete;
  ~SvgInlineNodeData();

  void Trace(cppgc::Visitor* visitor) const;

  SvgCharacterDataList character_data_list;
  HeapValueVector<SvgTextContentRange> text_length_range_list;
  HeapValueVector<SvgTextContentRange> text_path_range_list;
  // In the order of the texts. Those that no chunk starts in are left out.
  HeapValueVector<SvgTextChunkOffsets> chunk_offsets;
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_SVG_SVG_INLINE_NODE_DATA_H_
