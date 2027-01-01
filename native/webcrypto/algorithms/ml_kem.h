// Copyright 2026 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: components/webcrypto/algorithms/ml_kem.h

#ifndef MITTO_WEBCRYPTO_ALGORITHMS_ML_KEM_H_
#define MITTO_WEBCRYPTO_ALGORITHMS_ML_KEM_H_

#include <vector>

#include "base/containers/span.h"
#include "mitto/webcrypto/algorithm_implementation.h"

namespace mitto::webcrypto {

// Implementation of ML-KEM (768, 1024)
class MlKemImplementation : public AlgorithmImplementation {
 public:
  MlKemImplementation() = default;

  Status GenerateKey(const WebCryptoAlgorithm& algorithm,
                     bool extractable,
                     WebCryptoKeyUsageMask usages,
                     GenerateKeyResult* result) const override;

  Status ImportKey(WebCryptoKeyFormat format,
                   base::span<const uint8_t> key_data,
                   const WebCryptoAlgorithm& algorithm,
                   bool extractable,
                   WebCryptoKeyUsageMask usages,
                   WebCryptoKey* key) const override;

  Status ExportKey(WebCryptoKeyFormat format,
                   const WebCryptoKey& key,
                   std::vector<uint8_t>* buffer) const override;

  Status GetPublicKey(const WebCryptoKey& key,
                      WebCryptoKeyUsageMask usages,
                      WebCryptoKey* public_key) const override;

  Status Encapsulate(const WebCryptoAlgorithm& algorithm,
                     const WebCryptoKey& encapsulation_key,
                     std::vector<uint8_t>* out_shared_secret,
                     std::vector<uint8_t>* out_ciphertext) const override;

  Status Decapsulate(const WebCryptoAlgorithm& algorithm,
                     const WebCryptoKey& decapsulation_key,
                     base::span<const uint8_t> ciphertext,
                     std::vector<uint8_t>* out_shared_secret) const override;

  Status DeserializeKeyForClone(const WebCryptoKeyAlgorithm& algorithm,
                                WebCryptoKeyType type,
                                bool extractable,
                                WebCryptoKeyUsageMask usages,
                                base::span<const uint8_t> key_data,
                                WebCryptoKey* key) const override;

 private:
  Status ImportKeyRawPublic(base::span<const uint8_t> key_data,
                            const WebCryptoAlgorithm& algorithm,
                            bool extractable,
                            WebCryptoKeyUsageMask usages,
                            WebCryptoKey* key) const;

  Status ImportKeyRawSeed(base::span<const uint8_t> key_data,
                          const WebCryptoAlgorithm& algorithm,
                          bool extractable,
                          WebCryptoKeyUsageMask usages,
                          WebCryptoKey* key) const;

  Status ImportKeyPkcs8(base::span<const uint8_t> key_data,
                        const WebCryptoAlgorithm& algorithm,
                        bool extractable,
                        WebCryptoKeyUsageMask usages,
                        WebCryptoKey* key) const;

  Status ImportKeySpki(base::span<const uint8_t> key_data,
                       const WebCryptoAlgorithm& algorithm,
                       bool extractable,
                       WebCryptoKeyUsageMask usages,
                       WebCryptoKey* key) const;

  Status ImportKeyJwk(base::span<const uint8_t> key_data,
                      const WebCryptoAlgorithm& algorithm,
                      bool extractable,
                      WebCryptoKeyUsageMask usages,
                      WebCryptoKey* key) const;

  Status ExportKeyRawPublic(const WebCryptoKey& key,
                            std::vector<uint8_t>* buffer) const;
  Status ExportKeyRawSeed(const WebCryptoKey& key,
                          std::vector<uint8_t>* buffer) const;

  Status ExportKeyPkcs8(const WebCryptoKey& key,
                        std::vector<uint8_t>* buffer) const;

  Status ExportKeySpki(const WebCryptoKey& key,
                       std::vector<uint8_t>* buffer) const;

  Status ExportKeyJwk(const WebCryptoKey& key,
                      std::vector<uint8_t>* buffer) const;

  const WebCryptoKeyUsageMask all_public_key_usages_ =
      kWebCryptoKeyUsageEncapsulateKey | kWebCryptoKeyUsageEncapsulateBits;
  const WebCryptoKeyUsageMask all_private_key_usages_ =
      kWebCryptoKeyUsageDecapsulateKey | kWebCryptoKeyUsageDecapsulateBits;
};

}  // namespace mitto::webcrypto

#endif  // MITTO_WEBCRYPTO_ALGORITHMS_ML_KEM_H_
