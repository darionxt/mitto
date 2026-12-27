// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Copyright (C) 2014 Google Inc. All rights reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions are
// met:
//
//     * Redistributions of source code must retain the above copyright
// notice, this list of conditions and the following disclaimer.
//     * Redistributions in binary form must reproduce the above
// copyright notice, this list of conditions and the following disclaimer
// in the documentation and/or other materials provided with the
// distribution.
//     * Neither the name of Google Inc. nor the names of its
// contributors may be used to endorse or promote products derived from
// this software without specific prior written permission.
//
// THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS
// "AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT
// LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR
// A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT
// OWNER OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL,
// SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT
// LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE,
// DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
// THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
//
// Upstream: third_party/blink/renderer/core/events/current_input_event.cc
// Upstream: third_party/blink/renderer/core/frame/web_frame_widget_impl.cc

#include "mitto/dom/current_input_event.h"

#include "base/auto_reset.h"

namespace mitto {

namespace {

// Of the main thread, which alone handles input.
const WebMouseEvent* g_mouse_event = nullptr;
const WebKeyboardEvent* g_keyboard_event = nullptr;

}  // namespace

// static
const WebMouseEvent* CurrentInputEvent::GetMouseEvent() {
  return g_mouse_event;
}

// static
const WebKeyboardEvent* CurrentInputEvent::GetKeyboardEvent() {
  return g_keyboard_event;
}

CurrentInputEvent::Scope::Scope(const WebMouseEvent& event)
    : mouse_event_(&g_mouse_event, &event),
      keyboard_event_(&g_keyboard_event, nullptr) {}

CurrentInputEvent::Scope::Scope(const WebKeyboardEvent& event)
    : mouse_event_(&g_mouse_event, nullptr),
      keyboard_event_(&g_keyboard_event, &event) {}

CurrentInputEvent::Scope::~Scope() = default;

}  // namespace mitto
