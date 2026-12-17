// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
//           (C) 2005 Allan Sandfeld Jensen (kde@carewolf.com)
//           (C) 2005, 2006 Samuel Weinig (sam.weinig@gmail.com)
// Copyright (C) 2005, 2006, 2007, 2008, 2009 Apple Inc. All rights reserved.
// Copyright (C) 2010 Google Inc. All rights reserved.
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
// How far a sticky box is from the place that the flow gives it.
//
// Upstream: third_party/blink/renderer/core/page/scrolling/sticky_position_scrolling_constraints.h
// Upstream: third_party/blink/renderer/core/page/scrolling/sticky_position_scrolling_constraints.cc
// Upstream: third_party/blink/renderer/core/layout/layout_box_model_object.cc

#ifndef MITTO_LAYOUT_STICKY_POSITION_H_
#define MITTO_LAYOUT_STICKY_POSITION_H_

#include <optional>

#include "mitto/geometry/layout_unit.h"
#include "mitto/geometry/physical_offset.h"
#include "mitto/layout/geometry/axis.h"

namespace mitto {

class LayoutBox;

// StickyPositionScrollingConstraints. Where Blink keeps what the offset comes
// from, for the next scroll, this one is made again, as nothing scrolls yet.
// Each axis goes by the nearest container that scrolls along it.
class StickyPosition {
 public:
  struct Axis {
    // The insets at the left or the top and at the other side, where the style
    // has them.
    std::optional<LayoutUnit> min_inset;
    std::optional<LayoutUnit> max_inset;
    LayoutUnit offset;
    // That, and how far the sticky boxes around it move it.
    LayoutUnit total_offset;
  };

  // For `box`, which is sticky, as the last layout left it. The sticky boxes
  // around it have to have theirs.
  explicit StickyPosition(const LayoutBox& box);

  PhysicalOffset Offset() const { return {x_.offset, y_.offset}; }
  const Axis& AxisData(PhysicalAxis axis) const {
    return axis == PhysicalAxis::kHorizontal ? x_ : y_;
  }

 private:
  Axis x_;
  Axis y_;
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_STICKY_POSITION_H_
