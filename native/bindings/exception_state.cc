// Copyright (C) 2013 Google Inc. All rights reserved.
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

#include "mitto/bindings/exception_state.h"

#include "base/check.h"
#include "mitto/bindings/per_context_data.h"
#include "mitto/bindings/per_isolate_data.h"
#include "mitto/bindings/v8_conversions.h"
#include "v8/include/v8-exception.h"
#include "v8/include/v8-isolate.h"

namespace mitto::bindings {

ExceptionState::ExceptionState(v8::Isolate* isolate) : isolate_(isolate) {}

ExceptionState::~ExceptionState() = default;

void ExceptionState::ThrowTypeError(std::string_view message) {
  CHECK(!had_exception_);
  had_exception_ = true;
  if (!isolate_) {
    return;
  }
  isolate_->ThrowException(
      v8::Exception::TypeError(ToV8StringFromUtf8(isolate_, message)));
}

void ExceptionState::ThrowRangeError(std::string_view message) {
  CHECK(!had_exception_);
  had_exception_ = true;
  if (!isolate_) {
    return;
  }
  isolate_->ThrowException(
      v8::Exception::RangeError(ToV8StringFromUtf8(isolate_, message)));
}

void ExceptionState::ThrowDOMException(std::string_view name,
                                       std::string_view message) {
  CHECK(!had_exception_);
  had_exception_ = true;
  if (!isolate_) {
    return;
  }
  const PerIsolateData::DOMExceptionHooks& hooks =
      PerIsolateData::From(isolate_)->dom_exception_hooks();
  CHECK(hooks.create);
  // V8ThrowDOMException::CreateOrEmpty(): one that a call throws is of the
  // current realm, whatever its receiver's is.
  const ReceiverRealmScope current_realm(isolate_);
  isolate_->ThrowException(hooks.create(isolate_, name, message));
}

void ExceptionState::ThrowDOMException(v8::Local<v8::Value> exception) {
  CHECK(!had_exception_);
  had_exception_ = true;
  if (!isolate_) {
    return;
  }
  isolate_->ThrowException(exception);
}

void ExceptionState::RethrowV8Exception(v8::TryCatch& try_catch) {
  // What a scope inside another rethrows may be what this state threw, which
  // the outer scope then rethrows again, as Blink's nested scopes do.
  had_exception_ = true;
  if (isolate_) {
    try_catch.ReThrow();
  }
}

TryRethrowScope::TryRethrowScope(v8::Isolate* isolate,
                                 ExceptionState& exception_state)
    : try_catch_(isolate), exception_state_(exception_state) {}

TryRethrowScope::~TryRethrowScope() {
  if (try_catch_.HasCaught()) {
    exception_state_->RethrowV8Exception(try_catch_);
  }
}

void ThrowTypeError(v8::Isolate* isolate, std::string_view message) {
  isolate->ThrowException(
      v8::Exception::TypeError(ToV8StringFromUtf8(isolate, message)));
}

}  // namespace mitto::bindings
