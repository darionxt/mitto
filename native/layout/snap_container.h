// Copyright 2015 The Chromium Authors
// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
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
// Copyright (C) 2003, 2009, 2012 Apple Inc. All rights reserved.
//
// Other contributors:
//   Robert O'Callahan <roc+@cs.cmu.edu>
//   David Baron <dbaron@dbaron.org>
//   Christian Biesinger <cbiesinger@web.de>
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
// What a scroll container with `scroll-snap-type` keeps between its layouts, as
// Blink's PaintLayerScrollableArea does: where it may snap to, what it is
// snapped to, and what its events have told of.
//
// Upstream: third_party/blink/renderer/core/paint/paint_layer_scrollable_area.cc
// Upstream: third_party/blink/renderer/core/paint/paint_layer_scrollable_area.h

#ifndef MITTO_LAYOUT_SNAP_CONTAINER_H_
#define MITTO_LAYOUT_SNAP_CONTAINER_H_

#include <optional>

#include "mitto/dom/heap_vector.h"
#include "mitto/layout/scroll_snap_data.h"
#include "ui/gfx/geometry/point_f.h"
#include "v8/include/cppgc/garbage-collected.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

class Element;
class SnapSelectionStrategy;

class SnapContainer final : public cppgc::GarbageCollected<SnapContainer> {
 public:
  // The elements that the container is snapped to along each axis, or null.
  struct Targets {
    CPPGC_STACK_ALLOCATED();

   public:
    Element* block = nullptr;
    Element* inline_ = nullptr;
  };

  // `elements` are those of the areas in `data`, in their order.
  SnapContainer(SnapContainerData data,
                const HeapValueVector<cppgc::Member<Element>>& elements);
  SnapContainer(const SnapContainer&) = delete;
  SnapContainer& operator=(const SnapContainer&) = delete;
  ~SnapContainer();

  void Trace(cppgc::Visitor* visitor) const;

  const SnapContainerData& Data() const { return data_; }
  void SetData(SnapContainerData data,
               const HeapValueVector<cppgc::Member<Element>>& elements);

  // GetSnapPositionAndSetTarget(): where a scroll by `strategy` snaps to, whose
  // areas the container is snapped to from now on, or nothing.
  std::optional<gfx::PointF> FindSnapPositionAndSetTarget(
      const SnapSelectionStrategy& strategy);

  // SetTargetSnapAreaElementIds(): the compositor has snapped the container to
  // these areas, or to none.
  void SetTargetIds(const TargetSnapAreaIds& target_ids) {
    data_.set_target_ids(target_ids);
  }

  // UpdateFocusDataForSnapAreas(): the focus has moved.
  void UpdateFocus();

  // The areas that the last scrollsnapchange and scrollsnapchanging events were
  // for. Returns whether they are others than those that the container is
  // snapped to, or is to snap to, which they then become.
  bool UpdateScrollSnapChangeTargets();
  bool UpdateScrollSnapChangingTargets(const TargetSnapAreaIds& target_ids);
  bool HasScrollSnapChangingTargets() const {
    return scroll_snap_changing_target_ids_.has_value();
  }

  // GetSnapEventTargetAlongAxis(): what the events name for the areas of
  // `target_ids`. The element of a pseudo-element stands for it.
  Targets EventTargets(const TargetSnapAreaIds& target_ids,
                       bool is_horizontal_writing_mode) const;

  // The element or pseudo-element of an area, or null for no area.
  Element* AreaElement(SnapAreaId id) const;

  // GetSnappedQueryTargetAlongAxis(): what a query for scroll-state(snapped)
  // finds the container snapped to along each axis, or null.
  Element* GetSnappedQueryTargetX() const { return snapped_query_target_x_; }
  Element* GetSnappedQueryTargetY() const { return snapped_query_target_y_; }
  // snapped_query_target_ids_: those that the last event of the two was for.
  void SetSnappedQueryTargets(const TargetSnapAreaIds& target_ids);

 private:
  void SetAreaElements(const HeapValueVector<cppgc::Member<Element>>& elements);
  Element* EventTarget(SnapAreaId id) const;

  SnapContainerData data_;
  HeapVector<Element> area_elements_;
  std::optional<TargetSnapAreaIds> scroll_snap_change_target_ids_;
  std::optional<TargetSnapAreaIds> scroll_snap_changing_target_ids_;
  cppgc::Member<Element> snapped_query_target_x_;
  cppgc::Member<Element> snapped_query_target_y_;
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_SNAP_CONTAINER_H_
