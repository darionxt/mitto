// Copyright 2015 The Chromium Authors
// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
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

  // UpdateFocusDataForSnapAreas(): the focus has moved.
  void UpdateFocus();

  // The areas that the last scrollsnapchange and scrollsnapchanging events were
  // for. Returns whether they are others than those that the container is
  // snapped to, which they then become.
  bool UpdateScrollSnapChangeTargets();
  bool UpdateScrollSnapChangingTargets();
  bool HasScrollSnapChangingTargets() const {
    return scroll_snap_changing_target_ids_.has_value();
  }

  // GetSnapEventTargetAlongAxis(): what the events name for the areas that the
  // container is snapped to. The element of a pseudo-element stands for it.
  Targets EventTargets(bool is_horizontal_writing_mode) const;

 private:
  void SetAreaElements(const HeapValueVector<cppgc::Member<Element>>& elements);
  Element* EventTarget(SnapAreaId id) const;

  SnapContainerData data_;
  HeapVector<Element> area_elements_;
  std::optional<TargetSnapAreaIds> scroll_snap_change_target_ids_;
  std::optional<TargetSnapAreaIds> scroll_snap_changing_target_ids_;
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_SNAP_CONTAINER_H_
