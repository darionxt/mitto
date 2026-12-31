// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Copyright (C) 1998, 1999 Torben Weis <weis@kde.org>
//                     1999 Lars Knoll <knoll@kde.org>
//                     1999 Antti Koivisto <koivisto@kde.org>
//                     2000 Dirk Mueller <mueller@kde.org>
// Copyright (C) 2004, 2005, 2006, 2007, 2008 Apple Inc. All rights reserved.
//           (C) 2006 Graham Dennis (graham.dennis@gmail.com)
//           (C) 2006 Alexey Proskuryakov (ap@nypop.com)
// Copyright (C) 2009 Google Inc. All rights reserved.
// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009 Apple Inc.
//               All rights reserved.
//
// This library is free software; you can redistribute it and/or
// modify it under the terms of the GNU Library General Public
// License as published by the Free Software Foundation; either
// version 2 of the License, or (at your option) any later version.
//
// This library is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
// Library General Public License for more details.
//
// You should have received a copy of the GNU Library General Public License
// along with this library; see the file COPYING.LIB.  If not, write to
// the Free Software Foundation, Inc., 51 Franklin Street, Fifth Floor,
// Boston, MA 02110-1301, USA.
//
// How much of an element shows in another box or in the viewport, which an
// intersection observer goes by.
//
// Upstream: third_party/blink/renderer/core/intersection_observer/intersection_geometry.h
// Upstream: third_party/blink/renderer/core/intersection_observer/intersection_geometry.cc
// Upstream: third_party/blink/renderer/core/frame/local_frame_view.cc
// Upstream: third_party/blink/renderer/core/layout/layout_view.cc

#ifndef MITTO_DOM_INTERSECTION_GEOMETRY_H_
#define MITTO_DOM_INTERSECTION_GEOMETRY_H_

#include <stddef.h>

#include <optional>
#include <vector>

#include "base/containers/enum_set.h"
#include "mitto/dom/heap_value_vector.h"
#include "mitto/style/length.h"
#include "ui/gfx/geometry/rect_f.h"
#include "ui/gfx/geometry/transform.h"
#include "v8/include/cppgc/macros.h"
#include "v8/include/cppgc/member.h"

namespace mitto {

class Element;
class FramePlaces;
class InkOverflow;
class LayoutBox;
class LayoutObject;
class LayoutView;
class Node;

// Computes the intersection between an ancestor (root) node and a descendant
// (target) element, with overflow and CSS clipping applied. Without a root node
// it is that of the target with the viewport of the outermost document, which
// is the implicit root. If that one is another process's, the target's knows
// only what FramePlaces has of it.
//
// The boxes of the documents have to be up to date. Blink takes some of it from
// the last time where only something has scrolled, which gives the same.
class IntersectionGeometry {
  CPPGC_STACK_ALLOCATED();

 public:
  enum class Flag {
    kMinValue,
    // The target holds a frame of another process. Its content box counts, and
    // the rects are in layout's pixels, not in CSS ones.
    kForFrameViewportIntersection = kMinValue,
    // Find out whether the target is visible, which costs much more.
    kShouldComputeVisibility,
    // What the filters around the target draw of it counts, as for the DOM's
    // own observers, and not only where its box is.
    kRespectFilters,
    // The target's box reaches as far as its `overflow-clip-margin` lets its
    // contents show.
    kUseOverflowClipEdge,
    kMaxValue = kUseOverflowClipEdge,
  };
  using Flags = base::EnumSet<Flag>;

  // What the targets of one observer share, which the first of them works out.
  struct RootGeometry {
    // The root object's content rect in the root object's own coordinate
    // system, with the root margin.
    gfx::RectF local_root_rect;
    // The size of the same without it.
    gfx::SizeF pre_margin_size;
    float zoom = 1;
    gfx::Transform root_to_view_transform;
  };

  // A margin has no value, or one for each side from the top on: a fixed one or
  // a percentage of the size of what it is around, or for `target_margin` of
  // that of the root. `root_geometry` is worked out if it is nullopt.
  IntersectionGeometry(const Node* root,
                       const Element& target,
                       const std::vector<Length>& root_margin,
                       const std::vector<float>& thresholds,
                       const std::vector<Length>& target_margin,
                       const std::vector<Length>& scroll_margin,
                       Flags flags,
                       std::optional<RootGeometry>& root_geometry,
                       FramePlaces& places);

  // In CSS pixels in the viewport of the target's document, but the root's,
  // which is in that of its own.
  const gfx::RectF& TargetRect() const { return target_rect_; }
  const gfx::RectF& IntersectionRect() const { return intersection_rect_; }
  const gfx::RectF& RootRect() const { return root_rect_; }
  // What would show if the root itself cut nothing, for a frame's place alone.
  const gfx::RectF& UnclippedIntersectionRect() const {
    return unclipped_intersection_rect_;
  }

  double IntersectionRatio() const { return intersection_ratio_; }
  size_t ThresholdIndex() const { return threshold_index_; }

  // False where the target cannot be in the root, or one of them has no box.
  bool DidComputeGeometry() const { return did_compute_geometry_; }
  bool IsIntersecting() const { return threshold_index_ > 0; }
  // Whether the target intersects, and is painted as it is and beneath nothing,
  // if the flags ask for it.
  bool IsVisible() const { return is_visible_; }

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
                       const std::vector<Length>& target_margin,
                       const std::vector<Length>& scroll_margin,
                       FramePlaces& places);
  // Map intersection_rect_ from the coordinate system of the target to the
  // coordinate system of the root, applying intervening clips. False if they
  // leave nothing, not even an edge.
  bool ClipToRoot(const RootAndTarget& root_and_target,
                  const std::vector<Length>& scroll_margin,
                  FramePlaces& places);
  bool ApplyClip(const LayoutObject& target,
                 const LayoutBox& local_ancestor,
                 const LayoutBox& root,
                 gfx::RectF root_clip_rect,
                 const std::vector<Length>& scroll_margin,
                 bool ignore_local_clip_path,
                 FramePlaces& places);
  // The same for the implicit root of a page whose outermost document is
  // another process's. `root` is the topmost view of the target's.
  bool ApplyClipOfRemoteRoot(const LayoutObject& target,
                             const LayoutView& root,
                             bool ignore_local_clip_path,
                             FramePlaces& places);

  // What filters go by, if they count.
  InkOverflow* OverflowForFilters(FramePlaces& places) const;

  const Flags flags_;
  const bool root_is_implicit_;
  gfx::RectF target_rect_;
  gfx::RectF intersection_rect_;
  gfx::RectF unclipped_intersection_rect_;
  gfx::RectF root_rect_;
  double intersection_ratio_ = 0;
  size_t threshold_index_ = 0;
  bool did_compute_geometry_ = false;
  bool is_visible_ = false;
};

}  // namespace mitto

#endif  // MITTO_DOM_INTERSECTION_GEOMETRY_H_
