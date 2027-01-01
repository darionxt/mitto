// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: components/webcrypto/algorithms/rsa_ssa.cc

#include <stdint.h>

#include <memory>
#include <vector>

#include "base/containers/span.h"
#include "mitto/webcrypto/algorithms/rsa.h"
#include "mitto/webcrypto/algorithms/rsa_sign.h"
#include "mitto/webcrypto/status.h"

namespace mitto::webcrypto {

namespace {

class RsaSsaImplementation : public RsaHashedAlgorithm {
 public:
  RsaSsaImplementation()
      : RsaHashedAlgorithm(kWebCryptoKeyUsageVerify, kWebCryptoKeyUsageSign) {}

  const char* GetJwkAlgorithm(const WebCryptoAlgorithmId hash) const override {
    switch (hash) {
      case kWebCryptoAlgorithmIdSha1:
        return "RS1";
      case kWebCryptoAlgorithmIdSha256:
        return "RS256";
      case kWebCryptoAlgorithmIdSha384:
        return "RS384";
      case kWebCryptoAlgorithmIdSha512:
        return "RS512";
      default:
        return nullptr;
    }
  }

  Status Sign(const WebCryptoAlgorithm& algorithm,
              const WebCryptoKey& key,
              base::span<const uint8_t> data,
              std::vector<uint8_t>* buffer) const override {
    return RsaSign(key, 0, data, buffer);
  }

  Status Verify(const WebCryptoAlgorithm& algorithm,
                const WebCryptoKey& key,
                base::span<const uint8_t> signature,
                base::span<const uint8_t> data,
                bool* signature_match) const override {
    return RsaVerify(key, 0, signature, data, signature_match);
  }
};

}  // namespace

std::unique_ptr<AlgorithmImplementation> CreateRsaSsaImplementation() {
  return std::make_unique<RsaSsaImplementation>();
}

}  // namespace mitto::webcrypto
