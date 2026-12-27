// Copyright 2013 The Chromium Authors
// Copyright 2012 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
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

#include "mitto/dom/machine_cursor.h"

#include <stdint.h>

#include <string_view>

#include "mitto/dom/document.h"
#include "mitto/dom/editing_utilities.h"
#include "mitto/dom/element.h"
#include "mitto/dom/frame.h"
#include "mitto/dom/frame_selection.h"
#include "mitto/dom/remote_window.h"
#include "mitto/dom/selection_template.h"
#include "mitto/dom/text_control_element.h"
#include "mitto/dom/visible_selection.h"
#include "mitto/dom/web_input_event.h"
#include "mitto/dom/web_keyboard_event.h"
#include "mitto/dom/window.h"
#include "third_party/icu/source/common/unicode/utf16.h"

namespace mitto::machine_cursor {
namespace {

bool g_is_visible = true;
bool g_has_button_down = false;

// DomKey::IsCharacter(): whether KeyboardEvent's `key` is a character or one of
// the names that stand for one. Escape does too, which hides nothing.
bool IsCharacter(std::u16string_view key) {
  return key.size() == 1 || (key.size() == 2 && U16_IS_LEAD(key[0])) ||
         key == u"Backspace" || key == u"Tab" || key == u"Enter" ||
         key == u"Delete";
}

// RootEditableElementOfSelection().
bool IsSelectionEditable(const FrameSelection& frame_selection) {
  const SelectionInDomTree selection = frame_selection.GetSelectionInDomTree();
  if (selection.IsNone()) {
    return false;
  }
  if (RootEditableElementOf(selection.Anchor())) {
    return true;
  }
  // The anchor may be just before what is edited.
  frame_selection.GetDocument().UpdateStyleAndLayout();
  return RootEditableElementOf(
             frame_selection.ComputeVisibleSelectionInDomTree().Start()) !=
         nullptr;
}

// InputMethodController::TextInputType() is not kWebTextInputTypeNone.
bool TakesText(Document& document) {
  Element* const focused = document.FocusedElement();
  if (!focused) {
    return false;
  }
  // Blink asks the selection first, which may lay out the page.
  const TextControlElement* const control = AsTextControl(*focused);
  const bool is_editable =
      control ? control->IsTextControl() && !control->IsDisabledOrReadOnly()
              : IsEditable(*focused);
  return is_editable && IsSelectionEditable(document.EnsureFrameSelection());
}

}  // namespace

bool IsHiddenBy(const WebKeyboardEvent& key, Document& document) {
  constexpr uint32_t kShortcutModifiers = WebInputEvent::kAltKey |
                                          WebInputEvent::kControlKey |
                                          WebInputEvent::kMetaKey;
  return g_is_visible && key.type == WebKeyboardEvent::Type::kRawKeyDown &&
         IsCharacter(key.key) && !g_has_button_down &&
         (key.modifiers & kShortcutModifiers) == 0 && TakesText(document);
}

void Hide() {
  g_is_visible = false;
}

void Show() {
  g_is_visible = true;
}

void SetHasButtonDown(bool has_button_down) {
  g_has_button_down = has_button_down;
}

bool IsVisibleTo(const Frame& frame) {
  if (g_is_visible) {
    return true;
  }
  const Frame* top = &frame;
  while (const Frame* const parent = top->Parent()) {
    top = parent;
  }
  const Window* const window = frame.DomWindow();
  const Window* const top_window = top->DomWindow();
  return window && top_window &&
         !IsInSameProcess(window->Process(), top_window->Process());
}

}  // namespace mitto::machine_cursor
