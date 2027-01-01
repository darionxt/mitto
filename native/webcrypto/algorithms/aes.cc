// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: components/webcrypto/algorithms/aes.cc

#include "mitto/webcrypto/algorithms/aes.h"

#include <stddef.h>

#include "base/strings/strcat.h"
#include "mitto/webcrypto/algorithms/secret_key_util.h"
#include "mitto/webcrypto/algorithms/util.h"
#include "mitto/webcrypto/jwk.h"
#include "mitto/webcrypto/key_handle.h"
#include "mitto/webcrypto/status.h"
#include "mitto/webcrypto/web_crypto_algorithm_params.h"
#include "mitto/webcrypto/web_crypto_key_algorithm.h"

namespace mitto::webcrypto {

namespace {

// Creates an AES algorithm name for the given key size (in bytes). For
// instance "A128CBC" is the result of suffix="CBC", keylen_bytes=16.
std::string MakeJwkAesAlgorithmName(std::string_view suffix,
                                    size_t keylen_bytes) {
  if (keylen_bytes == 16) {
    return base::StrCat({"A128", suffix});
  }
  if (keylen_bytes == 24) {
    return base::StrCat({"A192", suffix});
  }
  if (keylen_bytes == 32) {
    return base::StrCat({"A256", suffix});
  }
  return std::string();
}

// Synthesizes an import algorithm given a key algorithm, so that
// deserialization can re-use the ImportKey*() methods.
WebCryptoAlgorithm SynthesizeImportAlgorithmForClone(
    const WebCryptoKeyAlgorithm& algorithm) {
  return WebCryptoAlgorithm(algorithm.Id(), nullptr);
}

}  // namespace

AesAlgorithm::AesAlgorithm(WebCryptoKeyUsageMask all_key_usages,
                           std::string_view jwk_suffix)
    : all_key_usages_(all_key_usages), jwk_suffix_(jwk_suffix) {}

AesAlgorithm::AesAlgorithm(std::string_view jwk_suffix)
    : all_key_usages_(kWebCryptoKeyUsageEncrypt | kWebCryptoKeyUsageDecrypt |
                      kWebCryptoKeyUsageWrapKey | kWebCryptoKeyUsageUnwrapKey),
      jwk_suffix_(jwk_suffix) {}

Status AesAlgorithm::GenerateKey(const WebCryptoAlgorithm& algorithm,
                                 bool extractable,
                                 WebCryptoKeyUsageMask usages,
                                 GenerateKeyResult* result) const {
  Status status = CheckKeyCreationUsages(all_key_usages_, usages);
  if (status.IsError()) {
    return status;
  }

  uint16_t keylen_bits = algorithm.AesKeyGenParams()->LengthBits();

  // 192-bit AES is intentionally unsupported (http://crbug.com/533699).
  if (keylen_bits == 192) {
    return Status::ErrorAes192BitUnsupported();
  }

  if (keylen_bits != 128 && keylen_bits != 256) {
    return Status::ErrorGenerateAesKeyLength();
  }

  return GenerateWebCryptoSecretKey(
      WebCryptoKeyAlgorithm::CreateAes(algorithm.Id(), keylen_bits),
      extractable, usages, keylen_bits, result);
}

Status AesAlgorithm::ImportKey(WebCryptoKeyFormat format,
                               base::span<const uint8_t> key_data,
                               const WebCryptoAlgorithm& algorithm,
                               bool extractable,
                               WebCryptoKeyUsageMask usages,
                               WebCryptoKey* key) const {
  switch (format) {
    case kWebCryptoKeyFormatRaw:
    case kWebCryptoKeyFormatRawSecret:
      return ImportKeyRaw(key_data, algorithm, extractable, usages, key);
    case kWebCryptoKeyFormatJwk:
      return ImportKeyJwk(key_data, algorithm, extractable, usages, key);
    default:
      return Status::ErrorUnsupportedImportKeyFormat();
  }
}

Status AesAlgorithm::ExportKey(WebCryptoKeyFormat format,
                               const WebCryptoKey& key,
                               std::vector<uint8_t>* buffer) const {
  switch (format) {
    case kWebCryptoKeyFormatRaw:
    case kWebCryptoKeyFormatRawSecret:
      return ExportKeyRaw(key, buffer);
    case kWebCryptoKeyFormatJwk:
      return ExportKeyJwk(key, buffer);
    default:
      return Status::ErrorUnsupportedExportKeyFormat();
  }
}

Status AesAlgorithm::ImportKeyRaw(base::span<const uint8_t> key_data,
                                  const WebCryptoAlgorithm& algorithm,
                                  bool extractable,
                                  WebCryptoKeyUsageMask usages,
                                  WebCryptoKey* key) const {
  Status status = CheckKeyCreationUsages(all_key_usages_, usages);
  if (status.IsError()) {
    return status;
  }

  const size_t keylen_bytes = key_data.size();

  // 192-bit AES is intentionally unsupported (http://crbug.com/533699).
  if (keylen_bytes == 24) {
    return Status::ErrorAes192BitUnsupported();
  }

  if (keylen_bytes != 16 && keylen_bytes != 32) {
    return Status::ErrorImportAesKeyLength();
  }

  // No possibility of overflow.
  unsigned int keylen_bits = keylen_bytes * 8;

  return CreateWebCryptoSecretKey(
      key_data, WebCryptoKeyAlgorithm::CreateAes(algorithm.Id(), keylen_bits),
      extractable, usages, key);
}

Status AesAlgorithm::ImportKeyJwk(base::span<const uint8_t> key_data,
                                  const WebCryptoAlgorithm& algorithm,
                                  bool extractable,
                                  WebCryptoKeyUsageMask usages,
                                  WebCryptoKey* key) const {
  Status status = CheckKeyCreationUsages(all_key_usages_, usages);
  if (status.IsError()) {
    return status;
  }

  std::vector<uint8_t> raw_data;
  JwkReader jwk;
  status = ReadSecretKeyNoExpectedAlgJwk(key_data, extractable, usages,
                                         &raw_data, &jwk);
  if (status.IsError()) {
    return status;
  }

  bool has_jwk_alg;
  std::string jwk_alg;
  status = jwk.GetAlg(&jwk_alg, &has_jwk_alg);
  if (status.IsError()) {
    return status;
  }

  if (has_jwk_alg) {
    std::string expected_algorithm_name =
        MakeJwkAesAlgorithmName(jwk_suffix_, raw_data.size());

    if (jwk_alg != expected_algorithm_name) {
      // Give a different error message if the key length was wrong.
      if (jwk_alg == MakeJwkAesAlgorithmName(jwk_suffix_, 16) ||
          jwk_alg == MakeJwkAesAlgorithmName(jwk_suffix_, 24) ||
          jwk_alg == MakeJwkAesAlgorithmName(jwk_suffix_, 32)) {
        return Status::ErrorJwkIncorrectKeyLength();
      }
      return Status::ErrorJwkAlgorithmInconsistent();
    }
  }

  return ImportKeyRaw(raw_data, algorithm, extractable, usages, key);
}

Status AesAlgorithm::ExportKeyRaw(const WebCryptoKey& key,
                                  std::vector<uint8_t>* buffer) const {
  *buffer = GetSymmetricKeyData(key);
  return Status::Success();
}

Status AesAlgorithm::ExportKeyJwk(const WebCryptoKey& key,
                                  std::vector<uint8_t>* buffer) const {
  const std::vector<uint8_t>& raw_data = GetSymmetricKeyData(key);

  WriteSecretKeyJwk(raw_data,
                    MakeJwkAesAlgorithmName(jwk_suffix_, raw_data.size()),
                    key.Extractable(), key.Usages(), buffer);

  return Status::Success();
}

bool AesAlgorithm::Supports(WebCryptoOperation op,
                            const WebCryptoAlgorithm& algorithm,
                            std::optional<unsigned int> length_bits) const {
  if (op == kWebCryptoOperationGenerateKey ||
      op == kWebCryptoOperationGetKeyLength) {
    uint16_t keylen_bits;
    if (op == kWebCryptoOperationGenerateKey) {
      keylen_bits = algorithm.AesKeyGenParams()->LengthBits();
    } else {
      keylen_bits = algorithm.AesDerivedKeyParams()->LengthBits();
    }
    return keylen_bits == 128 || keylen_bits == 256;
  }
  return true;
}

Status AesAlgorithm::DeserializeKeyForClone(
    const WebCryptoKeyAlgorithm& algorithm,
    WebCryptoKeyType type,
    bool extractable,
    WebCryptoKeyUsageMask usages,
    base::span<const uint8_t> key_data,
    WebCryptoKey* key) const {
  if (algorithm.ParamsType() != kWebCryptoKeyAlgorithmParamsTypeAes ||
      type != kWebCryptoKeyTypeSecret) {
    return Status::ErrorUnexpected();
  }

  return ImportKeyRaw(key_data, SynthesizeImportAlgorithmForClone(algorithm),
                      extractable, usages, key);
}

Status AesAlgorithm::GetKeyLength(
    const WebCryptoAlgorithm& key_length_algorithm,
    std::optional<unsigned int>* length_bits) const {
  *length_bits = key_length_algorithm.AesDerivedKeyParams()->LengthBits();

  if (length_bits->value() == 128 || length_bits->value() == 256) {
    return Status::Success();
  }

  // 192-bit AES is intentionally unsupported (http://crbug.com/533699).
  if (length_bits->value() == 192) {
    return Status::ErrorAes192BitUnsupported();
  }

  return Status::ErrorGetAesKeyLength();
}

}  // namespace mitto::webcrypto
