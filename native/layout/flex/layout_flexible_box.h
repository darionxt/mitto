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

  // Whether Chrome lays out or sizes this box by parts that have no boxes
  // here, so that the box's layout is not Chrome's: those of the element's own
  // shadow tree in a `select` that uses a menu list, a `meter`, a `progress`,
  // a `details`, a `marquee`, an `option`, an `optgroup` and an `input` other
  // than a checkbox or a radio button, and the theme's part of a checkbox or a
  // radio button of native appearance. Blink has no such method, as it has
  // the parts.
  bool HasPartsWithoutBoxes() const;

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
