// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/layout/layout_shift_tracker.cc

#include "mitto/dom/layout_shift_tracker.h"

#include <stddef.h>
#include <stdint.h>

#include <algorithm>
#include <functional>
#include <utility>

#include "mitto/bindings/script_wrappable.h"
#include "mitto/dom/document.h"
#include "mitto/dom/dom_rect_read_only.h"
#include "mitto/dom/element.h"
#include "mitto/dom/frame_scrolling.h"
#include "mitto/dom/layout_shift.h"
#include "mitto/dom/layout_shift_attribution.h"
#include "mitto/dom/node.h"
#include "mitto/dom/performance.h"
#include "mitto/dom/performance_entry.h"
#include "mitto/dom/pseudo_element.h"
#include "mitto/dom/window.h"
#include "mitto/layout/ink_overflow.h"
#include "mitto/layout/layout_object.h"
#include "mitto/layout/layout_view.h"
#include "mitto/layout/paint_properties.h"
#include "mitto/page_messages.h"
#include "ui/gfx/geometry/rect_conversions.h"
#include "ui/gfx/geometry/size.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

namespace {

// How long after an input shifts are expected.
constexpr base::TimeDelta kTimerDelay = base::Milliseconds(500);

constexpr size_t kMaxAttributions = 5;

DOMRectReadOnly* ToDOMRect(const gfx::RectF& rect, float scale) {
  return DOMRectReadOnly::Create(rect.x() / scale, rect.y() / scale,
                                 rect.width() / scale, rect.height() / scale);
}

}  // namespace

LayoutShiftTracker::Attribution::Attribution() = default;
LayoutShiftTracker::Attribution::Attribution(const Attribution&) = default;
LayoutShiftTracker::Attribution& LayoutShiftTracker::Attribution::operator=(
    const Attribution&) = default;
LayoutShiftTracker::Attribution::~Attribution() = default;

void LayoutShiftTracker::Attribution::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(node);
}

bool LayoutShiftTracker::Attribution::Encloses(const Attribution& other) const {
  return old_visual_rect.Contains(other.old_visual_rect) &&
         new_visual_rect.Contains(other.new_visual_rect);
}

uint64_t LayoutShiftTracker::Attribution::Area() const {
  const gfx::RectF intersection =
      gfx::IntersectRects(old_visual_rect, new_visual_rect);
  return static_cast<uint64_t>(old_visual_rect.size().GetArea() +
                               new_visual_rect.size().GetArea() -
                               intersection.size().GetArea());
}

LayoutShiftTracker::MovedNode::MovedNode() = default;
LayoutShiftTracker::MovedNode::MovedNode(const MovedNode&) = default;
LayoutShiftTracker::MovedNode& LayoutShiftTracker::MovedNode::operator=(
    const MovedNode&) = default;
LayoutShiftTracker::MovedNode::~MovedNode() = default;

void LayoutShiftTracker::MovedNode::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(node);
}

LayoutShiftTracker::LayoutShiftTracker(Document& document)
    : document_(&document) {
  // A script may have asked before the document rendered.
  if (IsObserved()) {
    is_asked_ = true;
    document.RequestLayoutInFrame(LayoutReason::kLayoutShift);
  }
}

LayoutShiftTracker::~LayoutShiftTracker() = default;

void LayoutShiftTracker::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(document_);
  visitor->Trace(shifts_);
  visitor->Trace(moved_nodes_);
  visitor->Trace(attributions_);
}

bool LayoutShiftTracker::IsObserved() const {
  const Window* const window = document_ ? document_->DefaultView() : nullptr;
  const Performance* const performance =
      window ? window->ExistingPerformance() : nullptr;
  return performance &&
         performance->HasObserverFor(PerformanceEntry::kLayoutShift);
}

void LayoutShiftTracker::DidChangeObservers() {
  if (is_asked_ || !IsObserved()) {
    return;
  }
  is_asked_ = true;
  // The next frame tells of what has moved since Chrome's last one, if the
  // boxes are still, or again, where that had them.
  if (document_->DefaultView()->HasHadTimeForFrameSinceStyleChange()) {
    needs_look_ = true;
    NotifyPrePaintFinished();
    return;
  }
  if (document_->HasLayoutOfLastFrame()) {
    Look(*document_->GetLayoutView());
  }
  document_->RequestLayoutInFrame(LayoutReason::kLayoutShift);
}

