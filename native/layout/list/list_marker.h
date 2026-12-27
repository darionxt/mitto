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

#include <stdint.h>

#include <optional>

#include "mitto/geometry/layout_unit.h"

namespace mitto {

class ComputedStyle;
class CounterStyleMap;
class Document;
class LayoutObject;
enum class SymbolMarker : uint8_t;

// What the box of a list item keeps of the element's `value` attribute.
struct ListItemValue {
  std::optional<int> value;
  // Whether it is the item's number, also if a `counter-set` came later.
  bool is_number = false;
};

namespace list_marker {

// What is between an image or a symbol and the item, in pixels, as Chrome on
// Macs had first.
inline constexpr int kMarkerPadding = 7;

// The box of the ::marker of the list item, or null for none.
LayoutObject* MarkerOf(const LayoutObject& list_item);
// The box of the list item that the marker is of.
LayoutObject& ListItemOf(const LayoutObject& marker);

// ComputedStyle::GeneratesMarkerImage(): whether an item of the style has the
// image of `list-style-image` for a marker, which it hasn't once that failed.
bool GeneratesImage(const ComputedStyle& list_item_style, Document& document);

// UpdateMarkerContentIfNeeded(): gives a marker without `content` the image, or
// the text that `list-style-type` writes for an item of the number, with a
// style out of `counter_styles`.
void UpdateContent(LayoutObject& marker,
                   int value,
                   const CounterStyleMap& counter_styles);

// How wide a text of `style` is that shows `symbol` in place of its characters.
LayoutUnit WidthOfSymbol(const ComputedStyle& style, SymbolMarker symbol);

// Where an outside marker starts, from the inline-start edge of its item.
LayoutUnit InlineOffsetOutside(const LayoutObject& marker,
                               LayoutUnit marker_inline_size);

}  // namespace list_marker

}  // namespace mitto

#endif  // MITTO_LAYOUT_LIST_LIST_MARKER_H_
