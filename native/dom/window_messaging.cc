// Copyright 2024 The Chromium Authors
// Copyright 2014 The Chromium Authors
// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Copyright (C) 2006, 2007, 2008, 2010 Apple Inc. All rights reserved.
// Copyright (C) 2010 Nokia Corporation and/or its subsidiary(-ies)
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
// Copyright (C) 1998, 1999 Torben Weis <weis@kde.org>
//                     1999 Lars Knoll <knoll@kde.org>
//                     1999 Antti Koivisto <koivisto@kde.org>
//                     2000 Simon Hausmann <hausmann@kde.org>
//                     2000 Stefan Schimanski <1Stein@gmx.de>
//                     2001 George Staikos <staikos@kde.org>
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009, 2010, 2011 Apple Inc. All
// rights reserved.
// Copyright (C) 2005 Alexey Proskuryakov <ap@nypop.com>
// Copyright (C) 2008 Nokia Corporation and/or its subsidiary(-ies)
// Copyright (C) 2008 Eric Seidel <eric@webkit.org>
// Copyright (C) 2008 Google Inc.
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
// The window's structuredClone() and postMessage(), as Blink's
// UniversalGlobalScope and DOMWindow run them. A message goes to the window
// that it is posted on from a task of that window's, as
// LocalDOMWindow::SchedulePostMessage() posts it, and names the window that
// posted it, the incumbent one, and that window's origin. One that a window
// posts to itself carries the task state of the task that posted it. One
// between windows that Chrome has in two processes goes as RemoteDOMWindow
// sends it, through the browser and LocalFrame::PostMessageEvent().
//
// Upstream: third_party/blink/renderer/core/frame/universal_global_scope.cc
// Upstream: third_party/blink/renderer/core/frame/dom_window.cc
// Upstream: third_party/blink/renderer/core/frame/local_dom_window.cc
// Upstream: third_party/blink/renderer/core/frame/local_frame.cc
// Upstream: third_party/blink/renderer/bindings/core/v8/serialization/post_message_helper.cc

#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "base/functional/bind.h"
#include "base/strings/strcat.h"
#include "base/strings/string_split.h"
#include "base/strings/utf_string_conversions.h"
#include "mitto/bindings/exception_state.h"
#include "mitto/dom/agent_cluster_key.h"
#include "mitto/dom/document.h"
#include "mitto/dom/frame.h"
#include "mitto/dom/message_event.h"
#include "mitto/dom/message_port.h"
#include "mitto/dom/remote_window.h"
#include "mitto/dom/scheduler_task_context.h"
#include "mitto/dom/serialized_script_value.h"
#include "mitto/dom/user_activation.h"
#include "mitto/dom/window.h"
#include "mitto/dom/window_task.h"
#include "url/gurl.h"
#include "url/origin.h"
#include "v8/include/cppgc/persistent.h"
#include "v8/include/v8-context.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-primitive.h"

namespace mitto {
namespace {

// Whom a message is for: any origin, or the one that the sender named, its own
// for "/".
struct TargetOrigin {
  bool Includes(const url::Origin& recipient) const {
    return any || origin.IsSameOriginWith(recipient);
  }

