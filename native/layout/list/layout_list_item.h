// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// A block container of `display: list-item`.
//
// Upstream: third_party/blink/renderer/core/layout/list/layout_list_item.h
// Upstream: third_party/blink/renderer/core/layout/list/layout_list_item.cc

#ifndef MITTO_LAYOUT_LIST_LAYOUT_LIST_ITEM_H_
#define MITTO_LAYOUT_LIST_LAYOUT_LIST_ITEM_H_

#include "mitto/layout/casting.h"
#include "mitto/layout/layout_block_flow.h"
#include "mitto/layout/layout_object.h"
#include "mitto/layout/list/list_marker.h"

namespace mitto {

class LayoutListItem final : public LayoutBlockFlow {
 public:
  explicit LayoutListItem(Node* node);

  const char* GetName() const override;

  // The box of its ::marker, or null for none.
  LayoutObject* Marker() const;

  ListItemValue& Value() { return value_; }

 private:
  ListItemValue value_;
};

template <>
struct DowncastTraits<LayoutListItem> {
  static bool AllowFrom(const LayoutObject& object) {
    return object.IsLayoutListItem();
  }
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_LIST_LAYOUT_LIST_ITEM_H_
