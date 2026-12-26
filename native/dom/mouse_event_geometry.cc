// Copyright (C) 2001 Peter Kelly (pmk@post.com)
// Copyright (C) 2001 Tobias Anton (anton@stud.fbi.fh-darmstadt.de)
// Copyright (C) 2006 Samuel Weinig (sam.weinig@gmail.com)
// Copyright (C) 2003, 2005, 2006, 2008 Apple Inc. All rights reserved.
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
#include "mitto/layout/adjust_for_absolute_zoom.h"
#include "mitto/layout/layout_object.h"
#include "mitto/layout/map_coordinates.h"
#include "mitto/style/computed_style.h"

namespace mitto {

std::optional<gfx::PointF> MouseEventOffsetInTarget(
    Node& target,
    const gfx::PointF& client_point) {
  // Must have an updated layout tree for this math to work correctly.
  // Document::UpdateStyleAndLayoutForNode() skips a node outside the document.
  if (target.IsConnected()) {
    target.GetDocument().UpdateStyleAndLayout();
  }

  // FindTargetLayoutObject(): the outermost svg of an element of SVG, which is
  // the closest box of CSS.
  const LayoutObject* layout_object = target.GetLayoutObject();
  while (layout_object && layout_object->IsSVGChild()) {
    layout_object = layout_object->Parent();
  }
  if (!layout_object) {
    return std::nullopt;
  }

  // InitCoordinates() keeps the point in layout's units.
  const float zoom_factor =
      AdjustForAbsoluteZoom::GetAbsoluteZoom(*layout_object);
  gfx::PointF absolute_location = client_point;
  absolute_location.Scale(zoom_factor);

  // Adjust offsetLocation to be relative to the target's padding box.
  gfx::PointF local_pos =
      AbsoluteToLocalPoint(*layout_object, absolute_location);

  // Adding this here to address crbug.com/570666. Basically we'd like to
  // find the local coordinates relative to the padding box not the border
  // box.
  if (layout_object->IsBoxModelObject()) {
    // LayoutBoxModelObject::BorderOutsets().
    const ComputedStyle& style = layout_object->Style();
    local_pos.Offset(-LayoutUnit(style.BorderLeftWidth()).ToFloat(),
                     -LayoutUnit(style.BorderTopWidth()).ToFloat());
  }

  const float inverse_zoom_factor = 1 / zoom_factor;
  return gfx::PointF(local_pos.x() * inverse_zoom_factor,
                     local_pos.y() * inverse_zoom_factor);
}

}  // namespace mitto
