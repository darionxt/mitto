// Copyright 2023 The Chromium Authors
// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/css/scroll_state_query_snapshot.cc
// Upstream: third_party/blink/renderer/core/css/container_query_evaluator.cc

#include "mitto/dom/scroll_state_query_snapshot.h"

#include <utility>

#include "mitto/css/container_query.h"
#include "mitto/dom/box_tree.h"
#include "mitto/dom/container_query_evaluator.h"
#include "mitto/dom/document.h"
#include "mitto/dom/element.h"
#include "mitto/dom/frame_scrolling.h"
#include "mitto/dom/snapped_query_scroll_snapshot.h"
#include "mitto/dom/style_engine.h"
#include "mitto/dom/style_invalidation.h"
#include "mitto/geometry/layout_unit.h"
#include "mitto/geometry/physical_offset.h"
#include "mitto/layout/casting.h"
#include "mitto/layout/layout_box.h"
#include "mitto/layout/layout_object.h"
#include "mitto/layout/layout_view.h"
#include "mitto/layout/map_coordinates.h"
#include "mitto/layout/scrollable_area.h"

namespace mitto {
namespace {

// FindScrollContainerScrollableArea(). Null also for a scroller that nothing
// has scrolled or snapped yet, and for one whose new style ends that.
ScrollableArea* ScrollerOf(const Element& container) {
  const LayoutObject* const object = container.GetLayoutObject();
  const LayoutBox* const scroller =
      object ? object->ContainingScrollContainer() : nullptr;
  const Element* const element = scroller ? scroller->GetElement() : nullptr;
  if (!scroller || (element && element->HasStyleWithoutScrolling())) {
    return nullptr;
  }
  return scroller->GetScrollableArea();
}

// What the scroller around `container` snaps it to.
ContainerEdges SnappedEdgesOf(const Element& container) {
  const ScrollableArea* const scroller = ScrollerOf(container);
  if (const SnappedQueryScrollSnapshot* const snapshot =
          scroller ? scroller->GetSnappedQueryScrollSnapshot() : nullptr) {
    return snapshot->SnappedEdgesOf(container);
  }
  const FrameScrolling* const frame_scrolling =
      container.GetDocument().ExistingFrameScrolling();
  // One in hidden content, where Blink still has both boxes.
  return frame_scrolling && !container.GetLayoutObject()
             ? frame_scrolling->KeptSnappedEdgesOf(container)
             : ContainerEdges();
}

// The edge that a sticky box is at that has gone by `offset` along an axis.
unsigned StuckEdge(LayoutUnit offset) {
  if (offset > 0) {
    return kContainerEdgeStart;
  }
  return offset < 0 ? kContainerEdgeEnd : kContainerEdgeNone;
}

}  // namespace

ScrollStateQuerySnapshot::Result::Result(
    scoped_refptr<const ContainerQuerySet> queries,
    bool matches)
    : queries(std::move(queries)), matches(matches) {}

ScrollStateQuerySnapshot::Result::Result(const Result&) = default;

ScrollStateQuerySnapshot::Result& ScrollStateQuerySnapshot::Result::operator=(
    const Result&) = default;

ScrollStateQuerySnapshot::Result::~Result() = default;

ScrollStateQuerySnapshot::ScrollStateQuerySnapshot(Element& container)
    : container_(&container) {
  state_.snapped = SnappedEdgesOf(container);
}

ScrollStateQuerySnapshot::~ScrollStateQuerySnapshot() = default;

// static
void ScrollStateQuerySnapshot::ForgetStateOf(Element& container) {
  container.ForgetScrollState();
  const LayoutBox* const box =
      DynamicTo<LayoutBox>(container.GetLayoutObject());
  if (ScrollableArea* const area = box ? box->GetScrollableArea() : nullptr) {
    area->ForgetLastScrolled();
  }
}

void ScrollStateQuerySnapshot::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(container_);
}

void ScrollStateQuerySnapshot::AddResult(const ContainerQuery& query,
                                         const ContainerQuerySet& queries,
                                         bool matches) {
  const uint64_t valid_from =
      container_->GetDocument().GetStyleEngine()->ValidFrom();
  if (valid_from_ != valid_from) {
    // All styles are made again since then, so what older ones asked for no
    // longer counts.
    valid_from_ = valid_from;
    results_.clear();
  }
  results_.insert_or_assign(&query,
                            Result(base::WrapRefCounted(&queries), matches));
}

void ScrollStateQuerySnapshot::SetDependsOnSnapped() {
  if (depends_on_snapped_) {
    return;
  }
  depends_on_snapped_ = true;
  // One that has no box yet hears of it when its scroller snaps to it.
  if (ScrollableArea* const scroller = ScrollerOf(*container_)) {
    scroller->EnsureSnappedQueryScrollSnapshot();
  }
}

void ScrollStateQuerySnapshot::SetSnapped(const ContainerEdges& snapped) {
  ContainerState state = state_;
  state.snapped = snapped;
  SetState(state);
}

bool ScrollStateQuerySnapshot::UpdateSnapshot() {
  LayoutObject* const object = container_->GetLayoutObject();
  if (container_->GetDocument().LeavesSnapshotToNextFrame(*container_) ||
      (!object && WasHiddenByAncestor(*container_, kPseudoIdNone))) {
    // Blink keeps its box, as the last frame or a read before it left that.
    return false;
  }
  // What has no box is neither stuck nor scrollable, but still snapped and
  // scrolled.
  ContainerState state = state_;
  state.stuck = ContainerEdges();
  state.scrollable = ContainerEdges();
  if (object) {
    // Its scroller may be one no more, which tells nothing then.
    state.snapped = SnappedEdgesOf(*container_);
    const PhysicalOffset sticky_offset = StickyPositionOffset(*object);
    state.stuck.horizontal = StuckEdge(sticky_offset.left);
    state.stuck.vertical = StuckEdge(sticky_offset.top);
    // The root element's `overflow` is that of the viewport.
    auto* const scroller = DynamicTo<LayoutBox>(
        object->IsDocumentElement() ? object->View() : object);
    if (scroller && scroller->IsScrollContainer()) {
      const ScrollableArea& area = scroller->EnsureScrollableArea();
      state.scrollable = area.ScrollableEdges();
      state.scrolled = area.LastScrolled();
    }
  }
  return SetState(state);
}

bool ScrollStateQuerySnapshot::ShouldScheduleNextService() const {
  return false;
}

bool ScrollStateQuerySnapshot::SetState(const ContainerState& state) {
  if (state_ == state) {
    return false;
  }
  state_ = state;
  // ApplyScrollState(), which Blink runs as it makes the style of the container
  // again. Nothing that its queries go by changes before that.
  StyleEngine& engine = *container_->GetDocument().GetStyleEngine();
  if (ContainerQueryEvaluator::HasOtherScrollStateResults(*container_,
                                                          engine)) {
    engine.DidChange(*container_, StyleReach::kDescendants);
  }
  return true;
}

}  // namespace mitto
