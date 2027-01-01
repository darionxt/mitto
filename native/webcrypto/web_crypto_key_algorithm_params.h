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
//
// The parameters of a key's algorithm, each of which writes the members that a
// page reads of it.
//
// Upstream: third_party/blink/public/platform/web_crypto_key_algorithm_params.h

#ifndef MITTO_WEBCRYPTO_WEB_CRYPTO_KEY_ALGORITHM_PARAMS_H_
#define MITTO_WEBCRYPTO_WEB_CRYPTO_KEY_ALGORITHM_PARAMS_H_

#include <stdint.h>

#include <vector>

#include "base/containers/span.h"
#include "mitto/webcrypto/web_crypto_algorithm.h"

namespace mitto::webcrypto {

// Interface used for serializing WebCryptoKeyAlgorithmParams to a javascript
// dictionary.
class WebCryptoKeyAlgorithmDictionary {
 public:
  virtual ~WebCryptoKeyAlgorithmDictionary() = default;

  virtual void SetString(const char*, const char*) = 0;
  virtual void SetUint(const char*, unsigned) = 0;
  virtual void SetAlgorithm(const char*, const WebCryptoAlgorithm&) = 0;
  virtual void SetUint8Array(const char*, const std::vector<uint8_t>&) = 0;
};

enum WebCryptoKeyAlgorithmParamsType {
  kWebCryptoKeyAlgorithmParamsTypeNone,
  kWebCryptoKeyAlgorithmParamsTypeHmac,
  kWebCryptoKeyAlgorithmParamsTypeAes,
  kWebCryptoKeyAlgorithmParamsTypeRsaHashed,
  kWebCryptoKeyAlgorithmParamsTypeEc,
};

class WebCryptoKeyAlgorithmParams {
 public:
  virtual ~WebCryptoKeyAlgorithmParams() = default;
  virtual WebCryptoKeyAlgorithmParamsType GetType() const;

  virtual void WriteToDictionary(WebCryptoKeyAlgorithmDictionary*) const = 0;
};

class WebCryptoAesKeyAlgorithmParams : public WebCryptoKeyAlgorithmParams {
 public:
  explicit WebCryptoAesKeyAlgorithmParams(uint16_t length_bits);
  ~WebCryptoAesKeyAlgorithmParams() override;

  uint16_t LengthBits() const { return length_bits_; }

  WebCryptoKeyAlgorithmParamsType GetType() const override;

  void WriteToDictionary(WebCryptoKeyAlgorithmDictionary* dict) const override;

 private:
  uint16_t length_bits_;
};

class WebCryptoHmacKeyAlgorithmParams : public WebCryptoKeyAlgorithmParams {
 public:
  WebCryptoHmacKeyAlgorithmParams(const WebCryptoAlgorithm& hash,
                                  unsigned length_bits);
  ~WebCryptoHmacKeyAlgorithmParams() override;

  const WebCryptoAlgorithm& GetHash() const { return hash_; }

  unsigned LengthBits() const { return length_bits_; }

  WebCryptoKeyAlgorithmParamsType GetType() const override;

  void WriteToDictionary(WebCryptoKeyAlgorithmDictionary* dict) const override;

 private:
  WebCryptoAlgorithm hash_;
  unsigned length_bits_;
};

class WebCryptoRsaHashedKeyAlgorithmParams
    : public WebCryptoKeyAlgorithmParams {
 public:
  WebCryptoRsaHashedKeyAlgorithmParams(
      unsigned modulus_length_bits,
      base::span<const uint8_t> public_exponent,
      const WebCryptoAlgorithm& hash);
  ~WebCryptoRsaHashedKeyAlgorithmParams() override;

  unsigned ModulusLengthBits() const { return modulus_length_bits_; }

  const std::vector<uint8_t>& PublicExponent() const {
    return public_exponent_;
  }

  const WebCryptoAlgorithm& GetHash() const { return hash_; }

  WebCryptoKeyAlgorithmParamsType GetType() const override;

  void WriteToDictionary(WebCryptoKeyAlgorithmDictionary* dict) const override;

 private:
  unsigned modulus_length_bits_;
  std::vector<uint8_t> public_exponent_;
  WebCryptoAlgorithm hash_;
};

class WebCryptoEcKeyAlgorithmParams : public WebCryptoKeyAlgorithmParams {
 public:
  explicit WebCryptoEcKeyAlgorithmParams(WebCryptoNamedCurve named_curve);
  ~WebCryptoEcKeyAlgorithmParams() override;

  WebCryptoNamedCurve NamedCurve() const { return named_curve_; }

  WebCryptoKeyAlgorithmParamsType GetType() const override;

  void WriteToDictionary(WebCryptoKeyAlgorithmDictionary* dict) const override;

 private:
  const WebCryptoNamedCurve named_curve_;
};

}  // namespace mitto::webcrypto

#endif  // MITTO_WEBCRYPTO_WEB_CRYPTO_KEY_ALGORITHM_PARAMS_H_
