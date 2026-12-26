// Copyright 2017 The Chromium Authors
// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/dom/relocatable_position.h"

#include <stdint.h>

#include "base/check.h"
#include "mitto/bindings/exception_state.h"
#include "mitto/dom/document.h"
#include "mitto/dom/node.h"
#include "mitto/dom/position.h"
#include "mitto/dom/range.h"
#include "v8/include/v8-isolate.h"

namespace mitto {

RelocatablePosition::RelocatablePosition(const Position& position)
    : original_position_(position) {
  if (position.IsNull()) {
    return;
  }
  range_ = Range::Create(*position.GetDocument());
  bindings::ExceptionState exception_state(v8::Isolate::GetCurrent());
  Node* const container = position.ComputeContainerNode();
  const uint32_t offset = position.ComputeOffsetInContainerNode();
  range_->SetStart(container, offset, exception_state);
  range_->SetEnd(container, offset, exception_state);
  DCHECK(!exception_state.HadException());
}

RelocatablePosition::~RelocatablePosition() = default;

Position RelocatablePosition::GetPosition() const {
  if (!range_) {
    return Position();
  }
  const Position position(range_->StartContainer(), range_->StartOffset());
  DCHECK(position.IsNotNull());
  return original_position_.IsConnected() &&
                 original_position_.IsEquivalent(position)
             ? original_position_
             : position;
}

}  // namespace mitto
