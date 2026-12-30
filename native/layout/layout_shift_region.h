// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The part of a view that a frame's layout shifts cover, old places and new.
//
// Upstream: third_party/blink/renderer/core/layout/layout_shift_region.h

#ifndef MITTO_LAYOUT_LAYOUT_SHIFT_REGION_H_
#define MITTO_LAYOUT_LAYOUT_SHIFT_REGION_H_

#include <stdint.h>

#include <vector>

#include "ui/gfx/geometry/rect.h"

namespace mitto {

// Its area takes a sweep line, in O(n log n) time for n rects, where uniting
// them one by one can take O(n^2). The approach is described at
// http://jeffe.cs.illinois.edu/open/klee.html.
//
// The line moves from left to right. What of it the region covers is kept in a
// segment tree, as in https://en.wikipedia.org/wiki/Segment_tree.
class LayoutShiftRegion {
 public:
  LayoutShiftRegion();
  LayoutShiftRegion(const LayoutShiftRegion&) = delete;
  LayoutShiftRegion& operator=(const LayoutShiftRegion&) = delete;
  ~LayoutShiftRegion();

  void AddRect(const gfx::Rect& rect);
  bool IsEmpty() const { return rects_.empty(); }
  void Reset() { rects_.clear(); }

  uint64_t Area() const;

 private:
  std::vector<gfx::Rect> rects_;
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_LAYOUT_SHIFT_REGION_H_
