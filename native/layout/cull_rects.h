// Copyright 2015 The Chromium Authors
// Copyright 2014 The Chromium Authors
// Copyright 2021 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// What of each layer Chrome paints: what shows, and some of what a scroll or a
// transform may bring in.
//
// Upstream: third_party/blink/renderer/platform/graphics/paint/cull_rect.h
// Upstream: third_party/blink/renderer/platform/graphics/paint/cull_rect.cc
// Upstream: third_party/blink/renderer/core/paint/cull_rect_updater.h
// Upstream: third_party/blink/renderer/core/paint/cull_rect_updater.cc

#ifndef MITTO_LAYOUT_CULL_RECTS_H_
#define MITTO_LAYOUT_CULL_RECTS_H_

#include <optional>
#include <unordered_map>

#include "base/memory/raw_ptr.h"
#include "base/memory/raw_ref.h"
#include "mitto/layout/geometry/physical_rect.h"
#include "mitto/layout/paint_properties.h"
#include "ui/gfx/geometry/rect.h"
#include "ui/gfx/geometry/rect_f.h"
#include "v8/include/cppgc/macros.h"

namespace mitto {

class LayoutBox;
class LayoutObject;
class LayoutView;

// CullRectUpdater. Blink keeps the rects from one frame to the next, and
// paints anew only after a scroll of some way, so that more than this may be
// painted. It lives as long as its PaintProperties.
class CullRects {
  CPPGC_STACK_ALLOCATED();

 public:
  // For `root`, the view of the topmost frame of a process, and those in it.
  CullRects(const LayoutView& root, PaintProperties& paint_properties);
  CullRects(const CullRects&) = delete;
  CullRects& operator=(const CullRects&) = delete;
  ~CullRects();

  // PaintInfo::IntersectsCullRect(): whether `object` paints what it has in
  // `rect`, in its own coordinates.
  bool MayPaint(const LayoutObject& object, const PhysicalRect& rect);
  // The same for what is in `container`, where that is before any scroll.
  bool MayPaintIn(const LayoutObject& container, const PhysicalRect& rect);

 private:
  // CullRect, infinite without a rect.
  using CullRect = std::optional<gfx::Rect>;

  struct Layer {
    // Of the box of the layer, and of what is in it.
    CullRect self;
    CullRect contents;
    bool subtree_is_infinite = false;
  };

  const Layer& LayerOf(const LayoutObject& object);
  // UpdateForSelf(), of an `object` with a layer, whose container has `parent`.
  Layer MakeLayer(const LayoutObject& object,
                  const LayoutObject& parent_object,
                  const Layer& parent);
  // CullRect::ApplyPaintPropertiesWithoutExpansion(). False if nothing is left.
  bool ApplyPaintProperties(const PaintProperties::State& source,
                            const PaintProperties::State& destination,
                            CullRect& cull_rect) const;
  // The same into a scroller, with CullRect::ApplyScrollTranslation().
  void ApplyScroll(const LayoutBox& scroller, CullRect& cull_rect);
  // LocalPixelDistanceToExpand().
  int DistanceToExpand(const PaintProperties::TransformNode& transform) const;
  int MinimumDistanceToExpand() const;

  bool Intersects(const CullRect& cull_rect,
                  const PaintProperties::State& of_cull_rect,
                  const PaintProperties::State& of_rect,
                  const PhysicalRect& rect) const;

  const raw_ref<const LayoutView> root_;
  const raw_ref<PaintProperties> paint_properties_;
  const float expansion_ratio_;
  // Nothing here keeps the boxes, which the document does.
  std::unordered_map<const LayoutObject*, Layer> layers_;
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_CULL_RECTS_H_
