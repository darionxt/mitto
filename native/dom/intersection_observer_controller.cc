// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Copyright (C) 1998, 1999 Torben Weis <weis@kde.org>
//                     1999 Lars Knoll <knoll@kde.org>
//                     1999 Antti Koivisto <koivisto@kde.org>
//                     2000 Dirk Mueller <mueller@kde.org>
// Copyright (C) 2004, 2005, 2006, 2007, 2008 Apple Inc. All rights reserved.
//           (C) 2006 Graham Dennis (graham.dennis@gmail.com)
//           (C) 2006 Alexey Proskuryakov (ap@nypop.com)
// Copyright (C) 2009 Google Inc. All rights reserved.
// Copyright (C) 1998, 1999 Torben Weis <weis@kde.org>
//                     1999 Lars Knoll <knoll@kde.org>
//                     1999 Antti Koivisto <koivisto@kde.org>
//                     2000 Simon Hausmann <hausmann@kde.org>
//                     2000 Stefan Schimanski <1Stein@gmx.de>
//                     2001 George Staikos <staikos@kde.org>
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009, 2010, 2011 Apple Inc. All
// rights reserved.
// Copyright (C) 2005 Alexey Proskuryakov <ap@nypop.com>
// Copyright (C) 2008 Nokia Corporation and/or its subsidiary(-ies)
// Copyright (C) 2008 Eric Seidel <eric@webkit.org>
// Copyright (C) 2008 Google Inc.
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

#include "mitto/dom/intersection_observer_controller.h"

#include <stddef.h>

#include <algorithm>
#include <utility>

#include "base/check.h"
#include "base/check_op.h"
#include "base/functional/bind.h"
#include "mitto/dom/display_lock_document_state.h"
#include "mitto/dom/document.h"
#include "mitto/dom/element.h"
#include "mitto/dom/event_loop.h"
#include "mitto/dom/frame.h"
#include "mitto/dom/heap_value_vector.h"
#include "mitto/dom/intersection_observer.h"
#include "mitto/dom/node.h"
#include "mitto/dom/performance.h"
#include "mitto/dom/window.h"
#include "mitto/dom/window_task.h"
#include "mitto/layout/layout_view.h"
#include "v8/include/cppgc/persistent.h"

namespace mitto {

ComputeIntersectionsContext::ComputeIntersectionsContext() = default;

ComputeIntersectionsContext::~ComputeIntersectionsContext() {
  // GetAndResetNextRunDelay() must have been called.
  CHECK_EQ(next_run_delay_, base::TimeDelta::Max());
}

double ComputeIntersectionsContext::GetTimeStamp(
    const IntersectionObserver& observer) const {
  const Window& window = *observer.GetWindow();
  return Performance::MonotonicTimeToDOMHighResTimeStamp(
      window.TimeOrigin(), monotonic_time_,
      window.CrossOriginIsolatedCapability());
}

std::optional<IntersectionGeometry::RootGeometry>&
ComputeIntersectionsContext::GetRootGeometry(
    const IntersectionObserver& observer) {
  if (&observer != root_geometry_observer_) {
    root_geometry_observer_ = &observer;
    root_geometry_.reset();
  }
  return root_geometry_;
}

void ComputeIntersectionsContext::UpdateNextRunDelay(base::TimeDelta delay) {
  CHECK(delay.is_positive());
  next_run_delay_ = std::min(next_run_delay_, delay);
}

base::TimeDelta ComputeIntersectionsContext::GetAndResetNextRunDelay() {
  return std::exchange(next_run_delay_, base::TimeDelta::Max());
}

IntersectionObserverController::IntersectionObserverController(Window& window)
    : window_(&window) {}

IntersectionObserverController::~IntersectionObserverController() = default;

void IntersectionObserverController::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(window_);
  visitor->Trace(tracked_explicit_root_observers_);
  visitor->Trace(tracked_implicit_root_observations_);
  visitor->Trace(pending_intersection_observers_);
  visitor->Trace(pending_synchronous_observers_);
}

// static
void IntersectionObserverController::RunIntersectionObserverSteps(Window& top) {
  {
    ComputeIntersectionsContext context;
    UpdateViewportIntersectionsForSubtree(top, {}, context);
  }
  // All of them first, as a script may remove a frame.
  HeapValueVector<cppgc::Member<IntersectionObserver>> observers;
  TakeSynchronousObservers(top, observers);
  for (const cppgc::Member<IntersectionObserver>& observer : observers) {
    observer->Deliver();
  }
}

// static
void IntersectionObserverController::TakeSynchronousObservers(
    Window& window,
    HeapValueVector<cppgc::Member<IntersectionObserver>>& observers) {
  if (IntersectionObserverController* const controller =
          window.GetIntersectionObserverController()) {
    observers.Append(controller->pending_synchronous_observers_.ToVector());
    controller->pending_synchronous_observers_.clear();
  }
  const Frame* const frame = window.GetFrame();
  for (size_t i = 0; frame && i < frame->ChildCount(); ++i) {
    const Frame* const child = frame->ChildAt(i);
    if (Window* const child_window = child ? child->DomWindow() : nullptr) {
      TakeSynchronousObservers(*child_window, observers);
    }
  }
}

