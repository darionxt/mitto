// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/layout/inline/inline_node_data.h"

#include "mitto/layout/inline/offset_mapping.h"

namespace mitto {

InlineItemsData::InlineItemsData() = default;

InlineItemsData::~InlineItemsData() = default;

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

}  // namespace mitto
