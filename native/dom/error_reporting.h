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
//
// What a window or a worker's global scope does with an error that a script
// left uncaught, and with a promise that it rejected with no handler, before
// the console hears of it, as Blink's V8Initializer, ExecutionContext and
// RejectedPromises do: it fires error, or unhandledrejection, at the global
// object, and only what no listener canceled goes on to the console, which
// for a Page is the Session, and for a worker its Worker object too.
//
// An error of a script whose errors are muted, one of another origin fetched
// without CORS, reaches the window's listeners as "Script error.", with no
// place and a null error, and its rejections fire no event; the console still
// hears all of it. V8 says which script an error belongs to, and whether its
// errors are muted, through the ScriptOrigin that the script was compiled
// with: shared cross-origin for a script whose errors are not muted.
//
// Upstream: third_party/blink/renderer/bindings/core/v8/v8_initializer.cc
// Upstream: third_party/blink/renderer/bindings/core/v8/capture_source_location.cc
// Upstream: third_party/blink/renderer/bindings/core/v8/rejected_promises.cc
// Upstream: third_party/blink/renderer/core/execution_context/execution_context.cc

#ifndef MITTO_DOM_ERROR_REPORTING_H_
#define MITTO_DOM_ERROR_REPORTING_H_

#include <stdint.h>

#include <string>

#include "base/functional/function_ref.h"
#include "v8/include/v8-exception.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-local-handle.h"
#include "v8/include/v8-message.h"
#include "v8/include/v8-promise.h"
#include "v8/include/v8-value.h"

namespace mitto {

class ExecutionContext;

// What V8's message of an error says, as Blink's MessageHandlerInMainThread()
// and MessageHandlerInWorker() take it for an ErrorEvent: its text, such as
// "Uncaught TypeError: x is not a function", and CaptureSourceLocation()'s
// place, the script's URL or else the context's, the document's or the
// worker's, its line, and its column counted from 1, as no DevTools asks V8
// for stack traces of uncaught errors.
struct ErrorMessageInfo {
  ErrorMessageInfo();
  ErrorMessageInfo(const ErrorMessageInfo&);
  ErrorMessageInfo& operator=(const ErrorMessageInfo&);
  ~ErrorMessageInfo();

  std::u16string message;
  std::u16string filename;
  uint32_t line = 0;
  uint32_t column = 0;
};
ErrorMessageInfo DescribeErrorMessage(v8::Isolate* isolate,
                                      ExecutionContext& execution_context,
                                      v8::Local<v8::Message> message);

// Tells the console of an error that no listener canceled, with the text of
// V8's message of it.
using ReportToConsole = base::FunctionRef<void(v8::Local<v8::Value> exception,
                                               const std::u16string& text)>;

// Reports `exception`, which nothing caught, and of which V8 made `message`,
// as Blink's MessageHandlerInMainThread() and DispatchErrorEvent() do: fires
// an ErrorEvent at the global object of the isolate's current context, a
// window or a worker's global scope, with `text`, what the message says as
// V8 gives it its message listeners (bindings::ReportException()), and the
// place and error that `message` gives, and then calls `to_console` unless a
// listener canceled it. An error thrown while the error listeners run goes to
// the console alone, after the one they run for. Without a context, it goes
// to the console alone.
//
// Without an `exception`, it is an error that no script threw, whose event has
// the document's URL, the line that its parser is at, if it is at one, and no
// error (bindings::ReportErrorWithoutException()).
void ReportUncaughtError(v8::Isolate* isolate,
                         v8::Local<v8::Message> message,
                         v8::Local<v8::Value> exception,
                         std::u16string text,
                         ReportToConsole to_console);

// V8Initializer's ExtractMessageForConsole(): for a DOMException with a
// message, which V8's message may say nothing of, its name and message, the
// unsanitized one if it has one, and else nothing.
std::u16string ExtractMessageForConsole(v8::Isolate* isolate,
                                        v8::Local<v8::Value> exception);

// What the console says of `exception`, an error that no listener canceled,
// whose ErrorEvent said `text`, as Blink's ErrorEvent::MessageForConsole()
// gives it: "Uncaught " and ExtractMessageForConsole() if it gives anything,
// and else `text`. `exception` is empty for an error that no script threw.
std::u16string MessageForConsole(v8::Isolate* isolate,
                                 v8::Local<v8::Value> exception,
                                 const std::u16string& text);

// Whether the rejection of `reason`, of a promise rejected with no handler,
// fires events at the window, as Blink decides for each from V8's message of
// the reason: only for a script whose errors are not muted.
bool RejectionFiresEvents(v8::Isolate* isolate, v8::Local<v8::Value> reason);

// Fires unhandledrejection at the global object of the current context for
// `promise`, rejected with `reason` and still with no handler, and returns
// whether no listener canceled it, which leaves it to the console.
bool DispatchUnhandledRejection(v8::Isolate* isolate,
                                v8::Local<v8::Promise> promise,
                                v8::Local<v8::Value> reason);

// The ScriptOrigin to compile a classic script from the URL `name` with, as
// Blink's ClassicScript::CreateScriptOrigin() makes it: shared cross-origin,
// so that the window's error listeners see its errors as they are, unless
// its errors are `muted`, as for a script of another origin whose response
// had opaque tainting. An inline script starts at `line_offset` and
// `column_offset` of its document, zero-based, so that its errors count
// lines and columns from the document's start. `host_defined_options` are
// what its import() calls resolve with (referrer_script_info.h).
v8::ScriptOrigin ClassicScriptOrigin(
    v8::Local<v8::Value> name,
    bool muted_errors,
    int line_offset = 0,
    int column_offset = 0,
    v8::Local<v8::Data> host_defined_options = v8::Local<v8::Data>());

// Reports what a script that the Runtime ran threw, which `try_catch`
// caught, as an error that nothing caught: the window's error event, then the
// console, with V8's message of it, which says where it was thrown. Nothing
// for one that ends the script's execution.
void ReportScriptException(v8::Isolate* isolate, const v8::TryCatch& try_catch);

// Fires rejectionhandled at the global object of the current context, once a
// handler has come for `promise` after its unhandledrejection.
void DispatchRejectionHandled(v8::Isolate* isolate,
                              v8::Local<v8::Promise> promise,
                              v8::Local<v8::Value> reason);

}  // namespace mitto

#endif  // MITTO_DOM_ERROR_REPORTING_H_
