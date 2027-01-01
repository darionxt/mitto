// Copyright 2026 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: components/webcrypto/algorithms/ml_dsa.h

#ifndef MITTO_WEBCRYPTO_ALGORITHMS_ML_DSA_H_
#define MITTO_WEBCRYPTO_ALGORITHMS_ML_DSA_H_

#include <optional>
#include <vector>

#include "base/containers/span.h"
#include "mitto/webcrypto/algorithm_implementation.h"

namespace mitto::webcrypto {

// Implementation of ML-DSA (44, 65, 87)
class MlDsaImplementation : public AlgorithmImplementation {
 public:
  MlDsaImplementation() = default;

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

  Status Sign(const WebCryptoAlgorithm& algorithm,
              const WebCryptoKey& key,
              base::span<const uint8_t> message,
              std::vector<uint8_t>* signature) const override;

  Status Verify(const WebCryptoAlgorithm& algorithm,
                const WebCryptoKey& key,
                base::span<const uint8_t> signature,
                base::span<const uint8_t> message,
                bool* signature_match) const override;

  bool Supports(WebCryptoOperation op,
                const WebCryptoAlgorithm& algorithm,
                std::optional<unsigned int> length_bits) const override;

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

  const WebCryptoKeyUsageMask all_public_key_usages_ = kWebCryptoKeyUsageVerify;
  const WebCryptoKeyUsageMask all_private_key_usages_ = kWebCryptoKeyUsageSign;
};

}  // namespace mitto::webcrypto

#endif  // MITTO_WEBCRYPTO_ALGORITHMS_ML_DSA_H_
