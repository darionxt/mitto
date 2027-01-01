// Copyright 2014 The Chromium Authors
// Copyright 2026 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: components/webcrypto/algorithms/chacha20_poly1305.cc

#include "mitto/webcrypto/algorithms/chacha20_poly1305.h"

#include <string_view>

#include "base/compiler_specific.h"
#include "base/logging.h"
#include "crypto/evp.h"
#include "crypto/openssl_util.h"
#include "mitto/webcrypto/algorithms/secret_key_util.h"
#include "mitto/webcrypto/algorithms/util.h"
#include "mitto/webcrypto/generate_key_result.h"
#include "mitto/webcrypto/jwk.h"
#include "mitto/webcrypto/key_handle.h"
#include "mitto/webcrypto/status.h"
#include "mitto/webcrypto/web_crypto_algorithm_params.h"
#include "mitto/webcrypto/web_crypto_key_algorithm.h"
#include "third_party/boringssl/src/include/openssl/evp.h"

namespace mitto::webcrypto {

namespace {
// Synthesizes an import algorithm given a key algorithm, so that
// deserialization can reuse the ImportKey*() methods.
WebCryptoAlgorithm SynthesizeImportAlgorithmForClone(
    const WebCryptoKeyAlgorithm& algorithm) {
  return WebCryptoAlgorithm(algorithm.Id(), nullptr);
}
}  // namespace

Status ChaCha20Poly1305Implementation::Encrypt(
    const WebCryptoAlgorithm& algorithm,
    const WebCryptoKey& key,
    base::span<const uint8_t> data,
    std::vector<uint8_t>* buffer) const {
  const WebCryptoAeadParams* params = algorithm.AeadParams();
  const std::vector<uint8_t>& raw_key = GetSymmetricKeyData(key);

  if (params->Iv().size() != 12) {
    return Status::ErrorIncorrectSizeChaCha20Poly1305Iv();
  }
  unsigned int tag_length_bits = 128;
  if (params->HasTagLengthBits()) {
    tag_length_bits = params->OptionalTagLengthBits();
    if (tag_length_bits != 128) {
      return Status::ErrorInvalidChaCha20Poly1305TagLength();
    }
  }

  return AeadEncryptDecrypt(ENCRYPT, raw_key, data, tag_length_bits / 8,
                            params->Iv(), params->OptionalAdditionalData(),
                            EVP_aead_chacha20_poly1305(), buffer);
}

Status ChaCha20Poly1305Implementation::Decrypt(
    const WebCryptoAlgorithm& algorithm,
    const WebCryptoKey& key,
    base::span<const uint8_t> data,
    std::vector<uint8_t>* buffer) const {
  const WebCryptoAeadParams* params = algorithm.AeadParams();
  const std::vector<uint8_t>& raw_key = GetSymmetricKeyData(key);

  if (params->Iv().size() != 12) {
    return Status::ErrorIncorrectSizeChaCha20Poly1305Iv();
  }
  unsigned int tag_length_bits = 128;
  if (params->HasTagLengthBits()) {
    tag_length_bits = params->OptionalTagLengthBits();
    if (tag_length_bits != 128) {
      return Status::ErrorInvalidChaCha20Poly1305TagLength();
    }
  }

  return AeadEncryptDecrypt(DECRYPT, raw_key, data, tag_length_bits / 8,
                            params->Iv(), params->OptionalAdditionalData(),
                            EVP_aead_chacha20_poly1305(), buffer);
}

Status ChaCha20Poly1305Implementation::GenerateKey(
    const WebCryptoAlgorithm& algorithm,
    bool extractable,
    WebCryptoKeyUsageMask usages,
    GenerateKeyResult* result) const {
  Status status = CheckKeyCreationUsages(all_key_usages_, usages);
  if (status.IsError()) {
    return status;
  }

  return GenerateWebCryptoSecretKey(
      WebCryptoKeyAlgorithm::CreateWithoutParams(algorithm.Id()), extractable,
      usages, /*keylen_bits=*/256, result);
}

Status ChaCha20Poly1305Implementation::ImportKey(
    WebCryptoKeyFormat format,
    base::span<const uint8_t> key_data,
    const WebCryptoAlgorithm& algorithm,
    bool extractable,
    WebCryptoKeyUsageMask usages,
    WebCryptoKey* key) const {
  switch (format) {
    case kWebCryptoKeyFormatRawSecret:
      return ImportKeyRaw(key_data, algorithm, extractable, usages, key);
    case kWebCryptoKeyFormatJwk:
      return ImportKeyJwk(key_data, algorithm, extractable, usages, key);
    default:
      return Status::ErrorUnsupportedImportKeyFormat();
  }
}

Status ChaCha20Poly1305Implementation::ImportKeyRaw(
    base::span<const uint8_t> key_data,
    const WebCryptoAlgorithm& algorithm,
    bool extractable,
    WebCryptoKeyUsageMask usages,
    WebCryptoKey* key) const {
  Status status = CheckKeyCreationUsages(all_key_usages_, usages);
  if (status.IsError()) {
    return status;
  }

  const size_t keylen_bytes = key_data.size();
  // Must be 256 bits
  if (keylen_bytes != 32) {
    return Status::ErrorImportChaCha20Poly1305KeyLength();
  }

  return CreateWebCryptoSecretKey(
      key_data, WebCryptoKeyAlgorithm::CreateWithoutParams(algorithm.Id()),
      extractable, usages, key);
}

Status ChaCha20Poly1305Implementation::ImportKeyJwk(
    base::span<const uint8_t> key_data,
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
    if (jwk_alg != "C20P") {
      return Status::ErrorJwkAlgorithmInconsistent();
    }
  }

