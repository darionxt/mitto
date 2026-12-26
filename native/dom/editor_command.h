// Copyright 2006 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/editing/commands/editor_command.cc
// Upstream: third_party/blink/renderer/core/editing/commands/editor_command.h

#ifndef MITTO_DOM_EDITOR_COMMAND_H_
#define MITTO_DOM_EDITOR_COMMAND_H_

#include <stdint.h>

#include <string>
#include <string_view>

#include "mitto/dom/editing_commands_utilities.h"
#include "mitto/dom/selection_modifier.h"
#include "v8/include/cppgc/macros.h"

namespace mitto {

class Document;

enum class EditingTriState : uint8_t {
  kFalse,
  kMixed,
  kTrue,
};

// A command that a script names to execCommand() and the queryCommand*()
// methods of a document, in any case.
class EditorCommand {
  CPPGC_STACK_ALLOCATED();

 public:
  struct Entry;

  // None for a name that scripts can't use, and in a document that no frame
  // shows.
  EditorCommand(Document& document, std::u16string_view name);

  bool IsSupported() const { return entry_; }
  // These three are of the selection that there is now.
  bool IsEnabled() const;
  EditingTriState GetState() const;
  std::u16string GetValue() const;
  bool IsValueInterpretedAsHTML() const;
  // Whether the command ran. A Known Gap does not.
  bool Execute(const std::u16string& value) const;

 private:
  Document& document_;
  const Entry* const entry_;
};

// The user's key deletes the selection, or for a caret as far as `granularity`
// goes, unless a listener cancels its beforeinput event. Returns whether the
// key has had its effect with that, which it has not where nothing is editable.
// A frame shows `document`.
bool DeleteByKey(Document& document,
                 DeleteDirection direction,
                 TextGranularity granularity);

// The user's key selects all (FrameSelection::SelectAll()). Returns whether it
// may: not in an editing host that looks empty. A frame shows `document`.
bool SelectAllByKey(Document& document);

}  // namespace mitto

#endif  // MITTO_DOM_EDITOR_COMMAND_H_
