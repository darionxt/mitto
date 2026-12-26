// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Copyright (C) 2000 Lars Knoll (knoll@kde.org)
//           (C) 2000 Antti Koivisto (koivisto@kde.org)
//           (C) 2000 Dirk Mueller (mueller@kde.org)
// Copyright (C) 2003, 2005, 2006, 2007, 2008, 2009, 2010, 2011 Apple Inc. All
// rights reserved.
// Copyright (C) 2006 Graham Dennis (graham.dennis@gmail.com)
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
// The border box of a box, and the inside of its borders, with the corners that
// its style rounds and shapes. Of Blink's ContouredBorderGeometry only what
// hit tests, motion paths and shapes of floats ask for.
//
// Upstream: third_party/blink/renderer/core/paint/contoured_border_geometry.h
// Upstream: third_party/blink/renderer/core/paint/contoured_border_geometry.cc
// Upstream: third_party/blink/renderer/core/style/computed_style.h

#ifndef MITTO_LAYOUT_GEOMETRY_CONTOURED_BORDER_GEOMETRY_H_
#define MITTO_LAYOUT_GEOMETRY_CONTOURED_BORDER_GEOMETRY_H_

#include "mitto/geometry/contoured_rect.h"
#include "mitto/layout/geometry/box_sides.h"
#include "mitto/layout/geometry/physical_rect.h"

namespace mitto {

class ComputedStyle;

// ComputedStyle::HasBorderRadius(): whether `style` rounds a corner, which a
// border-shape leaves to its shapes.
bool HasBorderRadius(const ComputedStyle& style);

// The border box of a box at `border_rect`, and that snapped to pixels. A part
// of an inline box has a round or shaped corner only between two sides that it
// includes.
ContouredRect ContouredBorder(const ComputedStyle& style,
                              const PhysicalRect& border_rect);
ContouredRect PixelSnappedContouredBorder(
    const ComputedStyle& style,
    const PhysicalRect& border_rect,
    PhysicalBoxSides sides_to_include = PhysicalBoxSides());

// The inside of the borders of a box with all its sides, as one of one fragment
// has them.
ContouredRect PixelSnappedContouredInnerBorder(const ComputedStyle& style,
                                               const PhysicalRect& border_rect);

}  // namespace mitto

#endif  // MITTO_LAYOUT_GEOMETRY_CONTOURED_BORDER_GEOMETRY_H_
