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

#include "mitto/dom/crypto_result_impl.h"

#include "base/check.h"
#include "base/functional/bind.h"
#include "base/memory/ref_counted.h"
#include "base/notreached.h"
#include "mitto/bindings/script_promise.h"
#include "mitto/dom/execution_context.h"
#include "mitto/dom/miscellaneous_operations.h"
#include "mitto/dom/stream_chunks.h"
#include "mitto/dom/window_task.h"
#include "v8/include/cppgc/persistent.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-local-handle.h"
#include "v8/include/v8-value.h"

namespace mitto {

namespace {

// WebCryptoErrorToExceptionCode(), with the exception itself.
v8::Local<v8::Value> CreateException(v8::Isolate* isolate,
                                     webcrypto::WebCryptoErrorType error_type,
                                     const std::string& error_details) {
  switch (error_type) {
    case webcrypto::kWebCryptoErrorTypeNotSupported:
      return CreateDOMException(isolate, "NotSupportedError", error_details);
    case webcrypto::kWebCryptoErrorTypeSyntax:
      return CreateDOMException(isolate, "SyntaxError", error_details);
    case webcrypto::kWebCryptoErrorTypeInvalidAccess:
      return CreateDOMException(isolate, "InvalidAccessError", error_details);
    case webcrypto::kWebCryptoErrorTypeData:
      return CreateDOMException(isolate, "DataError", error_details);
    case webcrypto::kWebCryptoErrorTypeOperation:
      return CreateDOMException(isolate, "OperationError", error_details);
    case webcrypto::kWebCryptoErrorTypeType:
      return CreateTypeError(isolate, error_details);
  }
  NOTREACHED();
}

}  // namespace

CryptoResultImpl::CryptoResultImpl(ExecutionContext& context,
                                   bindings::ScriptPromiseResolver* resolver)
    : context_(&context),
      resolver_(resolver),
      cancel_(base::MakeRefCounted<webcrypto::CryptoResultCancel>()) {
  // Sync cancellation state.
  if (!context.HasContext()) {
    Cancel();
    return;
  }
  context_destroyed_callback_ =
      context.AddContextDestroyedCallback(base::BindOnce(
          [](cppgc::WeakPersistent<CryptoResultImpl> result) {
            if (result) {
              result->Cancel();
            }
          },
          cppgc::WeakPersistent<CryptoResultImpl>(this)));
}

CryptoResultImpl::~CryptoResultImpl() {
  DCHECK(!resolver_);
}

void CryptoResultImpl::CompleteWithError(
    webcrypto::WebCryptoErrorType error_type,
    const std::string& error_details) {
  if (!resolver_) {
    return;
  }
  RunInContext(context_.Get(), [&] {
    v8::Isolate* const isolate = v8::Isolate::GetCurrent();
    resolver_->Reject(isolate,
                      CreateException(isolate, error_type, error_details));
  });
  ClearResolver();
}

void CryptoResultImpl::CompleteWithBuffer(base::span<const uint8_t> bytes) {
  if (!resolver_) {
    return;
  }
  RunInContext(context_.Get(), [&] {
    v8::Isolate* const isolate = v8::Isolate::GetCurrent();
    resolver_->Resolve(isolate, NewArrayBuffer(isolate, bytes));
  });
  ClearResolver();
}

void CryptoResultImpl::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(context_);
  visitor->Trace(resolver_);
  webcrypto::CryptoResult::Trace(visitor);
}

webcrypto::WebCryptoResult CryptoResultImpl::Result() {
  return webcrypto::WebCryptoResult(this, cancel_);
}

void CryptoResultImpl::Cancel() {
  cancel_->Cancel();
  ClearResolver();
}

void CryptoResultImpl::ClearResolver() {
  resolver_ = nullptr;
  if (context_destroyed_callback_) {
    context_->RemoveContextDestroyedCallback(context_destroyed_callback_);
    context_destroyed_callback_ = 0;
  }
}

}  // namespace mitto
