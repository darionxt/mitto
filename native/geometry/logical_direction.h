// Copyright 2025 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The sides of a box as its writing mode and direction name them.
//
// Upstream: third_party/blink/renderer/platform/geometry/logical_direction.h

#ifndef MITTO_GEOMETRY_LOGICAL_DIRECTION_H_
#define MITTO_GEOMETRY_LOGICAL_DIRECTION_H_

#include <stdint.h>

namespace mitto {

enum class LogicalDirection : uint8_t {
  kBlockStart = 0,
  kBlockEnd,
  kInlineStart,
  kInlineEnd
};

}  // namespace mitto

#endif  // MITTO_GEOMETRY_LOGICAL_DIRECTION_H_
