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

#include "mitto/webcrypto/web_crypto_algorithm_params.h"

#include <utility>

#include "base/check.h"

namespace mitto::webcrypto {

WebCryptoAesCbcParams::WebCryptoAesCbcParams(std::vector<uint8_t> iv)
    : iv_(std::move(iv)) {}

WebCryptoAesCbcParams::~WebCryptoAesCbcParams() = default;

WebCryptoAlgorithmParamsType WebCryptoAesCbcParams::GetType() const {
  return kWebCryptoAlgorithmParamsTypeAesCbcParams;
}

WebCryptoAlgorithmParamsWithHash::WebCryptoAlgorithmParamsWithHash(
    const WebCryptoAlgorithm& hash)
    : hash_(hash) {
  DCHECK(!hash.IsNull());
}

WebCryptoAlgorithmParamsWithHash::~WebCryptoAlgorithmParamsWithHash() = default;

WebCryptoAesCtrParams::WebCryptoAesCtrParams(uint8_t length_bits,
                                             std::vector<uint8_t> counter)
    : WebCryptoAlgorithmParams(),
      counter_(std::move(counter)),
      length_bits_(length_bits) {}

WebCryptoAesCtrParams::~WebCryptoAesCtrParams() = default;

WebCryptoAlgorithmParamsType WebCryptoAesCtrParams::GetType() const {
  return kWebCryptoAlgorithmParamsTypeAesCtrParams;
}

WebCryptoAesKeyGenParams::WebCryptoAesKeyGenParams(uint16_t length_bits)
    : length_bits_(length_bits) {}

WebCryptoAesKeyGenParams::~WebCryptoAesKeyGenParams() = default;

WebCryptoAlgorithmParamsType WebCryptoAesKeyGenParams::GetType() const {
  return kWebCryptoAlgorithmParamsTypeAesKeyGenParams;
}

WebCryptoHmacImportParams::WebCryptoHmacImportParams(
    const WebCryptoAlgorithm& hash,
    bool has_length_bits,
    unsigned length_bits)
    : WebCryptoAlgorithmParamsWithHash(hash),
      has_length_bits_(has_length_bits),
      optional_length_bits_(length_bits) {
  DCHECK(has_length_bits || !length_bits);
}

WebCryptoHmacImportParams::~WebCryptoHmacImportParams() = default;

WebCryptoAlgorithmParamsType WebCryptoHmacImportParams::GetType() const {
  return kWebCryptoAlgorithmParamsTypeHmacImportParams;
}

WebCryptoHmacKeyGenParams::WebCryptoHmacKeyGenParams(
    const WebCryptoAlgorithm& hash,
    bool has_length_bits,
    unsigned length_bits)
    : WebCryptoAlgorithmParamsWithHash(hash),
      has_length_bits_(has_length_bits),
      optional_length_bits_(length_bits) {
  DCHECK(has_length_bits || !length_bits);
}

WebCryptoHmacKeyGenParams::~WebCryptoHmacKeyGenParams() = default;

WebCryptoAlgorithmParamsType WebCryptoHmacKeyGenParams::GetType() const {
  return kWebCryptoAlgorithmParamsTypeHmacKeyGenParams;
}

WebCryptoAeadParams::WebCryptoAeadParams(std::vector<uint8_t> iv,
                                         bool has_additional_data,
                                         std::vector<uint8_t> additional_data,
                                         bool has_tag_length_bits,
                                         uint8_t tag_length_bits)
    : iv_(std::move(iv)),
      has_additional_data_(has_additional_data),
      optional_additional_data_(std::move(additional_data)),
      has_tag_length_bits_(has_tag_length_bits),
      optional_tag_length_bits_(tag_length_bits) {
  DCHECK(has_additional_data || optional_additional_data_.empty());
  DCHECK(has_tag_length_bits || !tag_length_bits);
}

WebCryptoAeadParams::~WebCryptoAeadParams() = default;

WebCryptoAlgorithmParamsType WebCryptoAeadParams::GetType() const {
  return kWebCryptoAlgorithmParamsTypeAeadParams;
}

WebCryptoRsaHashedImportParams::WebCryptoRsaHashedImportParams(
    const WebCryptoAlgorithm& hash)
    : WebCryptoAlgorithmParamsWithHash(hash) {}

WebCryptoRsaHashedImportParams::~WebCryptoRsaHashedImportParams() = default;

WebCryptoAlgorithmParamsType WebCryptoRsaHashedImportParams::GetType() const {
  return kWebCryptoAlgorithmParamsTypeRsaHashedImportParams;
}

WebCryptoRsaHashedKeyGenParams::WebCryptoRsaHashedKeyGenParams(
    const WebCryptoAlgorithm& hash,
    unsigned modulus_length_bits,
    std::vector<uint8_t> public_exponent)
    : modulus_length_bits_(modulus_length_bits),
      public_exponent_(std::move(public_exponent)),
      hash_(hash) {
  DCHECK(!hash.IsNull());
}

WebCryptoRsaHashedKeyGenParams::~WebCryptoRsaHashedKeyGenParams() = default;

WebCryptoAlgorithmParamsType WebCryptoRsaHashedKeyGenParams::GetType() const {
  return kWebCryptoAlgorithmParamsTypeRsaHashedKeyGenParams;
}

WebCryptoRsaOaepParams::WebCryptoRsaOaepParams(bool has_label,
                                               std::vector<uint8_t> label)
    : has_label_(has_label), optional_label_(std::move(label)) {
  DCHECK(has_label || optional_label_.empty());
}

WebCryptoRsaOaepParams::~WebCryptoRsaOaepParams() = default;

WebCryptoAlgorithmParamsType WebCryptoRsaOaepParams::GetType() const {
  return kWebCryptoAlgorithmParamsTypeRsaOaepParams;
}

WebCryptoRsaPssParams::WebCryptoRsaPssParams(unsigned salt_length_bytes)
    : salt_length_bytes_(salt_length_bytes) {}

WebCryptoRsaPssParams::~WebCryptoRsaPssParams() = default;

WebCryptoAlgorithmParamsType WebCryptoRsaPssParams::GetType() const {
  return kWebCryptoAlgorithmParamsTypeRsaPssParams;
}

WebCryptoEcdsaParams::WebCryptoEcdsaParams(const WebCryptoAlgorithm& hash)
    : WebCryptoAlgorithmParamsWithHash(hash) {}

WebCryptoEcdsaParams::~WebCryptoEcdsaParams() = default;

WebCryptoAlgorithmParamsType WebCryptoEcdsaParams::GetType() const {
  return kWebCryptoAlgorithmParamsTypeEcdsaParams;
}

WebCryptoEcKeyGenParams::WebCryptoEcKeyGenParams(
    WebCryptoNamedCurve named_curve)
    : named_curve_(named_curve) {}

WebCryptoEcKeyGenParams::~WebCryptoEcKeyGenParams() = default;

WebCryptoAlgorithmParamsType WebCryptoEcKeyGenParams::GetType() const {
  return kWebCryptoAlgorithmParamsTypeEcKeyGenParams;
}

WebCryptoEcKeyImportParams::WebCryptoEcKeyImportParams(
    WebCryptoNamedCurve named_curve)
    : named_curve_(named_curve) {}

WebCryptoEcKeyImportParams::~WebCryptoEcKeyImportParams() = default;

WebCryptoAlgorithmParamsType WebCryptoEcKeyImportParams::GetType() const {
  return kWebCryptoAlgorithmParamsTypeEcKeyImportParams;
}

WebCryptoEcdhKeyDeriveParams::WebCryptoEcdhKeyDeriveParams(
    const WebCryptoKey& public_key)
    : public_key_(public_key) {}

WebCryptoEcdhKeyDeriveParams::~WebCryptoEcdhKeyDeriveParams() = default;

WebCryptoAlgorithmParamsType WebCryptoEcdhKeyDeriveParams::GetType() const {
  return kWebCryptoAlgorithmParamsTypeEcdhKeyDeriveParams;
}

WebCryptoAesDerivedKeyParams::WebCryptoAesDerivedKeyParams(uint16_t length_bits)
    : length_bits_(length_bits) {}

WebCryptoAesDerivedKeyParams::~WebCryptoAesDerivedKeyParams() = default;

WebCryptoAlgorithmParamsType WebCryptoAesDerivedKeyParams::GetType() const {
  return kWebCryptoAlgorithmParamsTypeAesDerivedKeyParams;
}

WebCryptoHkdfParams::WebCryptoHkdfParams(const WebCryptoAlgorithm& hash,
                                         std::vector<uint8_t> salt,
                                         std::vector<uint8_t> info)
    : WebCryptoAlgorithmParamsWithHash(hash),
      salt_(std::move(salt)),
      info_(std::move(info)) {}

WebCryptoHkdfParams::~WebCryptoHkdfParams() = default;

WebCryptoAlgorithmParamsType WebCryptoHkdfParams::GetType() const {
  return kWebCryptoAlgorithmParamsTypeHkdfParams;
}

WebCryptoPbkdf2Params::WebCryptoPbkdf2Params(const WebCryptoAlgorithm& hash,
                                             std::vector<uint8_t> salt,
                                             unsigned iterations)
    : WebCryptoAlgorithmParamsWithHash(hash),
      salt_(std::move(salt)),
      iterations_(iterations) {}

WebCryptoPbkdf2Params::~WebCryptoPbkdf2Params() = default;

WebCryptoAlgorithmParamsType WebCryptoPbkdf2Params::GetType() const {
  return kWebCryptoAlgorithmParamsTypePbkdf2Params;
}

WebCryptoContextParams::WebCryptoContextParams(
    std::optional<std::vector<uint8_t>> context)
    : context_(std::move(context)) {}

WebCryptoContextParams::~WebCryptoContextParams() = default;

WebCryptoAlgorithmParamsType WebCryptoContextParams::GetType() const {
  return kWebCryptoAlgorithmParamsTypeContextParams;
}

}  // namespace mitto::webcrypto
