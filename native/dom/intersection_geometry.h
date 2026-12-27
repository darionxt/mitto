// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// How much of an element shows in another box or in the viewport, which an
// intersection observer goes by.
//
// Upstream: third_party/blink/renderer/core/intersection_observer/intersection_geometry.h
// Upstream: third_party/blink/renderer/core/intersection_observer/intersection_geometry.cc

#ifndef MITTO_DOM_INTERSECTION_GEOMETRY_H_
#define MITTO_DOM_INTERSECTION_GEOMETRY_H_

#include <stddef.h>

#include <optional>
#include <vector>

#include "mitto/dom/heap_value_vector.h"
#include "mitto/style/length.h"
#include "ui/gfx/geometry/rect_f.h"
#include "ui/gfx/geometry/transform.h"
#include "v8/include/cppgc/macros.h"
#include "v8/include/cppgc/member.h"

namespace mitto {

class Element;
class LayoutBox;
class LayoutObject;
class Node;
class PaintProperties;

// Computes the intersection between an ancestor (root) node and a descendant
// (target) element, with overflow and CSS clipping applied. Without a root node
// it is that of the target with the viewport of the outermost document, which
// is the implicit root.
//
// The boxes of the documents have to be up to date. Blink takes some of it from
// the last time where only something has scrolled, which gives the same.
class IntersectionGeometry {
  CPPGC_STACK_ALLOCATED();

 public:
  // What the targets of one observer share, which the first of them works out.
  struct RootGeometry {
    // The root object's content rect in the root object's own coordinate
    // system, with the root margin.
    gfx::RectF local_root_rect;
    gfx::Transform root_to_view_transform;
  };

  // A margin has no value, or one for each side from the top on: a fixed one or
  // a percentage of the size of what it is around. `root_geometry` is worked
  // out if it is nullopt.
  IntersectionGeometry(const Node* root,
                       const Element& target,
                       const std::vector<Length>& root_margin,
                       const std::vector<float>& thresholds,
                       const std::vector<Length>& scroll_margin,
                       std::optional<RootGeometry>& root_geometry,
                       PaintProperties& paint_properties);

  // In CSS pixels in the viewport of the target's document, but the root's,
  // which is in that of its own.
  const gfx::RectF& TargetRect() const { return target_rect_; }
  const gfx::RectF& IntersectionRect() const { return intersection_rect_; }
  const gfx::RectF& RootRect() const { return root_rect_; }

  double IntersectionRatio() const { return intersection_ratio_; }
  size_t ThresholdIndex() const { return threshold_index_; }

  // False where the target cannot be in the root, or one of them has no box.
  bool DidComputeGeometry() const { return did_compute_geometry_; }
  bool IsIntersecting() const { return threshold_index_ > 0; }

 private:
  struct RootAndTarget {
    CPPGC_STACK_ALLOCATED();

   public:
    RootAndTarget(const Node* root_node,
                  const Element& target_element,
                  bool has_scroll_margin);
    RootAndTarget(const RootAndTarget&) = delete;
    RootAndTarget& operator=(const RootAndTarget&) = delete;
    ~RootAndTarget();

    const LayoutObject* target;
    const LayoutObject* root;
    // This is collected only with a scroll margin.
    HeapValueVector<cppgc::Member<const LayoutBox>> intermediate_scrollers;
    // Whether `target` is in `root`'s chain of containing blocks, or in a frame
    // of the implicit root. It comes after what finding out fills.
    bool is_valid;

   private:
    bool ComputeRelationship(bool root_is_implicit, bool has_scroll_margin);
  };

  void ComputeGeometry(const RootGeometry& root_geometry,
                       const RootAndTarget& root_and_target,
                       const std::vector<float>& thresholds,
                       const std::vector<Length>& scroll_margin,
                       PaintProperties& paint_properties);
  // Map intersection_rect_ from the coordinate system of the target to the
  // coordinate system of the root, applying intervening clips. False if they
  // leave nothing, not even an edge.
  bool ClipToRoot(const RootAndTarget& root_and_target,
                  const std::vector<Length>& scroll_margin,
                  PaintProperties& paint_properties);
  bool ApplyClip(const LayoutObject& target,
                 const LayoutBox& root,
                 gfx::RectF root_clip_rect,
                 const std::vector<Length>& scroll_margin,
                 bool ignore_local_clip_path,
                 PaintProperties& paint_properties);

  const bool root_is_implicit_;
  gfx::RectF target_rect_;
  gfx::RectF intersection_rect_;
  gfx::RectF root_rect_;
  double intersection_ratio_ = 0;
  size_t threshold_index_ = 0;
  bool did_compute_geometry_ = false;
};

}  // namespace mitto

#endif  // MITTO_DOM_INTERSECTION_GEOMETRY_H_
