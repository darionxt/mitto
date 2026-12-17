// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// What of a box is known before its content is laid out.
//
// Upstream: third_party/blink/renderer/core/layout/geometry/fragment_geometry.h

#ifndef MITTO_LAYOUT_GEOMETRY_FRAGMENT_GEOMETRY_H_
#define MITTO_LAYOUT_GEOMETRY_FRAGMENT_GEOMETRY_H_

#include "mitto/layout/geometry/box_strut.h"
#include "mitto/layout/geometry/logical_size.h"

namespace mitto {

// This represents the initial (pre-layout) geometry of a fragment. E.g.
//  - The inline-size of the fragment.
//  - The block-size of the fragment (might be |kIndefiniteSize| if height is
//    'auto' for example).
//  - The border, scrollbar, and padding.
// This *doesn't* necessarily represent the final geometry of the fragment.
struct FragmentGeometry {
  LogicalSize border_box_size;
  BoxStrut border;
  BoxStrut scrollbar;
  BoxStrut padding;
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_GEOMETRY_FRAGMENT_GEOMETRY_H_
