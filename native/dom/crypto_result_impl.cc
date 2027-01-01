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

#include <optional>
#include <utility>
#include <vector>

#include "base/check.h"
#include "base/functional/bind.h"
#include "base/functional/callback.h"
#include "base/memory/ref_counted.h"
#include "base/notreached.h"
#include "mitto/bindings/dictionaries.h"
#include "mitto/bindings/exception_state.h"
#include "mitto/bindings/script_promise.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/bindings/v8_conversions.h"
#include "mitto/dom/crypto_key.h"
#include "mitto/dom/event_loop.h"
#include "mitto/dom/execution_context.h"
#include "mitto/dom/miscellaneous_operations.h"
#include "mitto/dom/performance_entry.h"
#include "mitto/dom/stream_chunks.h"
#include "mitto/dom/window_task.h"
#include "mitto/webcrypto/web_crypto_key.h"
#include "v8/include/cppgc/persistent.h"
#include "v8/include/v8-container.h"
#include "v8/include/v8-exception.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-json.h"
#include "v8/include/v8-local-handle.h"
#include "v8/include/v8-object.h"
#include "v8/include/v8-primitive.h"
#include "v8/include/v8-value.h"

namespace mitto {

namespace {

constinit thread_local size_t g_unsettled_count = 0;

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

void AddMember(V8ObjectBuilder& builder,
               std::string_view name,
               const std::optional<std::u16string>& value) {
  if (value) {
    builder.AddString(name, *value);
  }
}

// The object of `key`, whose members come in the order that Blink's dictionary
// gives them, by name.
v8::Local<v8::Object> JsonWebKeyToV8(v8::Isolate* isolate,
                                     const bindings::JsonWebKey& key) {
  V8ObjectBuilder builder(isolate);
  AddMember(builder, "alg", key.alg);
  AddMember(builder, "crv", key.crv);
  AddMember(builder, "d", key.d);
  AddMember(builder, "dp", key.dp);
  AddMember(builder, "dq", key.dq);
  AddMember(builder, "e", key.e);
  if (key.ext) {
    builder.Add("ext", v8::Boolean::New(isolate, *key.ext));
  }
  AddMember(builder, "k", key.k);
  if (key.key_ops) {
    std::vector<v8::Local<v8::Value>> key_ops;
    for (const std::u16string& key_op : *key.key_ops) {
      key_ops.push_back(bindings::ToV8String(isolate, key_op));
    }
    builder.Add("key_ops",
                v8::Array::New(isolate, key_ops.data(), key_ops.size()));
  }
  AddMember(builder, "kty", key.kty);
  AddMember(builder, "n", key.n);
  if (key.oth) {
    std::vector<v8::Local<v8::Value>> others;
    for (const bindings::RsaOtherPrimesInfo& info : *key.oth) {
      V8ObjectBuilder info_builder(isolate);
      AddMember(info_builder, "d", info.d);
      AddMember(info_builder, "r", info.r);
      AddMember(info_builder, "t", info.t);
      others.push_back(info_builder.Result());
    }
    builder.Add("oth", v8::Array::New(isolate, others.data(), others.size()));
  }
  AddMember(builder, "p", key.p);
  AddMember(builder, "priv", key.priv);
  AddMember(builder, "pub", key.pub);
  AddMember(builder, "q", key.q);
  AddMember(builder, "qi", key.qi);
  AddMember(builder, "use", key.use);
  AddMember(builder, "x", key.x);
  AddMember(builder, "y", key.y);
  return builder.Result();
}

}  // namespace

CryptoResultImpl::CryptoResultImpl(ExecutionContext& context,
                                   bindings::ScriptPromiseResolver* resolver)
    : context_(&context),
      resolver_(resolver),
      cancel_(base::MakeRefCounted<webcrypto::CryptoResultCancel>()) {
  ++g_unsettled_count;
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

// static
size_t CryptoResultImpl::UnsettledCount() {
  return g_unsettled_count;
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

void CryptoResultImpl::CompleteWithJson(std::string_view utf8_data) {
  if (!resolver_) {
    return;
  }
  RunInContext(context_.Get(), [&] {
    v8::Isolate* const isolate = v8::Isolate::GetCurrent();
    const v8::TryCatch try_catch(isolate);
    v8::Local<v8::Value> json_dictionary;
    bindings::JsonWebKey json_web_key;
    bindings::ExceptionState exception_state(isolate);
    const bool is_converted =
        v8::JSON::Parse(isolate->GetCurrentContext(),
                        bindings::ToV8StringFromUtf8(isolate, utf8_data))
            .ToLocal(&json_dictionary) &&
        bindings::FromV8(isolate, json_dictionary, exception_state,
                         &json_web_key);
    // A member that the key lacks is looked up on Object.prototype, where a
    // getter of the page's can remove the frame, which cancels this.
    if (!resolver_) {
      return;
    }
    if (!is_converted) {
      // No exception where a worker's thread is being terminated.
      if (try_catch.HasCaught() && !try_catch.HasTerminated()) {
        resolver_->Reject(isolate, try_catch.Exception());
      }
      return;
    }
    resolver_->Resolve(isolate, JsonWebKeyToV8(isolate, json_web_key));
  });
  ClearResolver();
}

void CryptoResultImpl::CompleteWithBoolean(bool value) {
  if (!resolver_) {
    return;
  }
  RunInContext(context_.Get(), [&] {
    v8::Isolate* const isolate = v8::Isolate::GetCurrent();
    resolver_->Resolve(isolate, v8::Boolean::New(isolate, value));
  });
  ClearResolver();
}

void CryptoResultImpl::CompleteWithKey(const webcrypto::WebCryptoKey& key) {
  if (!resolver_) {
    return;
  }
  RunInContext(context_.Get(), [&] {
    v8::Isolate* const isolate = v8::Isolate::GetCurrent();
    resolver_->Resolve(
        isolate, bindings::MakeGarbageCollected<CryptoKey>(key)->ToV8(isolate));
  });
  ClearResolver();
}

void CryptoResultImpl::CompleteWithKeyPair(
    const webcrypto::WebCryptoKey& public_key,
    const webcrypto::WebCryptoKey& private_key) {
  if (!resolver_) {
    return;
  }
  RunInContext(context_.Get(), [&] {
    v8::Isolate* const isolate = v8::Isolate::GetCurrent();
    // The members come in the order that Blink's dictionary gives them, by
    // name.
    V8ObjectBuilder builder(isolate);
    builder.Add(
        "privateKey",
        bindings::MakeGarbageCollected<CryptoKey>(private_key)->ToV8(isolate));
    builder.Add(
        "publicKey",
        bindings::MakeGarbageCollected<CryptoKey>(public_key)->ToV8(isolate));
    resolver_->Resolve(isolate, builder.Result());
  });
  ClearResolver();
}

// The members of both come in the order that Blink's dictionaries give them, by
// name.
void CryptoResultImpl::CompleteWithEncapsulatedKey(
    const webcrypto::WebCryptoKey& shared_key,
    base::span<const uint8_t> ciphertext) {
  if (!resolver_) {
    return;
  }
  RunInContext(context_.Get(), [&] {
    v8::Isolate* const isolate = v8::Isolate::GetCurrent();
    V8ObjectBuilder builder(isolate);
    builder.Add("ciphertext", NewArrayBuffer(isolate, ciphertext));
    builder.Add(
        "sharedKey",
        bindings::MakeGarbageCollected<CryptoKey>(shared_key)->ToV8(isolate));
    resolver_->Resolve(isolate, builder.Result());
  });
  ClearResolver();
}

void CryptoResultImpl::CompleteWithEncapsulatedBits(
    base::span<const uint8_t> shared_key,
    base::span<const uint8_t> ciphertext) {
  if (!resolver_) {
    return;
  }
  RunInContext(context_.Get(), [&] {
    v8::Isolate* const isolate = v8::Isolate::GetCurrent();
    V8ObjectBuilder builder(isolate);
    builder.Add("ciphertext", NewArrayBuffer(isolate, ciphertext));
    builder.Add("sharedKey", NewArrayBuffer(isolate, shared_key));
    resolver_->Resolve(isolate, builder.Result());
  });
  ClearResolver();
}

void CryptoResultImpl::RunReply(base::OnceClosure reply) {
  if (context_->IsInBackForwardCache()) {
    context_->HoldTask(TaskType::kInternalWebCrypto, std::move(reply));
    return;
  }
  std::move(reply).Run();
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
  // The crypto thread keeps this until it comes to the operation or ends it,
  // which can take minutes, and the window does not wait for that.
  context_ = nullptr;
}

void CryptoResultImpl::ClearResolver() {
  if (resolver_) {
    resolver_ = nullptr;
    --g_unsettled_count;
  }
  if (context_destroyed_callback_) {
    context_->RemoveContextDestroyedCallback(context_destroyed_callback_);
    context_destroyed_callback_ = 0;
  }
}

}  // namespace mitto
