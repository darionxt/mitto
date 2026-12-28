// Copyright 2024 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/css/snapped_query_scroll_snapshot.cc

#include "mitto/dom/snapped_query_scroll_snapshot.h"

#include "mitto/dom/document.h"
#include "mitto/dom/element.h"
#include "mitto/dom/scroll_state_query_snapshot.h"
#include "mitto/layout/layout_box.h"
#include "mitto/layout/scrollable_area.h"
#include "mitto/layout/snap_container.h"

namespace mitto {

SnappedQueryScrollSnapshot::SnappedQueryScrollSnapshot(ScrollableArea& scroller)
    : scroller_(&scroller) {}

SnappedQueryScrollSnapshot::~SnappedQueryScrollSnapshot() = default;

void SnappedQueryScrollSnapshot::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(scroller_);
  visitor->Trace(snapped_target_x_);
  visitor->Trace(snapped_target_y_);
}

void SnappedQueryScrollSnapshot::RestoreTargets(Element* x, Element* y) {
  snapped_target_x_ = x;
  snapped_target_y_ = y;
}

ContainerEdges SnappedQueryScrollSnapshot::SnappedEdgesOf(
    const Element& container) const {
  ContainerEdges edges;
  if (snapped_target_x_.Get() == &container) {
    edges.horizontal = kContainerEdgeBoth;
  }
  if (snapped_target_y_.Get() == &container) {
    edges.vertical = kContainerEdgeBoth;
  }
  return edges;
}

bool SnappedQueryScrollSnapshot::UpdateSnapshot() {
  const LayoutBox* const box = scroller_->GetLayoutBox();
  Element* const element = box ? box->GetElement() : nullptr;
  if (element && element->GetDocument().LeavesSnapshotToNextFrame(*element)) {
    return false;
  }
  // Null once the scroller has no `scroll-snap-type`.
  const SnapContainer* const container = scroller_->GetSnapContainer();
  const bool has_other_x =
      UpdateTarget(snapped_target_x_,
                   container ? container->GetSnappedQueryTargetX() : nullptr);
  const bool has_other_y =
      UpdateTarget(snapped_target_y_,
                   container ? container->GetSnappedQueryTargetY() : nullptr);
  return has_other_x || has_other_y;
}

bool SnappedQueryScrollSnapshot::ShouldScheduleNextService() const {
  return false;
}

bool SnappedQueryScrollSnapshot::UpdateTarget(cppgc::Member<Element>& target,
                                              Element* new_target) {
  Element* const old_target = target.Get();
  if (old_target == new_target) {
    return false;
  }
  target = new_target;
  InvalidateSnappedTarget(old_target);
  InvalidateSnappedTarget(new_target);
  return true;
}

void SnappedQueryScrollSnapshot::InvalidateSnappedTarget(Element* target) {
  if (ScrollStateQuerySnapshot* const queries =
          target ? target->GetScrollStateQuerySnapshot() : nullptr) {
    queries->SetSnapped(SnappedEdgesOf(*target));
  }
}

}  // namespace mitto
