// Where a mouse event's point is in its target's box, as Blink's
// MouseEvent::ComputeRelativePosition() works out offsetX and offsetY, for
// the class of mouse events to give them. The target's document is brought
// up to date first, as there.
//
// Upstream: third_party/blink/renderer/core/events/mouse_event.cc

#ifndef MITTO_DOM_MOUSE_EVENT_GEOMETRY_H_
#define MITTO_DOM_MOUSE_EVENT_GEOMETRY_H_

#include <optional>

#include "ui/gfx/geometry/point_f.h"

namespace mitto {

class Node;

// The point at `client_point`, in CSS pixels of the viewport, from the
// padding box of `target`'s box, in CSS pixels and not yet rounded, as
// offsetX() and offsetY() round it; null where `target` has no box, for which
// they are the event's page coordinates.
std::optional<gfx::PointF> MouseEventOffsetInTarget(
    Node& target,
    const gfx::PointF& client_point);

}  // namespace mitto

#endif  // MITTO_DOM_MOUSE_EVENT_GEOMETRY_H_
