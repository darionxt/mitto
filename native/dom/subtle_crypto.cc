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

#include "mitto/dom/subtle_crypto.h"

#include <stdint.h>

#include <variant>
#include <vector>

#include "base/containers/span.h"
#include "base/containers/to_vector.h"
#include "mitto/bindings/script_promise.h"
#include "mitto/bindings/v8_subtle_crypto.h"
#include "mitto/dom/crypto_result_impl.h"
#include "mitto/dom/execution_context.h"
#include "mitto/dom/normalize_algorithm.h"
#include "mitto/dom/stream_chunks.h"
#include "mitto/webcrypto/web_crypto_algorithm.h"
#include "mitto/webcrypto/webcrypto_impl.h"
#include "v8/include/v8-array-buffer.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-value.h"

namespace mitto {

namespace {

// A copy of the bytes that `data` holds now: none, if a page's script has
// detached its buffer since it was converted.
bool CopyBytes(v8::Isolate* isolate,
               const bindings::ArrayBufferOrArrayBufferView& data,
               bindings::ExceptionState& exception_state,
               std::vector<uint8_t>* bytes) {
  const auto value = std::visit(
      [](const auto& local) { return v8::Local<v8::Value>(local); }, data);
  base::span<const uint8_t> span;
  if (!BytesOfBufferSource(isolate, value, exception_state, &span)) {
    return false;
  }
  *bytes = base::ToVector(span);
  return true;
}

}  // namespace

SubtleCrypto::SubtleCrypto() = default;

SubtleCrypto::~SubtleCrypto() = default;

const bindings::WrapperTypeInfo* SubtleCrypto::GetWrapperTypeInfo() const {
  return &bindings::V8SubtleCrypto::kWrapperTypeInfo;
}

v8::Local<v8::Promise> SubtleCrypto::Digest(
    const bindings::ObjectOrDOMString& raw_algorithm,
    const bindings::ArrayBufferOrArrayBufferView& raw_data,
    bindings::ExceptionState& exception_state) {
  v8::Isolate* const isolate = v8::Isolate::GetCurrent();
  // Method described by:
  // https://w3c.github.io/webcrypto/Overview.html#SubtleCrypto-method-digest

  // 14.3.5.2: Let normalizedAlgorithm be the result of normalizing an
  //           algorithm, with alg set to algorithm and op set to "digest".
  webcrypto::WebCryptoAlgorithm normalized_algorithm;
  if (!NormalizeAlgorithm(isolate, raw_algorithm,
                          webcrypto::kWebCryptoOperationDigest,
                          normalized_algorithm, exception_state)) {
    return v8::Local<v8::Promise>();
  }

  // 14.3.5.4: Let data be the result of getting a copy of the bytes held by
  //           the data parameter passed to the digest method. This must
  //           happen after normalizing the algorithm, since normalization can
  //           run author getters that mutate or detach the data buffer.
  std::vector<uint8_t> data;
  if (!CopyBytes(isolate, raw_data, exception_state, &data)) {
    return v8::Local<v8::Promise>();
  }

  auto* const resolver =
      bindings::MakeGarbageCollected<bindings::ScriptPromiseResolver>(isolate);
  auto* const result = bindings::MakeGarbageCollected<CryptoResultImpl>(
      ExecutionContext::OfReceiver(), resolver);

  webcrypto::WebCryptoImpl::Digest(normalized_algorithm, data,
                                   result->Result());
  return resolver->Promise(isolate);
}

}  // namespace mitto
