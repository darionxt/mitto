// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: components/webcrypto/algorithms/sha.cc

#include <stdint.h>

#include <memory>
#include <vector>

#include "base/check_op.h"
#include "base/containers/span.h"
#include "base/location.h"
#include "crypto/openssl_util.h"
#include "mitto/webcrypto/algorithm_implementation.h"
#include "mitto/webcrypto/algorithm_implementations.h"
#include "mitto/webcrypto/algorithms/util.h"
#include "mitto/webcrypto/status.h"
#include "mitto/webcrypto/web_crypto_algorithm.h"
#include "third_party/boringssl/src/include/openssl/digest.h"

namespace mitto::webcrypto {

namespace {

class ShaImplementation : public AlgorithmImplementation {
 public:
  Status Digest(const WebCryptoAlgorithm& algorithm,
                base::span<const uint8_t> data,
                std::vector<uint8_t>* buffer) const override {
    bssl::ScopedEVP_MD_CTX digest_context;
    crypto::OpenSSLErrStackTracer err_tracer(FROM_HERE);

    const EVP_MD* digest_algorithm = GetDigest(algorithm.Id());
    if (!digest_algorithm) {
      return Status::ErrorUnsupported();
    }

    if (!EVP_DigestInit_ex(digest_context.get(), digest_algorithm, nullptr)) {
      return Status::OperationError();
    }

    if (!EVP_DigestUpdate(digest_context.get(), data.data(), data.size())) {
      return Status::OperationError();
    }

    const size_t hash_expected_size = EVP_MD_CTX_size(digest_context.get());
    if (hash_expected_size == 0) {
      return Status::ErrorUnexpected();
    }
    DCHECK_LE(hash_expected_size, static_cast<unsigned>(EVP_MAX_MD_SIZE));

    buffer->resize(hash_expected_size);
    unsigned result_size;  // ignored
    if (!EVP_DigestFinal_ex(digest_context.get(), buffer->data(),
                            &result_size) ||
        result_size != hash_expected_size) {
      return Status::OperationError();
    }

    return Status::Success();
  }
};

}  // namespace

std::unique_ptr<AlgorithmImplementation> CreateShaImplementation() {
  return std::make_unique<ShaImplementation>();
}

}  // namespace mitto::webcrypto
