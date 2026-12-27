// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Copyright (C) 2011 Google Inc. All Rights Reserved.
// Copyright (C) 2012 Apple Inc. All rights reserved.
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
// THIS SOFTWARE IS PROVIDED BY APPLE INC. ``AS IS'' AND ANY
// EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
// IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
// PURPOSE ARE DISCLAIMED.  IN NO EVENT SHALL APPLE INC. OR
// CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL,
// EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO,
// PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR
// PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY
// OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
//
// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
//           (C) 2001 Dirk Mueller (mueller@kde.org)
//           (C) 2006 Alexey Proskuryakov (ap@webkit.org)
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009, 2011, 2012 Apple Inc. All
// rights reserved.
// Copyright (C) 2008, 2009 Torch Mobile Inc. All rights reserved.
// (http://www.torchmobile.com/)
// Copyright (C) 2008, 2009, 2011, 2012 Google Inc. All rights reserved.
// Copyright (C) 2010 Nokia Corporation and/or its subsidiary(-ies)
// Copyright (C) Research In Motion Limited 2010-2011. All rights reserved.
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009, 2010, 2011 Apple Inc. All
// rights reserved.
// Copyright (C) 2008 Nokia Corporation and/or its subsidiary(-ies)
// Copyright (C) 2009 Torch Mobile Inc. All rights reserved.
// (http://www.torchmobile.com/)
//
// This library is free software; you can redistribute it and/or
// modify it under the terms of the GNU Library General Public
// License as published by the Free Software Foundation; either
// version 2 of the License, or (at your option) any later version.
//
// This library is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
// Library General Public License for more details.
//
// You should have received a copy of the GNU Library General Public License
// along with this library; see the file COPYING.LIB.  If not, write to
// the Free Software Foundation, Inc., 51 Franklin Street, Fifth Floor,
// Boston, MA 02110-1301, USA.

#include "mitto/dom/keyboard_event_manager.h"

#include <algorithm>
#include <optional>
#include <string>
#include <string_view>

#include "mitto/css/css_selector.h"
#include "mitto/dom/close_watcher.h"
#include "mitto/dom/document.h"
#include "mitto/dom/editor_key_bindings.h"
#include "mitto/dom/element.h"
#include "mitto/dom/event_handling_util.h"
#include "mitto/dom/event_target.h"
#include "mitto/dom/focus_controller.h"
#include "mitto/dom/focus_params.h"
#include "mitto/dom/focusgroup.h"
#include "mitto/dom/frame.h"
#include "mitto/dom/frame_scrolling.h"
#include "mitto/dom/html_element.h"
#include "mitto/dom/input_device_capabilities.h"
#include "mitto/dom/keyboard_event.h"
#include "mitto/dom/node.h"
#include "mitto/dom/scroll_manager.h"
#include "mitto/dom/shadow_root.h"
#include "mitto/dom/us_keyboard.h"
#include "mitto/dom/web_input_event.h"
#include "mitto/dom/web_keyboard_event.h"
#include "mitto/dom/window.h"
#include "mitto/layout/scrollable_area.h"
#include "third_party/icu/source/common/unicode/uchar.h"
#include "v8/include/cppgc/persistent.h"

