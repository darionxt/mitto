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

#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#include "base/check.h"
#include "base/containers/span.h"
#include "base/containers/to_vector.h"
#include "base/memory/scoped_refptr.h"
#include "base/strings/strcat.h"
#include "base/strings/stringprintf.h"
#include "base/strings/utf_string_conversion_utils.h"
#include "base/task/single_thread_task_runner.h"
#include "mitto/bindings/script_promise.h"
#include "mitto/bindings/v8_subtle_crypto.h"
#include "mitto/dom/crypto_key.h"
#include "mitto/dom/crypto_result_impl.h"
#include "mitto/dom/event_loop.h"
#include "mitto/dom/execution_context.h"
#include "mitto/dom/normalize_algorithm.h"
#include "mitto/dom/stream_chunks.h"
#include "mitto/webcrypto/web_crypto_algorithm.h"
#include "mitto/webcrypto/web_crypto_key.h"
#include "mitto/webcrypto/web_crypto_key_algorithm.h"
#include "mitto/webcrypto/web_crypto_result.h"
#include "mitto/webcrypto/webcrypto_impl.h"
#include "v8/include/v8-array-buffer.h"
#include "v8/include/v8-exception.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-value.h"

namespace mitto {

namespace {

// A copy of the bytes that `data` holds now: none, if a page's script has
// detached its buffer since it was converted.
bool CopyBytes(v8::Isolate* isolate,
               v8::Local<v8::Value> value,
               bindings::ExceptionState& exception_state,
               std::vector<uint8_t>* bytes) {
  base::span<const uint8_t> span;
  if (!BytesOfBufferSource(isolate, value, exception_state, &span)) {
    return false;
  }
  *bytes = base::ToVector(span);
  return true;
}

bool CopyBytes(v8::Isolate* isolate,
               const bindings::ArrayBufferOrArrayBufferView& data,
               bindings::ExceptionState& exception_state,
               std::vector<uint8_t>* bytes) {
  return CopyBytes(
      isolate,
      std::visit([](const auto& local) { return v8::Local<v8::Value>(local); },
                 data),
      exception_state, bytes);
}

// Appends `value` as a JSON string in UTF-8. A lone surrogate goes as three
// bytes that are not valid UTF-8, as Blink's conversion has it, so that the
// parser of the key refuses the whole of it.
void AppendJsonString(std::u16string_view value, std::string* json) {
  json->push_back('"');
  for (size_t i = 0; i < value.size(); ++i) {
    const char16_t unit = value[i];
    if (unit < 32 || unit == '"' || unit == '\\') {
      base::StringAppendF(json, "\\u%04X", static_cast<unsigned>(unit));
      continue;
    }
    // On success this leaves `i` at the last unit of the code point.
    base_icu::UChar32 code_point;
    if (!base::ReadUnicodeCharacter(value, &i, &code_point)) {
      code_point = unit;
    }
    base::WriteUnicodeCharacter(code_point, json);
  }
  json->push_back('"');
}

// Writes a JsonWebKey dictionary as a UTF8-encoded JSON octet string.
//
// Note: The choice of output as an octet string is to facilitate interop
// with the non-JWK formats, but does mean there is a second parsing step.
// This design choice should be revisited after crbug.com/614385).
std::vector<uint8_t> JsonOfWebKey(const bindings::JsonWebKey& key) {
  std::string json = "{";
  const auto add_name = [&json](std::string_view name) {
    if (json.size() > 1) {
      json.push_back(',');
    }
    base::StrAppend(&json, {"\"", name, "\":"});
  };
  const auto add_string = [&](std::string_view name,
                              const std::optional<std::u16string>& value) {
    if (value) {
      add_name(name);
      AppendJsonString(*value, &json);
    }
  };

  add_string("kty", key.kty);
  add_string("use", key.use);
  if (key.key_ops) {
    add_name("key_ops");
    json.push_back('[');
    for (const std::u16string& key_op : *key.key_ops) {
      if (json.back() != '[') {
        json.push_back(',');
      }
      AppendJsonString(key_op, &json);
    }
    json.push_back(']');
  }
  add_string("alg", key.alg);
  if (key.ext) {
    add_name("ext");
    json.append(*key.ext ? "true" : "false");
  }

  add_string("crv", key.crv);
  add_string("x", key.x);
  add_string("y", key.y);
  add_string("d", key.d);
  add_string("n", key.n);
  add_string("e", key.e);
  add_string("p", key.p);
  add_string("q", key.q);
  add_string("dp", key.dp);
  add_string("dq", key.dq);
  add_string("qi", key.qi);
  // TODO(eroman): Parse "oth" (crbug.com/441396)
  add_string("k", key.k);
  add_string("pub", key.pub);
  add_string("priv", key.priv);
  json.push_back('}');
  return base::ToVector(base::as_byte_span(json));
}

std::optional<webcrypto::WebCryptoOperation> StringToWebCryptoOperation(
    std::u16string_view op) {
  if (op == u"encrypt") {
    return webcrypto::kWebCryptoOperationEncrypt;
  }
  if (op == u"decrypt") {
    return webcrypto::kWebCryptoOperationDecrypt;
  }
  if (op == u"sign") {
    return webcrypto::kWebCryptoOperationSign;
  }
  if (op == u"verify") {
    return webcrypto::kWebCryptoOperationVerify;
  }
  if (op == u"digest") {
    return webcrypto::kWebCryptoOperationDigest;
  }
  if (op == u"generateKey") {
    return webcrypto::kWebCryptoOperationGenerateKey;
  }
  if (op == u"importKey") {
    return webcrypto::kWebCryptoOperationImportKey;
  }
  if (op == u"deriveKey" || op == u"deriveBits") {
    return webcrypto::kWebCryptoOperationDeriveBits;
  }
  if (op == u"exportKey") {
    return webcrypto::kWebCryptoOperationExportKey;
  }
  if (op == u"wrapKey") {
    return webcrypto::kWebCryptoOperationWrapKey;
  }
  if (op == u"unwrapKey") {
    return webcrypto::kWebCryptoOperationUnwrapKey;
  }
  if (op == u"encapsulateKey" || op == u"encapsulateBits") {
    return webcrypto::kWebCryptoOperationEncapsulate;
  }
  if (op == u"decapsulateKey" || op == u"decapsulateBits") {
    return webcrypto::kWebCryptoOperationDecapsulate;
  }
  if (op == u"getPublicKey") {
    return webcrypto::kWebCryptoOperationGetPublicKey;
  }
  return std::nullopt;
}

// NormalizeAlgorithm() for a caller that only asks whether it works: what it or
// a page's getter throws is dropped, as Blink's IGNORE_EXCEPTION drops it.
bool NormalizesAlgorithm(v8::Isolate* isolate,
                         const bindings::ObjectOrDOMString& raw,
                         webcrypto::WebCryptoOperation op,
                         webcrypto::WebCryptoAlgorithm& algorithm) {
  const v8::TryCatch try_catch(isolate);
  bindings::ExceptionState exception_state(isolate);
  return NormalizeAlgorithm(isolate, raw, op, algorithm, exception_state);
}

// Implements
// https://wicg.github.io/webcrypto-modern-algos/#partial-subtlecrypto-interface-checking-support-for-algorithm,
// though for many of the operations we will just return true without calling
// into the algorithm implementation if we do not need to.
bool SupportsInternal(v8::Isolate* isolate,
                      webcrypto::WebCryptoOperation op,
                      const bindings::ObjectOrDOMString& algorithm,
                      std::optional<uint32_t> length_bits) {
  webcrypto::WebCryptoAlgorithm normalized_algorithm;
  // 3.3.4.4  Let normalizedAlgorithm be the result of normalizing an algorithm,
  //          with alg set to alg and op set to op.
  if (!NormalizesAlgorithm(isolate, algorithm, op, normalized_algorithm)) {
    // 3.3.4.5  If an error occurred:
    //
    //          If op is "wrapKey", return the result of checking support for an
    //          algorithm with op set to "encrypt" and alg set to alg.
    //
    //          If op is "unwrapKey", return the result of checking support for
    //          an algorithm with op set to "decrypt" and alg set to alg.
    //
    //           Otherwise, return false.
    if (op == webcrypto::kWebCryptoOperationWrapKey) {
      return SupportsInternal(isolate, webcrypto::kWebCryptoOperationEncrypt,
                              algorithm, length_bits);
    }
    if (op == webcrypto::kWebCryptoOperationUnwrapKey) {
      return SupportsInternal(isolate, webcrypto::kWebCryptoOperationDecrypt,
                              algorithm, length_bits);
    }
    return false;
  }

  // NormalizeAlgorithm already ensures that
  //    (a) we support the algorithm
  //    (b) we support the op on that specific algorithm
  //
  // so we only need to do additional checks there are parameters as part of the
  // algorithm for that operation, or if we have to check the length_bits
  // parameter for deriveBits/deriveKey.
  switch (op) {
    case webcrypto::kWebCryptoOperationEncrypt:
    case webcrypto::kWebCryptoOperationDecrypt:
    case webcrypto::kWebCryptoOperationSign:
    case webcrypto::kWebCryptoOperationVerify:
    case webcrypto::kWebCryptoOperationDigest:
    case webcrypto::kWebCryptoOperationImportKey:
    case webcrypto::kWebCryptoOperationGetKeyLength:
    case webcrypto::kWebCryptoOperationWrapKey:
    case webcrypto::kWebCryptoOperationUnwrapKey:
    case webcrypto::kWebCryptoOperationEncapsulate:
    case webcrypto::kWebCryptoOperationDecapsulate:
    case webcrypto::kWebCryptoOperationGenerateKey:
    case webcrypto::kWebCryptoOperationGetPublicKey:
    case webcrypto::kWebCryptoOperationExportKey:
      if (normalized_algorithm.ParamsType() ==
          webcrypto::kWebCryptoAlgorithmParamsTypeNone) {
        return true;
      }
      break;
    case webcrypto::kWebCryptoOperationDeriveBits:
      break;
  }
  return webcrypto::WebCryptoImpl::Supports(op, normalized_algorithm,
                                            length_bits);
}

// Where the crypto thread's reply runs.
scoped_refptr<base::SingleThreadTaskRunner> CryptoTaskRunner() {
  return EventLoop::Get()->TaskRunner(TaskType::kInternalWebCrypto);
}

}  // namespace

SubtleCrypto::SubtleCrypto() = default;

SubtleCrypto::~SubtleCrypto() = default;

const bindings::WrapperTypeInfo* SubtleCrypto::GetWrapperTypeInfo() const {
  return &bindings::V8SubtleCrypto::kWrapperTypeInfo;
}

v8::Local<v8::Promise> SubtleCrypto::Encrypt(
    const bindings::ObjectOrDOMString& raw_algorithm,
    CryptoKey* key,
    const bindings::ArrayBufferOrArrayBufferView& raw_data,
    bindings::ExceptionState& exception_state) {
  v8::Isolate* const isolate = v8::Isolate::GetCurrent();
  // Method described by:
  // https://w3c.github.io/webcrypto/Overview.html#dfn-SubtleCrypto-method-encrypt

  // 14.3.1.2: Let normalizedAlgorithm be the result of normalizing an
  //           algorithm, with alg set to algorithm and op set to "encrypt".
  webcrypto::WebCryptoAlgorithm normalized_algorithm;
  if (!NormalizeAlgorithm(isolate, raw_algorithm,
                          webcrypto::kWebCryptoOperationEncrypt,
                          normalized_algorithm, exception_state)) {
    return v8::Local<v8::Promise>();
  }

  // 14.3.1.4: Let data be the result of getting a copy of the bytes held by
  //           the data parameter passed to the encrypt method. This must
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

  // 14.3.1.8: If the name member of normalizedAlgorithm is not equal to the
  //           name attribute of the [[algorithm]] internal slot of key then
  //           throw an InvalidAccessError.
  //
  // 14.3.1.9: If the [[usages]] internal slot of key does not contain an
  //           entry that is "encrypt", then throw an InvalidAccessError.
  if (!key->CanBeUsedForAlgorithm(
          normalized_algorithm, webcrypto::kWebCryptoKeyUsageEncrypt, result)) {
    return resolver->Promise(isolate);
  }

  webcrypto::WebCryptoImpl::Encrypt(normalized_algorithm, key->Key(), data,
                                    result->Result());
  return resolver->Promise(isolate);
}

v8::Local<v8::Promise> SubtleCrypto::Decrypt(
    const bindings::ObjectOrDOMString& raw_algorithm,
    CryptoKey* key,
    const bindings::ArrayBufferOrArrayBufferView& raw_data,
    bindings::ExceptionState& exception_state) {
  v8::Isolate* const isolate = v8::Isolate::GetCurrent();
  // Method described by:
  // https://w3c.github.io/webcrypto/Overview.html#dfn-SubtleCrypto-method-decrypt

  // 14.3.2.2: Let normalizedAlgorithm be the result of normalizing an
  //           algorithm, with alg set to algorithm and op set to "decrypt".
  webcrypto::WebCryptoAlgorithm normalized_algorithm;
  if (!NormalizeAlgorithm(isolate, raw_algorithm,
                          webcrypto::kWebCryptoOperationDecrypt,
                          normalized_algorithm, exception_state)) {
    return v8::Local<v8::Promise>();
  }

  // 14.3.2.4: Let data be the result of getting a copy of the bytes held by
  //           the data parameter passed to the decrypt method. This must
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

  // 14.3.2.8: If the name member of normalizedAlgorithm is not equal to the
  //           name attribute of the [[algorithm]] internal slot of key then
  //           throw an InvalidAccessError.
  //
  // 14.3.2.9: If the [[usages]] internal slot of key does not contain an
  //           entry that is "decrypt", then throw an InvalidAccessError.
  if (!key->CanBeUsedForAlgorithm(
          normalized_algorithm, webcrypto::kWebCryptoKeyUsageDecrypt, result)) {
    return resolver->Promise(isolate);
  }

  webcrypto::WebCryptoImpl::Decrypt(normalized_algorithm, key->Key(), data,
                                    result->Result());
  return resolver->Promise(isolate);
}

v8::Local<v8::Promise> SubtleCrypto::Sign(
    const bindings::ObjectOrDOMString& raw_algorithm,
    CryptoKey* key,
    const bindings::ArrayBufferOrArrayBufferView& raw_data,
    bindings::ExceptionState& exception_state) {
  v8::Isolate* const isolate = v8::Isolate::GetCurrent();
  // Method described by:
  // https://w3c.github.io/webcrypto/Overview.html#dfn-SubtleCrypto-method-sign

  // 14.3.3.2: Let normalizedAlgorithm be the result of normalizing an
  //           algorithm, with alg set to algorithm and op set to "sign".
  webcrypto::WebCryptoAlgorithm normalized_algorithm;
  if (!NormalizeAlgorithm(isolate, raw_algorithm,
                          webcrypto::kWebCryptoOperationSign,
                          normalized_algorithm, exception_state)) {
    return v8::Local<v8::Promise>();
  }

  // 14.3.3.4: Let data be the result of getting a copy of the bytes held by
  //           the data parameter passed to the sign method. This must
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

  // 14.3.3.8: If the name member of normalizedAlgorithm is not equal to the
  //           name attribute of the [[algorithm]] internal slot of key then
  //           throw an InvalidAccessError.
  //
  // 14.3.3.9: If the [[usages]] internal slot of key does not contain an
  //           entry that is "sign", then throw an InvalidAccessError.
  if (!key->CanBeUsedForAlgorithm(normalized_algorithm,
                                  webcrypto::kWebCryptoKeyUsageSign, result)) {
    return resolver->Promise(isolate);
  }

  webcrypto::WebCryptoImpl::Sign(normalized_algorithm, key->Key(), data,
                                 result->Result());
  return resolver->Promise(isolate);
}

v8::Local<v8::Promise> SubtleCrypto::VerifySignature(
    const bindings::ObjectOrDOMString& raw_algorithm,
    CryptoKey* key,
    const bindings::ArrayBufferOrArrayBufferView& raw_signature,
    const bindings::ArrayBufferOrArrayBufferView& raw_data,
    bindings::ExceptionState& exception_state) {
  v8::Isolate* const isolate = v8::Isolate::GetCurrent();
  // Method described by:
  // https://w3c.github.io/webcrypto/Overview.html#SubtleCrypto-method-verify

  // 14.3.4.2: Let normalizedAlgorithm be the result of normalizing an
  //           algorithm, with alg set to algorithm and op set to "verify".
  webcrypto::WebCryptoAlgorithm normalized_algorithm;
  if (!NormalizeAlgorithm(isolate, raw_algorithm,
                          webcrypto::kWebCryptoOperationVerify,
                          normalized_algorithm, exception_state)) {
    return v8::Local<v8::Promise>();
  }

  // 14.3.4.4: Let signature be the result of getting a copy of the bytes
  //           held by the signature parameter passed to the verify method.
  //
  // 14.3.4.5: Let data be the result of getting a copy of the bytes held by
  //           the data parameter passed to the verify method.
  //
  // Both copies must happen after normalizing the algorithm, since
  // normalization can run author getters that mutate or detach these buffers.
  std::vector<uint8_t> signature;
  std::vector<uint8_t> data;
  if (!CopyBytes(isolate, raw_signature, exception_state, &signature) ||
      !CopyBytes(isolate, raw_data, exception_state, &data)) {
    return v8::Local<v8::Promise>();
  }

  auto* const resolver =
      bindings::MakeGarbageCollected<bindings::ScriptPromiseResolver>(isolate);
  auto* const result = bindings::MakeGarbageCollected<CryptoResultImpl>(
      ExecutionContext::OfReceiver(), resolver);

  // 14.3.4.9: If the name member of normalizedAlgorithm is not equal to the
  //           name attribute of the [[algorithm]] internal slot of key then
  //           throw an InvalidAccessError.
  //
  // 14.3.4.10: If the [[usages]] internal slot of key does not contain an
  //            entry that is "verify", then throw an InvalidAccessError.
  if (!key->CanBeUsedForAlgorithm(
          normalized_algorithm, webcrypto::kWebCryptoKeyUsageVerify, result)) {
    return resolver->Promise(isolate);
  }

  webcrypto::WebCryptoImpl::VerifySignature(normalized_algorithm, key->Key(),
                                            signature, data, result->Result());
  return resolver->Promise(isolate);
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

v8::Local<v8::Promise> SubtleCrypto::GenerateKey(
    const bindings::ObjectOrDOMString& raw_algorithm,
    bool extractable,
    const std::vector<std::u16string>& raw_key_usages,
    bindings::ExceptionState& exception_state) {
  v8::Isolate* const isolate = v8::Isolate::GetCurrent();
  // Method described by:
  // https://w3c.github.io/webcrypto/Overview.html#dfn-SubtleCrypto-method-generateKey

  webcrypto::WebCryptoKeyUsageMask key_usages;
  if (!CryptoKey::ParseUsageMask(raw_key_usages, key_usages, exception_state)) {
    return v8::Local<v8::Promise>();
  }

  // 14.3.6.2: Let normalizedAlgorithm be the result of normalizing an
  //           algorithm, with alg set to algorithm and op set to
  //           "generateKey".
  webcrypto::WebCryptoAlgorithm normalized_algorithm;
  if (!NormalizeAlgorithm(isolate, raw_algorithm,
                          webcrypto::kWebCryptoOperationGenerateKey,
                          normalized_algorithm, exception_state)) {
    return v8::Local<v8::Promise>();
  }

  auto* const resolver =
      bindings::MakeGarbageCollected<bindings::ScriptPromiseResolver>(isolate);
  auto* const result = bindings::MakeGarbageCollected<CryptoResultImpl>(
      ExecutionContext::OfReceiver(), resolver);

  // NOTE: Steps (8) and (9) disallow empty usages on secret and private
  // keys. This normative requirement is enforced by the call below.
  webcrypto::WebCryptoImpl::GenerateKey(normalized_algorithm, extractable,
                                        key_usages, result->Result(),
                                        CryptoTaskRunner());
  return resolver->Promise(isolate);
}

v8::Local<v8::Promise> SubtleCrypto::ImportKey(
    const std::u16string& raw_format,
    const bindings::ArrayBufferOrArrayBufferViewOrJsonWebKey& raw_key_data,
    const bindings::ObjectOrDOMString& raw_algorithm,
    bool extractable,
    const std::vector<std::u16string>& raw_key_usages,
    bindings::ExceptionState& exception_state) {
  v8::Isolate* const isolate = v8::Isolate::GetCurrent();
  // Method described by:
  // https://w3c.github.io/webcrypto/Overview.html#SubtleCrypto-method-importKey

  webcrypto::WebCryptoKeyFormat format;
  if (!CryptoKey::ParseFormat(raw_format, format, exception_state)) {
    return v8::Local<v8::Promise>();
  }

  webcrypto::WebCryptoKeyUsageMask key_usages;
  if (!CryptoKey::ParseUsageMask(raw_key_usages, key_usages, exception_state)) {
    return v8::Local<v8::Promise>();
  }

  // 14.3.9.2: Let normalizedAlgorithm be the result of normalizing an
  //           algorithm, with alg set to algorithm and op set to
  //           "importKey". This must happen before copying the key data,
  //           since normalization can run author getters that mutate or
  //           detach the keyData buffer.
  webcrypto::WebCryptoAlgorithm normalized_algorithm;
  if (!NormalizeAlgorithm(isolate, raw_algorithm,
                          webcrypto::kWebCryptoOperationImportKey,
                          normalized_algorithm, exception_state)) {
    return v8::Local<v8::Promise>();
  }

  // In the case of JWK keyData will hold the UTF8-encoded JSON for the
  // JsonWebKey, otherwise it holds a copy of the BufferSource.
  std::vector<uint8_t> key_data;
  const auto* const json_web_key =
      std::get_if<bindings::JsonWebKey>(&raw_key_data);
  if (format == webcrypto::kWebCryptoKeyFormatJwk) {
    // 14.3.9.4: If format is equal to the string "jwk":
    //
    //  (1) If the keyData parameter passed to the importKey method is not a
    //      JsonWebKey dictionary, throw a TypeError.
    //
    //  (2) Let keyData be the keyData parameter passed to the importKey
    //      method.
    if (!json_web_key) {
      exception_state.ThrowTypeError(
          "Key data must be an object for JWK import");
      return v8::Local<v8::Promise>();
    }
    key_data = JsonOfWebKey(*json_web_key);
  } else {
    // 14.3.9.4: If format is equal to the string "raw", "pkcs8", or "spki":
    //
    //  (1) If the keyData parameter passed to the importKey method is a
    //      JsonWebKey dictionary, throw a TypeError.
    //
    //  (2) Let keyData be the result of getting a copy of the bytes held by
    //      the keyData parameter passed to the importKey method.
    //
    // This section doesn't mention the new key formats added in
    // https://wicg.github.io/webcrypto-modern-algos/#subtlecrypto-interface-keyformat
    // yet; assume for now that they should be treated in the same way.
    if (json_web_key) {
      exception_state.ThrowTypeError(
          "Key data must be a BufferSource for non-JWK formats");
      return v8::Local<v8::Promise>();
    }
    const auto* const buffer =
        std::get_if<v8::Local<v8::ArrayBuffer>>(&raw_key_data);
    if (!CopyBytes(isolate,
                   buffer ? v8::Local<v8::Value>(*buffer)
                          : v8::Local<v8::Value>(
                                std::get<v8::Local<v8::ArrayBufferView>>(
                                    raw_key_data)),
                   exception_state, &key_data)) {
      return v8::Local<v8::Promise>();
    }
  }

  auto* const resolver =
      bindings::MakeGarbageCollected<bindings::ScriptPromiseResolver>(isolate);
  auto* const result = bindings::MakeGarbageCollected<CryptoResultImpl>(
      ExecutionContext::OfReceiver(), resolver);

  webcrypto::WebCryptoImpl::ImportKey(format, key_data, normalized_algorithm,
                                      extractable, key_usages,
                                      result->Result());
  return resolver->Promise(isolate);
}

v8::Local<v8::Promise> SubtleCrypto::ExportKey(
    const std::u16string& raw_format,
    CryptoKey* key,
    bindings::ExceptionState& exception_state) {
  v8::Isolate* const isolate = v8::Isolate::GetCurrent();
  // Method described by:
  // https://w3c.github.io/webcrypto/Overview.html#dfn-SubtleCrypto-method-exportKey

  webcrypto::WebCryptoKeyFormat format;
  if (!CryptoKey::ParseFormat(raw_format, format, exception_state)) {
    return v8::Local<v8::Promise>();
  }

  // 14.3.10.6: If the name member of the [[algorithm]] internal slot of key
  //            does not identify a registered algorithm that supports the
  //            export key operation, then throw a NotSupportedError.
  const webcrypto::WebCryptoAlgorithmInfo* const algorithm_info =
      webcrypto::WebCryptoAlgorithm::LookupAlgorithmInfo(
          key->Key().Algorithm().Id());
  if (algorithm_info
          ->operation_to_params_type[webcrypto::kWebCryptoOperationExportKey] ==
      webcrypto::WebCryptoAlgorithmInfo::kUndefined) {
    exception_state.ThrowDOMException(
        "NotSupportedError",
        base::StrCat(
            {algorithm_info->name, ": Unsupported operation: exportKey"}));
    return v8::Local<v8::Promise>();
  }

  // 14.3.10.7: If the [[extractable]] internal slot of key is false, then
  //            throw an InvalidAccessError.
  if (!key->Extractable()) {
    exception_state.ThrowDOMException("InvalidAccessError",
                                      "key is not extractable");
    return v8::Local<v8::Promise>();
  }

  auto* const resolver =
      bindings::MakeGarbageCollected<bindings::ScriptPromiseResolver>(isolate);
  auto* const result = bindings::MakeGarbageCollected<CryptoResultImpl>(
      ExecutionContext::OfReceiver(), resolver);

  webcrypto::WebCryptoImpl::ExportKey(format, key->Key(), result->Result());
  return resolver->Promise(isolate);
}

v8::Local<v8::Promise> SubtleCrypto::WrapKey(
    const std::u16string& raw_format,
    CryptoKey* key,
    CryptoKey* wrapping_key,
    const bindings::ObjectOrDOMString& raw_wrap_algorithm,
    bindings::ExceptionState& exception_state) {
  v8::Isolate* const isolate = v8::Isolate::GetCurrent();
  // Method described by:
  // https://w3c.github.io/webcrypto/Overview.html#SubtleCrypto-method-wrapKey

  webcrypto::WebCryptoKeyFormat format;
  if (!CryptoKey::ParseFormat(raw_format, format, exception_state)) {
    return v8::Local<v8::Promise>();
  }

  // 14.3.11.2: Let normalizedAlgorithm be the result of normalizing an
  //            algorithm, with alg set to algorithm and op set to "wrapKey".
  //
  // 14.3.11.3: If an error occurred, let normalizedAlgorithm be the result
  //            of normalizing an algorithm, with alg set to algorithm and op
  //            set to "encrypt".
  webcrypto::WebCryptoAlgorithm normalized_algorithm;
  if (!NormalizeAlgorithm(isolate, raw_wrap_algorithm,
                          webcrypto::kWebCryptoOperationWrapKey,
                          normalized_algorithm, exception_state)) {
    return v8::Local<v8::Promise>();
  }

  auto* const resolver =
      bindings::MakeGarbageCollected<bindings::ScriptPromiseResolver>(isolate);
  auto* const result = bindings::MakeGarbageCollected<CryptoResultImpl>(
      ExecutionContext::OfReceiver(), resolver);

  // 14.3.11.9: If the name member of normalizedAlgorithm is not equal to the
  //            name attribute of the [[algorithm]] internal slot of
  //            wrappingKey then throw an InvalidAccessError.
  //
  // 14.3.11.10: If the [[usages]] internal slot of wrappingKey does not
  //             contain an entry that is "wrapKey", then throw an
  //             InvalidAccessError.
  if (!wrapping_key->CanBeUsedForAlgorithm(
          normalized_algorithm, webcrypto::kWebCryptoKeyUsageWrapKey, result)) {
    return resolver->Promise(isolate);
  }

  // 14.3.11.11: If the algorithm identified by the [[algorithm]] internal
  //             slot of key does not support the export key operation, then
  //             throw a NotSupportedError.
  const webcrypto::WebCryptoAlgorithmInfo* const algorithm_info =
      webcrypto::WebCryptoAlgorithm::LookupAlgorithmInfo(
          key->Key().Algorithm().Id());
  if (algorithm_info
          ->operation_to_params_type[webcrypto::kWebCryptoOperationExportKey] ==
      webcrypto::WebCryptoAlgorithmInfo::kUndefined) {
    result->CompleteWithError(
        webcrypto::kWebCryptoErrorTypeNotSupported,
        base::StrCat(
            {algorithm_info->name, ": Unsupported operation: exportKey"}));
    return resolver->Promise(isolate);
  }

  // 14.3.11.12: If the [[extractable]] internal slot of key is false, then
  //             throw an InvalidAccessError.
  if (!key->Extractable()) {
    result->CompleteWithError(webcrypto::kWebCryptoErrorTypeInvalidAccess,
                              "key is not extractable");
    return resolver->Promise(isolate);
  }

  webcrypto::WebCryptoImpl::WrapKey(format, key->Key(), wrapping_key->Key(),
                                    normalized_algorithm, result->Result());
  return resolver->Promise(isolate);
}

v8::Local<v8::Promise> SubtleCrypto::UnwrapKey(
    const std::u16string& raw_format,
    const bindings::ArrayBufferOrArrayBufferView& raw_wrapped_key,
    CryptoKey* unwrapping_key,
    const bindings::ObjectOrDOMString& raw_unwrap_algorithm,
    const bindings::ObjectOrDOMString& raw_unwrapped_key_algorithm,
    bool extractable,
    const std::vector<std::u16string>& raw_key_usages,
    bindings::ExceptionState& exception_state) {
  v8::Isolate* const isolate = v8::Isolate::GetCurrent();
  // Method described by:
  // https://w3c.github.io/webcrypto/Overview.html#SubtleCrypto-method-unwrapKey

  webcrypto::WebCryptoKeyFormat format;
  if (!CryptoKey::ParseFormat(raw_format, format, exception_state)) {
    return v8::Local<v8::Promise>();
  }

  webcrypto::WebCryptoKeyUsageMask key_usages;
  if (!CryptoKey::ParseUsageMask(raw_key_usages, key_usages, exception_state)) {
    return v8::Local<v8::Promise>();
  }

  // 14.3.12.3: Let normalizedAlgorithm be the result of normalizing an
  //            algorithm, with alg set to algorithm and op set to
  //            "unwrapKey".
  //
  // 14.3.12.4: If an error occurred, let normalizedAlgorithm be the result
  //            of normalizing an algorithm, with alg set to algorithm and op
  //            set to "decrypt".
  webcrypto::WebCryptoAlgorithm normalized_algorithm;
  if (!NormalizeAlgorithm(isolate, raw_unwrap_algorithm,
                          webcrypto::kWebCryptoOperationUnwrapKey,
                          normalized_algorithm, exception_state)) {
    return v8::Local<v8::Promise>();
  }

  // 14.3.12.6: Let normalizedKeyAlgorithm be the result of normalizing an
  //            algorithm, with alg set to unwrappedKeyAlgorithm and op set
  //            to "importKey".
  webcrypto::WebCryptoAlgorithm normalized_key_algorithm;
  if (!NormalizeAlgorithm(isolate, raw_unwrapped_key_algorithm,
                          webcrypto::kWebCryptoOperationImportKey,
                          normalized_key_algorithm, exception_state)) {
    return v8::Local<v8::Promise>();
  }

  // 14.3.12.2: Let wrappedKey be the result of getting a copy of the bytes
  //            held by the wrappedKey parameter passed to the unwrapKey
  //            method.
  std::vector<uint8_t> wrapped_key;
  if (!CopyBytes(isolate, raw_wrapped_key, exception_state, &wrapped_key)) {
    return v8::Local<v8::Promise>();
  }

  auto* const resolver =
      bindings::MakeGarbageCollected<bindings::ScriptPromiseResolver>(isolate);
  auto* const result = bindings::MakeGarbageCollected<CryptoResultImpl>(
      ExecutionContext::OfReceiver(), resolver);

  // 14.3.12.11: If the name member of normalizedAlgorithm is not equal to
  //             the name attribute of the [[algorithm]] internal slot of
  //             unwrappingKey then throw an InvalidAccessError.
  //
  // 14.3.12.12: If the [[usages]] internal slot of unwrappingKey does not
  //             contain an entry that is "unwrapKey", then throw an
  //             InvalidAccessError.
  if (!unwrapping_key->CanBeUsedForAlgorithm(
          normalized_algorithm, webcrypto::kWebCryptoKeyUsageUnwrapKey,
          result)) {
    return resolver->Promise(isolate);
  }

  // NOTE: Step (16) disallows empty usages on secret and private keys. This
  // normative requirement is enforced by the call below.
  webcrypto::WebCryptoImpl::UnwrapKey(
      format, wrapped_key, unwrapping_key->Key(), normalized_algorithm,
      normalized_key_algorithm, extractable, key_usages, result->Result());
  return resolver->Promise(isolate);
}

v8::Local<v8::Promise> SubtleCrypto::DeriveBits(
    const bindings::ObjectOrDOMString& raw_algorithm,
    CryptoKey* base_key,
    std::optional<uint32_t> length_bits,
    bindings::ExceptionState& exception_state) {
  v8::Isolate* const isolate = v8::Isolate::GetCurrent();
  // Method described by:
  // https://w3c.github.io/webcrypto/Overview.html#dfn-SubtleCrypto-method-deriveBits

  // 14.3.8.2: Let normalizedAlgorithm be the result of normalizing an
  //           algorithm, with alg set to algorithm and op set to
  //           "deriveBits".
  webcrypto::WebCryptoAlgorithm normalized_algorithm;
  if (!NormalizeAlgorithm(isolate, raw_algorithm,
                          webcrypto::kWebCryptoOperationDeriveBits,
                          normalized_algorithm, exception_state)) {
    return v8::Local<v8::Promise>();
  }

  auto* const resolver =
      bindings::MakeGarbageCollected<bindings::ScriptPromiseResolver>(isolate);
  auto* const result = bindings::MakeGarbageCollected<CryptoResultImpl>(
      ExecutionContext::OfReceiver(), resolver);

  // 14.3.8.7: If the name member of normalizedAlgorithm is not equal to the
  //           name attribute of the [[algorithm]] internal slot of baseKey
  //           then throw an InvalidAccessError.
  //
  // 14.3.8.8: If the [[usages]] internal slot of baseKey does not contain an
  //           entry that is "deriveBits", then throw an InvalidAccessError.
  if (!base_key->CanBeUsedForAlgorithm(normalized_algorithm,
                                       webcrypto::kWebCryptoKeyUsageDeriveBits,
                                       result)) {
    return resolver->Promise(isolate);
  }

  webcrypto::WebCryptoImpl::DeriveBits(normalized_algorithm, base_key->Key(),
                                       length_bits, result->Result(),
                                       CryptoTaskRunner());
  return resolver->Promise(isolate);
}

v8::Local<v8::Promise> SubtleCrypto::DeriveKey(
    const bindings::ObjectOrDOMString& raw_algorithm,
    CryptoKey* base_key,
    const bindings::ObjectOrDOMString& raw_derived_key_type,
    bool extractable,
    const std::vector<std::u16string>& raw_key_usages,
    bindings::ExceptionState& exception_state) {
  v8::Isolate* const isolate = v8::Isolate::GetCurrent();
  // Method described by:
  // https://w3c.github.io/webcrypto/Overview.html#SubtleCrypto-method-deriveKey

  webcrypto::WebCryptoKeyUsageMask key_usages;
  if (!CryptoKey::ParseUsageMask(raw_key_usages, key_usages, exception_state)) {
    return v8::Local<v8::Promise>();
  }

  // 14.3.7.2: Let normalizedAlgorithm be the result of normalizing an
  //           algorithm, with alg set to algorithm and op set to
  //           "deriveBits".
  webcrypto::WebCryptoAlgorithm normalized_algorithm;
  if (!NormalizeAlgorithm(isolate, raw_algorithm,
                          webcrypto::kWebCryptoOperationDeriveBits,
                          normalized_algorithm, exception_state)) {
    return v8::Local<v8::Promise>();
  }

  // 14.3.7.4: Let normalizedDerivedKeyAlgorithm be the result of normalizing
  //           an algorithm, with alg set to derivedKeyType and op set to
  //           "importKey".
  webcrypto::WebCryptoAlgorithm normalized_derived_key_algorithm;
  if (!NormalizeAlgorithm(isolate, raw_derived_key_type,
                          webcrypto::kWebCryptoOperationImportKey,
                          normalized_derived_key_algorithm, exception_state)) {
    return v8::Local<v8::Promise>();
  }

  // TODO(eroman): The description in the spec needs to be updated as
  // it doesn't describe algorithm normalization for the Get Key
  // Length parameters (https://github.com/w3c/webcrypto/issues/127)
  // For now reference step 10 which is the closest.
  //
  // 14.3.7.10: If the name member of normalizedDerivedKeyAlgorithm does not
  //            identify a registered algorithm that supports the get key length
  //            operation, then throw a NotSupportedError.
  webcrypto::WebCryptoAlgorithm key_length_algorithm;
  if (!NormalizeAlgorithm(isolate, raw_derived_key_type,
                          webcrypto::kWebCryptoOperationGetKeyLength,
                          key_length_algorithm, exception_state)) {
    return v8::Local<v8::Promise>();
  }

  auto* const resolver =
      bindings::MakeGarbageCollected<bindings::ScriptPromiseResolver>(isolate);
  auto* const result = bindings::MakeGarbageCollected<CryptoResultImpl>(
      ExecutionContext::OfReceiver(), resolver);

  // 14.3.7.11: If the name member of normalizedAlgorithm is not equal to the
  //            name attribute of the [[algorithm]] internal slot of baseKey
  //            then throw an InvalidAccessError.
  //
  // 14.3.7.12: If the [[usages]] internal slot of baseKey does not contain
  //            an entry that is "deriveKey", then throw an InvalidAccessError.
  if (!base_key->CanBeUsedForAlgorithm(normalized_algorithm,
                                       webcrypto::kWebCryptoKeyUsageDeriveKey,
                                       result)) {
    return resolver->Promise(isolate);
  }

  // NOTE: Step (16) disallows empty usages on secret and private keys. This
  // normative requirement is enforced by the call below.
  webcrypto::WebCryptoImpl::DeriveKey(
      normalized_algorithm, base_key->Key(), normalized_derived_key_algorithm,
      key_length_algorithm, extractable, key_usages, result->Result(),
      CryptoTaskRunner());
  return resolver->Promise(isolate);
}

v8::Local<v8::Promise> SubtleCrypto::EncapsulateKey(
    const bindings::ObjectOrDOMString& raw_encapsulation_algorithm,
    CryptoKey* encapsulation_key,
    const bindings::ObjectOrDOMString& raw_shared_key_algorithm,
    bool extractable,
    const std::vector<std::u16string>& raw_key_usages,
    bindings::ExceptionState& exception_state) {
  v8::Isolate* const isolate = v8::Isolate::GetCurrent();
  // Method described by:
  // https://wicg.github.io/webcrypto-modern-algos/#SubtleCrypto-method-encapsulateKey

  webcrypto::WebCryptoKeyUsageMask key_usages;
  if (!CryptoKey::ParseUsageMask(raw_key_usages, key_usages, exception_state)) {
    return v8::Local<v8::Promise>();
  }

  // 3.2.1.2: Let normalizedEncapsulationAlgorithm be the result of normalizing
  //          an algorithm, with alg set to algorithm and op set to
  //          "encapsulate".
  webcrypto::WebCryptoAlgorithm normalized_encapsulation_algorithm;
  if (!NormalizeAlgorithm(isolate, raw_encapsulation_algorithm,
                          webcrypto::kWebCryptoOperationEncapsulate,
                          normalized_encapsulation_algorithm,
                          exception_state)) {
    return v8::Local<v8::Promise>();
  }

  // 3.2.1.4: Let normalizedSharedKeyAlgorithm be the result of normalizing an
  //          algorithm, with alg set to sharedKeyAlgorithm and op set to
  //          "importKey".
  webcrypto::WebCryptoAlgorithm normalized_shared_key_algorithm;
  if (!NormalizeAlgorithm(isolate, raw_shared_key_algorithm,
                          webcrypto::kWebCryptoOperationImportKey,
                          normalized_shared_key_algorithm, exception_state)) {
    return v8::Local<v8::Promise>();
  }

  auto* const resolver =
      bindings::MakeGarbageCollected<bindings::ScriptPromiseResolver>(isolate);
  auto* const result = bindings::MakeGarbageCollected<CryptoResultImpl>(
      ExecutionContext::OfReceiver(), resolver);

  // 3.2.1.10: If the name member of normalizedEncapsulationAlgorithm is not
  //           equal to the name attribute of the algorithm internal slot of
  //           encapsulationKey then throw an InvalidAccessError.
  //
  // 3.2.1.11: If the usages internal slot of encapsulationKey does not contain
  //           an entry that is "encapsulateKey", then throw an
  //           InvalidAccessError.
  if (!encapsulation_key->CanBeUsedForAlgorithm(
          normalized_encapsulation_algorithm,
          webcrypto::kWebCryptoKeyUsageEncapsulateKey, result)) {
    return resolver->Promise(isolate);
  }

  webcrypto::WebCryptoImpl::EncapsulateKey(
      normalized_encapsulation_algorithm, encapsulation_key->Key(),
      normalized_shared_key_algorithm, extractable, key_usages,
      result->Result());
  return resolver->Promise(isolate);
}

v8::Local<v8::Promise> SubtleCrypto::EncapsulateBits(
    const bindings::ObjectOrDOMString& raw_encapsulation_algorithm,
    CryptoKey* encapsulation_key,
    bindings::ExceptionState& exception_state) {
  v8::Isolate* const isolate = v8::Isolate::GetCurrent();
  // Method described by:
  // https://wicg.github.io/webcrypto-modern-algos/#SubtleCrypto-method-encapsulateBits

  // 3.2.2.2: Let normalizedEncapsulationAlgorithm be the result of normalizing
  //          an algorithm, with alg set to encapsulationAlgorithm and op set to
  //          "encapsulate".
  webcrypto::WebCryptoAlgorithm normalized_encapsulation_algorithm;
  if (!NormalizeAlgorithm(isolate, raw_encapsulation_algorithm,
                          webcrypto::kWebCryptoOperationEncapsulate,
                          normalized_encapsulation_algorithm,
                          exception_state)) {
    return v8::Local<v8::Promise>();
  }

  auto* const resolver =
      bindings::MakeGarbageCollected<bindings::ScriptPromiseResolver>(isolate);
  auto* const result = bindings::MakeGarbageCollected<CryptoResultImpl>(
      ExecutionContext::OfReceiver(), resolver);

  // 3.2.2.8: If the name member of normalizedEncapsulationAlgorithm is not
  //          equal to the name attribute of the algorithm internal slot of
  //          encapsulationKey then throw an InvalidAccessError.
  //
  // 3.2.2.9: If the usages internal slot of encapsulationKey does not contain
  //          an entry that is "encapsulateBits", then throw an
  //          InvalidAccessError.
  if (!encapsulation_key->CanBeUsedForAlgorithm(
          normalized_encapsulation_algorithm,
          webcrypto::kWebCryptoKeyUsageEncapsulateBits, result)) {
    return resolver->Promise(isolate);
  }

  webcrypto::WebCryptoImpl::EncapsulateBits(normalized_encapsulation_algorithm,
                                            encapsulation_key->Key(),
                                            result->Result());
  return resolver->Promise(isolate);
}

v8::Local<v8::Promise> SubtleCrypto::DecapsulateKey(
    const bindings::ObjectOrDOMString& raw_decapsulation_algorithm,
    CryptoKey* decapsulation_key,
    base::span<const uint8_t> raw_ciphertext,
    const bindings::ObjectOrDOMString& raw_shared_key_algorithm,
    bool extractable,
    const std::vector<std::u16string>& raw_key_usages,
    bindings::ExceptionState& exception_state) {
  v8::Isolate* const isolate = v8::Isolate::GetCurrent();
  // Method described by:
  // https://wicg.github.io/webcrypto-modern-algos/#SubtleCrypto-method-decapsulateKey

  webcrypto::WebCryptoKeyUsageMask key_usages;
  if (!CryptoKey::ParseUsageMask(raw_key_usages, key_usages, exception_state)) {
    return v8::Local<v8::Promise>();
  }

  // 3.2.3.2: Let ciphertext be the result of getting a copy of the bytes held
  //          by the ciphertext parameter passed to the decapsulateKey() method.
  std::vector<uint8_t> ciphertext = base::ToVector(raw_ciphertext);

  // 3.2.3.3: Let normalizedAlgorithm be the result of normalizing an
  //          algorithm, with alg set to algorithm and op set to
  //          "decapsulate".
  webcrypto::WebCryptoAlgorithm normalized_decapsulation_algorithm;
  if (!NormalizeAlgorithm(isolate, raw_decapsulation_algorithm,
                          webcrypto::kWebCryptoOperationDecapsulate,
                          normalized_decapsulation_algorithm,
                          exception_state)) {
    return v8::Local<v8::Promise>();
  }

  // 3.2.3.5: Let normalizedSharedKeyAlgorithm be the result of normalizing an
  //          algorithm, with alg set to sharedKeyAlgorithm and op set to
  //          "importKey".
  webcrypto::WebCryptoAlgorithm normalized_shared_key_algorithm;
  if (!NormalizeAlgorithm(isolate, raw_shared_key_algorithm,
                          webcrypto::kWebCryptoOperationImportKey,
                          normalized_shared_key_algorithm, exception_state)) {
    return v8::Local<v8::Promise>();
  }

  auto* const resolver =
      bindings::MakeGarbageCollected<bindings::ScriptPromiseResolver>(isolate);
  auto* const result = bindings::MakeGarbageCollected<CryptoResultImpl>(
      ExecutionContext::OfReceiver(), resolver);

  // 3.2.3.11: If the name member of normalizedDecapsulationAlgorithm is not
  //           equal to the name attribute of the algorithm internal slot of
  //           decapsulationKey then throw an InvalidAccessError.
  //
  // 3.2.3.12: If the usages internal slot of decapsulationKey does not contain
  //           an entry that is "decapsulateKey", then throw an
  //           InvalidAccessError.
  if (!decapsulation_key->CanBeUsedForAlgorithm(
          normalized_decapsulation_algorithm,
          webcrypto::kWebCryptoKeyUsageDecapsulateKey, result)) {
    return resolver->Promise(isolate);
  }

  webcrypto::WebCryptoImpl::DecapsulateKey(
      normalized_decapsulation_algorithm, decapsulation_key->Key(), ciphertext,
      normalized_shared_key_algorithm, extractable, key_usages,
      result->Result());
  return resolver->Promise(isolate);
}

v8::Local<v8::Promise> SubtleCrypto::DecapsulateBits(
    const bindings::ObjectOrDOMString& raw_decapsulation_algorithm,
    CryptoKey* decapsulation_key,
    base::span<const uint8_t> raw_ciphertext,
    bindings::ExceptionState& exception_state) {
  v8::Isolate* const isolate = v8::Isolate::GetCurrent();
  // Method described by:
  // https://wicg.github.io/webcrypto-modern-algos/#SubtleCrypto-method-decapsulateBits

  // 3.2.4.2: Let ciphertext be the result of getting a copy of the bytes held
  //          by the ciphertext parameter passed to the decapsulateBits()
  //          method.
  std::vector<uint8_t> ciphertext = base::ToVector(raw_ciphertext);

  // 3.2.4.3: Let normalizedDecapsulationAlgorithm be the result of normalizing
  //          an algorithm, with alg set to decapsulationAlgorithm and op set to
  //          "decapsulate".
  webcrypto::WebCryptoAlgorithm normalized_decapsulation_algorithm;
  if (!NormalizeAlgorithm(isolate, raw_decapsulation_algorithm,
                          webcrypto::kWebCryptoOperationDecapsulate,
                          normalized_decapsulation_algorithm,
                          exception_state)) {
    return v8::Local<v8::Promise>();
  }

  auto* const resolver =
      bindings::MakeGarbageCollected<bindings::ScriptPromiseResolver>(isolate);
  auto* const result = bindings::MakeGarbageCollected<CryptoResultImpl>(
      ExecutionContext::OfReceiver(), resolver);

  // 3.2.4.9:  If the name member of normalizedDecapsulationAlgorithm is not
  //           equal to the name attribute of the [[algorithm]] internal slot of
  //           decapsulationKey then throw an InvalidAccessError.
  //
  // 3.2.4.10: If the usages internal slot of decapsulationKey does not
  //           contain an entry that is "decapsulateBits", then throw an
  //           InvalidAccessError.
  if (!decapsulation_key->CanBeUsedForAlgorithm(
          normalized_decapsulation_algorithm,
          webcrypto::kWebCryptoKeyUsageDecapsulateBits, result)) {
    return resolver->Promise(isolate);
  }

  webcrypto::WebCryptoImpl::DecapsulateBits(normalized_decapsulation_algorithm,
                                            decapsulation_key->Key(),
                                            ciphertext, result->Result());
  return resolver->Promise(isolate);
}

v8::Local<v8::Promise> SubtleCrypto::GetPublicKey(
    CryptoKey* key,
    const std::vector<std::u16string>& raw_key_usages,
    bindings::ExceptionState& exception_state) {
  v8::Isolate* const isolate = v8::Isolate::GetCurrent();
  // Method described by:
  // https://wicg.github.io/webcrypto-modern-algos/#SubtleCrypto-method-getPublicKey

  if (!webcrypto::WebCryptoAlgorithm::IsAsymmetric(
          key->Key().Algorithm().Id())) {
    exception_state.ThrowDOMException(
        "NotSupportedError",
        "getPublicKey can only be called with keys from an asymmetric "
        "algorithm");
    return v8::Local<v8::Promise>();
  }

  if (key->Key().GetType() != webcrypto::kWebCryptoKeyTypePrivate) {
    exception_state.ThrowDOMException(
        "InvalidAccessError",
        "getPublicKey can only be called with a private key");
    return v8::Local<v8::Promise>();
  }

  webcrypto::WebCryptoKeyUsageMask key_usages;
  if (!CryptoKey::ParseUsageMask(raw_key_usages, key_usages, exception_state)) {
    return v8::Local<v8::Promise>();
  }

  auto* const resolver =
      bindings::MakeGarbageCollected<bindings::ScriptPromiseResolver>(isolate);
  auto* const result = bindings::MakeGarbageCollected<CryptoResultImpl>(
      ExecutionContext::OfReceiver(), resolver);

  webcrypto::WebCryptoImpl::GetPublicKey(key->Key(), key_usages,
                                         result->Result());
  return resolver->Promise(isolate);
}

// Defined by
// https://wicg.github.io/webcrypto-modern-algos/#SubtleCrypto-method-supports,
// 3.2.6 and for the supports(operation, algorithm, length) section.
//
// static
bool SubtleCrypto::Supports(const std::u16string& operation,
                            const bindings::ObjectOrDOMString& algorithm,
                            std::optional<uint32_t> length) {
  const std::optional<webcrypto::WebCryptoOperation> op =
      StringToWebCryptoOperation(operation);
  return op &&
         SupportsInternal(v8::Isolate::GetCurrent(), *op, algorithm, length);
}

// Defined by
// https://wicg.github.io/webcrypto-modern-algos/#SubtleCrypto-method-supports,
// 3.2.6 and for the supports(operation, algorithm, additionalAlgorithm)
// section.
//
// static
bool SubtleCrypto::Supports(
    const std::u16string& operation,
    const bindings::ObjectOrDOMString& algorithm,
    const bindings::ObjectOrDOMString& additional_algorithm) {
  const std::optional<webcrypto::WebCryptoOperation> op =
      StringToWebCryptoOperation(operation);
  if (!op) {
    return false;
  }

  v8::Isolate* const isolate = v8::Isolate::GetCurrent();
  std::optional<uint32_t> length_bits;

  // 3.2.6.2  If operation is "deriveKey", "unwrapKey", "encapsulateKey" or
  //          "decapsulateKey": If the result of checking support for an
  //          algorithm with op set to "importKey" and alg set to
  //          additionalAlgorithm is false, return false.
  //
  // If operation is "wrapKey": If the result of checking support for
  //           an algorithm with op set to "exportKey" and alg set to
  //           additionalAlgorithm is false, return false.
  //
  // importKey is always supported, so that check is skipped.
  if (operation == u"wrapKey") {
    if (!SupportsInternal(isolate, webcrypto::kWebCryptoOperationExportKey,
                          additional_algorithm, length_bits)) {
      return false;
    }
  }

  if (operation == u"deriveKey") {
    // 3.2.6.4.1 If the result of checking support for an algorithm with op set
    //           to "get key length" and alg set to additionalAlgorithm is
    //           false, return false.
    if (!SupportsInternal(isolate, webcrypto::kWebCryptoOperationGetKeyLength,
                          additional_algorithm, length_bits)) {
      return false;
    }

    // 3.2.6.4.2 Let normalizedAdditionalAlgorithm be the result of normalizing
    //           an algorithm, with alg set to additionalAlgorithm and op set to
    //           "get key length".
    webcrypto::WebCryptoAlgorithm normalized_additional_algorithm;
    if (!NormalizesAlgorithm(isolate, additional_algorithm,
                             webcrypto::kWebCryptoOperationGetKeyLength,
                             normalized_additional_algorithm)) {
      return false;
    }

    // 3.2.6.4.3 Let length be the result of performing the get key length
    //           algorithm specified by additionalAlgorithm using
    //           normalizedAdditionalAlgorithm.
    if (!webcrypto::WebCryptoImpl::GetKeyLength(normalized_additional_algorithm,
                                                &length_bits)) {
      return false;
    }

    // 3.2.6.4.4 Set operation to "deriveBits".
    //
    // op should already be deriveBits
    CHECK(op == webcrypto::kWebCryptoOperationDeriveBits);
  }

  return SupportsInternal(isolate, *op, algorithm, length_bits);
}

}  // namespace mitto
