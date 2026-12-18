// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// A flex container.
//
// Upstream: third_party/blink/renderer/core/layout/flex/layout_flexible_box.h
// Upstream: third_party/blink/renderer/core/layout/flex/layout_flexible_box.cc

#ifndef MITTO_LAYOUT_FLEX_LAYOUT_FLEXIBLE_BOX_H_
#define MITTO_LAYOUT_FLEX_LAYOUT_FLEXIBLE_BOX_H_

#include "mitto/layout/layout_block.h"

namespace mitto {

class LayoutFlexibleBox final : public LayoutBlock {
 public:
  explicit LayoutFlexibleBox(Node* node);

  const char* GetName() const override;
};

template <>
struct DowncastTraits<LayoutFlexibleBox> {
  static bool AllowFrom(const LayoutObject& object) {
    return object.IsFlexibleBox();
  }
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_FLEX_LAYOUT_FLEXIBLE_BOX_H_