  bool any = false;
  url::Origin origin;
};

// PostMessageHelper::GetTargetOrigin(), or nullopt after throwing.
std::optional<TargetOrigin> GetTargetOrigin(
    const std::u16string& target_origin,
    const Window& source,
    bindings::ExceptionState& exception_state) {
  TargetOrigin target;
  if (target_origin == u"/") {
    target.origin = source.GetSecurityOrigin();
    return target;
  }
  if (target_origin == u"*") {
    target.any = true;
    return target;
  }
  target.origin = url::Origin::Create(GURL(target_origin));
  // No string can name an opaque origin.
  if (target.origin.opaque()) {
    exception_state.ThrowDOMException(
        "SyntaxError", base::StrCat({"Invalid target origin '",
                                     base::UTF16ToUTF8(target_origin),
                                     "' in a call to 'postMessage'."}));
    return std::nullopt;
  }
  return target;
}

// PostMessageHelper::MapStringToDelegatedCapability(), for a window, which
// only checks the names: whether it threw.
bool CheckDelegatedCapability(const std::u16string& capability,
                              bindings::ExceptionState& exception_state) {
  const std::string text = base::UTF16ToUTF8(capability);
  for (std::string_view name : base::SplitStringPiece(
           text, " ", base::KEEP_WHITESPACE, base::SPLIT_WANT_NONEMPTY)) {
    // CapabilityDelegationDigitalCredentials and CapabilityDelegationPopup
    // are off for stable.
    if (name == "payment" || name == "fullscreen" ||
        name == "display-capture") {
      return false;
    }
  }
  exception_state.ThrowDOMException(
      "NotSupportedError",
      base::StrCat({"Delegation of '", text, "' is not supported."}));
  return true;
}

// LocalDOMWindow::DispatchPostMessage() and
// DispatchMessageEventWithOriginCheck().
void DispatchPostMessage(Window& window,
                         SerializedScriptValue data,
                         std::vector<MessagePortChannel> channels,
                         Window* source,
                         const RendererProcess& source_process,
                         const AgentClusterKey& source_agent_cluster,
                         const TargetOrigin& target,
                         UserActivation* user_activation,
                         SchedulerTaskContext* task_state) {
  const url::Origin& source_origin = source_process.origin;
  const RendererProcess process = window.Process();
  const url::Origin& recipient = process.origin;
  const bool is_remote = !IsInSameProcess(source_process, process);
  // Between processes it is the browser that drops a message for another
  // origin, with its ports and without a word, as
  // RenderFrameProxyHost::RouteMessageEvent() does.
  if (is_remote && !target.Includes(recipient)) {
    return;
  }
  const std::vector<cppgc::Persistent<MessagePort>> ports =
      MessagePort::EntanglePorts(&window, std::move(channels));
  v8::Isolate* const isolate = v8::Isolate::GetCurrent();
  std::optional<SchedulerTaskScope> task_scope;
  if (task_state && !SchedulerTaskContext::Current(isolate)) {
    task_scope.emplace(isolate, task_state);
  }
  if (!target.Includes(recipient)) {
    window.AddConsoleMessage(
        ConsoleLevel::kWarning,
        base::StrCat({"Failed to execute 'postMessage' on 'DOMWindow': The "
                      "target origin provided ('",
                      target.origin.Serialize(),
                      "') does not match the recipient window's origin ('",
                      recipient.Serialize(), "')."}));
    return;
  }
  // RemoteDOMWindow::ForwardPostMessage() names the frame that the sender is
  // in by now, so a sender whose frame has gone or shows another document is
  // no source.
  RemoteWindow* const remote_source =
      is_remote ? RemoteWindow::From(*source, process) : nullptr;
  if (is_remote) {
    source = nullptr;
  }
  const std::u16string origin = base::UTF8ToUTF16(source_origin.Serialize());
  // DispatchMessageEventWithOriginCheck(): a WebAssembly module is an error
  // in a window of another origin than the sender's, an opaque one's own
  // included, and a value locked to its agent cluster, a SharedArrayBuffer's
  // or a module's, in another agent cluster, as Blink compares the sender's
  // with the recipient's: keyed by origin or by site, and by whether
  // Document-Isolation-Policy isolates it. So is a value with an object whose
  // interface the recipient does not expose.
  if ((data.IsOriginCheckRequired() &&
       !source_origin.IsSameOriginWith(window.GetSecurityOrigin())) ||
      (data.IsLockedToAgentCluster() &&
       source_agent_cluster != window.AgentCluster()) ||
      !data.CanDeserializeIn(window)) {
    MessageEvent* const error = MessageEvent::CreateError(origin, source);
    error->SetRemoteSource(remote_source);
    error->SetSenderOrigin(source_origin);
    window.DispatchEvent(error);
    return;
  }
  MessageEvent* const event = MessageEvent::CreateForMessage(
      std::move(data), origin, source, MessagePort::PortsOf(ports),
      user_activation);
  event->SetRemoteSource(remote_source);
  event->SetSenderOrigin(source_origin);
  window.DispatchEvent(event);
}

// DOMWindow::DoPostMessage().
void DoPostMessage(Window& window,
                   SerializedScriptValue data,
                   const std::vector<cppgc::Persistent<MessagePort>>& ports,
                   const bindings::WindowPostMessageOptions& options,
                   Window& source,
                   bindings::ExceptionState& exception_state) {
  if (!window.HasContext()) {
    return;
  }
  // Worked out at once, for its SyntaxError.
  std::optional<TargetOrigin> target =
      GetTargetOrigin(options.target_origin, source, exception_state);
  if (!target) {
    return;
  }
  v8::Isolate* const isolate = exception_state.GetIsolate();
  std::optional<std::vector<MessagePortChannel>> channels =
      MessagePort::DisentanglePorts(isolate, ports);
  if (!channels) {
    return;
  }
  UserActivation* const user_activation =
      options.include_user_activation ? UserActivation::CreateSnapshot(source)
                                      : nullptr;
  if (options.delegate) {
    if (CheckDelegatedCapability(options.delegate->value_or(std::u16string()),
                                 exception_state)) {
      return;
    }
    if (target->any) {
      exception_state.ThrowDOMException(
          "NotAllowedError", "Delegation to target origin '*' is not allowed.");
      return;
    }
    // The capability itself, which the message would carry, is for the payment
    // sheet, full screen and screen capture, which a Page has none of.
    Frame* const source_frame = source.GetFrame();
    if (!source_frame || !source_frame->HasTransientUserActivation()) {
      exception_state.ThrowDOMException(
          "NotAllowedError",
          "Delegation is not allowed without transient user activation.");
      return;
    }
    source_frame->ConsumeTransientUserActivation();
  }
  PostWindowTask(
      &window, TaskType::kPostedMessage,
      base::BindOnce(
          [](cppgc::WeakPersistent<Window> window, SerializedScriptValue data,
             std::vector<MessagePortChannel> channels,
             cppgc::Persistent<Window> source, RendererProcess source_process,
             AgentClusterKey source_agent_cluster, TargetOrigin target,
             cppgc::Persistent<UserActivation> user_activation,
             cppgc::Persistent<SchedulerTaskContext> task_state) {
            if (window) {
              DispatchPostMessage(*window, std::move(data), std::move(channels),
                                  source.Get(), source_process,
                                  source_agent_cluster, target,
                                  user_activation.Get(), task_state.Get());
            }
          },
          cppgc::WeakPersistent<Window>(&window), std::move(data),
          *std::move(channels), cppgc::Persistent<Window>(&source),
          source.Process(), source.AgentCluster(), *std::move(target),
          cppgc::Persistent<UserActivation>(user_activation),
          cppgc::Persistent<SchedulerTaskContext>(
              &source == &window ? SchedulerTaskContext::Current(isolate)
                                 : nullptr)));
}

}  // namespace

v8::Local<v8::Value> Window::StructuredClone(
    v8::Local<v8::Value> value,
    const bindings::StructuredSerializeOptions& options,
    bindings::ExceptionState& exception_state) {
  v8::Isolate* const isolate = exception_state.GetIsolate();
  v8::Local<v8::Context> context;
  if (!HasContext() || !ContextOfGlobalProxy(isolate).ToLocal(&context)) {
    return v8::Undefined(isolate);
  }
  // UniversalGlobalScope::structuredClone() enters the window's own context,
  // whose objects the clone and what this throws are, whoever calls it.
  const v8::Context::Scope context_scope(context);
  Transferables transferables;
  std::optional<SerializedScriptValue> serialized =
      MessagePort::SerializeMessageByMove(isolate, value, options.transfer,
                                          transferables);
  if (!serialized) {
    return v8::Undefined(isolate);
  }
  std::optional<std::vector<MessagePortChannel>> channels =
      MessagePort::DisentanglePorts(isolate, transferables.message_ports);
  if (!channels) {
    return v8::Undefined(isolate);
  }
  const std::vector<cppgc::Persistent<MessagePort>> ports =
      MessagePort::EntanglePorts(this, *std::move(channels));
  return serialized->Deserialize(isolate, MessagePort::PortsOf(ports));
}

void Window::PostMessage(v8::Local<v8::Value> message,
                         const std::u16string& target_origin,
                         const std::vector<v8::Local<v8::Object>>& transfer,
                         bindings::ExceptionState& exception_state) {
  bindings::WindowPostMessageOptions options;
  options.target_origin = target_origin;
  options.transfer = transfer;
  PostMessage(message, options, exception_state);
}

void Window::PostMessage(v8::Local<v8::Value> message,
                         const bindings::WindowPostMessageOptions& options,
                         bindings::ExceptionState& exception_state) {
  Transferables transferables;
  std::optional<SerializedScriptValue> serialized =
      MessagePort::SerializeMessageByMove(exception_state.GetIsolate(), message,
                                          options.transfer, transferables);
  if (!serialized) {
    return;
  }
  // The incumbent window, whose script posts the message.
  Window* const incumbent = Incumbent();
  DoPostMessage(*this, *std::move(serialized), transferables.message_ports,
                options, incumbent ? *incumbent : *this, exception_state);
}

}  // namespace mitto
