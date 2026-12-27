// Copyright (C) 2009 Google Inc. All rights reserved.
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
// THIS SOFTWARE IS PROVIDED BY APPLE INC. AND ITS CONTRIBUTORS ``AS IS''
// AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO,
// THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
// PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL APPLE INC. OR ITS CONTRIBUTORS
// BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR
// CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF
// SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS
// INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN
// CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE)
// ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF
// THE POSSIBILITY OF SUCH DAMAGE.
//
// Copyright 2022 The Chromium Authors
// Copyright 2015 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Copyright (C) 2008 Apple Inc. All Rights Reserved.
// Copyright (C) 2012 Google Inc. All Rights Reserved.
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

#include "mitto/dom/error_reporting.h"

#include <stdint.h>

#include <string>
#include <utility>
#include <vector>

#include "mitto/bindings/v8_conversions.h"
#include "mitto/bindings/v8_dom_exception.h"
#include "mitto/dom/document.h"
#include "mitto/dom/dom_exception.h"
#include "mitto/dom/error_event.h"
#include "mitto/dom/event_target.h"
#include "mitto/dom/execution_context.h"
#include "mitto/dom/promise_rejection_event.h"
#include "mitto/dom/window.h"
#include "v8/include/cppgc/persistent.h"
#include "v8/include/v8-context.h"
#include "v8/include/v8-exception.h"
#include "v8/include/v8-persistent-handle.h"
#include "v8/include/v8-primitive.h"

