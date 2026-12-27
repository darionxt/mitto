// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
//           (C) 2001 Dirk Mueller (mueller@kde.org)
// Copyright (C) 2004, 2005, 2006, 2007, 2008 Apple Inc. All rights reserved.
// Copyright (C) 2006 Alexey Proskuryakov (ap@webkit.org)
//           (C) 2007, 2008 Nikolas Zimmermann <zimmermann@kde.org>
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
// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
//           (C) 2000 Simon Hausmann <hausmann@kde.org>
// Copyright (C) 2004, 2006, 2009, 2010 Apple Inc. All rights reserved.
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
//
// Copyright (c) 2013, Opera Software ASA. All rights reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions
// are met:
// 1. Redistributions of source code must retain the above copyright
//    notice, this list of conditions and the following disclaimer.
// 2. Redistributions in binary form must reproduce the above copyright
//    notice, this list of conditions and the following disclaimer in the
//    documentation and/or other materials provided with the distribution.
// 3. Neither the name of Opera Software ASA nor the names of its
//    contributors may be used to endorse or promote products derived
//    from this software without specific prior written permission.
//
// THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS
// "AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT
// LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS
// FOR A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE
// COPYRIGHT HOLDER OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT,
// INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES
// (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR
// SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION)
// HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT,
// STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE)
// ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED
// OF THE POSSIBILITY OF SUCH DAMAGE.

#include "mitto/dom/event_handlers.h"

#include <algorithm>
#include <iterator>
#include <string>
#include <string_view>

#include "mitto/bindings/v8_event_target.h"
#include "mitto/bindings/v8_html_body_element.h"
#include "mitto/bindings/v8_html_frame_set_element.h"
#include "mitto/bindings/v8_message_port.h"
#include "mitto/dom/document.h"
#include "mitto/dom/event_target.h"
#include "mitto/dom/html_body_element.h"
#include "mitto/dom/html_frame_set_element.h"
#include "mitto/dom/message_port.h"
#include "mitto/dom/window.h"
#include "v8/include/v8-primitive.h"

// Upstream: third_party/blink/renderer/core/dom/events/event_target.h
// Upstream: third_party/blink/renderer/core/html/html_body_element.h
// Upstream: third_party/blink/renderer/core/frame/window_event_handlers.h

namespace mitto {

namespace {

// The events whose handlers an HTMLBodyElement takes from its window: those of
// WindowEventHandlers, and the window's own of GlobalEventHandlers, as Blink's
// DEFINE_WINDOW_ATTRIBUTE_EVENT_LISTENER lines have them.
constexpr std::u16string_view kWindowEvents[] = {
    u"afterprint",
    u"beforeprint",
    u"beforeunload",
    u"blur",
    u"error",
    u"focus",
    u"hashchange",
    u"languagechange",
    u"load",
    u"message",
    u"messageerror",
    u"move",
    u"offline",
    u"online",
    u"openerchange",
    u"orientationchange",
    u"pagehide",
    u"pageshow",
    u"popstate",
    u"rejectionhandled",
    u"resize",
    u"scroll",
    u"storage",
    u"timezonechange",
    u"unhandledrejection",
    u"unload",
};

// What the receiver's handler for `type` belongs to: the receiver, or for an
// HTMLBodyElement and a window's event, its window, which may be none.
// Returns false for a receiver that is not an EventTarget.
bool HandlerTarget(v8::Isolate* isolate,
                   v8::Local<v8::Object> receiver,
                   const std::u16string& type,
                   EventTarget** target) {
  EventTarget* const event_target =
      bindings::V8EventTarget::ToWrappable(isolate, receiver);
  if (!event_target) {
    return false;
  }
  *target = event_target;
  // A frameset's are its window's too, as Blink's
  // DEFINE_WINDOW_ATTRIBUTE_EVENT_LISTENER lines of both have them.
  Element* body = bindings::V8HTMLBodyElement::ToWrappable(isolate, receiver);
  if (!body) {
    body = bindings::V8HTMLFrameSetElement::ToWrappable(isolate, receiver);
  }
  if (body && std::find(std::begin(kWindowEvents), std::end(kWindowEvents),
                        type) != std::end(kWindowEvents)) {
    *target = body->GetDocument().DefaultView();
  }
  return true;
}

bool GetEventHandler(v8::Isolate* isolate,
                     v8::Local<v8::Object> receiver,
                     const std::u16string& type,
                     v8::Local<v8::Value>* handler) {
  EventTarget* target = nullptr;
  if (!HandlerTarget(isolate, receiver, type, &target)) {
    return false;
  }
  *handler = target ? target->AttributeEventHandler(isolate, type)
                    : v8::Null(isolate).As<v8::Value>();
  return true;
}

bool SetEventHandler(v8::Isolate* isolate,
                     v8::Local<v8::Object> receiver,
                     const std::u16string& type,
                     v8::Local<v8::Value> handler) {
  EventTarget* target = nullptr;
  if (!HandlerTarget(isolate, receiver, type, &target)) {
    return false;
  }
  if (target) {
    target->SetAttributeEventHandler(isolate, type, handler);
  }
  // MessagePort's setters of onmessage and onmessageerror start the port,
  // whatever they are set to, as Blink's do.
  if (type == u"message" || type == u"messageerror") {
    if (MessagePort* const port =
            bindings::V8MessagePort::ToWrappable(isolate, receiver)) {
      port->Start();
    }
  }
  return true;
}

}  // namespace

void AddEventHandlerHooks(bindings::PerIsolateData::ObjectHooks& hooks) {
  hooks.get_event_handler = &GetEventHandler;
  hooks.set_event_handler = &SetEventHandler;
}

}  // namespace mitto
