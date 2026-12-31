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

#include "mitto/dom/intersection_geometry.h"

#include <algorithm>

#include "base/check.h"
#include "base/check_op.h"
#include "base/numerics/safe_conversions.h"
#include "mitto/dom/box_tree.h"
#include "mitto/dom/document.h"
#include "mitto/dom/element.h"
#include "mitto/dom/frame_places.h"
#include "mitto/dom/node.h"
#include "mitto/dom/target_visibility.h"
#include "mitto/geometry/layout_unit.h"
#include "mitto/layout/adjust_for_absolute_zoom.h"
#include "mitto/layout/casting.h"
#include "mitto/layout/clip_path_clipper.h"
#include "mitto/layout/geometry/box_strut.h"
#include "mitto/layout/geometry/physical_rect.h"
#include "mitto/layout/layout_box.h"
#include "mitto/layout/layout_embedded_content.h"
#include "mitto/layout/layout_inline.h"
#include "mitto/layout/layout_object.h"
#include "mitto/layout/layout_text.h"
#include "mitto/layout/layout_view.h"
#include "mitto/layout/map_coordinates.h"
#include "mitto/layout/map_coordinates_flags.h"
#include "mitto/layout/paint_properties.h"
#include "mitto/layout/svg/layout_svg_root.h"
#include "mitto/layout/svg/svg_markers.h"
#include "mitto/style/computed_style.h"
#include "ui/gfx/geometry/outsets_f.h"
#include "ui/gfx/geometry/quad_f.h"
#include "ui/gfx/geometry/size_f.h"
#include "ui/gfx/geometry/vector2d_f.h"

