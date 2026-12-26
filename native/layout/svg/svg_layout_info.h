// Copyright 2024 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/layout/svg/svg_layout_info.h

#ifndef MITTO_LAYOUT_SVG_SVG_LAYOUT_INFO_H_
#define MITTO_LAYOUT_SVG_SVG_LAYOUT_INFO_H_

namespace mitto {

// What a container tells the boxes in it as it lays them out.
struct SVGLayoutInfo {
  bool force_layout = false;
  bool scale_factor_changed = false;
  bool viewport_changed = false;
};

// What they tell it.
struct SVGLayoutResult {
  bool bounds_changed;
  bool has_viewport_dependence;
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_SVG_SVG_LAYOUT_INFO_H_