namespace mitto {

namespace {

// The execution context of the current context, a window or a worker's global
// scope, while the Page still runs its scripts, as Blink's
// ScriptState::ContextIsValid() asks.
ExecutionContext* CurrentContext(v8::Isolate* isolate) {
  if (!isolate->InContext()) {
    return nullptr;
  }
  ExecutionContext* const context =
      ExecutionContext::From(isolate, isolate->GetCurrentContext());
  if (!context || !context->HasContext()) {
    return nullptr;
  }
  if (context->IsWindow() && !static_cast<Window*>(context)->Document()) {
    return nullptr;
  }
  return context;
}

std::u16string ToU16String(v8::Isolate* isolate, v8::Local<v8::Value> value) {
  if (value.IsEmpty() || !value->IsString()) {
    return std::u16string();
  }
  const v8::Local<v8::String> string = value.As<v8::String>();
  std::u16string text(static_cast<size_t>(string->Length()), u'\0');
  string->WriteV2(isolate, 0, string->Length(),
                  reinterpret_cast<uint16_t*>(text.data()));
  return text;
}

// The ErrorEvent of V8's message, which says `text`, as Blink's
// MessageHandlerInMainThread() makes it.
ErrorEvent* ErrorEventOf(v8::Isolate* isolate,
                         ExecutionContext& execution_context,
                         v8::Local<v8::Message> message,
                         v8::Local<v8::Value> exception,
                         const std::u16string& text) {
  const ErrorMessageInfo info =
      DescribeErrorMessage(isolate, execution_context, message);
  return ErrorEvent::CreateForScriptError(text, info.filename, info.line,
                                          info.column, exception);
}

// The ErrorEvent of an error of `execution_context` that no script threw, at
// the place that CaptureSourceLocation() gives while none runs.
ErrorEvent* ErrorEventWithoutException(ExecutionContext& execution_context,
                                       const std::u16string& text) {
  std::optional<MarkupPosition> position;
  if (execution_context.IsWindow()) {
    position = static_cast<Window&>(execution_context)
                   .GetDocument()
                   .ParsingLinePosition();
  }
  return ErrorEvent::CreateForScriptError(
      text, execution_context.Url(),
      position ? static_cast<uint32_t>(position->line + 1) : 0,
      position ? static_cast<uint32_t>(position->column + 1) : 0,
      v8::Local<v8::Value>());
}

}  // namespace

ErrorMessageInfo::ErrorMessageInfo() = default;
ErrorMessageInfo::ErrorMessageInfo(const ErrorMessageInfo&) = default;
ErrorMessageInfo& ErrorMessageInfo::operator=(const ErrorMessageInfo&) =
    default;
ErrorMessageInfo::~ErrorMessageInfo() = default;

ErrorMessageInfo DescribeErrorMessage(v8::Isolate* isolate,
                                      ExecutionContext& execution_context,
                                      v8::Local<v8::Message> message) {
  const v8::Local<v8::Context> context = isolate->GetCurrentContext();
  ErrorMessageInfo info;
  info.message = ToU16String(isolate, message->Get());
  info.filename =
      ToU16String(isolate, message->GetScriptOrigin().ResourceName());
  if (info.filename.empty()) {
    info.filename = execution_context.Url();
  }
  int line = 0;
  int column = 0;
  if (message->GetLineNumber(context).To(&line) &&
      message->GetStartColumn(context).To(&column)) {
    ++column;
  }
  info.line = static_cast<uint32_t>(line < 0 ? 0 : line);
  info.column = static_cast<uint32_t>(column < 0 ? 0 : column);
  return info;
}

void ReportUncaughtError(v8::Isolate* isolate,
                         v8::Local<v8::Message> message,
                         v8::Local<v8::Value> exception,
                         std::u16string text,
                         ReportToConsole to_console) {
  ExecutionContext* const context = CurrentContext(isolate);
  if (!context) {
    to_console(exception, text);
    return;
  }
  ExecutionContext::ErrorEventState& state = context->GetErrorEventState();
  if (state.draining_pending_exceptions) {
    return;
  }
  if (state.in_dispatch_error_event) {
    state.pending_exceptions.emplace_back(
        v8::Global<v8::Value>(isolate, exception), std::move(text));
    return;
  }
  bool canceled = false;
  EventTarget* const target = context->ErrorEventTarget();
  if (target && (!message.IsEmpty() || exception.IsEmpty())) {
    const v8::HandleScope handle_scope(isolate);
    // A script whose errors are muted shows the context's listeners nothing
    // of its error.
    const cppgc::Persistent<ErrorEvent> event(
        exception.IsEmpty() ? ErrorEventWithoutException(*context, text)
        : message->IsSharedCrossOrigin()
            ? ErrorEventOf(isolate, *context, message, exception, text)
            : ErrorEvent::CreateSanitized());
    event->SetTrusted(true);
    state.in_dispatch_error_event = true;
    target->DispatchEvent(event.Get());
    state.in_dispatch_error_event = false;
    canceled = event->DefaultPrevented();
  }
  state.draining_pending_exceptions = true;
  if (!canceled) {
    to_console(exception, text);
  }
  std::vector<ExecutionContext::PendingException> pending;
  pending.swap(state.pending_exceptions);
  for (const ExecutionContext::PendingException& pending_exception : pending) {
    const v8::HandleScope handle_scope(isolate);
    to_console(pending_exception.exception.Get(isolate),
               pending_exception.text);
  }
  state.draining_pending_exceptions = false;
}

std::u16string ExtractMessageForConsole(v8::Isolate* isolate,
                                        v8::Local<v8::Value> exception) {
  const DOMException* const dom_exception =
      bindings::V8DOMException::ToWrappable(isolate, exception);
  return dom_exception ? dom_exception->ToStringForConsole() : std::u16string();
}

std::u16string MessageForConsole(v8::Isolate* isolate,
                                 v8::Local<v8::Value> exception,
                                 const std::u16string& text) {
  if (exception.IsEmpty()) {
    return text;
  }
  const std::u16string for_console =
      ExtractMessageForConsole(isolate, exception);
  return for_console.empty() ? text : u"Uncaught " + for_console;
}

bool RejectionFiresEvents(v8::Isolate* isolate, v8::Local<v8::Value> reason) {
  // Blink's PromiseRejectHandler(): V8's message of the reason, which for an
  // error says where it was made, and for another value where the script was
  // that rejected it.
  const v8::Local<v8::Message> message =
      v8::Exception::CreateMessage(isolate, reason);
  return !message.IsEmpty() && message->IsSharedCrossOrigin();
}

bool DispatchUnhandledRejection(v8::Isolate* isolate,
                                v8::Local<v8::Promise> promise,
                                v8::Local<v8::Value> reason) {
  ExecutionContext* const context = CurrentContext(isolate);
  EventTarget* const target = context ? context->ErrorEventTarget() : nullptr;
  if (!target) {
    return true;
  }
  const cppgc::Persistent<PromiseRejectionEvent> event(
      PromiseRejectionEvent::CreateForRejection(u"unhandledrejection",
                                                /*cancelable=*/true, promise,
                                                reason));
  event->SetTrusted(true);
  return target->DispatchEvent(event.Get());
}

v8::ScriptOrigin ClassicScriptOrigin(v8::Local<v8::Value> name,
                                     bool muted_errors,
                                     int line_offset,
                                     int column_offset,
                                     v8::Local<v8::Data> host_defined_options) {
  return v8::ScriptOrigin(name, line_offset, column_offset,
                          /*resource_is_shared_cross_origin=*/!muted_errors,
                          /*script_id=*/-1,
                          /*source_map_url=*/v8::Local<v8::Value>(),
                          /*resource_is_opaque=*/false,
                          /*is_wasm=*/false, /*is_module=*/false,
                          host_defined_options);
}

void ReportScriptException(v8::Isolate* isolate,
                           const v8::TryCatch& try_catch) {
  if (try_catch.HasCaught() && try_catch.CanContinue()) {
    bindings::ReportException(isolate, try_catch.Exception(),
                              try_catch.Message());
  }
}

void DispatchRejectionHandled(v8::Isolate* isolate,
                              v8::Local<v8::Promise> promise,
                              v8::Local<v8::Value> reason) {
  ExecutionContext* const context = CurrentContext(isolate);
  EventTarget* const target = context ? context->ErrorEventTarget() : nullptr;
  if (!target) {
    return;
  }
  const cppgc::Persistent<PromiseRejectionEvent> event(
      PromiseRejectionEvent::CreateForRejection(u"rejectionhandled",
                                                /*cancelable=*/false, promise,
                                                reason));
  event->SetTrusted(true);
  target->DispatchEvent(event.Get());
}

}  // namespace mitto
