// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: components/webcrypto/algorithm_registry.cc

#include "mitto/webcrypto/algorithm_registry.h"

#include <memory>

#include "base/no_destructor.h"
#include "mitto/webcrypto/algorithm_implementation.h"
#include "mitto/webcrypto/algorithm_implementations.h"
#include "mitto/webcrypto/status.h"

namespace mitto::webcrypto {

namespace {

// This class is used as a singleton. All methods must be threadsafe.
class AlgorithmRegistry {
 public:
  AlgorithmRegistry()
      : sha_(CreateShaImplementation()),
        aes_gcm_(CreateAesGcmImplementation()),
        aes_cbc_(CreateAesCbcImplementation()),
        aes_ctr_(CreateAesCtrImplementation()),
        aes_kw_(CreateAesKwImplementation()),
        chacha20_poly1305_(CreateChaCha20Poly1305Implementation()),
        hmac_(CreateHmacImplementation()),
        hkdf_(CreateHkdfImplementation()),
        pbkdf2_(CreatePbkdf2Implementation()) {}

  const AlgorithmImplementation* GetAlgorithm(WebCryptoAlgorithmId id) const {
    switch (id) {
      case kWebCryptoAlgorithmIdSha1:
      case kWebCryptoAlgorithmIdSha256:
      case kWebCryptoAlgorithmIdSha384:
      case kWebCryptoAlgorithmIdSha512:
        return sha_.get();
      case kWebCryptoAlgorithmIdAesGcm:
        return aes_gcm_.get();
      case kWebCryptoAlgorithmIdAesCbc:
        return aes_cbc_.get();
      case kWebCryptoAlgorithmIdAesCtr:
        return aes_ctr_.get();
      case kWebCryptoAlgorithmIdAesKw:
        return aes_kw_.get();
      case kWebCryptoAlgorithmIdHmac:
        return hmac_.get();
      case kWebCryptoAlgorithmIdHkdf:
        return hkdf_.get();
      case kWebCryptoAlgorithmIdPbkdf2:
        return pbkdf2_.get();
      case kWebCryptoAlgorithmIdChaCha20Poly1305:
        return chacha20_poly1305_.get();
      default:
        return nullptr;
    }
  }

 private:
  const std::unique_ptr<AlgorithmImplementation> sha_;
  const std::unique_ptr<AlgorithmImplementation> aes_gcm_;
  const std::unique_ptr<AlgorithmImplementation> aes_cbc_;
  const std::unique_ptr<AlgorithmImplementation> aes_ctr_;
  const std::unique_ptr<AlgorithmImplementation> aes_kw_;
  const std::unique_ptr<AlgorithmImplementation> chacha20_poly1305_;
  const std::unique_ptr<AlgorithmImplementation> hmac_;
  const std::unique_ptr<AlgorithmImplementation> hkdf_;
  const std::unique_ptr<AlgorithmImplementation> pbkdf2_;
};

}  // namespace

Status GetAlgorithmImplementation(WebCryptoAlgorithmId id,
                                  const AlgorithmImplementation** impl) {
  static const base::NoDestructor<AlgorithmRegistry> algorithm_registry;
  *impl = algorithm_registry->GetAlgorithm(id);
  if (*impl) {
    return Status::Success();
  }
  return Status::ErrorUnsupported();
}

}  // namespace mitto::webcrypto
