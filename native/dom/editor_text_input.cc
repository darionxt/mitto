// Copyright (C) 2006, 2007, 2008, 2009, 2010, 2011 Apple Inc. All rights
// reserved.
// Copyright (C) 2006 Alexey Proskuryakov (ap@webkit.org)
// Copyright (C) 2012 Digia Plc. and/or its subsidiary(-ies)
// Copyright (C) 2006, 2007, 2008, 2011 Apple Inc. All rights reserved.
// Copyright (C) 2008 Nokia Corporation and/or its subsidiary(-ies)
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions
// are met:
// 1. Redistributions of source code must retain the above copyright
//    notice, this list of conditions and the following disclaimer.
// 2. Redistributions in binary form must reproduce the above copyright
//    notice, this list of conditions and the following disclaimer in the
//    documentation and/or other materials provided with the distribution.
//
// THIS SOFTWARE IS PROVIDED BY APPLE COMPUTER, INC. ``AS IS'' AND ANY
// EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
// IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
// PURPOSE ARE DISCLAIMED.  IN NO EVENT SHALL APPLE COMPUTER, INC. OR
// CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL,
// EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO,
// PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR
// PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY
// OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.

#include "mitto/dom/editor_text_input.h"

#include "base/check_op.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/dom/document.h"
#include "mitto/dom/edit_command.h"
#include "mitto/dom/editing_fragments.h"
#include "mitto/dom/editing_utilities.h"
#include "mitto/dom/event_target.h"
#include "mitto/dom/focus_controller.h"
#include "mitto/dom/frame.h"
#include "mitto/dom/frame_selection.h"
#include "mitto/dom/input_event.h"
#include "mitto/dom/keyboard_event.h"
#include "mitto/dom/position.h"
#include "mitto/dom/replace_selection_command.h"
#include "mitto/dom/selection_template.h"
#include "mitto/dom/text_control_element.h"
#include "mitto/dom/text_event.h"
#include "mitto/dom/typing_command.h"
#include "mitto/dom/visible_selection.h"
#include "mitto/dom/window.h"
#include "mitto/layout/scroll_into_view_util.h"
#include "v8/include/cppgc/persistent.h"

namespace mitto {
namespace {

VisibleSelection VisibleSelectionOf(Document& document) {
  document.UpdateStyleAndLayout();
  return document.EnsureFrameSelection().ComputeVisibleSelectionInDomTree();
}

// Editor::SelectionForCommand(): when an event handler has moved the selection
// outside of a text control we should use the target control's selection for
// this editing operation.
VisibleSelection SelectionForTextEvent(Document& document,
                                       const TextEvent& event) {
  document.UpdateStyleAndLayout();
  const SelectionInDomTree selection =
      document.EnsureFrameSelection().GetSelectionInDomTree();
  const Node* const target =
      event.Target() ? event.Target()->ToNode() : nullptr;
  if (target && IsTextControl(*target) &&
      (selection.IsNone() ||
       EnclosingTextControl(selection.anchor) != target)) {
    const SelectionInDomTree selection_of_target =
        static_cast<const TextControlElement*>(target)->Selection();
    if (!selection_of_target.IsNone()) {
      return VisibleSelection(selection_of_target);
    }
  }
  return VisibleSelection(selection);
}

// Editor::RevealSelectionAfterEditingOperation().
void RevealSelection(Document& document) {
  document.EnsureFrameSelection().RevealSelection(
      ScrollAlignment::ToEdgeIfNeeded());
}

// Editor::InsertLineBreak() and Editor::InsertParagraphSeparator().
bool InsertNewline(Document& document, bool is_line_break) {
  const VisibleSelection selection = VisibleSelectionOf(document);
  if (!selection.RootEditableElement()) {
    return false;
  }
  if (!(is_line_break || !IsRichlyEditablePosition(selection.Anchor())
            ? TypingCommand::InsertLineBreak(document)
            : TypingCommand::InsertParagraphSeparator(document))) {
    return false;
  }
  RevealSelection(document);
  return true;
}

// Editor::InsertTextWithoutSendingTextEvent().
bool InsertText(Document& document, const TextEvent& event) {
  const VisibleSelection selection = SelectionForTextEvent(document, event);
  if (!selection.RootEditableElement()) {
    return false;
  }
  EditingState editing_state;
  TypingCommand::InsertText(document, event.Data(), selection.AsSelection(),
                            editing_state);
  if (editing_state.IsAborted()) {
    return false;
  }
  // That of the frame with the focus, which a listener may have moved.
  Document& edited = selection.Start().AnchorNode()->GetDocument();
  if (Frame* const frame = edited.GetFrame()) {
    Window* const window =
        frame->GetFocusController().FocusedOrMainFrame().DomWindow();
    if (window && window->HasDocument()) {
      RevealSelection(window->GetDocument());
    }
  }
  return true;
}

// Editor::ReplaceSelectionWithFragment() and
// Editor::ReplaceSelectionWithText().
void Paste(Document& document, const TextEvent& event) {
  const VisibleSelection selection = VisibleSelectionOf(document);
  if (selection.IsNone() || !IsEditablePosition(selection.Start())) {
    return;
  }
  DocumentFragment* const fragment =
      event.PastingFragment()
          ? event.PastingFragment()
          : CreateFragmentFromText(selection.ToNormalizedEphemeralRange(),
                                   event.Data());
  bindings::MakeGarbageCollected<ReplaceSelectionCommand>(
      document, *fragment,
      ReplaceSelectionCommand::Options{.match_style = true,
                                       .prevent_nesting = true},
      InputEvent::Kind::kInsertFromPaste, event.GetDataTransfer())
      ->Apply();
  RevealSelection(document);
}

}  // namespace

bool HandleTextInputEvent(Document& document,
                          const std::u16string& text,
                          const KeyboardEvent& keypress,
                          bool is_line_break) {
  // Platforms should differentiate real commands like selectAll from text input
  // in disguise (like insertNewline), and avoid dispatching text input events
  // from keydown default handlers.
  DCHECK_EQ(keypress.Type(), u"keypress");
  EventTarget* const target = keypress.Target();
  Frame* const frame = document.GetFrame();
  if (!frame || !frame->DomWindow() || !target) {
    return false;
  }
  const cppgc::Persistent<TextEvent> event(
      TextEvent::Create(*frame->DomWindow(), text, is_line_break));
  event->SetUnderlyingEvent(&keypress);
  target->DispatchEvent(event.Get());
  return event->DefaultHandled() || event->DefaultPrevented();
}

void DefaultTextInputEventHandler(Document& document, TextEvent& event) {
  // The default of a drop is EditDrag's, which leaves the event for it.
  if (event.IsDrop()) {
    return;
  }
  if (event.IsPaste()) {
    Paste(document, event);
    event.SetDefaultHandled();
    return;
  }
  if (event.Data() == u"\n" ? InsertNewline(document, event.IsLineBreak())
                            : InsertText(document, event)) {
    event.SetDefaultHandled();
  }
}

}  // namespace mitto
