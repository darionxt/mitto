// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/layout/replaced_size_utils.h"

#include "mitto/layout/block_node.h"
#include "mitto/layout/constraint_space.h"
#include "mitto/layout/length_utils.h"
#include "mitto/style/computed_style.h"

namespace mitto {

LogicalSize ComputeReplacedSize(const BlockNode& node,
                                const ConstraintSpace& space,
                                const BoxStrut& border_padding,
                                ReplacedSizeMode mode) {
  LayoutUnit inline_size = border_padding.InlineSum();
  if (space.IsFixedInlineSize()) {
    inline_size = space.AvailableSize().inline_size;
  } else if (mode != ReplacedSizeMode::kIgnoreInlineLengths) {
    auto MinMaxSizesFunc = [&](SizeType) -> MinMaxSizesResult {
      return {{border_padding.InlineSum(), border_padding.InlineSum()},
              /*depends_on_block_constraints=*/false};
    };
    const ComputedStyle& style = node.Style();
    const LayoutUnit extent = ResolveMainInlineLength(
        space, style, border_padding, MinMaxSizesFunc, style.LogicalWidth(),
        /*auto_length=*/&Length::MinContent());
    inline_size =
        ComputeMinMaxInlineSizes(space, node, border_padding,
                                 /*auto_min_length=*/nullptr, MinMaxSizesFunc)
            .ClampSizeToMinAndMax(extent == kIndefiniteSize
                                      ? border_padding.InlineSum()
                                      : extent);
  }

  const LayoutUnit block_size =
      mode == ReplacedSizeMode::kIgnoreBlockLengths
          ? border_padding.BlockSum()
          : ComputeBlockSizeForFragment(space, node, border_padding,
                                        /*intrinsic_size=*/
                                        border_padding.BlockSum(), inline_size);
  return LogicalSize(inline_size, block_size);
}

}  // namespace mitto
