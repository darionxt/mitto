// What the editor does by itself for a key that no listener canceled, as
// Blink's Editor::HandleEditingKeyboardEvent() finds the command of the key in
// EditingBehavior's table for Windows and runs it if it is enabled: the arrow
// keys, Home, End, Page Up and Page Down move the caret in editable text or,
// with Shift, extend the selection, and Ctrl+A selects all. The keys that
// change the text have no command here yet.
//
// Upstream: third_party/blink/renderer/core/editing/commands/editor_command.cc
// Upstream: third_party/blink/renderer/core/editing/commands/move_commands.cc
// Upstream: third_party/blink/renderer/core/editing/editing_behavior.cc
// Upstream: third_party/blink/renderer/core/editing/editor_key_bindings.cc

#ifndef MITTO_DOM_EDITOR_KEY_BINDINGS_H_
#define MITTO_DOM_EDITOR_KEY_BINDINGS_H_

namespace mitto {

class Document;
class KeyboardEvent;

// Whether the editor handled `event`, a keydown in `document`, which a frame
// shows. The events that a command fires may take the frame away.
bool HandleEditingKeyboardEvent(Document& document, const KeyboardEvent& event);

}  // namespace mitto

#endif  // MITTO_DOM_EDITOR_KEY_BINDINGS_H_
