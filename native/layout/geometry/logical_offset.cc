// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/layout/geometry/logical_offset.h"

#include "mitto/geometry/physical_offset.h"
#include "mitto/geometry/physical_size.h"
#include "mitto/layout/geometry/logical_size.h"
#include "mitto/layout/geometry/writing_mode_converter.h"

namespace mitto {

PhysicalOffset LogicalOffset::ConvertToPhysical(
    WritingDirectionMode writing_direction,
    PhysicalSize outer_size,
    PhysicalSize inner_size) const {
  return WritingModeConverter(writing_direction, outer_size)
      .ToPhysical(*this, inner_size);
}

}  // namespace mitto
