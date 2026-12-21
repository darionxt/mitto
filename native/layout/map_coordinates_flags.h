// Copyright 2016 The Chromium Authors
// Copyright 2023 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// What a mapping of coordinates between boxes leaves out, as Blink's
// MapCoordinatesFlags says, and how a visual rect is clipped on its way, as
// its VisualRectFlags say. Blink's modes for the paint property trees, frames
// and remote frames are not here, as no mapping here goes through them.
//
// Upstream: third_party/blink/renderer/core/layout/map_coordinates_flags.h
// Upstream: third_party/blink/renderer/platform/graphics/visual_rect_flags.h

#ifndef MITTO_LAYOUT_MAP_COORDINATES_FLAGS_H_
#define MITTO_LAYOUT_MAP_COORDINATES_FLAGS_H_

#include "base/containers/enum_set.h"

namespace mitto {

enum class MapCoordinatesMode {
  kMinValue,
  // Only needed in some special cases to intentionally ignore transforms.
  kIgnoreTransforms = kMinValue,
  // Ignore offset adjustments caused by position:sticky calculations when
  // walking the chain.
  kIgnoreStickyOffset,
  // Ignore the dynamic scroll offset from the container (i.e., the amount
  // scrolled). The static ScrollOrigin (which can be non-zero in some writing
  // modes/directions) is still applied.
  kIgnoreScrollOffset,
  // Ignore both the static ScrollOrigin and the dynamic scroll offset.
  kIgnoreScrollOriginAndOffset,
  kMaxValue = kIgnoreScrollOriginAndOffset,
};

using MapCoordinatesFlags = base::EnumSet<MapCoordinatesMode>;

enum class VisualRectFlag {
  kMinValue,
  // Use gfx::RectF::InclusiveIntersect instead of gfx::RectF::Intersect for
  // intersection.
  kEdgeInclusive = kMinValue,
  // Don't expand visual rect for pixel-moving filters.
  kIgnoreFilters,
  // When mapping to absolute coordinates and the main frame is remote, don't
  // apply the main frame root scroller's overflow clip.
  kDontApplyMainFrameOverflowClip,
  // If the local root frame has a remote frame parent, apply the
  // transformation from the local root frame to the viewport, i.e., (0, 0)
  // maps to the origin of the window rendering the remote main Document.
  kApplyRemoteViewportTransform,
  // Skip all ancestor clips, including the viewport clip. Callers that need to
  // derive both the unclipped and clipped rects can map once with this flag to
  // obtain the unclipped geometry and once without it for the fully clipped
  // rect, ensuring identical transform and scroll offset logic.
  kSkipAncestorAndViewportClips,
  kMaxValue = kSkipAncestorAndViewportClips,
};

using VisualRectFlags = base::EnumSet<VisualRectFlag>;

}  // namespace mitto

#endif  // MITTO_LAYOUT_MAP_COORDINATES_FLAGS_H_
