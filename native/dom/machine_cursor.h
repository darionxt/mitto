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
//
// The cursor of the Machine that a Page is on, which all of its windows share:
// whether it shows, as the CursorManager of Chrome's browser process has it on
// Windows, where typing hides it. While it is hidden, nothing that comes under
// a mouse that rests is hovered.
//
// Upstream: ui/wm/core/cursor_manager.cc
// Upstream: ui/wm/core/compound_event_filter.cc
// Upstream: third_party/blink/renderer/core/editing/ime/input_method_controller.cc

#ifndef MITTO_DOM_MACHINE_CURSOR_H_
#define MITTO_DOM_MACHINE_CURSOR_H_

namespace mitto {

class Document;
class Frame;
struct WebKeyboardEvent;

namespace machine_cursor {

// CursorManager::ShouldHideCursorOnKeyEvent(): whether `key`, which goes to
// `document`, hides the cursor, where Windows' setting for it is as it comes:
// one that gives a character, but Escape and a shortcut, into text that a user
// may edit, while no button of the mouse is down.
bool IsHiddenBy(const WebKeyboardEvent& key, Document& document);

// What typing does, and any use of the mouse after it.
void Hide();
void Show();

// aura::Env's mouse_button_flags_: whether a button is down after an event of
// the mouse.
void SetHasButtonDown(bool has_button_down);

// Page::IsCursorVisible() of the page that `frame` is in. Only the process of
// the window's top-level frame hears that the cursor hides.
bool IsVisibleTo(const Frame& frame);

}  // namespace machine_cursor
}  // namespace mitto

#endif  // MITTO_DOM_MACHINE_CURSOR_H_
