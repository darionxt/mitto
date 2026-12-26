// Copyright (C) 2001 Peter Kelly (pmk@post.com)
// Copyright (C) 2001 Tobias Anton (anton@stud.fbi.fh-darmstadt.de)
// Copyright (C) 2006 Samuel Weinig (sam.weinig@gmail.com)
// Copyright (C) 2003, 2005, 2006, 2008 Apple Inc. All rights reserved.
// Copyright (C) 1998, 1999 Torben Weis <weis@kde.org>
//                     1999 Lars Knoll <knoll@kde.org>
//                     1999 Antti Koivisto <koivisto@kde.org>
//                     2000 Dirk Mueller <mueller@kde.org>
// Copyright (C) 2004, 2005, 2006, 2007, 2008 Apple Inc. All rights reserved.
//           (C) 2006 Graham Dennis (graham.dennis@gmail.com)
//           (C) 2006 Alexey Proskuryakov (ap@nypop.com)
// Copyright (C) 2009 Google Inc. All rights reserved.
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

#include "mitto/dom/mouse_event_geometry.h"

#include "mitto/dom/document.h"
#include "mitto/dom/node.h"
#include "mitto/dom/style_engine.h"
#include "mitto/dom/svg_element.h"
#include "mitto/dom/window.h"
#include "mitto/layout/layout_box.h"
#include "mitto/layout/layout_object.h"
#include "mitto/layout/layout_view.h"
#include "mitto/layout/map_coordinates.h"
#include "mitto/layout/paint_layer.h"
#include "mitto/layout/scrollable_area.h"
#include "mitto/style/computed_style.h"
#include "ui/gfx/geometry/vector2d_f.h"

namespace mitto {
namespace {

// FindTargetLayoutObject(): an element of SVG goes to its outermost svg, which
// is its closest ancestor with a CSS box. The elements in an svg have no
// layout object here, so the walk is up the tree, and ends at one that has
// none in Blink either, but for a switch, whose other children than the one
// that it chooses pass as well.
const LayoutObject* FindTargetLayoutObject(Node& target) {
  const LayoutObject* const layout_object = target.GetLayoutObject();
  if (layout_object) {
    return layout_object;
  }
  StyleEngine* const engine = target.GetDocument().GetStyleEngine();
  if (!engine) {
    return nullptr;
  }
  for (Node* node = &target; IsSVGElement(node); node = node->ParentNode()) {
    auto& element = static_cast<SVGElement&>(*node);
    if (IsOutermostSVGSVGElement(element)) {
      return element.GetLayoutObject();
    }
    const ComputedStyle* const style = engine->EnsureComputedStyle(element);
    if (!style || !element.LayoutObjectIsNeeded(style->Display())) {
      return nullptr;
    }
  }
  return nullptr;
}

}  // namespace

float LayoutZoomFactor(const Window* window) {
  // The display's scale, which StyleEngine::InitialZoom() is too once a
  // document has its style engine.
  return window && window->GetFrame()
             ? static_cast<float>(window->DevicePixelRatio())
             : 1;
}

gfx::Vector2dF LayoutViewportScrollOffset(const Document& document) {
  const LayoutView* const view = document.GetLayoutView();
  const ScrollableArea* const area = view ? view->GetScrollableArea() : nullptr;
  return area ? area->GetScrollOffset() : gfx::Vector2dF();
}

std::optional<gfx::PointF> MouseEventOffsetInTarget(
    Node& target,
    const gfx::PointF& absolute_location,
    float zoom_factor) {
  // Must have an updated layout tree for this math to work correctly.
  // Document::UpdateStyleAndLayoutForNode() skips a node outside the document.
  if (target.IsConnected()) {
    target.GetDocument().UpdateStyleAndLayout();
  }

  const LayoutObject* const layout_object = FindTargetLayoutObject(target);
  if (!layout_object) {
    return std::nullopt;
  }

  // Adjust offsetLocation to be relative to the target's padding box.
  gfx::PointF local_pos =
      AbsoluteToLocalPoint(*layout_object, absolute_location);

  // Adding this here to address crbug.com/570666. Basically we'd like to
  // find the local coordinates relative to the padding box not the border
  // box.
  if (layout_object->IsBox()) {
    // A table and its cells have the borders that they share.
    const PhysicalBoxStrut borders =
        To<LayoutBox>(*layout_object).BorderOutsets();
    local_pos.Offset(-borders.left.ToFloat(), -borders.top.ToFloat());
  } else if (layout_object->IsBoxModelObject()) {
    // LayoutBoxModelObject::BorderOutsets() of an inline box.
    const ComputedStyle& style = layout_object->Style();
    local_pos.Offset(-LayoutUnit(style.BorderLeftWidth()).ToFloat(),
                     -LayoutUnit(style.BorderTopWidth()).ToFloat());
  }

  const float inverse_zoom_factor = 1 / zoom_factor;
  return gfx::PointF(local_pos.x() * inverse_zoom_factor,
                     local_pos.y() * inverse_zoom_factor);
}

std::optional<gfx::PointF> MouseEventLocationInLayer(
    Node& target,
    const gfx::PointF& page_point,
    float zoom_factor) {
  // Adjust layerLocation to be relative to the layer.
  // FIXME: event.layerX and event.layerY are poorly defined,
  // and probably don't always correspond to PaintLayer offsets.
  // https://bugs.webkit.org/show_bug.cgi?id=21868
  const Node* node = &target;
  while (node && !node->GetLayoutObject()) {
    node = node->ParentNode();
  }
  if (!node) {
    return std::nullopt;
  }

  // EnclosingLayer() and EnclosingSelfPaintingLayer(): the view, at the top,
  // has a layer that paints itself.
  const LayoutObject* layer_object = node->GetLayoutObject();
  while (!HasSelfPaintingLayer(*layer_object) && layer_object->Parent()) {
    layer_object = layer_object->Parent();
  }

  gfx::PointF layer_location = page_point;
  layer_location.Scale(zoom_factor);
  // LocalFrameView::DocumentToFrame().
  layer_location -= LayoutViewportScrollOffset(node->GetDocument());
  layer_location -=
      gfx::Vector2dF(LocalToAbsolutePoint(*layer_object, PhysicalOffset()));
  layer_location.Scale(1 / zoom_factor);
  return layer_location;
}

}  // namespace mitto
