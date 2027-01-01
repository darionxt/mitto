// Copyright 2014 The Chromium Authors
// Copyright 2026 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: components/webcrypto/algorithms/chacha20_poly1305.h

#ifndef MITTO_WEBCRYPTO_ALGORITHMS_CHACHA20_POLY1305_H_
#define MITTO_WEBCRYPTO_ALGORITHMS_CHACHA20_POLY1305_H_

#include <stdint.h>

#include <optional>
#include <vector>

#include "base/containers/span.h"
#include "mitto/webcrypto/algorithm_implementation.h"
#include "mitto/webcrypto/web_crypto_key.h"

namespace mitto::webcrypto {

// This class implements ChaCha20-Poly1305, a Authenticated Encryption with
// Associated Data (AEAD) algorithm using the ChaCha20 stream cipher as well as
// the Poly1305 authenticator. This is specified in RFC 8439
// (https://www.rfc-editor.org/rfc/rfc8439).
class ChaCha20Poly1305Implementation : public AlgorithmImplementation {
 public:
  Status Encrypt(const WebCryptoAlgorithm& algorithm,
                 const WebCryptoKey& key,
                 base::span<const uint8_t> data,
                 std::vector<uint8_t>* buffer) const override;

  Status Decrypt(const WebCryptoAlgorithm& algorithm,
                 const WebCryptoKey& key,
                 base::span<const uint8_t> data,
                 std::vector<uint8_t>* buffer) const override;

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

  Status DeserializeKeyForClone(const WebCryptoKeyAlgorithm& algorithm,
                                WebCryptoKeyType type,
                                bool extractable,
                                WebCryptoKeyUsageMask usages,
                                base::span<const uint8_t> key_data,
                                WebCryptoKey* key) const override;

  Status GetKeyLength(const WebCryptoAlgorithm& key_length_algorithm,
                      std::optional<unsigned int>* length_bits) const override;

  bool Supports(WebCryptoOperation op,
                const WebCryptoAlgorithm& algorithm,
                std::optional<unsigned int> length_bits) const override;

 private:
  Status ImportKeyRaw(base::span<const uint8_t> key_data,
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

  Status ExportKeyJwk(const WebCryptoKey& key,
                      std::vector<uint8_t>* buffer) const;

  const WebCryptoKeyUsageMask all_key_usages_{
      kWebCryptoKeyUsageEncrypt | kWebCryptoKeyUsageDecrypt |
      kWebCryptoKeyUsageWrapKey | kWebCryptoKeyUsageUnwrapKey};
};

}  // namespace mitto::webcrypto

#endif  // MITTO_WEBCRYPTO_ALGORITHMS_CHACHA20_POLY1305_H_
