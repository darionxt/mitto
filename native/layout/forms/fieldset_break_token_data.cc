// Copyright 2022 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/layout/forms/fieldset_break_token_data.h

#include "mitto/layout/forms/fieldset_break_token_data.h"

namespace mitto {

FieldsetBreakTokenData::FieldsetBreakTokenData(
    LayoutUnit legend_block_size_contribution)
    : BreakTokenAlgorithmData(kFieldsetData),
      legend_block_size_contribution(legend_block_size_contribution) {}

}  // namespace mitto
