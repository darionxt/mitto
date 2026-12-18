// Copyright 2024 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/layout/inline/logical_line_container.h"

#include "mitto/bindings/script_wrappable.h"
#include "mitto/layout/inline/logical_line_item.h"

namespace mitto {

LogicalLineContainer::LogicalLineContainer()
    : base_line_(bindings::MakeGarbageCollected<LogicalLineItems>()) {}

LogicalLineContainer::~LogicalLineContainer() = default;

void LogicalLineContainer::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(base_line_);
}

void LogicalLineContainer::Clear() {
  base_line_->clear();
}

void LogicalLineContainer::Shrink() {
  base_line_->Shrink(0);
}

void LogicalLineContainer::MoveInBlockDirection(LayoutUnit delta) {
  base_line_->MoveInBlockDirection(delta);
}

uint32_t LogicalLineContainer::EstimatedFragmentItemCount() const {
  return 1 + base_line_->size();
}

}  // namespace mitto
