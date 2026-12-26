// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/layout/inline/physical_line_box_fragment.h"

#include "base/check.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/layout/inline/line_box_fragment_builder.h"

namespace mitto {

// static
const PhysicalLineBoxFragment* PhysicalLineBoxFragment::Create(
    LineBoxFragmentBuilder* builder) {
  DCHECK(builder->children_.empty());
  return bindings::MakeGarbageCollected<PhysicalLineBoxFragment>(
      base::PassKey<PhysicalLineBoxFragment>(), builder);
}

PhysicalLineBoxFragment::PhysicalLineBoxFragment(
    base::PassKey<PhysicalLineBoxFragment>,
    LineBoxFragmentBuilder* builder)
    : PhysicalFragment(builder, kFragmentLineBox, builder->line_box_type_),
      metrics_(builder->metrics_),
      base_direction_(builder->base_direction_),
      has_hanging_(builder->hang_inline_size_ != 0),
      is_line_for_parallel_flow_(builder->is_line_for_parallel_flow_) {
  // A line box must have a metrics unless it's an empty line box.
  DCHECK(!metrics_.IsEmpty() || IsEmptyLineBox());
}

PhysicalLineBoxFragment::~PhysicalLineBoxFragment() = default;

}  // namespace mitto
