// Copyright 2025 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// What the layout algorithm of a multicol container keeps in the break token of
// its box.
//
// Upstream: third_party/blink/renderer/core/layout/multicol_break_token_data.h

#ifndef MITTO_LAYOUT_MULTICOL_BREAK_TOKEN_DATA_H_
#define MITTO_LAYOUT_MULTICOL_BREAK_TOKEN_DATA_H_

#include "mitto/geometry/layout_unit.h"
#include "mitto/layout/break_token_algorithm_data.h"
#include "mitto/layout/casting.h"

namespace mitto {

class MulticolBreakTokenData final : public BreakTokenAlgorithmData {
 public:
  explicit MulticolBreakTokenData(LayoutUnit consumed_row_block_size);

  // In nested block fragmentation, when a column row (specified by the
  // `column-height` property) is too tall to fit in one outer fragmentainer,
  // the remainder needs to be handled in subsequent outer fragmentainers.
  const LayoutUnit consumed_row_block_size;
};

template <>
struct DowncastTraits<MulticolBreakTokenData> {
  static bool AllowFrom(const BreakTokenAlgorithmData& data) {
    return data.Type() == BreakTokenAlgorithmData::kMulticolData;
  }
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_MULTICOL_BREAK_TOKEN_DATA_H_
