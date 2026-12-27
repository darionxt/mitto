// Copyright (C) 2004, 2005, 2007 Nikolas Zimmermann <zimmermann@kde.org>
// Copyright (C) 2004, 2005, 2008 Rob Buis <buis@kde.org>
// Copyright (C) 2005, 2007 Eric Seidel <eric@webkit.org>
// Copyright (C) 2009 Google, Inc.
// Copyright (C) 2009 Dirk Schulze <krit@webkit.org>
// Copyright (C) Research In Motion Limited 2010. All rights reserved.
// Copyright (C) 2009 Jeff Schiller <codedread@gmail.com>
// Copyright (C) 2011 Renata Hodovan <reni@webkit.org>
// Copyright (C) 2011 University of Szeged
// Copyright (C) 2004, 2005, 2007, 2008 Nikolas Zimmermann <zimmermann@kde.org>
// Copyright (C) 2004, 2005, 2006, 2007, 2008 Rob Buis <buis@kde.org>
// Copyright (C) Research In Motion Limited 2009-2010. All rights reserved.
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
// The bounds of the markers of paths, lines, polylines and polygons. Blink's
// LayoutSVGPath has them in its decorated bounding box, and has them computed
// anew when a marker changes. Here they are computed when something asks.
//
// Upstream: third_party/blink/renderer/core/layout/svg/layout_svg_path.cc
// Upstream: third_party/blink/renderer/core/layout/svg/layout_svg_resource_marker.cc
// Upstream: third_party/blink/renderer/core/layout/svg/svg_marker_data.h
// Upstream: third_party/blink/renderer/core/layout/svg/svg_marker_data.cc

#ifndef MITTO_LAYOUT_SVG_SVG_MARKERS_H_
#define MITTO_LAYOUT_SVG_SVG_MARKERS_H_

#include "ui/gfx/geometry/rect_f.h"

namespace mitto {

class LayoutObject;

// LayoutObject::DecoratedBoundingBox() of `object`, a box in an svg, with the
// markers in it.
gfx::RectF DecoratedBoundingBoxWithMarkers(const LayoutObject& object);

}  // namespace mitto

#endif  // MITTO_LAYOUT_SVG_SVG_MARKERS_H_
