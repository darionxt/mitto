// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/layout/geometry/logical_rect.h"

#include <algorithm>

#include "mitto/layout/geometry/physical_rect.h"

namespace mitto {

namespace {

inline LogicalOffset Min(LogicalOffset a, LogicalOffset b) {
  return {std::min(a.inline_offset, b.inline_offset),
          std::min(a.block_offset, b.block_offset)};
}

inline LogicalOffset Max(LogicalOffset a, LogicalOffset b) {
  return {std::max(a.inline_offset, b.inline_offset),
          std::max(a.block_offset, b.block_offset)};
}

}  // namespace

void LogicalRect::Contract(const BoxStrut& strut) {
  ExpandEdges(-strut.block_start, -strut.inline_end, -strut.block_end,
              -strut.inline_start);
}

void LogicalRect::Unite(const LogicalRect& other) {
  if (other.IsEmpty())
    return;
  if (IsEmpty()) {
    *this = other;
    return;
  }

  UniteEvenIfEmpty(other);
}

void LogicalRect::UniteEvenIfEmpty(const LogicalRect& other) {
  LogicalOffset new_end_offset(Max(EndOffset(), other.EndOffset()));
  LogicalOffset new_start_offset(Min(offset, other.offset));
  size = new_end_offset - new_start_offset;
  offset = {new_end_offset.inline_offset - size.inline_size,
            new_end_offset.block_offset - size.block_size};
}

}  // namespace mitto
