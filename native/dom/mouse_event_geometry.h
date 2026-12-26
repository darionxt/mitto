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
//
// Where a mouse event's point is in its target's box and layer, as Blink's
// MouseEvent::ComputeRelativePosition() works out offsetX and offsetY, and
// layerX and layerY, for MouseEvent to give them. The target's document is
// brought up to date first, as there.
//
// Upstream: third_party/blink/renderer/core/events/mouse_event.cc
// Upstream: third_party/blink/renderer/core/frame/local_frame_view.cc

#ifndef MITTO_DOM_MOUSE_EVENT_GEOMETRY_H_
#define MITTO_DOM_MOUSE_EVENT_GEOMETRY_H_

#include <optional>

#include "ui/gfx/geometry/point_f.h"
#include "ui/gfx/geometry/vector2d_f.h"

namespace mitto {

class Document;
class Node;
class Window;

// The zoom between CSS pixels and layout's units in `window`'s frame, which is
// 1 for a window without one or for none.
float LayoutZoomFactor(const Window* window);

// How far the layout viewport of `document` has scrolled, in layout's units, as
// its last layout left it: Blink asks for none here either.
gfx::Vector2dF LayoutViewportScrollOffset(const Document& document);

// The point at `absolute_location`, in layout's units of the viewport, from
// the padding box of `target`'s box, divided by `zoom_factor` and not yet
// rounded, as offsetX() and offsetY() round it; null where `target` has no
// box, for which they are the event's page coordinates.
std::optional<gfx::PointF> MouseEventOffsetInTarget(
    Node& target,
    const gfx::PointF& absolute_location,
    float zoom_factor);

// The point at `page_point`, in CSS pixels of the document, from the corner
// of the layer that paints `target`, or else its nearest ancestor with a box,
// in CSS pixels too, as layerX() and layerY() floor it; null where
// none has a box, for which they are the event's page coordinates too. Layout
// is as MouseEventOffsetInTarget() left it.
std::optional<gfx::PointF> MouseEventLocationInLayer(
    Node& target,
    const gfx::PointF& page_point,
    float zoom_factor);

}  // namespace mitto

#endif  // MITTO_DOM_MOUSE_EVENT_GEOMETRY_H_
