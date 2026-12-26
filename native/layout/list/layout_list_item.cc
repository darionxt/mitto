// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/layout/list/layout_list_item.h"

namespace mitto {

LayoutListItem::LayoutListItem(Node* node) : LayoutBlockFlow(node) {
  AddType(kListItem);
}

const char* LayoutListItem::GetName() const {
  return "LayoutListItem";
}

LayoutObject* LayoutListItem::Marker() const {
  return list_marker::MarkerOf(*this);
}

}  // namespace mitto