namespace mitto {

namespace {

// Convert a Length value to physical pixels.
LayoutUnit ComputeMargin(const Length& length,
                         float reference_length,
                         float zoom) {
  if (length.IsPercent()) {
    return LayoutUnit(
        base::saturated_cast<int>(reference_length * length.Percent() / 100.0));
  }
  DCHECK(length.IsFixed());
  return LayoutUnit(length.Pixels() * zoom);
}

// Expand rect by the given margin values.
void ApplyMargin(gfx::RectF& expand_rect,
                 const std::vector<Length>& margin,
                 float zoom,
                 const gfx::SizeF& reference_size) {
  if (margin.empty()) {
    return;
  }
  DCHECK_EQ(margin.size(), 4u);
  expand_rect.Outset(gfx::OutsetsF(PhysicalBoxStrut(
      ComputeMargin(margin[0], reference_size.height(), zoom),
      ComputeMargin(margin[1], reference_size.width(), zoom),
      ComputeMargin(margin[2], reference_size.height(), zoom),
      ComputeMargin(margin[3], reference_size.width(), zoom))));
}

// Returns the root intersect rect for the given root object, before applying
// margins, in the coordinate system of the root object.
//
// https://w3c.github.io/IntersectionObserver/#intersectionobserver-root-intersection-rectangle
gfx::RectF InitializeRootRect(const LayoutBox& root) {
  // TODO(https://github.com/w3c/IntersectionObserver/issues/518):
  // This doesn't strictly conform to the current spec (which says we should use
  // the padding box rect) when there is overflow-clip-margin. We should also
  // consider overflow-clip along only one axis.
  return gfx::RectF(
      (root.IsLayoutView() && !OwnerLayoutBox(To<LayoutView>(root))) ||
              root.GetOverflowClipAxes() == kOverflowClipBothAxis
          ? OverflowClipRect(root)
          : PhysicalBorderBoxRect(root));
}

// Return the bounding box of target in target's own coordinate system.
gfx::RectF InitializeTargetRect(const LayoutObject& target,
                                IntersectionGeometry::Flags flags) {
  if (flags.Has(IntersectionGeometry::Flag::kForFrameViewportIntersection)) {
    // LayoutEmbeddedContent::ReplacedContentRect().
    const auto& box = To<LayoutEmbeddedContent>(target);
    return gfx::RectF(PhysicalRect(PhysicalContentBoxRect(box).offset,
                                   PhysicalSize(box.FrameSize())));
  }
  if (target.IsSVGChild()) {
    return DecoratedBoundingBoxWithMarkers(target);
  }
  if (const auto* const layout_box = DynamicTo<LayoutBox>(target)) {
    PhysicalRect bounds = PhysicalBorderBoxRect(*layout_box);
    // Only use overflow clip rect if we need to use overflow clip edge and
    // overflow clip margin may have an effect, meaning we clip to the overflow
    // clip edge and not something else.
    if (flags.Has(IntersectionGeometry::Flag::kUseOverflowClipEdge) &&
        layout_box->ShouldApplyOverflowClipMargin()) {
      // OverflowClipRect() may be larger than PhysicalBorderBoxRect().
      bounds.Unite(OverflowClipRect(*layout_box));
    }
    return gfx::RectF(bounds);
  }
  if (const auto* const layout_inline = DynamicTo<LayoutInline>(target)) {
    // LayoutInline::LocalBoundingBoxRectF().
    std::vector<gfx::QuadF> quads;
    QuadsInAncestor(*layout_inline, quads, layout_inline);
    if (quads.empty()) {
      return gfx::RectF();
    }
    gfx::RectF result = quads[0].BoundingBox();
    for (const gfx::QuadF& quad : quads) {
      result.Union(quad.BoundingBox());
    }
    return result;
  }
  return gfx::RectF(To<LayoutText>(target).PhysicalLinesBoundingBox());
}

// IntersectionGeometry::GetTargetLayoutObject(): what is hidden has no box, or
// one that only a read of its geometry has given it.
const LayoutObject* GetTargetLayoutObject(const Element& target_element) {
  const LayoutObject* const target =
      target_element.IsConnected() ? target_element.GetLayoutObject() : nullptr;
  if (!target ||
      !(target->IsBoxModelObject() || target->IsText() || target->IsSVG())) {
    return nullptr;
  }
  if (MayBeInHiddenContent(target_element) &&
      IsInHiddenContentCrossingFrames(const_cast<Element&>(target_element))) {
    return nullptr;
  }
  return target;
}

// IntersectionGeometry::GetExplicitRootLayoutObject().
const LayoutObject* GetExplicitRootLayoutObject(const Node& root_node) {
  if (!root_node.IsConnected()) {
    return nullptr;
  }
  if (root_node.IsDocumentNode()) {
    return static_cast<const Document&>(root_node).GetLayoutView();
  }
  return root_node.GetLayoutObject();
}

IntersectionGeometry::RootGeometry MakeRootGeometry(
    const LayoutObject& root,
    const std::vector<Length>& margin,
    PaintProperties& paint_properties) {
  IntersectionGeometry::RootGeometry geometry;
  // TODO(crbug.com/1456208): Support inline root.
  const auto* const box = DynamicTo<LayoutBox>(root);
  if (!box || !root.GetNode()) {
    return geometry;
  }
  geometry.local_root_rect = InitializeRootRect(*box);
  geometry.pre_margin_size = geometry.local_root_rect.size();
  geometry.zoom = root.Style().EffectiveZoom();
  ApplyMargin(geometry.local_root_rect, margin, geometry.zoom,
              geometry.pre_margin_size);
  geometry.root_to_view_transform = paint_properties.LocalToViewTransform(root);
  return geometry;
}

size_t FirstThresholdGreaterThan(float ratio,
                                 const std::vector<float>& thresholds) {
  size_t result = 0;
  while (result < thresholds.size() && thresholds[result] <= ratio) {
    ++result;
  }
  return result;
}

}  // namespace

IntersectionGeometry::IntersectionGeometry(
    const Node* root_node,
    const Element& target_element,
    const std::vector<Length>& root_margin,
    const std::vector<float>& thresholds,
    const std::vector<Length>& target_margin,
    const std::vector<Length>& scroll_margin,
    Flags flags,
    std::optional<RootGeometry>& root_geometry,
    FramePlaces& places)
    : flags_(flags), root_is_implicit_(!root_node) {
  const RootAndTarget root_and_target(root_node, target_element,
                                      !scroll_margin.empty());
  if (!root_and_target.is_valid) {
    return;
  }

  if (!root_geometry) {
    root_geometry = MakeRootGeometry(*root_and_target.root, root_margin,
                                     places.GetPaintProperties());
  }

  ComputeGeometry(*root_geometry, root_and_target, thresholds, target_margin,
                  scroll_margin, places);
}

IntersectionGeometry::RootAndTarget::RootAndTarget(
    const Node* root_node,
    const Element& target_element,
    bool has_scroll_margin)
    : target(GetTargetLayoutObject(target_element)),
      root(!target     ? nullptr
           : root_node ? GetExplicitRootLayoutObject(*root_node)
                       : FramePlaces::LocalRootView(*target)),
      is_valid(ComputeRelationship(!root_node, has_scroll_margin)) {}

IntersectionGeometry::RootAndTarget::~RootAndTarget() = default;

bool IntersectionGeometry::RootAndTarget::ComputeRelationship(
    bool root_is_implicit,
    bool has_scroll_margin) {
  if (!root || !target || root == target) {
    return false;
  }

  if (&target->GetDocument() != &root->GetDocument()) {
    // The target and the explicit root are required to be in the same frame.
    if (!root_is_implicit) {
      return false;
    }
    if (!has_scroll_margin) {
      // When scroll margins are defined intermediate_scrollers still needs to
      // get populated.
      return true;
    }
  }

  const LayoutObject* container = target;
  while (container != root) {
    if (const auto* const view = DynamicTo<LayoutView>(container)) {
      // We need to jump up the frame tree, to the box of the iframe element,
      // which is not a scroller.
      container = OwnerLayoutBox(*view);
      if (!container) {
        return false;
      }
      continue;
    }

    LayoutObject::AncestorSkipInfo skip_info(root);
    container = container->Container(&skip_info);
    if (!container || skip_info.AncestorSkipped()) {
      // The root is not in the containing block chain of the target.
      return false;
    }

    if (has_scroll_margin && container != root &&
        container->IsScrollContainer()) {
      intermediate_scrollers.push_back(To<LayoutBox>(container));
    }
  }
  return true;
}

void IntersectionGeometry::ComputeGeometry(
    const RootGeometry& root_geometry,
    const RootAndTarget& root_and_target,
    const std::vector<float>& thresholds,
    const std::vector<Length>& target_margin,
    const std::vector<Length>& scroll_margin,
    FramePlaces& places) {
  CHECK_GE(thresholds.size(), 1u);
  did_compute_geometry_ = true;

  PaintProperties& paint_properties = places.GetPaintProperties();
  const LayoutObject& root = *root_and_target.root;
  const LayoutObject& target = *root_and_target.target;

  // Initially:
  //   target_rect_ is in target's coordinate system
  //   root_rect_ is in root's coordinate system
  target_rect_ = InitializeTargetRect(target, flags_);
  // One without an area stays so whatever margin there is around it.
  const bool target_is_empty = target_rect_.IsEmpty();
  ApplyMargin(target_rect_, target_margin, root_geometry.zoom,
              root_geometry.pre_margin_size);
  root_rect_ = root_geometry.local_root_rect;

  // We have to map/clip target_rect_ up to the root, so we begin with the
  // intersection rect in target's coordinate system. After ClipToRoot, it will
  // be in root's coordinate system.
  intersection_rect_ = target_rect_;
  const bool does_intersect =
      ClipToRoot(root_and_target, scroll_margin, places);

  target_rect_ =
      paint_properties.LocalToViewTransform(target).MapRect(target_rect_);

  if (!does_intersect) {
    intersection_rect_ = gfx::RectF();
    // Nothing asks for it then.
    unclipped_intersection_rect_ = gfx::RectF();
  } else if (root_is_implicit_) {
    // Generate matrix to transform from the space of the implicit root to the
    // absolute coordinates of the target document.
    const auto& root_view = To<LayoutView>(root);
    gfx::Transform view_to_page =
        paint_properties.ViewToAncestorViewTransform(*target.View(), root_view);
    if (const FramePlaces::Place* const place = places.PlaceOf(root_view)) {
      view_to_page.PostConcat(place->main_frame_transform);
    }
    const gfx::Transform matrix = view_to_page.InverseOrIdentity();
    intersection_rect_ =
        matrix.ProjectQuad(gfx::QuadF(intersection_rect_)).BoundingBox();
    if (flags_.Has(Flag::kForFrameViewportIntersection)) {
      unclipped_intersection_rect_ =
          matrix.ProjectQuad(gfx::QuadF(unclipped_intersection_rect_))
              .BoundingBox();
    }
  } else {
    // `intersection_rect_` is in root's coordinate system; map it up to
    // absolute coordinates for target's containing document (which is the same
    // as root's document).
    intersection_rect_ =
        root_geometry.root_to_view_transform.MapRect(intersection_rect_);
  }
  // Map root_rect_ from root's coordinate system to absolute coordinates.
  root_rect_ = root_geometry.root_to_view_transform.MapRect(root_rect_);

  // Some corner cases for threshold index:
  //   - If target rect is zero area, because it has zero width and/or zero
  //     height,
  //     only two states are recognized:
  //     - 0 means not intersecting.
  //     - 1 means intersecting.
  //     No other threshold crossings are possible.
  //   - Otherwise:
  //     - If root and target do not intersect, the threshold index is 0.

  //     - If root and target intersect but the intersection has zero-area
  //       (i.e., they have a coincident edge or corner), we consider the
  //       intersection to have "crossed" a zero threshold, but not crossed
  //       any non-zero threshold.

  if (does_intersect) {
    // One of no width that a transform turns has a bounding box with an area.
    if (target_is_empty || target_rect_.IsEmpty()) {
      intersection_ratio_ = 1;
    } else {
      const float intersection_area = intersection_rect_.size().GetArea();
      const float area_of_interest = target_rect_.size().GetArea();
      intersection_ratio_ = std::min(intersection_area / area_of_interest, 1.f);
    }
    threshold_index_ =
        FirstThresholdGreaterThan(intersection_ratio_, thresholds);
  }
  if (IsIntersecting() && flags_.Has(Flag::kShouldComputeVisibility)) {
    is_visible_ = IsTargetVisible(target, target_rect_, places);
  }

  if (flags_.Has(Flag::kForFrameViewportIntersection)) {
    return;
  }
  // This must be the last step after all calculations in zoomed coordinates.
  AdjustForAbsoluteZoom::AdjustRectMaybeExcludingCSSZoom(target_rect_, target);
  AdjustForAbsoluteZoom::AdjustRectMaybeExcludingCSSZoom(intersection_rect_,
                                                         target);
  AdjustForAbsoluteZoom::AdjustRectMaybeExcludingCSSZoom(root_rect_, root);
}

bool IntersectionGeometry::ClipToRoot(const RootAndTarget& root_and_target,
                                      const std::vector<Length>& scroll_margin,
                                      FramePlaces& places) {
  // TODO(crbug.com/1456208): Support inline root.
  const auto* const root = DynamicTo<LayoutBox>(root_and_target.root);
  if (!root) {
    return false;
  }

  const LayoutObject* target = root_and_target.target;
  bool ignore_local_clip_path = false;
  // Apply clip and scroll margin for each intermediate scroller.
  for (const cppgc::Member<const LayoutBox>& scroller :
       root_and_target.intermediate_scrollers) {
    gfx::RectF scroller_rect(OverflowClipRect(*scroller));
    if (const std::optional<gfx::RectF> clip_path_box =
            LocalClipPathBoundingBox(*scroller)) {
      scroller_rect.Intersect(*clip_path_box);
    }
    if (!ApplyClip(*target, *scroller, *scroller, scroller_rect, scroll_margin,
                   ignore_local_clip_path, places)) {
      return false;
    }
    target = scroller.Get();
    // We have already applied clip-path on scroller (now target) above, so we
    // don't need to apply clip-path on target in the next ApplyClip().
    ignore_local_clip_path = true;
  }

  if (const auto* const root_view = DynamicTo<LayoutView>(root);
      root_is_implicit_ && root_view && places.PlaceOf(*root_view)) {
    if (!root_and_target.intermediate_scrollers.empty()) {
      // Blink's `local_ancestor` is still the last scroller here, so that what
      // shows in it counts as a rect of the main frame, and once more less its
      // scroll offset (https://crbug.com/462704277).
      const LayoutBox& scroller =
          *root_and_target.intermediate_scrollers.back();
      return ApplyClip(scroller, scroller, *root, root_rect_, scroll_margin,
                       ignore_local_clip_path, places);
    }
    return ApplyClipOfRemoteRoot(*target, *root_view, ignore_local_clip_path,
                                 places);
  }
  return ApplyClip(*target, *root, *root, root_rect_, scroll_margin,
                   ignore_local_clip_path, places);
}

bool IntersectionGeometry::ApplyClip(const LayoutObject& target,
                                     const LayoutBox& local_ancestor,
                                     const LayoutBox& root,
                                     gfx::RectF root_clip_rect,
                                     const std::vector<Length>& scroll_margin,
                                     bool ignore_local_clip_path,
                                     FramePlaces& places) {
  PaintProperties& paint_properties = places.GetPaintProperties();
  VisualRectFlags flags = {VisualRectFlag::kEdgeInclusive};
  if (ignore_local_clip_path) {
    flags.Put(VisualRectFlag::kIgnoreLocalClipPath);
  }

  // Map and clip rect into root element coordinates.
  if (!paint_properties.MapToVisualRectInAncestorSpace(
          target, local_ancestor, intersection_rect_, flags,
          OverflowForFilters(places))) {
    return false;
  }
  if (local_ancestor.IsScrollContainer()) {
    // Convert the rect from the scrolling contents space to the border box
    // space.
    intersection_rect_.Offset(
        -gfx::Vector2dF(ScrolledContentOffset(local_ancestor)));
  } else if (const auto* const svg_root =
                 DynamicTo<LayoutSVGRoot>(local_ancestor)) {
    // In case the ancestor in an SVG element with a viewbox property we need to
    // convert the child's coordinates to the SVG coordinates
    intersection_rect_ =
        paint_properties.ReplacedContentTransform(*svg_root).MapRect(
            intersection_rect_);
  }
  if (root.IsScrollContainer()) {
    // If the root is scrollable, apply the scroll margin to inflate the
    // root_clip_rect.
    ApplyMargin(root_clip_rect, scroll_margin, root.Style().EffectiveZoom(),
                root_clip_rect.size());
  }

  unclipped_intersection_rect_ = intersection_rect_;
  return intersection_rect_.InclusiveIntersect(root_clip_rect);
}

bool IntersectionGeometry::ApplyClipOfRemoteRoot(const LayoutObject& target,
                                                 const LayoutView& root,
                                                 bool ignore_local_clip_path,
                                                 FramePlaces& places) {
  PaintProperties& paint_properties = places.GetPaintProperties();
  VisualRectFlags flags = {VisualRectFlag::kEdgeInclusive};
  if (ignore_local_clip_path) {
    flags.Put(VisualRectFlag::kIgnoreLocalClipPath);
  }

  // LayoutObject::MapToVisualRectInAncestorSpace() without an ancestor, which
  // takes one frame after the other.
  const LayoutObject* object = &target;
  const LayoutView* view = target.View();
  PhysicalRect rect;
  while (true) {
    if (!paint_properties.MapToVisualRectInAncestorSpace(
            *object, *view, intersection_rect_, flags,
            OverflowForFilters(places))) {
      return false;
    }
    intersection_rect_.Offset(-gfx::Vector2dF(ScrolledContentOffset(*view)));
    rect = PhysicalRect::EnclosingRect(intersection_rect_);
    if (view == &root) {
      break;
    }
    // LayoutView::ViewRect().
    if (!rect.InclusiveIntersect(PhysicalBorderBoxRect(*view))) {
      return false;
    }
    // Frames are painted at rounded-int position. Since we cannot efficiently
    // compute the subpixel offset of painting at this point in a a bottom-up
    // walk, round to the enclosing int rect, which will enclose the actual
    // visible rect.
    rect.ExpandEdgesToPixelBoundaries();
    const LayoutBox* const owner = OwnerLayoutBox(*view);
    rect.Move(PhysicalContentBoxRect(*owner).offset);
    intersection_rect_ = gfx::RectF(rect);
    object = owner;
    view = owner->View();
    flags.Remove(VisualRectFlag::kIgnoreLocalClipPath);
  }

  // LocalFrameView::MapToVisualRectInRemoteRootFrame().
  const FramePlaces::Place& place = *places.PlaceOf(root);
  if (!rect.InclusiveIntersect(PhysicalRect(place.main_frame_intersection))) {
    return false;
  }
  const auto to_page = [&place](const PhysicalRect& each) {
    return PhysicalRect::EnclosingRect(
        place.main_frame_transform.MapRect(gfx::RectF(each)));
  };
  unclipped_intersection_rect_ = gfx::RectF(to_page(rect));

  // We still need to apply the remote main frame's overflow clip here. A root
  // margin cannot be applied to it, which is disallowed for implicit-root
  // cross-origin observation.
  if (place.viewport_intersection.IsEmpty()) {
    return false;
  }
  // Map the clip from the coordinate system of the local root frame to the
  // coordinate system of the remote main frame.
  const gfx::Rect clip_rect =
      ToPixelSnappedRect(to_page(PhysicalRect(place.viewport_intersection)));
  intersection_rect_ = unclipped_intersection_rect_;
  return intersection_rect_.InclusiveIntersect(gfx::RectF(clip_rect));
}

InkOverflow* IntersectionGeometry::OverflowForFilters(
    FramePlaces& places) const {
  return flags_.Has(Flag::kRespectFilters) ? &places.GetInkOverflow() : nullptr;
}

}  // namespace mitto
