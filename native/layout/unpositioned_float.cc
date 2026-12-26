// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/layout/unpositioned_float.h"

namespace mitto {

UnpositionedFloat::UnpositionedFloat(BlockNode node,
                                     const BlockBreakToken* token,
                                     const LogicalSize& available_size,
                                     const LogicalSize& percentage_size,
                                     const BfcOffset& origin_bfc_offset,
                                     const ConstraintSpace& parent_space,
                                     const ComputedStyle& parent_style,
                                     LayoutUnit fragmentainer_block_size,
                                     LayoutUnit fragmentainer_block_offset)
    : node(node),
      token(token),
      available_size(available_size),
      percentage_size(percentage_size),
      origin_bfc_offset(origin_bfc_offset),
      parent_space(parent_space),
      parent_style(parent_style),
      fragmentainer_block_size(fragmentainer_block_size),
      fragmentainer_block_offset(fragmentainer_block_offset) {}

}  // namespace mitto
