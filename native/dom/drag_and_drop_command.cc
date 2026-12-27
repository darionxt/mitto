// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/dom/drag_and_drop_command.h"

#include "base/notreached.h"

namespace mitto {

DragAndDropCommand::DragAndDropCommand(Document& document)
    : CompositeEditCommand(document) {}

DragAndDropCommand::~DragAndDropCommand() = default;

bool DragAndDropCommand::IsDragAndDropCommand() const {
  return true;
}

void DragAndDropCommand::DoApply(EditingState& editing_state) {
  NOTREACHED();
}

}  // namespace mitto
