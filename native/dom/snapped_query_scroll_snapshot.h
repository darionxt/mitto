// Copyright 2024 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/css/snapped_query_scroll_snapshot.h

#ifndef MITTO_DOM_SNAPPED_QUERY_SCROLL_SNAPSHOT_H_
#define MITTO_DOM_SNAPPED_QUERY_SCROLL_SNAPSHOT_H_

#include "mitto/dom/post_layout_snapshot_client.h"
#include "mitto/layout/container_state.h"
#include "v8/include/cppgc/garbage-collected.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

class Element;
class ScrollableArea;

// What a scroller was snapped to at the last frame, or was about to snap to,
// for the containers in it whose queries ask whether they are snapped. It tells
// each of another state of its own.
class SnappedQueryScrollSnapshot final
    : public cppgc::GarbageCollected<SnappedQueryScrollSnapshot>,
      public PostLayoutSnapshotClient {
 public:
  explicit SnappedQueryScrollSnapshot(ScrollableArea& scroller);
  SnappedQueryScrollSnapshot(const SnappedQueryScrollSnapshot&) = delete;
  SnappedQueryScrollSnapshot& operator=(const SnappedQueryScrollSnapshot&) =
      delete;
  ~SnappedQueryScrollSnapshot();

  void Trace(cppgc::Visitor* visitor) const override;

  Element* TargetX() const { return snapped_target_x_.Get(); }
  Element* TargetY() const { return snapped_target_y_.Get(); }
  // Those that an earlier area of the same scroller had.
  void RestoreTargets(Element* x, Element* y);

  // Those of the axes along which the scroller was snapped to `container`.
  ContainerEdges SnappedEdgesOf(const Element& container) const;

  // PostLayoutSnapshotClient:
  bool UpdateSnapshot() override;
  bool ShouldScheduleNextService() const override;

 private:
  // Returns whether `target` was another one than `new_target`.
  bool UpdateTarget(cppgc::Member<Element>& target, Element* new_target);
  void InvalidateSnappedTarget(Element* target);

  const cppgc::Member<ScrollableArea> scroller_;
  cppgc::Member<Element> snapped_target_x_;
  cppgc::Member<Element> snapped_target_y_;
};

}  // namespace mitto

#endif  // MITTO_DOM_SNAPPED_QUERY_SCROLL_SNAPSHOT_H_
