// Copyright 2025 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// What the layout algorithm of a multicol container keeps in the break token of
// its box. In Blink some other algorithms have such data too.
//
// Upstream: third_party/blink/renderer/core/layout/multicol_break_token_data.h

#ifndef MITTO_LAYOUT_MULTICOL_BREAK_TOKEN_DATA_H_
#define MITTO_LAYOUT_MULTICOL_BREAK_TOKEN_DATA_H_

#include "mitto/geometry/layout_unit.h"
#include "v8/include/cppgc/garbage-collected.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

class MulticolBreakTokenData final
    : public cppgc::GarbageCollected<MulticolBreakTokenData> {
 public:
  explicit MulticolBreakTokenData(LayoutUnit consumed_row_block_size)
      : consumed_row_block_size(consumed_row_block_size) {}

  void Trace(cppgc::Visitor* visitor) const {}

  // In nested block fragmentation, when a column row (specified by the
  // `column-height` property) is too tall to fit in one outer fragmentainer,
  // the remainder needs to be handled in subsequent outer fragmentainers.
  const LayoutUnit consumed_row_block_size;
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_MULTICOL_BREAK_TOKEN_DATA_H_
