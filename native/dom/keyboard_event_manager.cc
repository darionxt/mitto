// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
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
#include <string_view>

#include "mitto/css/css_selector.h"
#include "mitto/dom/document.h"
#include "mitto/dom/element.h"
#include "mitto/dom/event_target.h"
#include "mitto/dom/focus_controller.h"
#include "mitto/dom/frame.h"
#include "mitto/dom/html_element.h"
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

}  // namespace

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
