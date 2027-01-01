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
// The parameters of a normalized algorithm, one class for each dictionary of
// the Web Cryptography API that a page gives them in. Each is named as in the
// specification, except that
//
//   - Structure names are prefixed by "WebCrypto"
//   - Optional fields are prefixed by "optional"
//   - Data length properties are suffixed by either "Bits" or "Bytes"
//
// Upstream: third_party/blink/public/platform/web_crypto_algorithm_params.h

#ifndef MITTO_WEBCRYPTO_WEB_CRYPTO_ALGORITHM_PARAMS_H_
#define MITTO_WEBCRYPTO_WEB_CRYPTO_ALGORITHM_PARAMS_H_

#include <stdint.h>

#include <optional>
#include <vector>

#include "mitto/webcrypto/web_crypto_algorithm.h"
#include "mitto/webcrypto/web_crypto_key.h"

namespace mitto::webcrypto {

class WebCryptoAlgorithmParams {
 public:
  WebCryptoAlgorithmParams() = default;
  virtual ~WebCryptoAlgorithmParams() = default;
  virtual WebCryptoAlgorithmParamsType GetType() const = 0;
};

class WebCryptoAesCbcParams : public WebCryptoAlgorithmParams {
 public:
  explicit WebCryptoAesCbcParams(std::vector<uint8_t> iv);
  ~WebCryptoAesCbcParams() override;

  WebCryptoAlgorithmParamsType GetType() const override;

  const std::vector<uint8_t>& Iv() const { return iv_; }

 private:
  const std::vector<uint8_t> iv_;
};

class WebCryptoAlgorithmParamsWithHash : public WebCryptoAlgorithmParams {
 public:
  explicit WebCryptoAlgorithmParamsWithHash(const WebCryptoAlgorithm& hash);
  ~WebCryptoAlgorithmParamsWithHash() override;

  const WebCryptoAlgorithm& GetHash() const { return hash_; }

 private:
  const WebCryptoAlgorithm hash_;
};

class WebCryptoAesCtrParams : public WebCryptoAlgorithmParams {
 public:
  WebCryptoAesCtrParams(uint8_t length_bits, std::vector<uint8_t> counter);
  ~WebCryptoAesCtrParams() override;

  WebCryptoAlgorithmParamsType GetType() const override;

  const std::vector<uint8_t>& Counter() const { return counter_; }
  uint8_t LengthBits() const { return length_bits_; }

 private:
  const std::vector<uint8_t> counter_;
  const uint8_t length_bits_;
};

class WebCryptoAesKeyGenParams : public WebCryptoAlgorithmParams {
 public:
  explicit WebCryptoAesKeyGenParams(uint16_t length_bits);
  ~WebCryptoAesKeyGenParams() override;

  WebCryptoAlgorithmParamsType GetType() const override;

  uint16_t LengthBits() const { return length_bits_; }

 private:
  const uint16_t length_bits_;
};

class WebCryptoHmacImportParams : public WebCryptoAlgorithmParamsWithHash {
 public:
  WebCryptoHmacImportParams(const WebCryptoAlgorithm& hash,
                            bool has_length_bits,
                            unsigned length_bits);
  ~WebCryptoHmacImportParams() override;

  WebCryptoAlgorithmParamsType GetType() const override;

  bool HasLengthBits() const { return has_length_bits_; }

  unsigned OptionalLengthBits() const { return optional_length_bits_; }

 private:
  const bool has_length_bits_;
  const unsigned optional_length_bits_;
};

class WebCryptoHmacKeyGenParams : public WebCryptoAlgorithmParamsWithHash {
 public:
  WebCryptoHmacKeyGenParams(const WebCryptoAlgorithm& hash,
                            bool has_length_bits,
                            unsigned length_bits);
  ~WebCryptoHmacKeyGenParams() override;

  WebCryptoAlgorithmParamsType GetType() const override;

