// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/layout/inline/line_box_fragment_builder.h"

#include "base/types/pass_key.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/layout/layout_result.h"

namespace mitto {

LineBoxFragmentBuilder::LineBoxFragmentBuilder(
    InlineNode node,
    const ComputedStyle* style,
    const ConstraintSpace& space,
    WritingDirectionMode writing_direction,
    const InlineBreakToken* break_token)
    : FragmentBuilder(node,
                      style,
                      space,
                      // Always use LTR because line items are in visual order.
                      {writing_direction.GetWritingMode(), TextDirection::kLtr},
                      break_token) {}

LineBoxFragmentBuilder::~LineBoxFragmentBuilder() = default;

const LayoutResult* LineBoxFragmentBuilder::ToLineBoxFragment() {
  Finalize();
  writing_direction_.SetWritingMode(ToLineWritingMode(GetWritingMode()));
  return bindings::MakeGarbageCollected<LayoutResult>(
      base::PassKey<LineBoxFragmentBuilder>(),
      PhysicalLineBoxFragment::Create(this), this);
}

}  // namespace mitto
