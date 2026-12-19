// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// A flex container, and a -webkit-box.
//
// Upstream: third_party/blink/renderer/core/layout/flex/layout_flexible_box.h
// Upstream: third_party/blink/renderer/core/layout/flex/layout_flexible_box.cc

#ifndef MITTO_LAYOUT_FLEX_LAYOUT_FLEXIBLE_BOX_H_
#define MITTO_LAYOUT_FLEX_LAYOUT_FLEXIBLE_BOX_H_

#include "mitto/layout/layout_block.h"

namespace mitto {

class ComputedStyle;
class LayoutObject;

class LayoutFlexibleBox final : public LayoutBlock {
 public:
  explicit LayoutFlexibleBox(Node* node);

  // The items' order and the order of the lines change where content
  // overflows the box, which is the side it can be scrolled to.
  bool HasTopOverflow() const override;
  bool HasLeftOverflow() const override;

  const char* GetName() const override;

 protected:
  bool IsChildAllowed(LayoutObject* child,
                      const ComputedStyle& style) const override;
};

template <>
struct DowncastTraits<LayoutFlexibleBox> {
  static bool AllowFrom(const LayoutObject& object) {
    return object.IsFlexibleBox();
  }
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_FLEX_LAYOUT_FLEXIBLE_BOX_H_
