// Copyright 2019 The Chromium Authors
// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// A range of the text of a block that holds lines.
//
// Upstream: third_party/blink/renderer/core/layout/inline/text_offset_range.h
// Upstream: third_party/blink/renderer/core/layout/inline/text_offset_range.cc

#ifndef MITTO_LAYOUT_INLINE_TEXT_OFFSET_RANGE_H_
#define MITTO_LAYOUT_INLINE_TEXT_OFFSET_RANGE_H_

#include <stdint.h>

#include <ostream>

#include "base/check_op.h"

namespace mitto {

// Represents a range of text, as a |start| and |end| offset pair.
struct TextOffsetRange {
  TextOffsetRange() = default;
  TextOffsetRange(uint32_t start, uint32_t end) : start(start), end(end) {
    AssertValid();
  }

  uint32_t Length() const {
    AssertValid();
    return end - start;
  }

  void AssertValid() const { DCHECK_GE(end, start); }
  void AssertNotEmpty() const { DCHECK_GT(end, start); }

  bool operator==(const TextOffsetRange& other) const {
    return start == other.start && end == other.end;
  }

  uint32_t start = 0;
  uint32_t end = 0;
};

inline std::ostream& operator<<(std::ostream& ostream,
                                const TextOffsetRange& offset) {
  return ostream << "{" << offset.start << ", " << offset.end << "}";
}

}  // namespace mitto

#endif  // MITTO_LAYOUT_INLINE_TEXT_OFFSET_RANGE_H_
