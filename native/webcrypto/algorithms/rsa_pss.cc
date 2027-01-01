// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: components/webcrypto/algorithms/rsa_pss.cc

#include <stdint.h>

#include <memory>
#include <vector>

#include "base/containers/span.h"
#include "base/numerics/safe_math.h"
#include "mitto/webcrypto/algorithms/rsa.h"
#include "mitto/webcrypto/algorithms/rsa_sign.h"
#include "mitto/webcrypto/status.h"
#include "mitto/webcrypto/web_crypto_algorithm_params.h"

namespace mitto::webcrypto {

namespace {

class RsaPssImplementation : public RsaHashedAlgorithm {
 public:
  RsaPssImplementation()
      : RsaHashedAlgorithm(kWebCryptoKeyUsageVerify, kWebCryptoKeyUsageSign) {}

  const char* GetJwkAlgorithm(const WebCryptoAlgorithmId hash) const override {
    switch (hash) {
      case kWebCryptoAlgorithmIdSha1:
        return "PS1";
      case kWebCryptoAlgorithmIdSha256:
        return "PS256";
      case kWebCryptoAlgorithmIdSha384:
        return "PS384";
      case kWebCryptoAlgorithmIdSha512:
        return "PS512";
      default:
        return nullptr;
    }
  }

  Status Sign(const WebCryptoAlgorithm& algorithm,
              const WebCryptoKey& key,
              base::span<const uint8_t> data,
              std::vector<uint8_t>* buffer) const override {
    return RsaSign(key, algorithm.RsaPssParams()->SaltLengthBytes(), data,
                   buffer);
  }

  Status Verify(const WebCryptoAlgorithm& algorithm,
                const WebCryptoKey& key,
                base::span<const uint8_t> signature,
                base::span<const uint8_t> data,
                bool* signature_match) const override {
    return RsaVerify(key, algorithm.RsaPssParams()->SaltLengthBytes(),
                     signature, data, signature_match);
  }

  bool Supports(WebCryptoOperation op,
                const WebCryptoAlgorithm& algorithm,
                std::optional<unsigned int> length_bits) const override {
    if ((op == kWebCryptoOperationSign) || (op == kWebCryptoOperationVerify)) {
      // There are salt restrictions, but realistically they need to be
      // calculated against the size of the key, which isn't part of the
      // algorithm.
      return true;
    } else {
      return RsaHashedAlgorithm::Supports(op, algorithm, length_bits);
    }
  }
};

}  // namespace

std::unique_ptr<AlgorithmImplementation> CreateRsaPssImplementation() {
  return std::make_unique<RsaPssImplementation>();
}

}  // namespace mitto::webcrypto
