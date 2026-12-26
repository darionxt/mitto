// Copyright 2026 The mitto Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.
//
// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/timing/event_timing.cc

#include "mitto/dom/event_timing.h"

#include <string_view>

#include "mitto/dom/event.h"
#include "mitto/dom/event_timing_queue.h"
#include "mitto/dom/frame.h"
#include "mitto/dom/performance.h"
#include "mitto/dom/performance_event_timing.h"
#include "mitto/dom/window.h"

namespace mitto {
namespace {

// IsStandardEventType().
bool IsMeasured(const Event& event) {
  const std::u16string_view type = event.Type();
  // compositionend is measured even if untrusted, as the specification has it.
  if (type == u"compositionend") {
    return true;
  }
  // Fully trusted instead of trusted, because some untrusted events
  // synthetically generate trusted events.
  if (!event.IsFullyTrusted()) {
    return false;
  }
  // The continuous ones come too often.
  if (type == u"mousemove" || type == u"pointermove" || type == u"touchmove" ||
      type == u"pointerrawupdate" || type == u"wheel" || type == u"drag") {
    return false;
  }
  // The event of a wheel is left out already, and a Page makes no TouchEvent.
  return event.IsMouseEvent() || event.IsPointerEvent() ||
         event.IsKeyboardEvent() || event.IsInputEvent() ||
         event.IsCompositionEvent() || event.IsDragEvent();
}

}  // namespace

EventTiming::EventTiming(Frame* frame, const Event& event) {
  if (!frame || !IsMeasured(event)) {
    return;
  }
  Window* const window = frame->DomWindow();
  if (!window || !window->HasContext()) {
    return;
  }
  EventTimingQueue* const queue = window->Performance()->EventTimings();
  // Most events are measured by EventDispatcher::Dispatch(), but some are
  // filtered before, and are measured where that is.
  if (queue->CurrentEvent() == &event) {
    return;
  }
  queue_ = queue;
  event_ = &event;
  entry_ = queue->ProcessingStart(event);
}

EventTiming::~EventTiming() {
  if (entry_) {
    queue_->ProcessingEnd(*entry_, *event_);
  }
}

}  // namespace mitto