  return ImportKeyRaw(raw_data, algorithm, extractable, usages, key);
}

Status ChaCha20Poly1305Implementation::ExportKey(
    WebCryptoKeyFormat format,
    const WebCryptoKey& key,
    std::vector<uint8_t>* buffer) const {
  switch (format) {
    case kWebCryptoKeyFormatRawSecret:
      return ExportKeyRaw(key, buffer);
    case kWebCryptoKeyFormatJwk:
      return ExportKeyJwk(key, buffer);
    default:
      return Status::ErrorUnsupportedExportKeyFormat();
  }
}

Status ChaCha20Poly1305Implementation::ExportKeyRaw(
    const WebCryptoKey& key,
    std::vector<uint8_t>* buffer) const {
  *buffer = GetSymmetricKeyData(key);
  return Status::Success();
}

Status ChaCha20Poly1305Implementation::ExportKeyJwk(
    const WebCryptoKey& key,
    std::vector<uint8_t>* buffer) const {
  const std::vector<uint8_t>& raw_data = GetSymmetricKeyData(key);
  WriteSecretKeyJwk(raw_data, "C20P", key.Extractable(), key.Usages(), buffer);

  return Status::Success();
}

Status ChaCha20Poly1305Implementation::DeserializeKeyForClone(
    const WebCryptoKeyAlgorithm& algorithm,
    WebCryptoKeyType type,
    bool extractable,
    WebCryptoKeyUsageMask usages,
    base::span<const uint8_t> key_data,
    WebCryptoKey* key) const {
  if (algorithm.ParamsType() != kWebCryptoKeyAlgorithmParamsTypeNone ||
      type != kWebCryptoKeyTypeSecret) {
    return Status::ErrorUnexpected();
  }

  return ImportKeyRaw(key_data, SynthesizeImportAlgorithmForClone(algorithm),
                      extractable, usages, key);
}

Status ChaCha20Poly1305Implementation::GetKeyLength(
    const WebCryptoAlgorithm& key_length_algorithm,
    std::optional<unsigned int>* length_bits) const {
  *length_bits = 256;
  return Status::Success();
}

bool ChaCha20Poly1305Implementation::Supports(
    WebCryptoOperation op,
    const WebCryptoAlgorithm& algorithm,
    std::optional<unsigned int> length_bits) const {
  if (op == kWebCryptoOperationEncrypt || op == kWebCryptoOperationDecrypt) {
    const WebCryptoAeadParams* params = algorithm.AeadParams();
    unsigned int tag_length_bits = 128;
    if (params->HasTagLengthBits()) {
      tag_length_bits = params->OptionalTagLengthBits();
    }
    return (params->Iv().size() == 12) && (tag_length_bits == 128);
  }
  return true;
}

std::unique_ptr<AlgorithmImplementation>
CreateChaCha20Poly1305Implementation() {
  return std::make_unique<ChaCha20Poly1305Implementation>();
}

}  // namespace mitto::webcrypto
