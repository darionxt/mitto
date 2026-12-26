// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/dom/scheduling.h"

#include "mitto/bindings/dictionaries.h"
#include "mitto/bindings/v8_scheduling.h"
#include "mitto/dom/focus_controller.h"
#include "mitto/dom/frame.h"
#include "mitto/dom/pending_user_input.h"
#include "mitto/dom/window.h"

namespace mitto {

Scheduling::Scheduling(Window* window) : window_(window) {}

Scheduling::~Scheduling() = default;

const bindings::WrapperTypeInfo* Scheduling::GetWrapperTypeInfo() const {
  return &bindings::V8Scheduling::kWrapperTypeInfo;
}

void Scheduling::Trace(cppgc::Visitor* visitor) const {
  bindings::ScriptWrappable::Trace(visitor);
  visitor->Trace(window_);
}

bool Scheduling::IsInputPending(
    const bindings::IsInputPendingOptions& options) const {
  Frame* const frame = window_ ? window_->GetFrame() : nullptr;
  if (!frame || !PendingUserInput::HasPending()) {
    return false;
  }
  // LocalFrame::CanAccessEvent() for a key, whose attribution is the focused
  // frame. None of the events that a Page has yet is a continuous one, which
  // `options` would ask for.
  return frame->GetFocusController().FocusedFrame() == frame;
}

}  // namespace mitto
