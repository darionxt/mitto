// Copyright 2015 The Chromium Authors
// Copyright 2016 The Chromium Authors
// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
//           (C) 2000 Dirk Mueller (mueller@kde.org)
//           (C) 2004 Allan Sandfeld Jensen (kde@carewolf.com)
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2011 Apple Inc.
//               All rights reserved.
// Copyright (C) 2009 Google Inc. All rights reserved.
// Copyright (C) 2009 Torch Mobile Inc. All rights reserved.
//               (http://www.torchmobile.com/)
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
// Copyright (C) 2006, 2007, 2008, 2009, 2010, 2011, 2012 Apple Inc. All rights
// reserved.
//
// Portions are Copyright (C) 1998 Netscape Communications Corporation.
//
// Other contributors:
//   Robert O'Callahan <roc+@cs.cmu.edu>
//   David Baron <dbaron@dbaron.org>
//   Christian Biesinger <cbiesinger@web.de>
//   Randall Jesup <rjesup@wgate.com>
//   Roland Mainz <roland.mainz@informatik.med.uni-giessen.de>
//   Josh Soref <timeless@mac.com>
//   Boris Zbarsky <bzbarsky@mit.edu>
//
// This library is free software; you can redistribute it and/or
// modify it under the terms of the GNU Lesser General Public
// License as published by the Free Software Foundation; either
// version 2.1 of the License, or (at your option) any later version.
//
// This library is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
// Lesser General Public License for more details.
//
// You should have received a copy of the GNU Lesser General Public
// License along with this library; if not, write to the Free Software
// Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA 02110-1301, USA
//
// Alternatively, the contents of this file may be used under the terms
// of either the Mozilla Public License Version 1.1, found at
// http://www.mozilla.org/MPL/ (the "MPL") or the GNU General Public
// License Version 2.0, found at http://www.fsf.org/copyleft/gpl.html
// (the "GPL"), in which case the provisions of the MPL or the GPL are
// applicable instead of those above.  If you wish to allow use of your
// version of this file only under the terms of one of those two
// licenses (the MPL or the GPL) and not to allow others to use your
// version of this file under the LGPL, indicate your decision by
// deletingthe provisions above and replace them with the notice and
// other provisions required by the MPL or the GPL, as the case may be.
// If you do not delete the provisions above, a recipient may use your
// version of this file under any of the LGPL, the MPL or the GPL.
//
// The spaces that Chrome paints boxes in, and the clips that it paints them
// through, for what maps coordinates by them: Blink's paint property trees.
//
// Upstream: third_party/blink/renderer/core/paint/paint_property_tree_builder.cc
// Upstream: third_party/blink/renderer/core/paint/paint_property_tree_builder.h
// Upstream: third_party/blink/renderer/platform/graphics/paint/geometry_mapper.cc
// Upstream: third_party/blink/renderer/platform/graphics/paint/geometry_mapper.h
// Upstream: third_party/blink/renderer/platform/graphics/paint/geometry_mapper_transform_cache.cc
// Upstream: third_party/blink/renderer/platform/graphics/paint/geometry_mapper_transform_cache.h
// Upstream: third_party/blink/renderer/core/layout/layout_object.cc
// Upstream: third_party/blink/renderer/core/layout/layout_view.cc
// Upstream: third_party/blink/renderer/core/paint/paint_layer_clipper.cc
// Upstream: third_party/blink/renderer/platform/graphics/paint/clip_paint_property_node.h
// Upstream: third_party/blink/renderer/platform/graphics/paint/effect_paint_property_node.h

#ifndef MITTO_LAYOUT_PAINT_PROPERTIES_H_
#define MITTO_LAYOUT_PAINT_PROPERTIES_H_

#include <deque>
#include <optional>
#include <unordered_map>

#include "base/memory/raw_ptr.h"
#include "mitto/geometry/physical_offset.h"
#include "mitto/layout/geometry/physical_rect.h"
#include "mitto/layout/map_coordinates_flags.h"
#include "ui/gfx/geometry/rect_f.h"
#include "ui/gfx/geometry/transform.h"
#include "v8/include/cppgc/macros.h"

namespace mitto {

class InkOverflow;
class LayoutBox;
class LayoutBoxModelObject;
class LayoutObject;
class LayoutSVGRoot;
class LayoutView;

// LocalFrame::OwnerLayoutObject(): the box of the element that holds the frame
// of `view`'s document, or null for the outermost document.
const LayoutBox* OwnerLayoutBox(const LayoutView& view);

// EffectPaintPropertyNode::HasFilterThatMovesPixels(), of the node that a box
// has for its filters and its reflection.
bool MovesPixelsByFilter(const LayoutObject& object);

// Blink makes the property trees of all boxes before it paints them. A Page
// paints nothing, so this makes the part of them that something asks for: that
// of a box and of those around it, through the frames that hold its document.
// It keeps them for the next box, so it lives while no layout changes, no
// style and no scroll offset. Only what moves or cuts a rect is here.
//
// Mapping by them differs from map_coordinates.h, which goes from container to
// container as Blink does where it has no property trees: a rect is moved in
// one go, each clip on its own, and a box that is transformed, or that isolates
// what is in it, starts on a whole pixel.
class PaintProperties {
  CPPGC_STACK_ALLOCATED();

