// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Lays floats out and finds their places.
//
// Upstream: third_party/blink/renderer/core/layout/floats_utils.h
// Upstream: third_party/blink/renderer/core/layout/floats_utils.cc

#ifndef MITTO_LAYOUT_FLOATS_UTILS_H_
#define MITTO_LAYOUT_FLOATS_UTILS_H_

#include "mitto/geometry/layout_unit.h"
#include "mitto/layout/positioned_float.h"

namespace mitto {

class ExclusionSpace;
struct UnpositionedFloat;

// Calculate and return the inline size of the unpositioned float.
LayoutUnit ComputeMarginBoxInlineSizeForUnpositionedFloat(UnpositionedFloat*);

// Position and lay out a float, and add it to the exclusion space.
PositionedFloat PositionFloat(UnpositionedFloat*, ExclusionSpace*);

}  // namespace mitto

#endif  // MITTO_LAYOUT_FLOATS_UTILS_H_
