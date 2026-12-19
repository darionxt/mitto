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
  target.GetDocument().UpdateStyleAndLayout();

  // FindTargetLayoutObject(): an element of SVG goes to its outermost svg,
  // which its box is in, once the elements in an svg have boxes.
  const LayoutObject* const layout_object = target.GetLayoutObject();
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
