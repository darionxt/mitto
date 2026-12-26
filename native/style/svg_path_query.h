// Copyright (C) 2007 Eric Seidel <eric@webkit.org>
// Copyright (C) Research In Motion Limited 2010. All rights reserved.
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
// The length of an SVG path and the points along it, in Blink's own arithmetic
// for the element <path>, which cuts curves into lines, where every other shape
// asks Skia.
//
// Upstream: third_party/blink/renderer/core/svg/svg_path_query.h

#ifndef MITTO_STYLE_SVG_PATH_QUERY_H_
#define MITTO_STYLE_SVG_PATH_QUERY_H_

#include "mitto/css/svg_path.h"
#include "ui/gfx/geometry/point_f.h"

namespace mitto {

float TotalLengthOf(const SvgPath& path);
// `length` is from 0 to TotalLengthOf(path).
gfx::PointF PointAtLengthOf(const SvgPath& path, float length);

}  // namespace mitto

#endif  // MITTO_STYLE_SVG_PATH_QUERY_H_
