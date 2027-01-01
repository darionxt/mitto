// Copyright 2023 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: components/webcrypto/algorithms/x25519.h

#ifndef MITTO_WEBCRYPTO_ALGORITHMS_X25519_H_
#define MITTO_WEBCRYPTO_ALGORITHMS_X25519_H_

#include <optional>
#include <vector>

#include "base/containers/span.h"
#include "mitto/webcrypto/algorithm_implementation.h"

namespace mitto::webcrypto {

// This class implements X25519, a key agreement algorithm using the X25519
// function specified in RFC 8410. https://www.rfc-editor.org/rfc/rfc8410
class X25519Implementation : public AlgorithmImplementation {
 public:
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

  Status DeriveBits(const WebCryptoAlgorithm& algorithm,
                    const WebCryptoKey& base_key,
                    std::optional<unsigned int> length_bits,
                    std::vector<uint8_t>* derived_bytes) const override;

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

  const WebCryptoKeyUsageMask all_public_key_usages_{};
  const WebCryptoKeyUsageMask all_private_key_usages_{
      kWebCryptoKeyUsageDeriveKey | kWebCryptoKeyUsageDeriveBits};
};

}  // namespace mitto::webcrypto

#endif  // MITTO_WEBCRYPTO_ALGORITHMS_X25519_H_
