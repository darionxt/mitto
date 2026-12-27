// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/layout/svg/svg_content_container.h
// Upstream: third_party/blink/renderer/core/layout/svg/svg_content_container.cc

#ifndef MITTO_LAYOUT_SVG_SVG_CONTENT_CONTAINER_H_
#define MITTO_LAYOUT_SVG_SVG_CONTENT_CONTAINER_H_

#include "mitto/layout/hit_test_phase.h"
#include "mitto/layout/layout_object_child_list.h"
#include "mitto/layout/svg/svg_layout_info.h"
#include "ui/gfx/geometry/rect_f.h"
#include "v8/include/cppgc/macros.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

class HitTestLocation;
class HitTestResult;
class LayoutObject;

// Content representation for an SVG container. Wraps a LayoutObjectChildList
// with additional state related to the children of the container. Used by
// <svg>, <g> etc.
class SVGContentContainer {
  CPPGC_DISALLOW_NEW();

 public:
  static bool IsChildAllowed(const LayoutObject& child);
  // Whether the boxes of `child` count for those of the container around it.
  static bool HasValidBoundingBoxForContainer(const LayoutObject& child);

  SVGLayoutResult Layout(const SVGLayoutInfo& layout_info);
  // Hit tests the boxes in it, at a location in the coordinates in it.
  bool HitTest(HitTestResult& result,
               const HitTestLocation& location,
               HitTestPhase phase) const;

  const gfx::RectF& ObjectBoundingBox() const { return object_bounding_box_; }
  bool ObjectBoundingBoxValid() const { return object_bounding_box_valid_; }
  const gfx::RectF& DecoratedBoundingBox() const {
    return decorated_bounding_box_;
  }
  void MarkBoundsDirtyFromRemovedChild() {
    bounds_dirty_from_removed_child_ = true;
  }
  gfx::RectF ComputeStrokeBoundingBox() const;

  LayoutObjectChildList& Children() { return children_; }
  const LayoutObjectChildList& Children() const { return children_; }

  void Trace(cppgc::Visitor* visitor) const;

 private:
  bool UpdateBoundingBoxes();

  LayoutObjectChildList children_;

  gfx::RectF object_bounding_box_;
  gfx::RectF decorated_bounding_box_;

  bool object_bounding_box_valid_ = false;
  bool bounds_dirty_from_removed_child_ = false;
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_SVG_SVG_CONTENT_CONTAINER_H_
