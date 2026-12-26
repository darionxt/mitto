// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// What the two boxes that a ::marker can have share: whose it is, what it says
// and where it goes.
//
// Upstream: third_party/blink/renderer/core/layout/list/list_marker.h
// Upstream: third_party/blink/renderer/core/layout/list/list_marker.cc

#ifndef MITTO_LAYOUT_LIST_LIST_MARKER_H_
#define MITTO_LAYOUT_LIST_LIST_MARKER_H_

#include <optional>

#include "mitto/geometry/layout_unit.h"

namespace mitto {

class ComputedStyle;
class CounterStyleMap;
class LayoutObject;

// What the box of a list item keeps of the element's `value` attribute.
struct ListItemValue {
  std::optional<int> value;
  // Whether it is the item's number, also if a `counter-set` came later.
  bool is_number = false;
};

namespace list_marker {

// The box of the ::marker of the list item, or null for none.
LayoutObject* MarkerOf(const LayoutObject& list_item);
// The box of the list item that the marker is of.
LayoutObject& ListItemOf(const LayoutObject& marker);

// Gives a marker without `content` the text that `list-style-type` writes for
// an item of the number, with a style out of `counter_styles`, or none for an
// image.
void UpdateText(LayoutObject& marker,
                int value,
                const CounterStyleMap& counter_styles);

// Where an outside marker starts, from the inline-start edge of its item.
LayoutUnit InlineOffsetOutside(const ComputedStyle& marker_style,
                               const ComputedStyle& list_item_style,
                               LayoutUnit marker_inline_size);

}  // namespace list_marker

}  // namespace mitto

#endif  // MITTO_LAYOUT_LIST_LIST_MARKER_H_
