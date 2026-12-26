// Copyright 2021 The Chromium Authors
// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/layout/oof_positioned_node.h"

#include "mitto/layout/geometry/writing_mode_converter.h"

namespace mitto {

PhysicalOofPositionedNode LogicalOofPositionedNodeToPhysical(
    const LogicalOofPositionedNode& logical,
    const WritingModeConverter& converter) {
  return PhysicalOofPositionedNode(
      logical.Node(), logical.StaticPosition().ConvertToPhysical(converter),
      logical.RequiresContentBeforeBreaking(),
      {logical.InlineContainer(),
       converter.ToPhysical(logical.InlineContainerInfo().RelativeOffset(),
                            PhysicalSize())});
}

LogicalOofPositionedNode PhysicalOofPositionedNodeToLogical(
    const PhysicalOofPositionedNode& physical,
    const WritingModeConverter& converter) {
  return LogicalOofPositionedNode(
      physical.Node(), physical.StaticPosition().ConvertToLogical(converter),
      physical.RequiresContentBeforeBreaking(),
      {physical.InlineContainer(),
       converter.ToLogical(physical.InlineContainerInfo().RelativeOffset(),
                           PhysicalSize())});
}

}  // namespace mitto
