// Copyright 2023 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// A place in the text of a block that holds lines: an item, and an offset in
// the text that is in it or at its start.
//
// Upstream: third_party/blink/renderer/core/layout/inline/inline_item_text_index.h

#ifndef MITTO_LAYOUT_INLINE_INLINE_ITEM_TEXT_INDEX_H_
#define MITTO_LAYOUT_INLINE_INLINE_ITEM_TEXT_INDEX_H_

#include <stdint.h>

#include <ostream>

namespace mitto {

// Represents an index of `InlineItem` and its text offset.
struct InlineItemTextIndex {
  explicit operator bool() const { return text_offset || item_index; }
  bool IsZero() const { return !text_offset && !item_index; }

  bool operator==(const InlineItemTextIndex& other) const {
    return text_offset == other.text_offset && item_index == other.item_index;
  }
  bool operator>(const InlineItemTextIndex& other) const {
    return text_offset > other.text_offset || item_index > other.item_index;
  }
  bool operator<(const InlineItemTextIndex& other) const {
    return text_offset < other.text_offset || item_index < other.item_index;
  }
  bool operator>=(const InlineItemTextIndex& other) const {
    return !operator<(other);
  }
  bool operator<=(const InlineItemTextIndex& other) const {
    return !operator>(other);
  }

  uint32_t item_index = 0;
  uint32_t text_offset = 0;
};

inline std::ostream& operator<<(std::ostream& ostream,
                                const InlineItemTextIndex& index) {
  return ostream << "{" << index.item_index << "," << index.text_offset << "}";
}

}  // namespace mitto

#endif  // MITTO_LAYOUT_INLINE_INLINE_ITEM_TEXT_INDEX_H_
