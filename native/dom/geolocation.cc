// Copyright (C) 2008, 2009, 2010, 2011 Apple Inc. All Rights Reserved.
// Copyright (C) 2009 Torch Mobile, Inc.
// Copyright 2010, The Android Open Source Project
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
// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Copyright (C) 2007 Apple Inc. All rights reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions
// are met:
//
// 1.  Redistributions of source code must retain the above copyright
//     notice, this list of conditions and the following disclaimer.
// 2.  Redistributions in binary form must reproduce the above copyright
//     notice, this list of conditions and the following disclaimer in the
//     documentation and/or other materials provided with the distribution.
// 3.  Neither the name of Apple Computer, Inc. ("Apple") nor the names of
//     its contributors may be used to endorse or promote products derived
//     from this software without specific prior written permission.
//
// THIS SOFTWARE IS PROVIDED BY APPLE AND ITS CONTRIBUTORS "AS IS" AND ANY
// EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED
// WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE
// DISCLAIMED. IN NO EVENT SHALL APPLE OR ITS CONTRIBUTORS BE LIABLE FOR ANY
// DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES
// (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES;
// LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND
// ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF
// THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.

#include "mitto/dom/geolocation.h"

#include <string>
#include <tuple>

#include "base/functional/bind.h"
#include "base/location.h"
#include "base/memory/raw_ptr.h"
#include "base/time/time.h"
#include "base/timer/timer.h"
#include "mitto/bindings/v8_conversions.h"
#include "mitto/bindings/v8_geolocation.h"
#include "mitto/bindings/v8_window.h"
#include "mitto/dom/document.h"
#include "mitto/dom/geolocation_position_error.h"
#include "mitto/dom/window.h"
#include "v8/include/cppgc/garbage-collected.h"
#include "v8/include/cppgc/persistent.h"
#include "v8/include/v8-context.h"
#include "v8/include/v8-exception.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-microtask-queue.h"
#include "v8/include/v8-primitive.h"
#include "v8/include/v8-traced-handle.h"

namespace mitto {

namespace {

// SecurityOrigin::IsSecure()'s message for a page that is not a secure
// context, which Blink's Geolocation passes on.
constexpr char16_t kInsecureOrigin[] =
    u"Only secure origins are allowed (see: https://goo.gl/Y0ZkNV).";
constexpr char16_t kTimeoutExpired[] = u"Timeout expired";
// What a document whose permissions policy withholds it is told.
constexpr char16_t kPolicyError[] =
    u"Geolocation has been disabled in this document by permissions policy.";
constexpr char kPolicyConsoleWarning[] =
    "Geolocation access has been blocked because of a permissions policy "
    "applied to the current document. See https://crbug.com/414348233 for more "
    "details.";
// PositionOptions' default timeout, 0xFFFFFFFF: none.
constexpr uint32_t kNoTimeout = UINT32_MAX;

}  // namespace

// One request of getCurrentPosition() or watchPosition(), as Blink's
// GeoNotifier: its callbacks, and the timer of its timeout or of an error
// that it reports from a task of its own.
class GeoNotifier final : public cppgc::GarbageCollected<GeoNotifier> {
 public:
  GeoNotifier(v8::Isolate* isolate,
              Geolocation* geolocation,
              v8::Local<v8::Function> success_callback,
              v8::Local<v8::Function> error_callback,
              uint32_t timeout_ms,
              int32_t watch_id)
      : geolocation_(geolocation),
        success_callback_(isolate, success_callback),
        timeout_ms_(timeout_ms),
        watch_id_(watch_id) {
    if (!error_callback.IsEmpty()) {
      error_callback_.Reset(isolate, error_callback);
    }
  }

  void Trace(cppgc::Visitor* visitor) const {
    visitor->Trace(geolocation_);
    visitor->Trace(success_callback_);
    visitor->Trace(error_callback_);
    visitor->Trace(next_);
  }

  // Blink's GeoNotifier::SetFatalError(): the error goes to the error
  // callback from a task of its own, and ends the request.
  void SetFatalError(uint16_t code, std::u16string message) {
    fatal_code_ = code;
    fatal_message_ = std::move(message);
    Start(base::TimeDelta());
  }
  // Blink's GeoNotifier::StartTimer(): the request's timeout.
  void StartTimer() { Start(base::Milliseconds(timeout_ms_)); }
  void Stop() { timer_.Stop(); }
  // Whether the request's timer runs, and will end it or report its error.
  bool WaitsOnTimer() const {
    return timer_.IsRunning() &&
           (fatal_code_ != 0 || timeout_ms_ != kNoTimeout);
  }