// static
void IntersectionObserverController::UpdateViewportIntersectionsForSubtree(
    Window& window,
    ComputeFlags parent_flags,
    ComputeIntersectionsContext& context) {
  if (!window.HasDocument()) {
    return;
  }

  // LocalFrameView::GetIntersectionObservationFlags(). For observers with
  // implicit roots, we need to check state on the whole frame tree, as passed
  // down from the parent.
  ComputeFlags flags;
  if (parent_flags.Has(
          IntersectionObservation::kImplicitRootObserversNeedUpdate)) {
    flags.Put(IntersectionObservation::kImplicitRootObserversNeedUpdate);
  }
  if (window.CanAccessTop()) {
    flags.Put(IntersectionObservation::kReportImplicitRootBounds);
  }
  window.GetDocument().UpdateLayoutForRequiredIntersections();
  // Observers with explicit roots only need to be checked on the same frame,
  // since in this case target and root must be in the same document.
  if (window.GetDocument().TakeNeedsIntersectionUpdate()) {
    flags.Put(IntersectionObservation::kExplicitRootObserversNeedUpdate);
    flags.Put(IntersectionObservation::kImplicitRootObserversNeedUpdate);
  }

  // Update anyway, even if the frame does not render yet. If the layout is
  // dirty, this will create a degenerate "not intersecting" notification.
  if (IntersectionObserverController* const controller =
          window.GetIntersectionObserverController()) {
    // Those with implicit roots look again already.
    if (flags.Has(IntersectionObservation::kImplicitRootObserversNeedUpdate) &&
        controller->HasFrameMoved(context.GetFramePlaces())) {
      flags.Put(IntersectionObservation::kExplicitRootObserversNeedUpdate);
    }
    controller->ComputeIntersections(flags, context);
  }

  const Frame* const frame = window.GetFrame();
  for (size_t i = 0; frame && i < frame->ChildCount(); ++i) {
    const Frame* const child = frame->ChildAt(i);
    if (Window* const child_window = child ? child->DomWindow() : nullptr) {
      UpdateViewportIntersectionsForSubtree(*child_window, flags, context);
    }
  }
}

// static
bool IntersectionObserverController::IsTrackingInFramesOf(
    const Document& document) {
  const Window* const window = document.DefaultView();
  if (!window) {
    return false;
  }
  if (const DisplayLockDocumentState* const locks =
          document.GetDisplayLockDocumentState();
      locks && locks->IsObservingViewport()) {
    return true;
  }
  const IntersectionObserverController* const controller =
      window->GetIntersectionObserverController();
  if (controller &&
      !(controller->tracked_explicit_root_observers_.empty() &&
        controller->tracked_implicit_root_observations_.empty())) {
    return true;
  }
  const Frame* const frame = window->GetFrame();
  for (size_t i = 0; frame && i < frame->ChildCount(); ++i) {
    const Frame* const child = frame->ChildAt(i);
    const Window* const child_window = child ? child->DomWindow() : nullptr;
    if (child_window && child_window->HasDocument() &&
        IsTrackingInFramesOf(child_window->GetDocument())) {
      return true;
    }
  }
  return false;
}

void IntersectionObserverController::RequestUpdate() {
  // LocalFrameView::SetIntersectionObservationState() asks the frames around
  // this one too.
  Window* window = window_.Get();
  while (window && window->HasDocument()) {
    window->GetDocument().RequireIntersectionUpdate();
    const Frame* const frame = window->GetFrame();
    const Frame* const parent = frame ? frame->Parent() : nullptr;
    window = parent ? parent->DomWindow() : nullptr;
  }
}

void IntersectionObserverController::ComputeIntersections(
    ComputeFlags flags,
    ComputeIntersectionsContext& context) {
  // If the root or the target has disappeared, then this observer or
  // observation is toast. If it is in another document, that document will take
  // over updates. No script runs here, but the collector may.
  const auto is_here = [this](const Node* node) {
    return node && node->GetDocument().DefaultView() == window_.Get();
  };
  tracked_explicit_root_observers_.EraseIf(
      [this, &is_here](IntersectionObserver* observer) {
        if (!observer || observer->Tracker() != this) {
          return true;
        }
        if (observer->HasObservations() && is_here(observer->Root())) {
          return false;
        }
        observer->SetTracker(nullptr);
        return true;
      });
  context.ForgetRootGeometry();
  for (size_t i = 0; i < tracked_explicit_root_observers_.size(); ++i) {
    if (IntersectionObserver* const observer =
            tracked_explicit_root_observers_[i]) {
      observer->ComputeIntersections(flags, context);
    }
  }
  // If the root is not connected, then we should have just generated "not
  // intersecting" notifications as needed, and there's nothing more to do with
  // this observer until the root gets inserted.
  tracked_explicit_root_observers_.EraseIf([](IntersectionObserver* observer) {
    if (!observer) {
      return true;
    }
    if (observer->Root() && observer->Root()->IsConnected()) {
      return false;
    }
    observer->SetTracker(nullptr);
    return true;
  });

  tracked_implicit_root_observations_.EraseIf(
      [this, &is_here](IntersectionObservation* observation) {
        if (!observation || observation->Tracker() != this) {
          return true;
        }
        if (observation->Observer() && is_here(observation->Target())) {
          return false;
        }
        observation->SetTracker(nullptr);
        return true;
      });
  for (size_t i = 0; i < tracked_implicit_root_observations_.size(); ++i) {
    if (IntersectionObservation* const observation =
            tracked_implicit_root_observations_[i]) {
      observation->ComputeIntersection(flags, context);
    }
  }
  tracked_implicit_root_observations_.EraseIf(
      [](IntersectionObservation* observation) {
        if (!observation) {
          return true;
        }
        if (observation->Target() && observation->Target()->IsConnected()) {
          return false;
        }
        observation->SetTracker(nullptr);
        return true;
      });

  const base::TimeDelta delay = context.GetAndResetNextRunDelay();
  if (delay != base::TimeDelta::Max()) {
    ScheduleDelayedIntersection(delay);
  }
}