  bool HasLengthBits() const { return has_length_bits_; }

  unsigned OptionalLengthBits() const { return optional_length_bits_; }

 private:
  const bool has_length_bits_;
  const unsigned optional_length_bits_;
};

class WebCryptoAeadParams : public WebCryptoAlgorithmParams {
 public:
  WebCryptoAeadParams(std::vector<uint8_t> iv,
                      bool has_additional_data,
                      std::vector<uint8_t> additional_data,
                      bool has_tag_length_bits,
                      uint8_t tag_length_bits);
  ~WebCryptoAeadParams() override;

  WebCryptoAlgorithmParamsType GetType() const override;

  const std::vector<uint8_t>& Iv() const { return iv_; }

  bool HasAdditionalData() const { return has_additional_data_; }
  const std::vector<uint8_t>& OptionalAdditionalData() const {
    return optional_additional_data_;
  }

  bool HasTagLengthBits() const { return has_tag_length_bits_; }
  unsigned OptionalTagLengthBits() const { return optional_tag_length_bits_; }

 private:
  const std::vector<uint8_t> iv_;
  const bool has_additional_data_;
  const std::vector<uint8_t> optional_additional_data_;
  const bool has_tag_length_bits_;
  const uint8_t optional_tag_length_bits_;
};

class WebCryptoRsaHashedImportParams : public WebCryptoAlgorithmParamsWithHash {
 public:
  explicit WebCryptoRsaHashedImportParams(const WebCryptoAlgorithm& hash);
  ~WebCryptoRsaHashedImportParams() override;

  WebCryptoAlgorithmParamsType GetType() const override;
};

class WebCryptoRsaHashedKeyGenParams : public WebCryptoAlgorithmParams {
 public:
  WebCryptoRsaHashedKeyGenParams(const WebCryptoAlgorithm& hash,
                                 unsigned modulus_length_bits,
                                 std::vector<uint8_t> public_exponent);
  ~WebCryptoRsaHashedKeyGenParams() override;

  WebCryptoAlgorithmParamsType GetType() const override;

  unsigned ModulusLengthBits() const { return modulus_length_bits_; }
  const std::vector<uint8_t>& PublicExponent() const {
    return public_exponent_;
  }
  const WebCryptoAlgorithm& GetHash() const { return hash_; }

  // Converts the public exponent (big-endian WebCrypto BigInteger),
  // with or without leading zeros, to uint32_t. Returns true on success and
  // false on overflow.
  std::optional<uint32_t> PublicExponentAsU32() const {
    uint32_t result = 0;
    for (uint8_t byte : public_exponent_) {
      if (result > UINT32_MAX >> 8) {
        return std::nullopt;  // Overflow.
      }
      result <<= 8;
      result |= byte;
    }
    return result;
  }

 private:
  const unsigned modulus_length_bits_;
  const std::vector<uint8_t> public_exponent_;
  const WebCryptoAlgorithm hash_;
};

class WebCryptoRsaOaepParams : public WebCryptoAlgorithmParams {
 public:
  WebCryptoRsaOaepParams(bool has_label, std::vector<uint8_t> label);
  ~WebCryptoRsaOaepParams() override;

  WebCryptoAlgorithmParamsType GetType() const override;

  bool HasLabel() const { return has_label_; }
  const std::vector<uint8_t>& OptionalLabel() const { return optional_label_; }

 private:
  const bool has_label_;
  const std::vector<uint8_t> optional_label_;
};

class WebCryptoRsaPssParams : public WebCryptoAlgorithmParams {
 public:
  explicit WebCryptoRsaPssParams(unsigned salt_length_bytes);
  ~WebCryptoRsaPssParams() override;

  WebCryptoAlgorithmParamsType GetType() const override;

  unsigned SaltLengthBytes() const { return salt_length_bytes_; }

