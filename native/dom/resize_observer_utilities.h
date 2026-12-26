// Copyright 2026 The Chromium Authors
// Copyright 2020 The Chromium Authors
// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// How large the boxes of an element are that a ResizeObserver tells of.
//
// Upstream: third_party/blink/renderer/core/resize_observer/resize_observer_box_options.h
// Upstream: third_party/blink/renderer/core/resize_observer/resize_observer_utilities.h
// Upstream: third_party/blink/renderer/core/resize_observer/resize_observer_utilities.cc

#ifndef MITTO_DOM_RESIZE_OBSERVER_UTILITIES_H_
#define MITTO_DOM_RESIZE_OBSERVER_UTILITIES_H_

#include <optional>

#include "mitto/layout/geometry/physical_rect.h"
#include "ui/gfx/geometry/rect_f.h"
#include "ui/gfx/geometry/size_f.h"

namespace mitto {

class ComputedStyle;
class LayoutBox;
class LayoutObject;

enum class ResizeObserverBoxOptions {
  kBorderBox,
  kContentBox,
  kDevicePixelContentBox,
};

// ComputeZoomAdjustedBox(): the width is the inline size of `layout_box`'s
// `box_option`, and the height its block size, without the zoom of `style`,
// its own. A device-pixel-content-box keeps the zoom, which has the display's
// scale in it, and is snapped to the pixels that it would be painted on.
gfx::SizeF ComputeZoomAdjustedBox(ResizeObserverBoxOptions box_option,
                                  const LayoutBox& layout_box,
                                  const ComputedStyle& style);

// ComputeZoomAdjustedSVGBox(): the same for the box of an element in an SVG
// image, whose content and border box are both its bounding box. An element
// that draws nothing, such as a gradient, has none.
// Upstream: third_party/blink/renderer/core/resize_observer/resize_observation.cc
std::optional<gfx::SizeF> ComputeZoomAdjustedSVGBox(
    ResizeObserverBoxOptions box_option,
    const LayoutObject& layout_object);

// ZoomAdjustedPhysicalRect(): `content_rect` without the zoom of `style`.
gfx::RectF ZoomAdjustedPhysicalRect(const PhysicalRect& content_rect,
                                    const ComputedStyle& style);

}  // namespace mitto

#endif  // MITTO_DOM_RESIZE_OBSERVER_UTILITIES_H_
