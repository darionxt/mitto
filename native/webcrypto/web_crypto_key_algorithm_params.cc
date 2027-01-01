// Copyright (C) 2014 Google Inc. All rights reserved.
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

#include "mitto/webcrypto/web_crypto_key_algorithm_params.h"

namespace mitto::webcrypto {

WebCryptoKeyAlgorithmParamsType WebCryptoKeyAlgorithmParams::GetType() const {
  return kWebCryptoKeyAlgorithmParamsTypeNone;
}

WebCryptoAesKeyAlgorithmParams::WebCryptoAesKeyAlgorithmParams(
    uint16_t length_bits)
    : length_bits_(length_bits) {}

WebCryptoAesKeyAlgorithmParams::~WebCryptoAesKeyAlgorithmParams() = default;

WebCryptoKeyAlgorithmParamsType WebCryptoAesKeyAlgorithmParams::GetType()
    const {
  return kWebCryptoKeyAlgorithmParamsTypeAes;
}

void WebCryptoAesKeyAlgorithmParams::WriteToDictionary(
    WebCryptoKeyAlgorithmDictionary* dict) const {
  dict->SetUint("length", length_bits_);
}

WebCryptoHmacKeyAlgorithmParams::WebCryptoHmacKeyAlgorithmParams(
    const WebCryptoAlgorithm& hash,
    unsigned length_bits)
    : hash_(hash), length_bits_(length_bits) {}

WebCryptoHmacKeyAlgorithmParams::~WebCryptoHmacKeyAlgorithmParams() = default;

WebCryptoKeyAlgorithmParamsType WebCryptoHmacKeyAlgorithmParams::GetType()
    const {
  return kWebCryptoKeyAlgorithmParamsTypeHmac;
}

void WebCryptoHmacKeyAlgorithmParams::WriteToDictionary(
    WebCryptoKeyAlgorithmDictionary* dict) const {
  dict->SetAlgorithm("hash", hash_);
  dict->SetUint("length", length_bits_);
}

WebCryptoRsaHashedKeyAlgorithmParams::WebCryptoRsaHashedKeyAlgorithmParams(
    unsigned modulus_length_bits,
    base::span<const uint8_t> public_exponent,
    const WebCryptoAlgorithm& hash)
    : modulus_length_bits_(modulus_length_bits),
      public_exponent_(public_exponent.begin(), public_exponent.end()),
      hash_(hash) {}

WebCryptoRsaHashedKeyAlgorithmParams::~WebCryptoRsaHashedKeyAlgorithmParams() =
    default;

WebCryptoKeyAlgorithmParamsType WebCryptoRsaHashedKeyAlgorithmParams::GetType()
    const {
  return kWebCryptoKeyAlgorithmParamsTypeRsaHashed;
}

void WebCryptoRsaHashedKeyAlgorithmParams::WriteToDictionary(
    WebCryptoKeyAlgorithmDictionary* dict) const {
  dict->SetAlgorithm("hash", hash_);
  dict->SetUint("modulusLength", modulus_length_bits_);
  dict->SetUint8Array("publicExponent", public_exponent_);
}

WebCryptoEcKeyAlgorithmParams::WebCryptoEcKeyAlgorithmParams(
    WebCryptoNamedCurve named_curve)
    : named_curve_(named_curve) {}

WebCryptoEcKeyAlgorithmParams::~WebCryptoEcKeyAlgorithmParams() = default;

WebCryptoKeyAlgorithmParamsType WebCryptoEcKeyAlgorithmParams::GetType() const {
  return kWebCryptoKeyAlgorithmParamsTypeEc;
}

void WebCryptoEcKeyAlgorithmParams::WriteToDictionary(
    WebCryptoKeyAlgorithmDictionary* dict) const {
  switch (named_curve_) {
    case kWebCryptoNamedCurveP256:
      dict->SetString("namedCurve", "P-256");
      break;
    case kWebCryptoNamedCurveP384:
      dict->SetString("namedCurve", "P-384");
      break;
    case kWebCryptoNamedCurveP521:
      dict->SetString("namedCurve", "P-521");
      break;
  }
}

}  // namespace mitto::webcrypto
