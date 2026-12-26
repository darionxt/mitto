// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/dom/user_activation.h"

#include "mitto/bindings/v8_user_activation.h"
#include "mitto/dom/frame.h"
#include "mitto/dom/window.h"

namespace mitto {

// static
UserActivation* UserActivation::CreateSnapshot(const Window& window) {
  return bindings::MakeGarbageCollected<UserActivation>(SnapshotOf(window));
}

// static
UserActivationSnapshot UserActivation::SnapshotOf(const Window& window) {
  const Frame* const frame = window.GetFrame();
  return {.has_been_active = frame && frame->HasStickyUserActivation(),
          .is_active = frame && frame->HasTransientUserActivation()};
}

UserActivation::UserActivation(const UserActivationSnapshot& snapshot)
    : snapshot_(snapshot) {}

UserActivation::UserActivation(Window* window) : window_(window) {}

UserActivation::~UserActivation() = default;

const bindings::WrapperTypeInfo* UserActivation::GetWrapperTypeInfo() const {
  return &bindings::V8UserActivation::kWrapperTypeInfo;
}

void UserActivation::Trace(cppgc::Visitor* visitor) const {
  bindings::ScriptWrappable::Trace(visitor);
  visitor->Trace(window_);
}

bool UserActivation::HasBeenActive() const {
  const Frame* const frame = window_ ? window_->GetFrame() : nullptr;
  return frame ? frame->HasStickyUserActivation() : snapshot_.has_been_active;
}

bool UserActivation::IsActive() const {
  const Frame* const frame = window_ ? window_->GetFrame() : nullptr;
  return frame ? frame->HasTransientUserActivation() : snapshot_.is_active;
}

}  // namespace mitto
