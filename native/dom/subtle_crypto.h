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
//
// Web Cryptography's SubtleCrypto, the `subtle` of a window's or a worker's
// `crypto`. Each operation normalises its algorithm, which may run a page's
// getters, before it copies the data that it works on. native/webcrypto has
// the algorithms.
//
// Upstream: third_party/blink/renderer/modules/crypto/subtle_crypto.h
// Upstream: third_party/blink/renderer/modules/crypto/subtle_crypto.cc

#ifndef MITTO_DOM_SUBTLE_CRYPTO_H_
#define MITTO_DOM_SUBTLE_CRYPTO_H_

#include <stdint.h>

#include <optional>
#include <string>
#include <vector>

#include "base/containers/span.h"
#include "mitto/bindings/dictionaries.h"
#include "mitto/bindings/exception_state.h"
#include "mitto/bindings/script_wrappable.h"
#include "v8/include/v8-local-handle.h"
#include "v8/include/v8-promise.h"

namespace mitto {

class CryptoKey;

class SubtleCrypto final : public bindings::ScriptWrappable {
 public:
  SubtleCrypto();
  ~SubtleCrypto() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;

  // The members of the interface.
  v8::Local<v8::Promise> Encrypt(
      const bindings::ObjectOrDOMString& raw_algorithm,
      CryptoKey* key,
      const bindings::ArrayBufferOrArrayBufferView& raw_data,
      bindings::ExceptionState& exception_state);
  v8::Local<v8::Promise> Decrypt(
      const bindings::ObjectOrDOMString& raw_algorithm,
      CryptoKey* key,
      const bindings::ArrayBufferOrArrayBufferView& raw_data,
      bindings::ExceptionState& exception_state);
  v8::Local<v8::Promise> Sign(
      const bindings::ObjectOrDOMString& raw_algorithm,
      CryptoKey* key,
      const bindings::ArrayBufferOrArrayBufferView& raw_data,
      bindings::ExceptionState& exception_state);
  v8::Local<v8::Promise> VerifySignature(
      const bindings::ObjectOrDOMString& raw_algorithm,
      CryptoKey* key,
      const bindings::ArrayBufferOrArrayBufferView& raw_signature,
      const bindings::ArrayBufferOrArrayBufferView& raw_data,
      bindings::ExceptionState& exception_state);
  v8::Local<v8::Promise> Digest(
      const bindings::ObjectOrDOMString& raw_algorithm,
      const bindings::ArrayBufferOrArrayBufferView& raw_data,
      bindings::ExceptionState& exception_state);
  v8::Local<v8::Promise> GenerateKey(
      const bindings::ObjectOrDOMString& raw_algorithm,
      bool extractable,
      const std::vector<std::u16string>& raw_key_usages,
      bindings::ExceptionState& exception_state);
  v8::Local<v8::Promise> ImportKey(
      const std::u16string& raw_format,
      const bindings::ArrayBufferOrArrayBufferViewOrJsonWebKey& raw_key_data,
      const bindings::ObjectOrDOMString& raw_algorithm,
      bool extractable,
      const std::vector<std::u16string>& raw_key_usages,
      bindings::ExceptionState& exception_state);
  v8::Local<v8::Promise> ExportKey(const std::u16string& raw_format,
                                   CryptoKey* key,
                                   bindings::ExceptionState& exception_state);
  v8::Local<v8::Promise> WrapKey(
      const std::u16string& raw_format,
      CryptoKey* key,
      CryptoKey* wrapping_key,
      const bindings::ObjectOrDOMString& raw_wrap_algorithm,
      bindings::ExceptionState& exception_state);
  v8::Local<v8::Promise> UnwrapKey(
      const std::u16string& raw_format,
      const bindings::ArrayBufferOrArrayBufferView& raw_wrapped_key,
      CryptoKey* unwrapping_key,
      const bindings::ObjectOrDOMString& raw_unwrap_algorithm,
      const bindings::ObjectOrDOMString& raw_unwrapped_key_algorithm,
      bool extractable,
      const std::vector<std::u16string>& raw_key_usages,
      bindings::ExceptionState& exception_state);
  v8::Local<v8::Promise> DeriveBits(
      const bindings::ObjectOrDOMString& raw_algorithm,
      CryptoKey* base_key,
      std::optional<uint32_t> length_bits,
      bindings::ExceptionState& exception_state);
  v8::Local<v8::Promise> DeriveKey(
      const bindings::ObjectOrDOMString& raw_algorithm,
      CryptoKey* base_key,
      const bindings::ObjectOrDOMString& raw_derived_key_type,
      bool extractable,
      const std::vector<std::u16string>& raw_key_usages,
      bindings::ExceptionState& exception_state);
  v8::Local<v8::Promise> EncapsulateKey(
      const bindings::ObjectOrDOMString& raw_encapsulation_algorithm,
      CryptoKey* encapsulation_key,
      const bindings::ObjectOrDOMString& raw_shared_key_algorithm,
      bool extractable,
      const std::vector<std::u16string>& raw_key_usages,
      bindings::ExceptionState& exception_state);
  v8::Local<v8::Promise> EncapsulateBits(
      const bindings::ObjectOrDOMString& raw_encapsulation_algorithm,
      CryptoKey* encapsulation_key,
      bindings::ExceptionState& exception_state);
  v8::Local<v8::Promise> DecapsulateKey(
      const bindings::ObjectOrDOMString& raw_decapsulation_algorithm,
      CryptoKey* decapsulation_key,
      base::span<const uint8_t> raw_ciphertext,
      const bindings::ObjectOrDOMString& raw_shared_key_algorithm,
      bool extractable,
      const std::vector<std::u16string>& raw_key_usages,
      bindings::ExceptionState& exception_state);
  v8::Local<v8::Promise> DecapsulateBits(
      const bindings::ObjectOrDOMString& raw_decapsulation_algorithm,
      CryptoKey* decapsulation_key,
      base::span<const uint8_t> raw_ciphertext,
      bindings::ExceptionState& exception_state);
  v8::Local<v8::Promise> GetPublicKey(
      CryptoKey* key,
      const std::vector<std::u16string>& raw_key_usages,
      bindings::ExceptionState& exception_state);
  static bool Supports(const std::u16string& operation,
                       const bindings::ObjectOrDOMString& algorithm,
                       std::optional<uint32_t> length);
  static bool Supports(const std::u16string& operation,
                       const bindings::ObjectOrDOMString& algorithm,
                       const bindings::ObjectOrDOMString& additional_algorithm);
};

}  // namespace mitto

#endif  // MITTO_DOM_SUBTLE_CRYPTO_H_
