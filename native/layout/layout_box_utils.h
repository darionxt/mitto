// Copyright 2019 The Chromium Authors
// Copyright 2025 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// What layout works out about a box from its fragments.
//
// Upstream: third_party/blink/renderer/core/layout/layout_box_utils.h
// Upstream: third_party/blink/renderer/core/layout/layout_box_utils.cc
// Upstream: third_party/blink/renderer/core/layout/tree_traversal_utils.cc

#ifndef MITTO_LAYOUT_LAYOUT_BOX_UTILS_H_
#define MITTO_LAYOUT_LAYOUT_BOX_UTILS_H_

#include "mitto/geometry/layout_unit.h"

namespace mitto {

class LayoutBox;
class PhysicalBoxFragment;

// The inline-size of a box that may be broken, by its first fragment.
LayoutUnit BoxInlineSize(const LayoutBox& box);

// The total block-size of all fragments of a box, as if it were not broken.
LayoutUnit BoxTotalBlockSize(const LayoutBox& box);

// Set the LayoutBox location for direct children of the specified fragment, or,
// if the specified fragment establishes a root fragmentation context (i.e. when
// it does not participate in any outer fragmentation context), do this for the
// entire fragmented subtree. This function is called after layout of each
// node. For fragmented content, we need to have laid out the entire
// fragmentation context before we can tell where boxes are relatively to each
// other.
void UpdateChildLayoutBoxLocations(const PhysicalBoxFragment& fragment);

}  // namespace mitto

#endif  // MITTO_LAYOUT_LAYOUT_BOX_UTILS_H_
