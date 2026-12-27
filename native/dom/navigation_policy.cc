/*
 * Copyright (C) 2009 Google Inc. All rights reserved.
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions are
 * met:
 *
 *     * Redistributions of source code must retain the above copyright
 * notice, this list of conditions and the following disclaimer.
 *     * Redistributions in binary form must reproduce the above
 * copyright notice, this list of conditions and the following disclaimer
 * in the documentation and/or other materials provided with the
 * distribution.
 *     * Neither the name of Google Inc. nor the names of its
 * contributors may be used to endorse or promote products derived from
 * this software without specific prior written permission.
 *
 * THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS
 * "AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT
 * LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR
 * A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT
 * OWNER OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL,
 * SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT
 * LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE,
 * DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
 * THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
 * (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
 * OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
 */

#include "mitto/dom/navigation_policy.h"

#include "mitto/dom/current_input_event.h"
#include "mitto/dom/document.h"
#include "mitto/dom/event.h"
#include "mitto/dom/mouse_event.h"
#include "mitto/dom/sandbox_flags.h"
#include "mitto/dom/ui_event_with_key_state.h"
#include "mitto/dom/us_keyboard.h"
#include "mitto/dom/web_input_event.h"
#include "mitto/dom/web_keyboard_event.h"
#include "mitto/dom/web_mouse_event.h"
#include "mitto/dom/window.h"

namespace mitto {

namespace {

// NavigationPolicyFromEventInternal(): a MouseEvent's button and keys, or a
// KeyboardEvent's keys, which simulate a click of the first button.
NavigationPolicy NavigationPolicyFromEventInternal(const Event* event,
                                                   bool mac) {
  if (!event || (!event->IsMouseEvent() && !event->IsKeyboardEvent())) {
    return NavigationPolicy::kCurrentTab;
  }
  const auto& keys = static_cast<const UIEventWithKeyState&>(*event);
  const int16_t button =
      event->IsMouseEvent() ? static_cast<const MouseEvent&>(keys).Button() : 0;
  return NavigationPolicyFromEventModifiers(button, keys.CtrlKey(),
                                            keys.ShiftKey(), keys.AltKey(),
                                            keys.MetaKey(), mac);
}

// NavigationPolicyFromCurrentEvent(): what the input that is handled asks for,
// a button that comes up or a key of Enter, which clicks.
NavigationPolicy NavigationPolicyFromCurrentEvent(bool mac) {
  int16_t button = 0;
  uint32_t modifiers = 0;
  if (const WebMouseEvent* const mouse_event =
          CurrentInputEvent::GetMouseEvent()) {
    if (mouse_event->type != WebMouseEvent::Type::kMouseUp) {
      return NavigationPolicy::kCurrentTab;
    }
    switch (mouse_event->button) {
      case WebPointerProperties::Button::kLeft:
        button = 0;
        break;
      case WebPointerProperties::Button::kMiddle:
        button = 1;
        break;
      case WebPointerProperties::Button::kRight:
        button = 2;
        break;
      default:
        return NavigationPolicy::kCurrentTab;
    }
    modifiers = mouse_event->modifiers;
  } else if (const WebKeyboardEvent* const key_event =
                 CurrentInputEvent::GetKeyboardEvent();
             key_event && key_event->windows_key_code == VKEY_RETURN) {
    modifiers = key_event->modifiers;
  } else {
    return NavigationPolicy::kCurrentTab;
  }
  return NavigationPolicyFromEventModifiers(
      button, modifiers & WebInputEvent::kControlKey,
      modifiers & WebInputEvent::kShiftKey, modifiers & WebInputEvent::kAltKey,
      modifiers & WebInputEvent::kMetaKey, mac);
}

}  // namespace

NavigationPolicy NavigationPolicyFromEventModifiers(int16_t button,
                                                    bool ctrl,
                                                    bool shift,
                                                    bool alt,
                                                    bool meta,
                                                    bool mac) {
  const bool new_tab_modifier = (button == 1) || (mac ? meta : ctrl);
  if (new_tab_modifier && alt && !shift) {
    return NavigationPolicy::kSplitView;
  }
  if (!new_tab_modifier && !shift && !alt) {
    return NavigationPolicy::kCurrentTab;
  } else if (new_tab_modifier) {
    return shift ? NavigationPolicy::kNewForegroundTab
                 : NavigationPolicy::kNewBackgroundTab;
  }
  return shift ? NavigationPolicy::kNewWindow : NavigationPolicy::kDownload;
}

NavigationPolicy NavigationPolicyFromEvent(const Event* event,
                                           const Window& window) {
  const bool mac = window.Start().navigator.platform == "MacIntel";
  const NavigationPolicy event_policy =
      NavigationPolicyFromEventInternal(event, mac);
  if (event_policy == NavigationPolicyFromCurrentEvent(mac)) {
    return event_policy;
  }
  switch (event_policy) {
    // No downloads from synthesized events without user intention.
    case NavigationPolicy::kDownload:
    // No split view from synthesized events without user intention.
    case NavigationPolicy::kSplitView:
      return NavigationPolicy::kCurrentTab;
    // No "tab-unders" from synthesized events without user intention.
    case NavigationPolicy::kNewBackgroundTab:
      return NavigationPolicy::kNewForegroundTab;
    case NavigationPolicy::kCurrentTab:
    case NavigationPolicy::kNewForegroundTab:
    case NavigationPolicy::kNewWindow:
      return event_policy;
  }
}

NavigationPolicy NavigationPolicyForFrame(NavigationPolicy policy,
                                          bool untrusted_event,
                                          const Window& window) {
  // A sandboxed iframe with popup restrictions should not be able to open a
  // new browsing context by emulating a user gesture in JS (e.g. Ctrl+click),
  // as kIgnoreSyntheticClicksForSandboxPropagation, on by default, extends to
  // a sandbox that pop-ups do not escape.
  if (policy != NavigationPolicy::kCurrentTab && untrusted_event &&
      window.HasDocument() &&
      (window.GetDocument().IsSandboxed(SandboxFlags::kPopups) ||
       window.GetDocument().IsSandboxed(
           SandboxFlags::kPropagatesToAuxiliaryBrowsingContexts))) {
    return NavigationPolicy::kCurrentTab;
  }
  return policy;
}

}  // namespace mitto
