// Copyright 2021 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/layout/svg/svg_inline_node_data.h

#include "mitto/layout/svg/svg_inline_node_data.h"

#include "mitto/layout/layout_object.h"
#include "mitto/layout/layout_text.h"

namespace mitto {

void SvgTextContentRange::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(layout_object);
}

SvgTextChunkOffsets::SvgTextChunkOffsets() = default;
SvgTextChunkOffsets::SvgTextChunkOffsets(const LayoutText* text)
    : layout_text(text) {}
SvgTextChunkOffsets::SvgTextChunkOffsets(const SvgTextChunkOffsets&) = default;
SvgTextChunkOffsets& SvgTextChunkOffsets::operator=(
    const SvgTextChunkOffsets&) = default;
SvgTextChunkOffsets::~SvgTextChunkOffsets() = default;

void SvgTextChunkOffsets::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(layout_text);
}

SvgInlineNodeData::SvgInlineNodeData() = default;
SvgInlineNodeData::~SvgInlineNodeData() = default;

void SvgInlineNodeData::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(text_length_range_list);
  visitor->Trace(text_path_range_list);
  visitor->Trace(chunk_offsets);
}

}  // namespace mitto