void LayoutShiftTracker::WillMove(const Node& root) {
  // A ReattachHookScope of a node without a box, as one of `display: contents`
  // is, keeps nothing of what is in it.
  keeps_moved_boxes_ = root.GetLayoutObject();
}

void LayoutShiftTracker::WillMoveBox(const Node& node) {
  if (!is_asked_ || !keeps_moved_boxes_ || !node.GetLayoutObject()) {
    return;
  }
  if (const std::optional<LayoutShifts::Geometry> geometry =
          shifts_.GeometryOf(*node.GetLayoutObject())) {
    MovedNode moved;
    moved.node = &node;
    moved.geometry = *geometry;
    moved_node_indexes_.insert_or_assign(&node, moved_nodes_.size());
    moved_nodes_.push_back(moved);
  }
}

void LayoutShiftTracker::DidAttachMovedBox(const Node& node) {
  const auto found = moved_node_indexes_.find(&node);
  if (found == moved_node_indexes_.end()) {
    return;
  }
  const MovedNode& moved = moved_nodes_[found->second];
  if (moved.node.Get() == &node) {
    shifts_.SetGeometry(*node.GetLayoutObject(), moved.geometry);
  }
  moved_node_indexes_.erase(found);
}

void LayoutShiftTracker::DidRemoveNode(const Node& node) {
  if (moved_node_indexes_.empty()) {
    return;
  }
  moved_node_indexes_.erase(&node);
  if (!node.IsElementNode()) {
    return;
  }
  const auto& element = static_cast<const Element&>(node);
  if (!element.HasPseudoElements()) {
    return;
  }
  // Those that moveBefore() has left there, as Detach() keeps some for their
  // animations. In Blink they go with the boxes.
  for (const PseudoId pseudo_id : kElementChildPseudoOrder) {
    if (pseudo_id == kPseudoIdNone) {
      continue;
    }
    if (const PseudoElement* const pseudo_element =
            element.GetPseudoElement(pseudo_id)) {
      DidRemoveNode(*pseudo_element);
    }
  }
  if (const PseudoElement* const first_letter =
          element.GetPseudoElement(kPseudoIdFirstLetter)) {
    DidRemoveNode(*first_letter);
  }
}

void LayoutShiftTracker::NotifyPrePaintFinished() {
  if (!std::exchange(needs_look_, false) || !document_) {
    return;
  }
  // Layouts of the documents in this one's frames may have changed something.
  document_->UpdateStyleAndLayout();
  document_->RequestLayoutAtNextChange(LayoutReason::kLayoutShift);
  if (const LayoutView* const view = document_->GetLayoutView()) {
    Look(*view);
  }
}

void LayoutShiftTracker::Look(const LayoutView& view) {
  {
    InkOverflow ink_overflow;
    PaintProperties paint_properties;
    shifts_.Look(view, paint_properties, ink_overflow, *this);
  }
  moved_nodes_.clear();
  moved_node_indexes_.clear();
  MarkShift();
  region_.Reset();
  frame_max_distance_ = 0;
  attributions_.clear();
}

void LayoutShiftTracker::DidShift(const LayoutObject& object,
                                  const gfx::RectF& visible_old_rect,
                                  const gfx::RectF& visible_new_rect,
                                  float distance) {
  frame_max_distance_ = std::max(frame_max_distance_, distance);
  region_.AddRect(gfx::ToRoundedRect(visible_old_rect));
  region_.AddRect(gfx::ToRoundedRect(visible_new_rect));
  if (Node* const node = object.GetNode()) {
    Attribution attribution;
    attribution.node = node;
    attribution.old_visual_rect = visible_old_rect;
    attribution.new_visual_rect = visible_new_rect;
    MaybeRecordAttribution(attribution);
  }
}

