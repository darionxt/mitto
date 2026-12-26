// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/layout/inline/inline_node_data.h"

#include "base/check_op.h"
#include "mitto/layout/inline/offset_mapping.h"
#include "mitto/layout/svg/svg_inline_node_data.h"

namespace mitto {

InlineItemsData::InlineItemsData() = default;

InlineItemsData::~InlineItemsData() = default;

void InlineItemsData::GetOpenTagItems(uint32_t start_index,
                                      uint32_t size,
                                      OpenTagItems* open_items) const {
  DCHECK_LE(size, items.size());
  for (uint32_t index = start_index; index < start_index + size; ++index) {
    const InlineItem& item = *items[index];
    if (item.Type() == InlineItem::kOpenTag) {
      open_items->push_back(&item);
    } else if (item.Type() == InlineItem::kCloseTag) {
      open_items->pop_back();
    }
  }
}

void InlineItemsData::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(items);
  visitor->Trace(offset_mapping);
}

#if DCHECK_IS_ON()
void InlineItemsData::CheckConsistency() const {
  for (size_t i = 0; i < items.size(); ++i) {
    items[i]->CheckTextType(text_content);
  }
}
#endif

InlineNodeData::InlineNodeData() = default;

InlineNodeData::~InlineNodeData() = default;

void InlineNodeData::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(svg_node_data);
  InlineItemsData::Trace(visitor);
}

}  // namespace mitto
