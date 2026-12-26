// Copyright 2023 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// An inline box of `display: inline list-item`, whose marker is always inside.
//
// Upstream: third_party/blink/renderer/core/layout/list/layout_inline_list_item.h
// Upstream: third_party/blink/renderer/core/layout/list/layout_inline_list_item.cc

#ifndef MITTO_LAYOUT_LIST_LAYOUT_INLINE_LIST_ITEM_H_
#define MITTO_LAYOUT_LIST_LAYOUT_INLINE_LIST_ITEM_H_

#include "mitto/layout/casting.h"
#include "mitto/layout/layout_inline.h"
#include "mitto/layout/layout_object.h"
#include "mitto/layout/list/list_marker.h"

namespace mitto {

class LayoutInlineListItem final : public LayoutInline {
 public:
  explicit LayoutInlineListItem(Node* node);

  const char* GetName() const override;

  // The box of its ::marker, or null for none.
  LayoutObject* Marker() const;

  ListItemValue& Value() { return value_; }

 private:
  ListItemValue value_;
};

template <>
struct DowncastTraits<LayoutInlineListItem> {
  static bool AllowFrom(const LayoutObject& object) {
    return object.IsInlineListItem();
  }
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_LIST_LAYOUT_INLINE_LIST_ITEM_H_
