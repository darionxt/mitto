// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/dom/keyboard_event_manager.h"

#include <algorithm>
#include <string_view>

#include "mitto/css/css_selector.h"
#include "mitto/dom/close_watcher.h"
#include "mitto/dom/document.h"
#include "mitto/dom/element.h"
#include "mitto/dom/event_target.h"
#include "mitto/dom/focus_controller.h"
#include "mitto/dom/frame.h"
#include "mitto/dom/html_element.h"
#include "mitto/dom/input_device_capabilities.h"
#include "mitto/dom/keyboard_event.h"
#include "mitto/dom/web_keyboard_event.h"
#include "mitto/dom/window.h"
#include "v8/include/cppgc/persistent.h"

namespace mitto {
namespace {

// Document::EventTargetNodeForDocument().
Node* EventTargetNodeForDocument(const Document& document) {
  Node* node = document.FocusedElement();
  if (!node && document.IsHTMLDocument()) {
    node = document.Body();
  }
  return node ? node : document.DocumentElement();
}

// KeycodeConverter::IsDomKeyForModifier(), by the names of the keys.
bool IsModifier(std::u16string_view key) {
  static constexpr std::u16string_view kModifiers[] = {
      u"Accel",   u"Alt",     u"AltGraph",   u"CapsLock",
      u"Control", u"Fn",      u"FnLock",     u"Hyper",
      u"Meta",    u"NumLock", u"Shift",      u"ScrollLock",
      u"Super",   u"Symbol",  u"SymbolLock", u"ShiftLevel5"};
  return std::ranges::contains(kModifiers, key);
}

// Node::UpdateHadKeyboardEvent().
void UpdateHadKeyboardEvent(Node& node) {
  Document& document = node.GetDocument();
  if (document.HadKeyboardEvent()) {
    return;
  }
  document.SetHadKeyboardEvent(true);
  // Changes to HadKeyboardEvent may affect :focus-visible matching.
  if (node.GetLayoutObject() && node.IsElementNode()) {
    static_cast<Element&>(node).PseudoStateChanged(
        CssPseudoType::kFocusVisible);
  }
}

WebInputEventResult ToWebInputEventResult(DispatchEventResult result) {
  switch (result) {
    case DispatchEventResult::kNotCanceled:
      return WebInputEventResult::kNotHandled;
    case DispatchEventResult::kCanceledByEventHandler:
      return WebInputEventResult::kHandledApplication;
    case DispatchEventResult::kCanceledByDefaultEventHandler:
      return WebInputEventResult::kHandledSystem;
  }
}

void DefaultTabEventHandler(Frame& frame, KeyboardEvent& event) {
  // We should only advance focus on tabs if no special modifier keys are held
  // down. Tabs can be used in design mode editing.
  if (event.CtrlKey() || event.MetaKey() || event.AltKey() ||
      frame.DomWindow()->GetDocument().InDesignMode()) {
    return;
  }
  const FocusType focus_type =
      event.ShiftKey() ? FocusType::kBackward : FocusType::kForward;
  if (frame.GetFocusController().AdvanceFocus(
          focus_type, /*initial_focus=*/false,
          frame.DomWindow()->GetInputDeviceCapabilities()->FiresTouchEvents(
              false))) {
    event.SetDefaultHandled();
  }
}

}  // namespace

// static
void KeyboardEventManager::DefaultKeyboardEventHandler(Frame& frame,
                                                       KeyboardEvent& event) {
  // Nothing here is for the keydown of an input method, of the key code 229.
  if (event.Type() != u"keydown" || event.KeyCode() == 0xE5) {
    return;
  }
  if (event.Key() == u"Tab") {
    DefaultTabEventHandler(frame, event);
  } else if (event.Key() == u"Escape") {
    // DefaultEscapeEventHandler().
    frame.DomWindow()->GetCloseWatcherStack().EscapeKeyHandler(event);
  }
}

// static
WebInputEventResult KeyboardEventManager::KeyEvent(
    Frame& frame,
    const WebKeyboardEvent& key) {
  const cppgc::Persistent<Window> window(frame.DomWindow());
  if (!window || !window->HasDocument()) {
    return WebInputEventResult::kNotHandled;
  }
  // Check for cases where we are too early for events -- possible unmatched key
  // up from pressing return in the location bar.
  const cppgc::Persistent<Node> node(
      EventTargetNodeForDocument(window->GetDocument()));
  if (!node) {
    return WebInputEventResult::kNotHandled;
  }

  // To be meaningful enough to indicate user intention, a keyboard event needs
  // - not to be a modifier event
  // https://crbug.com/709765
  const bool down = key.type == WebKeyboardEvent::Type::kRawKeyDown;
  if (down && !IsModifier(key.key) && key.key != u"Escape") {
    frame.NotifyUserActivation();
  }

  KeyboardEvent* const event = KeyboardEvent::Create(key, *window);
  // If this keydown did not involve a meta-key press, update the keyboard
  // event state and trigger :focus-visible matching if necessary.
  if (down && !event->CtrlKey() && !event->AltKey() && !event->MetaKey()) {
    UpdateHadKeyboardEvent(*node);
  }
  const DispatchEventResult result = node->DispatchEventWithResult(event);
  // If frame changed as a result of keydown dispatch, then return early to
  // avoid sending a subsequent keypress message to the new frame.
  if (down && result == DispatchEventResult::kNotCanceled &&
      frame.DomWindow() &&
      &frame.GetFocusController().FocusedOrMainFrame() != &frame) {
    return WebInputEventResult::kHandledSystem;
  }
  return ToWebInputEventResult(result);
}

}  // namespace mitto