bool IntersectionObserverController::HasFrameMoved(FramePlaces& places) {
  bool tracks_visibility = false;
  bool has_observer = false;
  for (size_t i = 0; i < tracked_explicit_root_observers_.size(); ++i) {
    if (const IntersectionObserver* const observer =
            tracked_explicit_root_observers_[i]) {
      has_observer = true;
      tracks_visibility |= observer->TrackVisibility();
    }
  }
  const LayoutView* const view = window_->GetDocument().GetLayoutView();
  if (!has_observer || !view || FramePlaces::LocalRootView(*view) != view) {
    return false;
  }
  const FramePlaces::Place* const place = places.PlaceOf(*view);
  if (!place) {
    return false;
  }
  // Blink's occlusion state is unknown while nothing in the frame asks for it.
  const bool is_not_occluded =
      tracks_visibility && places.IsGuaranteedNotOccluded(*view);
  const bool has_moved =
      std::exchange(viewport_intersection_, place->viewport_intersection) !=
      place->viewport_intersection;
  return std::exchange(is_not_occluded_, is_not_occluded) != is_not_occluded ||
         has_moved;
}

void IntersectionObserverController::AddTrackedObserver(
    IntersectionObserver& observer) {
  // Each observe() comes here, so the list is only walked the first time.
  if (observer.Tracker() == this || !observer.HasObservations()) {
    return;
  }
  observer.SetTracker(this);
  tracked_explicit_root_observers_.PushBackInPlaceOfGone(&observer);
}

void IntersectionObserverController::AddTrackedObservation(
    IntersectionObservation& observation) {
  if (!observation.Observer()->RootIsImplicit() ||
      observation.Tracker() == this) {
    return;
  }
  observation.SetTracker(this);
  tracked_implicit_root_observations_.PushBackInPlaceOfGone(&observation);
}

void IntersectionObserverController::ScheduleDelayedIntersection(
    base::TimeDelta delay) {
  const base::TimeTicks time = base::TimeTicks::Now() + delay;
  if (!delayed_intersection_time_.is_null() &&
      delayed_intersection_time_ <= time) {
    return;
  }
  delayed_intersection_time_ = time;
  PostDelayedTaskInContext(
      window_.Get(), TaskType::kInternalDefault,
      base::BindOnce(
          [](const cppgc::WeakPersistent<IntersectionObserverController>&
                 controller,
             base::TimeTicks task_time) {
            // One that a sooner one took the place of does nothing.
            if (controller &&
                controller->delayed_intersection_time_ == task_time) {
              controller->delayed_intersection_time_ = base::TimeTicks();
              controller->RequestUpdate();
            }
          },
          cppgc::WeakPersistent<IntersectionObserverController>(this), time),
      delay);
}

void IntersectionObserverController::ScheduleForDelivery(
    IntersectionObserver& observer) {
  if (!observer.IsForScript()) {
    pending_synchronous_observers_.push_back(&observer);
    return;
  }
  const bool is_scheduled = !pending_intersection_observers_.empty();
  pending_intersection_observers_.push_back(&observer);
  if (is_scheduled) {
    return;
  }
  PostTaskInContext(
      window_.Get(), TaskType::kInternalIntersectionObserver,
      base::BindOnce(
          [](const cppgc::WeakPersistent<IntersectionObserverController>&
                 controller) {
            if (controller) {
              controller->DeliverNotifications();
            }
          },
          cppgc::WeakPersistent<IntersectionObserverController>(this)));
}

void IntersectionObserverController::DeliverNotifications() {
  const HeapValueVector<cppgc::Member<IntersectionObserver>> observers =
      pending_intersection_observers_.ToVector();
  pending_intersection_observers_.clear();
  for (const cppgc::Member<IntersectionObserver>& observer : observers) {
    observer->Deliver();
  }
}

}  // namespace mitto
