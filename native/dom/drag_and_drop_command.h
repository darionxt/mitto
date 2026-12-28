// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#ifndef MITTO_DOM_DRAG_AND_DROP_COMMAND_H_
#define MITTO_DOM_DRAG_AND_DROP_COMMAND_H_

#include "mitto/dom/composite_edit_command.h"

// The edits of one drop, the deletion of what was dragged and the insertion,
// which it holds together so that one undo takes back both. It does nothing
// itself, and is the last command of its document's editor while they run.
//
// Upstream: third_party/blink/renderer/core/editing/commands/drag_and_drop_command.h
// Upstream: third_party/blink/renderer/core/editing/commands/drag_and_drop_command.cc

namespace mitto {

class Document;
class EditingState;

class DragAndDropCommand final : public CompositeEditCommand {
 public:
  explicit DragAndDropCommand(Document& document);
  ~DragAndDropCommand() override;

  // CompositeEditCommand:
  bool IsDragAndDropCommand() const override;

 private:
  // CompositeEditCommand:
  void DoApply(EditingState& editing_state) override;
};

}  // namespace mitto

#endif  // MITTO_DOM_DRAG_AND_DROP_COMMAND_H_
