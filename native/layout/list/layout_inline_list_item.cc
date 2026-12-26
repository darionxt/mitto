// Copyright 2023 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/layout/list/layout_inline_list_item.h"

namespace mitto {

LayoutInlineListItem::LayoutInlineListItem(Node* node) : LayoutInline(node) {
  AddType(kInlineListItem);
}

const char* LayoutInlineListItem::GetName() const {
  return "LayoutInlineListItem";
}

LayoutObject* LayoutInlineListItem::Marker() const {
  return list_marker::MarkerOf(*this);
}

}  // namespace mitto