namespace mitto {
namespace {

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

// WTF::DeprecatedEqualIgnoringCase().
bool EqualIgnoringCase(std::u16string_view a, std::u16string_view b) {
  return std::ranges::equal(a, b, [](char16_t x, char16_t y) {
    return u_foldCase(x, U_FOLD_CASE_DEFAULT) ==
           u_foldCase(y, U_FOLD_CASE_DEFAULT);
  });
}

// TreeScope::GetElementByAccessKey(): the last element of `root`'s tree, or of
// a shadow tree in it, whose accesskey attribute is `key`.
Element* GetElementByAccessKey(const Node& root, std::u16string_view key) {
  if (key.empty()) {
    return nullptr;
  }
  Element* result = nullptr;
  for (Node* node = root.NextInTree(&root); node;
       node = node->NextInTree(&root)) {
    if (!node->IsElementNode()) {
      continue;
    }
    Element& element = static_cast<Element&>(*node);
    const std::u16string* const access_key =
        element.FindAttribute(u"accesskey");
    if (access_key && EqualIgnoringCase(*access_key, key)) {
      result = &element;
    }
    if (const ShadowRoot* const shadow_root = element.GetShadowRoot()) {
      if (Element* const shadow_result =
              GetElementByAccessKey(*shadow_root, key)) {
        result = shadow_result;
      }
    }
  }
  return result;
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

struct KeyScroll {
  ScrollDirection direction;
  ScrollGranularity granularity;
};

// What a key without a character scrolls, if any.
std::optional<KeyScroll> MapKeyCodeForScroll(const KeyboardEvent& event) {
  // A key with Alt is one of the system's.
  if (event.ShiftKey() || event.MetaKey() || event.AltKey()) {
    return std::nullopt;
  }
  const int key_code = event.KeyCode();
  // Match FF behavior in the sense that Ctrl+home/end are the only Ctrl key
  // combinations which affect scrolling.
  if (event.CtrlKey() && key_code != VKEY_HOME && key_code != VKEY_END) {
    return std::nullopt;
  }
  switch (key_code) {
    case VKEY_LEFT:
      return KeyScroll{ScrollDirection::kScrollLeftIgnoringWritingMode,
                       ScrollGranularity::kScrollByLine};
    case VKEY_RIGHT:
      return KeyScroll{ScrollDirection::kScrollRightIgnoringWritingMode,
                       ScrollGranularity::kScrollByLine};
    case VKEY_UP:
      return KeyScroll{ScrollDirection::kScrollUpIgnoringWritingMode,
                       ScrollGranularity::kScrollByLine};
    case VKEY_DOWN:
      return KeyScroll{ScrollDirection::kScrollDownIgnoringWritingMode,
                       ScrollGranularity::kScrollByLine};
    case VKEY_HOME:
      return KeyScroll{ScrollDirection::kScrollUpIgnoringWritingMode,
                       ScrollGranularity::kScrollByDocument};
    case VKEY_END:
      return KeyScroll{ScrollDirection::kScrollDownIgnoringWritingMode,
                       ScrollGranularity::kScrollByDocument};
    case VKEY_PRIOR:  // page up
      return KeyScroll{ScrollDirection::kScrollUpIgnoringWritingMode,
                       ScrollGranularity::kScrollByPage};
    case VKEY_NEXT:  // page down
      return KeyScroll{ScrollDirection::kScrollDownIgnoringWritingMode,
                       ScrollGranularity::kScrollByPage};
    default:
      return std::nullopt;
  }
}

void DefaultSpaceEventHandler(Frame& frame, KeyboardEvent& event) {
  if (event.CtrlKey() || event.MetaKey() || event.AltKey()) {
    return;
  }
  FrameScrolling& frame_scrolling =
      frame.DomWindow()->GetDocument().EnsureFrameScrolling();
  frame_scrolling.WillScrollByKey();
  // Unlike the keys below, it leaves the frames around this one alone.
  if (ScrollManager::LogicalScroll(
          frame,
          event.ShiftKey() ? ScrollDirection::kScrollBlockDirectionBackward
                           : ScrollDirection::kScrollBlockDirectionForward,
          ScrollGranularity::kScrollByPage, /*start_node=*/nullptr,
          /*via_key=*/true) == ScrollManager::LogicalScrollResult::kScrolled) {
    frame_scrolling.DidScrollByKey(event.KeyCode());
    event.SetDefaultHandled();
  }
}

void DefaultNavigationKeyEventHandler(Frame& frame, KeyboardEvent& event) {
  Document& document = frame.DomWindow()->GetDocument();
  if (focusgroup::HandleKeyboardEvent(event, document)) {
    event.SetDefaultHandled();
    return;
  }
  const std::optional<KeyScroll> scroll = MapKeyCodeForScroll(event);
  if (!scroll) {
    return;
  }
  FrameScrolling& frame_scrolling = document.EnsureFrameScrolling();
  frame_scrolling.WillScrollByKey();
  if (ScrollManager::BubblingScroll(frame, scroll->direction,
                                    scroll->granularity,
                                    /*start_node=*/nullptr, /*via_key=*/true)) {
    frame_scrolling.DidScrollByKey(event.KeyCode());
    event.SetDefaultHandled();
  }
}

}  // namespace

// static
bool KeyboardEventManager::HandleAccessKey(Frame& frame,
                                           const WebKeyboardEvent& event) {
  // IE matches lower and upper case access keys regardless of Shift key state -
  // but if both upper and lower case variants are present in a document, the
  // correct element is matched based on Shift key state. Blink ignores the
  // Shift key.
  if ((event.modifiers &
       (WebInputEvent::kKeyModifiers & ~WebInputEvent::kShiftKey)) !=
      WebInputEvent::kAltKey) {
    return false;
  }
  Window* const window = frame.DomWindow();
  if (!window || !window->HasDocument()) {
    return false;
  }
  const cppgc::Persistent<Element> element(
      GetElementByAccessKey(window->GetDocument(), event.text));
  if (!element) {
    return false;
  }
  element->Focus(FocusParams(SelectionBehaviorOnFocus::kReset,
                             FocusType::kAccessKey, {},
                             FocusTrigger::kUserGesture));
  element->AccessKeyAction();
  return true;
}

// static
void KeyboardEventManager::DefaultKeyboardEventHandler(Frame& frame,
                                                       KeyboardEvent& event) {
  Document& document = frame.DomWindow()->GetDocument();
  // The editor's events may have taken the document away.
  const auto shows_document = [&frame, &document] {
    return frame.DomWindow() && frame.DomWindow()->HasDocument() &&
           &frame.DomWindow()->GetDocument() == &document;
  };
  if (event.Type() == u"keypress") {
    if (HandleEditingKeyboardEvent(document, event)) {
      event.SetDefaultHandled();
    } else if (event.CharCode() == u' ' && shows_document()) {
      DefaultSpaceEventHandler(frame, event);
    }
    return;
  }
  if (event.Type() == u"keyup") {
    if (FrameScrolling* const scrolling = document.ExistingFrameScrolling();
        scrolling && !event.DefaultHandled()) {
      scrolling->DidReleaseKey(event.KeyCode());
    }
    return;
  }
  // Nothing here is for the keydown of an input method, of the key code 229.
  if (event.Type() != u"keydown" || event.KeyCode() == 0xE5) {
    return;
  }
  // Editor commands can consume Home/End before focusgroup navigation, so try
  // focusgroup navigation first.
  const std::u16string& key = event.Key();
  const bool is_home_or_end = key == u"Home" || key == u"End";
  if ((is_home_or_end && focusgroup::HandleKeyboardEvent(event, document)) ||
      HandleEditingKeyboardEvent(document, event)) {
    event.SetDefaultHandled();
    return;
  }

  if (!shows_document()) {
    return;
  }
  if (key == u"Tab") {
    DefaultTabEventHandler(frame, event);
  } else if (key == u"Escape") {
    // DefaultEscapeEventHandler().
    frame.DomWindow()->GetCloseWatcherStack().EscapeKeyHandler(event);
  } else if (key != u"Enter") {
    DefaultNavigationKeyEventHandler(frame, event);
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
  return event_handling_util::ToWebInputEventResult(result);
}

}  // namespace mitto