void LayoutShiftTracker::MaybeRecordAttribution(
    const Attribution& attribution) {
  size_t smallest = 0;
  for (size_t i = 0; i < attributions_.size(); ++i) {
    if (attribution.Encloses(attributions_[i])) {
      attributions_[i] = attribution;
      return;
    }
    if (attributions_[i].Encloses(attribution)) {
      return;
    }
    if (attributions_[smallest].Area() > attributions_[i].Area()) {
      smallest = i;
    }
  }
  if (attributions_.size() < kMaxAttributions) {
    attributions_.push_back(attribution);
  } else if (attribution.Area() > attributions_[smallest].Area()) {
    attributions_[smallest] = attribution;
  }
}

void LayoutShiftTracker::MarkShift() {
  const gfx::Size viewport = FrameScrolling::VisibleViewportSize(*document_);
  if (region_.IsEmpty() || viewport.IsEmpty()) {
    return;
  }
  const double impact_fraction =
      static_cast<double>(region_.Area()) /
      (static_cast<double>(viewport.width()) * viewport.height());
  const double viewport_max_dimension =
      std::max(viewport.width(), viewport.height());
  const double move_distance_factor =
      std::min(double{frame_max_distance_} / viewport_max_dimension, 1.0);
  const double score_delta = impact_fraction * move_distance_factor;
  if (pressed_mouse_buttons_ > 0) {
    pending_score_delta_ += score_delta;
  } else {
    ReportShift(score_delta);
  }
}

void LayoutShiftTracker::ReportShift(double score_delta) {
  Window* const window = document_ ? document_->DefaultView() : nullptr;
  if (!window || !window->GetFrame()) {
    return;
  }
  // The largest first. Those of the same area stay in the order of the tree.
  std::ranges::stable_sort(attributions_.AsSpan(), std::ranges::greater(),
                           &Attribution::Area);
  Performance& performance = *window->Performance();
  LayoutShift& entry = *bindings::MakeGarbageCollected<LayoutShift>(
      performance.Now(), score_delta, HasRecentInput(),
      most_recent_input_timestamp_.is_null()
          ? 0.0
          : performance.ToHighResTimeStamp(most_recent_input_timestamp_),
      performance.NavigationId());
  const float scale = window->Start().scale;
  for (const Attribution& attribution : attributions_) {
    entry.AddSource(*bindings::MakeGarbageCollected<LayoutShiftAttribution>(
        attribution.node.Get(), ToDOMRect(attribution.old_visual_rect, scale),
        ToDOMRect(attribution.new_visual_rect, scale)));
  }
  performance.AddLayoutShift(entry);
}

void LayoutShiftTracker::NotifyMouseDown(base::TimeTicks time_stamp) {
  UpdateInputTimestamps(time_stamp);
  ++pressed_mouse_buttons_;
}

void LayoutShiftTracker::NotifyMouseUp(base::TimeTicks time_stamp) {
  if (pressed_mouse_buttons_ > 0 && --pressed_mouse_buttons_ > 0) {
    return;
  }
  UpdateInputTimestamps(time_stamp);
  if (const double score_delta = std::exchange(pending_score_delta_, 0);
      score_delta > 0) {
    ReportShift(score_delta);
  }
}

void LayoutShiftTracker::NotifyKeyDown(base::TimeTicks time_stamp) {
  UpdateInputTimestamps(time_stamp);
}

void LayoutShiftTracker::NotifyChangeEvent() {
  UpdateInputTimestamps(base::TimeTicks::Now());
}

void LayoutShiftTracker::UpdateInputTimestamps(base::TimeTicks time_stamp) {
  most_recent_input_timestamp_ =
      std::max(time_stamp, most_recent_input_timestamp_);
  most_recent_input_processing_timestamp_ = base::TimeTicks::Now();
}

bool LayoutShiftTracker::HasRecentInput() const {
  // Blink asks whether a timer still runs that each input starts again.
  return !most_recent_input_processing_timestamp_.is_null() &&
         base::TimeTicks::Now() - most_recent_input_processing_timestamp_ <
             kTimerDelay;
}

}  // namespace mitto
