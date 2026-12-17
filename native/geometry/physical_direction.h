// Copyright 2024 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The sides of a box.
//
// Upstream: third_party/blink/renderer/platform/geometry/physical_direction.h

#ifndef MITTO_GEOMETRY_PHYSICAL_DIRECTION_H_
#define MITTO_GEOMETRY_PHYSICAL_DIRECTION_H_

#include <stdint.h>

namespace mitto {

enum class PhysicalDirection : uint8_t { kUp = 0, kRight, kDown, kLeft };

}  // namespace mitto

#endif  // MITTO_GEOMETRY_PHYSICAL_DIRECTION_H_
