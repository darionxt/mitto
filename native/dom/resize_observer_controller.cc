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

#include "mitto/dom/resize_observer_controller.h"

#include <algorithm>

#include "mitto/bindings/v8_conversions.h"
#include "mitto/dom/document.h"
#include "mitto/dom/heap_value_vector.h"
#include "mitto/dom/resize_observer.h"
#include "mitto/dom/window.h"
#include "v8/include/v8-isolate.h"

namespace mitto {

ResizeObserverController::ResizeObserverController() = default;
ResizeObserverController::~ResizeObserverController() = default;

void ResizeObserverController::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(observers_);
}

void ResizeObserverController::AddObserver(ResizeObserver& observer) {
  observers_.PushBackInPlaceOfGone(&observer);
}

void ResizeObserverController::AddObserverBeforeOthers(
    ResizeObserver& observer) {
  observers_.insert(0, &observer);
}

void ResizeObserverController::UpdateLayoutOfTargets() {
  // The places of those that the collector took.
  observers_.EraseIf([](const ResizeObserver* each) { return !each; });
  for (ResizeObserver* const observer : observers_.ToVector()) {
    if (observer) {
      observer->UpdateLayoutOfTargets();
    }
  }
}

bool ResizeObserverController::Notify(Window& window) {
  if (GatherObservations() != kDepthBottom) {
    DeliverObservations();
    // The callbacks can have changed the page, and another round is needed to
    // find deeper targets and those that were left out.
    return true;
  }
  const bool has_skipped = SkippedObservations();
  ClearObservations();
  if (!has_skipped || loop_limit_error_dispatched_) {
    return false;
  }
  loop_limit_error_dispatched_ = true;
  // The next frame tells of what was left out.
  window.GetDocument().RequestLayoutForObserver(LayoutReason::kResizeObservers);
  bindings::ReportErrorWithoutException(
      v8::Isolate::GetCurrent(),
      u"ResizeObserver loop completed with undelivered notifications.");
  return true;
}

void ResizeObserverController::ClearLimit() {
  min_depth_ = 0;
  loop_limit_error_dispatched_ = false;
}

size_t ResizeObserverController::GatherObservations() {
  size_t shallowest = kDepthBottom;
  for (ResizeObserver* const observer : observers_.ToVector()) {
    if (observer) {
      shallowest =
          std::min(shallowest, observer->GatherObservations(min_depth_));
    }
  }
  min_depth_ = shallowest;
  return min_depth_;
}

bool ResizeObserverController::SkippedObservations() const {
  for (size_t i = 0; i < observers_.size(); ++i) {
    if (observers_[i] && observers_[i]->SkippedObservations()) {
      return true;
    }
  }
  return false;
}

void ResizeObserverController::DeliverObservations() {
  // A callback may make another observer, which waits for the next round.
  for (ResizeObserver* const observer : observers_.ToVector()) {
    if (observer) {
      observer->DeliverObservations();
    }
  }
}

void ResizeObserverController::ClearObservations() {
  for (size_t i = 0; i < observers_.size(); ++i) {
    if (observers_[i]) {
      observers_[i]->ClearObservations();
    }
  }
}

}  // namespace mitto