 public:
  // TransformPaintPropertyNode, with its GeometryMapperTransformCache.
  struct TransformNode {
    raw_ptr<const TransformNode> parent = nullptr;
    // To the space of the parent, with the origin applied.
    gfx::Transform matrix;
    bool flattens_inherited_transform = false;

    // The nearest ancestor, or the node itself, that is not known to be in one
    // plane with its parent, and the transforms to it and from it.
    raw_ptr<const TransformNode> plane_root = nullptr;
    gfx::Transform to_plane_root;
    gfx::Transform from_plane_root;

    // To the root. The projection is nullopt where the plane is seen from its
    // edge.
    struct ScreenTransform {
      gfx::Transform to_screen;
      std::optional<gfx::Transform> projection_from_screen;
    };
    mutable std::optional<ScreenTransform> screen_transform;
  };

  // ClipPaintPropertyNode, whose rect is LayoutClipRect().
  struct ClipNode {
    raw_ptr<const ClipNode> parent = nullptr;
    raw_ptr<const TransformNode> local_transform_space = nullptr;
    gfx::RectF rect;
    // PixelMovingFilter(): the box whose filter moves what the clips below this
    // one leave. Such a clip cuts nothing itself.
    CPPGC_PLUGIN_IGNORE("The document holds the boxes.")
    raw_ptr<const LayoutObject> filter = nullptr;
    PhysicalOffset filter_paint_offset;
  };

  // PropertyTreeState, and where a box is in it.
  struct State {
    raw_ptr<const TransformNode> transform = nullptr;
    raw_ptr<const ClipNode> clip = nullptr;
    PhysicalOffset paint_offset;
  };

  // Which nodes of ObjectPaintProperties a box has, for what asks how it came
  // to be where it is.
  struct Nodes {
    // PaintOffsetTranslation(), without that of a sticky box: how far the space
    // of the box starts from the corner of the one around it.
    std::optional<gfx::Vector2d> paint_offset_translation;
    // TransformIsolationNode().
    bool isolates = false;
    // OverflowClip().
    bool clips_overflow = false;
  };

  PaintProperties();
  PaintProperties(const PaintProperties&) = delete;
  PaintProperties& operator=(const PaintProperties&) = delete;
  ~PaintProperties();

  // FragmentData::PaintOffset() alone, without the clips, which it does not go
  // by and which can cost much more.
  static PhysicalOffset PaintOffsetOf(const LayoutObject& object);

  // FragmentData::LocalBorderBoxProperties() and PaintOffset(): what `object`
  // itself is painted in.
  const State& LocalBorderBox(const LayoutObject& object);
  // FragmentData::ContentsProperties(): what the boxes in `object` are, if it
  // contains them. The paint offset is that of its border box.
  const State& Contents(const LayoutObject& object);
  const Nodes& NodesOf(const LayoutObject& object);

  // LayoutObject::MapToVisualRectInAncestorSpace() with kUseGeometryMapper:
  // what of `rect`, in the coordinates of `object`, shows in those of the
  // contents of `ancestor`, which may be in a document around that of `object`.
  // False where a clip on the way takes it all. With `ink_overflow` it is what
  // the filters on the way make of the rect, as without kIgnoreFilters.
  bool MapToVisualRectInAncestorSpace(const LayoutObject& object,
                                      const LayoutBoxModelObject& ancestor,
                                      gfx::RectF& rect,
                                      VisualRectFlags visual_rect_flags,
                                      InkOverflow* ink_overflow = nullptr);

  // PaintLayerClipper::CalculateBackgroundClipRectInternal() with
  // kIgnoreOverflowClip: the clips of the boxes around `object`, and its own
  // but for that of its overflow, in the coordinates of the box `container`
  // around it, whose clips don't count. nullopt for none. For a box that clips
  // its overflow it is what of its visual overflow they leave, outside of which
  // nothing in it paints. It goes by the first fragment of each box.
  std::optional<PhysicalRect> ClipRectInContainer(const LayoutObject& object,
                                                  const LayoutObject& container,
                                                  InkOverflow& ink_overflow);