 private:
  const unsigned salt_length_bytes_;
};

class WebCryptoEcdsaParams : public WebCryptoAlgorithmParamsWithHash {
 public:
  explicit WebCryptoEcdsaParams(const WebCryptoAlgorithm& hash);
  ~WebCryptoEcdsaParams() override;

  WebCryptoAlgorithmParamsType GetType() const override;
};

class WebCryptoEcKeyGenParams : public WebCryptoAlgorithmParams {
 public:
  explicit WebCryptoEcKeyGenParams(WebCryptoNamedCurve named_curve);
  ~WebCryptoEcKeyGenParams() override;

  WebCryptoAlgorithmParamsType GetType() const override;

  WebCryptoNamedCurve NamedCurve() const { return named_curve_; }

 private:
  const WebCryptoNamedCurve named_curve_;
};

class WebCryptoEcKeyImportParams : public WebCryptoAlgorithmParams {
 public:
  explicit WebCryptoEcKeyImportParams(WebCryptoNamedCurve named_curve);
  ~WebCryptoEcKeyImportParams() override;

  WebCryptoAlgorithmParamsType GetType() const override;

  WebCryptoNamedCurve NamedCurve() const { return named_curve_; }

 private:
  const WebCryptoNamedCurve named_curve_;
};

class WebCryptoEcdhKeyDeriveParams : public WebCryptoAlgorithmParams {
 public:
  explicit WebCryptoEcdhKeyDeriveParams(const WebCryptoKey& public_key);
  ~WebCryptoEcdhKeyDeriveParams() override;

  WebCryptoAlgorithmParamsType GetType() const override;

  const WebCryptoKey& PublicKey() const { return public_key_; }

 private:
  const WebCryptoKey public_key_;
};

class WebCryptoAesDerivedKeyParams : public WebCryptoAlgorithmParams {
 public:
  explicit WebCryptoAesDerivedKeyParams(uint16_t length_bits);
  ~WebCryptoAesDerivedKeyParams() override;

  WebCryptoAlgorithmParamsType GetType() const override;

  uint16_t LengthBits() const { return length_bits_; }

 private:
  const uint16_t length_bits_;
};

class WebCryptoHkdfParams : public WebCryptoAlgorithmParamsWithHash {
 public:
  WebCryptoHkdfParams(const WebCryptoAlgorithm& hash,
                      std::vector<uint8_t> salt,
                      std::vector<uint8_t> info);
  ~WebCryptoHkdfParams() override;

  const std::vector<uint8_t>& Salt() const { return salt_; }

  const std::vector<uint8_t>& Info() const { return info_; }

  WebCryptoAlgorithmParamsType GetType() const override;

 private:
  const std::vector<uint8_t> salt_;
  const std::vector<uint8_t> info_;
};

class WebCryptoPbkdf2Params : public WebCryptoAlgorithmParamsWithHash {
 public:
  WebCryptoPbkdf2Params(const WebCryptoAlgorithm& hash,
                        std::vector<uint8_t> salt,
                        unsigned iterations);
  ~WebCryptoPbkdf2Params() override;

  WebCryptoAlgorithmParamsType GetType() const override;

  const std::vector<uint8_t>& Salt() const { return salt_; }
  unsigned Iterations() const { return iterations_; }

 private:
  const std::vector<uint8_t> salt_;
  const unsigned iterations_;
};

class WebCryptoContextParams : public WebCryptoAlgorithmParams {
 public:
  explicit WebCryptoContextParams(std::optional<std::vector<uint8_t>> context);
  ~WebCryptoContextParams() override;

  WebCryptoAlgorithmParamsType GetType() const override;

  const std::optional<std::vector<uint8_t>>& Context() const {
    return context_;
  }

 private:
  const std::optional<std::vector<uint8_t>> context_;
};

}  // namespace mitto::webcrypto

#endif  // MITTO_WEBCRYPTO_WEB_CRYPTO_ALGORITHM_PARAMS_H_