  // Whether its timer had a delay, which a fatal error has not.
  bool is_delayed() const { return fatal_code_ == 0 && timeout_ms_ > 0; }

  uint16_t fatal_code() const { return fatal_code_; }
  const std::u16string& fatal_message() const { return fatal_message_; }
  int32_t watch_id() const { return watch_id_; }
  v8::Local<v8::Function> success_callback(v8::Isolate* isolate) const {
    return success_callback_.Get(isolate);
  }
  v8::Local<v8::Function> error_callback(v8::Isolate* isolate) const {
    return error_callback_.Get(isolate);
  }
  GeoNotifier* next() const { return next_.Get(); }
  void set_next(GeoNotifier* next) { next_ = next; }

 private:
  void Start(base::TimeDelta delay) {
    timer_.Start(
        FROM_HERE, delay,
        base::BindOnce(&Geolocation::Fire, base::Unretained(geolocation_.Get()),
                       base::Unretained(this)));
  }

  cppgc::Member<Geolocation> geolocation_;
  v8::TracedReference<v8::Function> success_callback_;
  v8::TracedReference<v8::Function> error_callback_;
  const uint32_t timeout_ms_;
  // 0 for getCurrentPosition().
  const int32_t watch_id_;
  uint16_t fatal_code_ = 0;
  std::u16string fatal_message_;
  base::OneShotTimer timer_;
  cppgc::Member<GeoNotifier> next_;
};

// static
Geolocation* Geolocation::Create() {
  return bindings::MakeGarbageCollected<Geolocation>();
}

Geolocation::Geolocation() = default;
Geolocation::~Geolocation() = default;

const bindings::WrapperTypeInfo* Geolocation::GetWrapperTypeInfo() const {
  return &bindings::V8Geolocation::kWrapperTypeInfo;
}

void Geolocation::Trace(cppgc::Visitor* visitor) const {
  bindings::ScriptWrappable::Trace(visitor);
  visitor->Trace(first_);
}

void Geolocation::GetCurrentPositionForBindings(
    v8::Local<v8::Function> success_callback,
    v8::Local<v8::Function> error_callback,
    const bindings::PositionOptions& options) {
  v8::Isolate* const isolate = v8::Isolate::GetCurrent();
  Window& window = Window::OfReceiver();
  if (!window.HasContext()) {
    return;
  }
  StartRequest(window, bindings::MakeGarbageCollected<GeoNotifier>(
                           isolate, this, success_callback, error_callback,
                           options.timeout,
                           /*watch_id=*/0));
}

int32_t Geolocation::WatchPositionForBindings(
    v8::Local<v8::Function> success_callback,
    v8::Local<v8::Function> error_callback,
    const bindings::PositionOptions& options) {
  v8::Isolate* const isolate = v8::Isolate::GetCurrent();
  Window& window = Window::OfReceiver();
  if (!window.HasContext()) {
    return 0;
  }
  // ExecutionContext::CircularSequentialID(): from 1, never 0.
  last_watch_id_ = last_watch_id_ == INT32_MAX ? 1 : last_watch_id_ + 1;
  StartRequest(window, bindings::MakeGarbageCollected<GeoNotifier>(
                           isolate, this, success_callback, error_callback,
                           options.timeout, last_watch_id_));
  return last_watch_id_;
}

void Geolocation::ClearWatch(int32_t watch_id) {
  for (GeoNotifier* notifier = first_.Get(); notifier;
       notifier = notifier->next()) {
    if (watch_id != 0 && notifier->watch_id() == watch_id) {
      Remove(notifier);
      return;
    }
  }
}

size_t Geolocation::TimerCount() const {
  size_t count = 0;
  for (const GeoNotifier* notifier = first_.Get(); notifier;
       notifier = notifier->next()) {
    if (notifier->WaitsOnTimer()) {
      ++count;
    }
  }
  return count;
}

void Geolocation::ContextDestroyed() {
  for (GeoNotifier* notifier = first_.Get(); notifier;
       notifier = notifier->next()) {
    notifier->Stop();
  }
  first_ = nullptr;
}

void Geolocation::StartRequest(Window& window, GeoNotifier* notifier) {
  if (!observes_context_) {
    observes_context_ = true;
    window.AddContextDestroyedCallback(base::BindOnce(
        [](cppgc::WeakPersistent<Geolocation> geolocation) {
          if (geolocation) {
            geolocation->ContextDestroyed();
          }
        },
        cppgc::WeakPersistent<Geolocation>(this)));
  }
  notifier->set_next(first_.Get());
  first_ = notifier;
  if (!window.IsSecureContextForBindings()) {
    notifier->SetFatalError(GeolocationPositionError::kPermissionDenied,
                            kInsecureOrigin);
    return;
  }
  if (!window.GetDocument().IsFeatureEnabledOrReport("geolocation",
                                                     kPolicyConsoleWarning)) {
    notifier->SetFatalError(GeolocationPositionError::kPermissionDenied,
                            kPolicyError);
    return;
  }
  // A page of a tab that a Session opened is visible, and has no
  // position cached. The browser shows its prompt, which nobody answers, so
  // only the timeout can end the request.
  notifier->StartTimer();
}

bool Geolocation::Has(const GeoNotifier& notifier) const {
  for (const GeoNotifier* current = first_.Get(); current;
       current = current->next()) {
    if (current == &notifier) {
      return true;
    }
  }
  return false;
}

void Geolocation::Remove(GeoNotifier* notifier) {
  notifier->Stop();
  GeoNotifier* previous = nullptr;
  for (GeoNotifier* current = first_.Get(); current;
       current = current->next()) {
    if (current == notifier) {
      if (previous) {
        previous->set_next(current->next());
      } else {
        first_ = current->next();
      }
      return;
    }
    previous = current;
  }
}

void Geolocation::Fire(GeoNotifier* notifier) {
  v8::Isolate* const isolate = v8::Isolate::GetCurrent();
  const v8::HandleScope handle_scope(isolate);
  // Blink's GeoNotifier::TimerFired(): a fatal error ends any request, and a
  // timeout ends a one-shot, while a watch waits on.
  const bool fatal = notifier->fatal_code() != 0;
  const uint16_t code =
      fatal ? notifier->fatal_code() : GeolocationPositionError::kTimeout;
  const std::u16string message =
      fatal ? notifier->fatal_message() : std::u16string(kTimeoutExpired);
  const v8::Local<v8::Function> error_callback =
      notifier->error_callback(isolate);
  // A window that the back/forward cache keeps hears of it once it comes
  // back, as a task of its frozen queues does: that of the request's success
  // callback, whose page the cache keeps whole.
  v8::Local<v8::Context> callback_context;
  if (notifier->success_callback(isolate)->GetCreationContext(isolate).ToLocal(
          &callback_context)) {
    Window* const frozen = Window::From(isolate, callback_context);
    if (frozen && frozen->IsInBackForwardCache()) {
      frozen->HoldTask(TaskType::kMiscPlatformAPI,
                       base::BindOnce(
                           [](cppgc::Persistent<Geolocation> geolocation,
                              cppgc::Persistent<GeoNotifier> notifier) {
                             // Not for a watch that a script has cleared
                             // since.
                             if (geolocation->Has(*notifier)) {
                               geolocation->Fire(notifier.Get());
                             }
                           },
                           cppgc::Persistent<Geolocation>(this),
                           cppgc::Persistent<GeoNotifier>(notifier)),
                       /*delayed=*/notifier->is_delayed());
      return;
    }
  }
  // The callback runs in its own context, which has to be there still.
  v8::Local<v8::Context> context;
  if (!error_callback.IsEmpty() &&
      error_callback->GetCreationContext(isolate).ToLocal(&context)) {
    const v8::Context::Scope context_scope(context);
    const Window* const window = Window::From(isolate, context);
    if (window && window->HasContext()) {
      v8::Local<v8::Value> argument =
          GeolocationPositionError::Create(code, message)->ToV8(isolate);
      // As Blink's V8ScriptRunner::CallFunction(): what the callback queued
      // runs once it returns.
      const v8::MicrotasksScope microtasks_scope(
          context, v8::MicrotasksScope::kRunMicrotasks);
      const v8::TryCatch try_catch(isolate);
      if (error_callback->Call(context, v8::Undefined(isolate), 1, &argument)
              .IsEmpty() &&
          try_catch.HasCaught()) {
        bindings::ReportException(isolate, try_catch.Exception(),
                                  try_catch.Message());
      }
    }
  }
  if (fatal || notifier->watch_id() == 0) {
    Remove(notifier);
  }
}

}  // namespace mitto
