// Copyright 2021 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/layout/svg/svg_text_layout_attributes_builder.h

#ifndef MITTO_LAYOUT_SVG_SVG_TEXT_LAYOUT_ATTRIBUTES_BUILDER_H_
#define MITTO_LAYOUT_SVG_SVG_TEXT_LAYOUT_ATTRIBUTES_BUILDER_H_

#include <stddef.h>
#include <stdint.h>

#include <string_view>
#include <vector>

#include "mitto/dom/heap_value_vector.h"
#include "mitto/layout/inline/inline_item.h"
#include "mitto/layout/svg/svg_character_data.h"
#include "mitto/layout/svg/svg_inline_node_data.h"
#include "v8/include/cppgc/macros.h"

namespace mitto {

class LayoutBlockFlow;

// This class builds a list of <addressable character offset,
// its attribute values> for the specified SVG <text>.
//
// This is almost an implementation of '3. Resolve character positioning'
// in the algorithm [1]. However this runs as the inline items are collected
// rather than during the SVG text layout algorithm, as their collection uses
// the result of this class.
//
// Also, this is responsible to make the lists of index ranges for textLength
// and <textPath>.
//
// [1] https://svgwg.org/svg2-draft/text.html#TextLayoutAlgorithm
class SvgTextLayoutAttributesBuilder final {
  CPPGC_STACK_ALLOCATED();

 public:
  explicit SvgTextLayoutAttributesBuilder(const LayoutBlockFlow& block_flow);
  SvgTextLayoutAttributesBuilder(const SvgTextLayoutAttributesBuilder&) =
      delete;
  SvgTextLayoutAttributesBuilder& operator=(
      const SvgTextLayoutAttributesBuilder&) = delete;
  ~SvgTextLayoutAttributesBuilder();

  void Build(std::u16string_view ifc_text_content, const InlineItems& items);

  // This function can be called just once after Build().
  SvgInlineNodeData* CreateSvgInlineNodeData();

  // Where in the text the character of the entry `index` of the character data
  // is. This function can be called after Build().
  uint32_t IfcTextContentOffsetAt(size_t index) const {
    return ifc_text_content_offsets_[index];
  }

 private:
  const LayoutBlockFlow& block_flow_;

  // The results of Build(). The first is named 'resolved' because this is
  // the outcome of '3. Resolve character positioning', and the second has the
  // offset in the text of each of its characters.
  SvgCharacterDataList resolved_;
  std::vector<uint32_t> ifc_text_content_offsets_;
  // This is used in "5. Apply 'textLength' attribute".
  HeapValueVector<SvgTextContentRange> text_length_range_list_;
  // This is used in "8. Position on path".
  HeapValueVector<SvgTextContentRange> text_path_range_list_;
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_SVG_SVG_TEXT_LAYOUT_ATTRIBUTES_BUILDER_H_
