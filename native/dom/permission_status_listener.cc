// Copyright 2021 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/dom/permission_status_listener.h"

#include <utility>

#include "mitto/dom/permission_status.h"

namespace mitto {

PermissionStatusListener::PermissionStatusListener(int kind,
                                                   std::u16string name)
    : kind_(kind), name_(std::move(name)) {}

PermissionStatusListener::~PermissionStatusListener() = default;

void PermissionStatusListener::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(observers_);
}

void PermissionStatusListener::OnPermissionStatusChange(std::u16string state) {
  if (state_ == state) {
    return;
  }
  state_ = std::move(state);
  // A copy, as a listener of the event may ask for another PermissionStatus.
  for (const auto& observer : observers_.ToVector()) {
    observer->OnPermissionStatusChange();
  }
}

void PermissionStatusListener::AddObserver(PermissionStatus& observer) {
  observers_.push_back(&observer);
}

void PermissionStatusListener::ContextDestroyed() {
  observers_.clear();
}

}  // namespace mitto
