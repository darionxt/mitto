// Copyright 2016 The Chromium Authors
// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
//           (C) 2005 Allan Sandfeld Jensen (kde@carewolf.com)
//           (C) 2005, 2006 Samuel Weinig (sam.weinig@gmail.com)
// Copyright (C) 2005, 2006, 2007, 2008, 2009 Apple Inc. All rights reserved.
// Copyright (C) 2010 Google Inc. All rights reserved.
// Copyright (C) 2005, 2006, 2007, 2008, 2009, 2010 Apple Inc.
//               All rights reserved.
// Copyright (C) 2013 Adobe Systems Incorporated. All rights reserved.
//           (C) 2000 Dirk Mueller (mueller@kde.org)
//           (C) 2004 Allan Sandfeld Jensen (kde@carewolf.com)
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2011 Apple Inc.
//               All rights reserved.
// Copyright (C) 2009 Google Inc. All rights reserved.
// Copyright (C) 2009 Torch Mobile Inc. All rights reserved.
//               (http://www.torchmobile.com/)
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
//   Christian Biesinger <cbiesinger@gmail.com>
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
// How far a sticky box is from the place that the flow gives it.
//
// Upstream: third_party/blink/renderer/core/page/scrolling/sticky_position_scrolling_constraints.h
// Upstream: third_party/blink/renderer/core/page/scrolling/sticky_position_scrolling_constraints.cc
// Upstream: third_party/blink/renderer/core/layout/layout_box.cc
// Upstream: third_party/blink/renderer/core/layout/layout_box_model_object.cc
// Upstream: third_party/blink/renderer/core/layout/layout_object.cc
// Upstream: third_party/blink/renderer/core/layout/table/layout_table_cell.cc
// Upstream: third_party/blink/renderer/core/layout/table/layout_table_row.cc
// Upstream: third_party/blink/renderer/core/paint/paint_layer_scrollable_area.cc

#ifndef MITTO_LAYOUT_STICKY_POSITION_H_
#define MITTO_LAYOUT_STICKY_POSITION_H_

#include <optional>

#include "mitto/geometry/layout_unit.h"
#include "mitto/geometry/physical_offset.h"
#include "mitto/layout/geometry/axis.h"

namespace mitto {

class LayoutBoxModelObject;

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
    // That, and how far the sticky boxes between it and its containing block
    // move it, which are inline ones, or the row of a cell, whose containing
    // block is the table. It counts for a sticky box in the same containing
    // block.
    LayoutUnit total_sticky_box_offset;
    // That, and how far those around the containing block move both. It counts
    // for a sticky box whose containing block is in this one.
    LayoutUnit total_containing_block_offset;
  };

  // For `object`, which is sticky, as the last layout left it: a box, or an
  // inline box, all of whose lines count as one. The sticky boxes around it
  // have to have theirs.
  explicit StickyPosition(const LayoutBoxModelObject& object);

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
