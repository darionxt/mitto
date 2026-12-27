// Copyright 2022 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// What the layout algorithm of a fieldset keeps in the break token of its box.
//
// Upstream: third_party/blink/renderer/core/layout/forms/fieldset_break_token_data.h

#ifndef MITTO_LAYOUT_FORMS_FIELDSET_BREAK_TOKEN_DATA_H_
#define MITTO_LAYOUT_FORMS_FIELDSET_BREAK_TOKEN_DATA_H_

#include "mitto/geometry/layout_unit.h"
#include "mitto/layout/break_token_algorithm_data.h"
#include "mitto/layout/casting.h"

namespace mitto {

class FieldsetBreakTokenData final : public BreakTokenAlgorithmData {
 public:
  explicit FieldsetBreakTokenData(LayoutUnit legend_block_size_contribution);

  // How far the legend reaches past the border at the block's start.
  const LayoutUnit legend_block_size_contribution;
};

template <>
struct DowncastTraits<FieldsetBreakTokenData> {
  static bool AllowFrom(const BreakTokenAlgorithmData& data) {
    return data.Type() == BreakTokenAlgorithmData::kFieldsetData;
  }
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_FORMS_FIELDSET_BREAK_TOKEN_DATA_H_
