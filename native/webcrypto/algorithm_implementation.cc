// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: components/webcrypto/algorithm_implementation.cc

#include "mitto/webcrypto/algorithm_implementation.h"

#include "base/notreached.h"
#include "crypto/evp.h"
#include "mitto/webcrypto/key_handle.h"
#include "mitto/webcrypto/status.h"

namespace mitto::webcrypto {

AlgorithmImplementation::~AlgorithmImplementation() = default;

Status AlgorithmImplementation::Encrypt(const WebCryptoAlgorithm& algorithm,
                                        const WebCryptoKey& key,
                                        base::span<const uint8_t> data,
                                        std::vector<uint8_t>* buffer) const {
  return Status::ErrorUnsupported();
}

Status AlgorithmImplementation::Decrypt(const WebCryptoAlgorithm& algorithm,
                                        const WebCryptoKey& key,
                                        base::span<const uint8_t> data,
                                        std::vector<uint8_t>* buffer) const {
  return Status::ErrorUnsupported();
}

Status AlgorithmImplementation::Sign(const WebCryptoAlgorithm& algorithm,
                                     const WebCryptoKey& key,
                                     base::span<const uint8_t> data,
                                     std::vector<uint8_t>* buffer) const {
  return Status::ErrorUnsupported();
}

Status AlgorithmImplementation::Verify(const WebCryptoAlgorithm& algorithm,
                                       const WebCryptoKey& key,
                                       base::span<const uint8_t> signature,
                                       base::span<const uint8_t> data,
                                       bool* signature_match) const {
  return Status::ErrorUnsupported();
}

Status AlgorithmImplementation::Digest(const WebCryptoAlgorithm& algorithm,
                                       base::span<const uint8_t> data,
                                       std::vector<uint8_t>* buffer) const {
  return Status::ErrorUnsupported();
}

Status AlgorithmImplementation::GenerateKey(const WebCryptoAlgorithm& algorithm,
                                            bool extractable,
                                            WebCryptoKeyUsageMask usages,
                                            GenerateKeyResult* result) const {
  return Status::ErrorUnsupported();
}

Status AlgorithmImplementation::DeriveBits(
    const WebCryptoAlgorithm& algorithm,
    const WebCryptoKey& base_key,
    std::optional<unsigned int> length_bits,
    std::vector<uint8_t>* derived_bytes) const {
  return Status::ErrorUnsupported();
}

Status AlgorithmImplementation::GetKeyLength(
    const WebCryptoAlgorithm& key_length_algorithm,
    std::optional<unsigned int>* length_bits) const {
  return Status::ErrorUnsupported();
}

Status AlgorithmImplementation::ImportKey(WebCryptoKeyFormat format,
                                          base::span<const uint8_t> key_data,
                                          const WebCryptoAlgorithm& algorithm,
                                          bool extractable,
                                          WebCryptoKeyUsageMask usages,
                                          WebCryptoKey* key) const {
  return Status::ErrorUnsupported();
}

Status AlgorithmImplementation::ExportKey(WebCryptoKeyFormat format,
                                          const WebCryptoKey& key,
                                          std::vector<uint8_t>* buffer) const {
  return Status::ErrorUnsupported();
}

Status AlgorithmImplementation::Encapsulate(
    const WebCryptoAlgorithm& algorithm,
    const WebCryptoKey& encapsulation_key,
    std::vector<uint8_t>* out_shared_secret,
    std::vector<uint8_t>* out_ciphertext) const {
  return Status::ErrorUnsupported();
}

Status AlgorithmImplementation::Decapsulate(
    const WebCryptoAlgorithm& algorithm,
    const WebCryptoKey& decapsulation_key,
    base::span<const uint8_t> ciphertext,
    std::vector<uint8_t>* out_shared_secret) const {
  return Status::ErrorUnsupported();
}

Status AlgorithmImplementation::GetPublicKey(const WebCryptoKey& key,
                                             WebCryptoKeyUsageMask usages,
                                             WebCryptoKey* public_key) const {
  return Status::ErrorUnsupported();
}

bool AlgorithmImplementation::Supports(
    WebCryptoOperation op,
    const WebCryptoAlgorithm& algorithm,
    std::optional<unsigned int> length_bits) const {
  return false;
}

Status AlgorithmImplementation::SerializeKeyForClone(
    const WebCryptoKey& key,
    std::vector<uint8_t>* key_data) const {
  switch (key.GetType()) {
    case kWebCryptoKeyTypeSecret:
      *key_data = GetSymmetricKeyData(key);
      return Status::Success();

    case kWebCryptoKeyTypePublic: {
      *key_data = crypto::evp::PublicKeyToBytes(GetEVP_PKEY(key));
      return Status::Success();
    }

    case kWebCryptoKeyTypePrivate: {
      *key_data = crypto::evp::PrivateKeyToBytes(GetEVP_PKEY(key));
      return Status::Success();
    }
  }
  NOTREACHED();
}

Status AlgorithmImplementation::DeserializeKeyForClone(
    const WebCryptoKeyAlgorithm& algorithm,
    WebCryptoKeyType type,
    bool extractable,
    WebCryptoKeyUsageMask usages,
    base::span<const uint8_t> key_data,
    WebCryptoKey* key) const {
  return Status::ErrorUnsupported();
}

}  // namespace mitto::webcrypto
