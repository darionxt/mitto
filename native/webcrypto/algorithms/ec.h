// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: components/webcrypto/algorithms/ec.h

#ifndef MITTO_WEBCRYPTO_ALGORITHMS_EC_H_
#define MITTO_WEBCRYPTO_ALGORITHMS_EC_H_

#include <stdint.h>

#include <vector>

#include "base/containers/span.h"
#include "mitto/webcrypto/algorithm_implementation.h"
#include "mitto/webcrypto/web_crypto_algorithm.h"

namespace mitto::webcrypto {

// Base class for an EC algorithm. Provides functionality for generating,
// importing, and exporting keys.
class EcAlgorithm : public AlgorithmImplementation {
 public:
  // |all_public_key_usages| and |all_private_key_usages| are the set of
  // WebCrypto key usages that are valid for created keys (public and private
  // respectively).
  EcAlgorithm(WebCryptoKeyUsageMask all_public_key_usages,
              WebCryptoKeyUsageMask all_private_key_usages)
      : all_public_key_usages_(all_public_key_usages),
        all_private_key_usages_(all_private_key_usages) {}

  // For instance "ES256".
  virtual const char* GetJwkAlgorithm(
      const WebCryptoNamedCurve curve) const = 0;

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
  Status ImportKeyRaw(base::span<const uint8_t> key_data,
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

  Status ExportKeyRaw(const WebCryptoKey& key,
                      std::vector<uint8_t>* buffer) const;

  Status ExportKeyPkcs8(const WebCryptoKey& key,
                        std::vector<uint8_t>* buffer) const;

  Status ExportKeySpki(const WebCryptoKey& key,
                       std::vector<uint8_t>* buffer) const;

  Status ExportKeyJwk(const WebCryptoKey& key,
                      std::vector<uint8_t>* buffer) const;

  const WebCryptoKeyUsageMask all_public_key_usages_;
  const WebCryptoKeyUsageMask all_private_key_usages_;
};

}  // namespace mitto::webcrypto

#endif  // MITTO_WEBCRYPTO_ALGORITHMS_EC_H_
