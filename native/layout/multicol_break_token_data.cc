// Copyright 2025 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/layout/multicol_break_token_data.h

#include "mitto/layout/multicol_break_token_data.h"

namespace mitto {

MulticolBreakTokenData::MulticolBreakTokenData(
    LayoutUnit consumed_row_block_size)
    : BreakTokenAlgorithmData(kMulticolData),
      consumed_row_block_size(consumed_row_block_size) {}

}  // namespace mitto