  // The transform from the coordinates of `object` to those of the view of its
  // document, as LayoutObject::MapLocalToAncestor() with kUseGeometryMapper
  // gives it.
  gfx::Transform LocalToViewTransform(const LayoutObject& object);
  // The transform from the coordinates of a view to those of `ancestor`, the
  // view of a document around it or itself, as LayoutView::MapAncestorToLocal()
  // with kUseGeometryMapper and kTraverseDocumentBoundaries inverts it. Unlike
  // what is in the view, it starts between two pixels where its frame's box
  // does.
  gfx::Transform ViewToAncestorViewTransform(const LayoutView& view,
                                             const LayoutView& ancestor);
  // Whether between `object` and `view`, that of its document or one around
  // that, nothing but 2D translations and proportional enlargements transforms
  // it, as LayoutObject::HasDistortingVisualEffects() asks.
  bool IsOnlyMovedOrEnlargedIn(const LayoutObject& object,
                               const LayoutView& view);
  // ObjectPaintProperties::ReplacedContentTransform(): from the coordinates of
  // what is in an outermost svg to those that it is painted in itself.
  gfx::Transform ReplacedContentTransform(const LayoutSVGRoot& svg_root);

  // GeometryMapper::SourceToDestinationProjection(), or nullopt where
  // `destination` cannot be seen from its front.
  std::optional<gfx::Transform> SourceToDestinationProjection(
      const TransformNode& source,
      const TransformNode& destination) const;
  // GeometryMapper::SourceToDestinationRect(): `rect` of the space of `source`
  // in that of `destination`, or `rect` itself if nothing leads back from the
  // screen to that, as after `scale(0)`.
  gfx::RectF MapRect(const TransformNode& source,
                     const TransformNode& destination,
                     const gfx::RectF& rect) const;
  // GeometryMapper::LocalToAncestorClipRect(): what the clips between
  // `ancestor` and `local` leave, in the space of `ancestor`, or nullopt for no
  // clip.
  std::optional<gfx::RectF> ClipRectBelow(const State& local,
                                          const State& ancestor) const;
  // GeometryMapper::LocalToAncestorVisualRect(): what of `rect`, in the space
  // that `object` is painted in, shows in that of `view`, the view of its
  // document or of one around it, with what the filters on the way make of it.
  gfx::RectF VisualRectIn(const LayoutView& view,
                          const LayoutObject& object,
                          gfx::RectF rect,
                          InkOverflow& ink_overflow);

 private:
  // PaintPropertyTreeBuilderFragmentContext, as it is for the children of a
  // box.
  struct Context {
    State current;
    State absolute_position;
    State fixed_position;
    bool should_flatten_inherited_transform = true;
  };

  struct Box {
    State local_border_box;
    State contents;
    // ObjectPaintProperties::ClipPathClip().
    raw_ptr<const ClipNode> clip_path_clip = nullptr;
    Nodes nodes;
    Context context_for_children;
  };

  const Box& BoxOf(const LayoutObject& object);
  // FragmentPaintPropertyTreeBuilder::UpdateForSelf() and UpdateForChildren().
  Box MakeBox(const LayoutObject& object, Context context);
  // PaintPropertyTreeBuilder::SetupContextForFrame(), for the document whose
  // frame `owner` holds, or for the outermost one.
  Context ContextForFrame(const LayoutBox* owner);

  const TransformNode* AddTransform(const TransformNode* parent,
                                    const gfx::Transform& matrix,
                                    bool flattens_inherited_transform);
  const ClipNode* AddClip(const State& state, const gfx::RectF& rect);

  const TransformNode& root_transform() const { return transforms_.front(); }
  // GeometryMapperTransformCache::UpdateScreenTransform().
  const TransformNode::ScreenTransform& ScreenTransformOf(
      const TransformNode& node) const;
  // GeometryMapper::LocalToAncestorClipRect(), or nullopt for no clip.
  std::optional<gfx::RectF> LocalToAncestorClipRect(
      const ClipNode* descendant_clip,
      const State& ancestor,
      VisualRectFlags visual_rect_flags) const;
  // ClipPaintPropertyNode::NearestPixelMovingFilterClip().
  static const ClipNode* NearestFilterClip(const ClipNode* clip);
  // GeometryMapper::LocalToAncestorVisualRect(), with the filters on the way
  // for `ink_overflow`.
  bool MapVisualRect(State local,
                     const State& ancestor,
                     gfx::RectF& rect,
                     VisualRectFlags visual_rect_flags,
                     InkOverflow* ink_overflow) const;
  // The same without any filter.
  bool LocalToAncestorVisualRect(const State& local,
                                 const State& ancestor,
                                 gfx::RectF& rect,
                                 VisualRectFlags visual_rect_flags) const;

  bool makes_clips_ = true;
  // Nodes stay where they are while others are added.
  std::deque<TransformNode> transforms_;
  std::deque<ClipNode> clips_;
  CPPGC_PLUGIN_IGNORE("The document holds the boxes.")
  std::unordered_map<const LayoutObject*, Box> boxes_;
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_PAINT_PROPERTIES_H_
