// Copyright 2014 The Chromium Authors
// Copyright 2015 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: components/webcrypto/algorithms/pbkdf2.cc

#include <stdint.h>

#include <memory>

#include "base/containers/span.h"
#include "crypto/openssl_util.h"
#include "mitto/webcrypto/algorithm_implementation.h"
#include "mitto/webcrypto/algorithms/secret_key_util.h"
#include "mitto/webcrypto/algorithms/util.h"
#include "mitto/webcrypto/key_handle.h"
#include "mitto/webcrypto/status.h"
#include "mitto/webcrypto/web_crypto_algorithm_params.h"
#include "mitto/webcrypto/web_crypto_key_algorithm.h"
#include "third_party/boringssl/src/include/openssl/evp.h"

namespace mitto::webcrypto {

namespace {

const WebCryptoKeyUsageMask kAllKeyUsages =
    kWebCryptoKeyUsageDeriveKey | kWebCryptoKeyUsageDeriveBits;

class Pbkdf2Implementation : public AlgorithmImplementation {
 public:
  Pbkdf2Implementation() = default;

  Status ImportKey(WebCryptoKeyFormat format,
                   base::span<const uint8_t> key_data,
                   const WebCryptoAlgorithm& algorithm,
                   bool extractable,
                   WebCryptoKeyUsageMask usages,
                   WebCryptoKey* key) const override {
    switch (format) {
      case kWebCryptoKeyFormatRaw:
      case kWebCryptoKeyFormatRawSecret:
        return ImportKeyRaw(key_data, algorithm, extractable, usages, key);
      default:
        return Status::ErrorUnsupportedImportKeyFormat();
    }
  }

  Status ImportKeyRaw(base::span<const uint8_t> key_data,
                      const WebCryptoAlgorithm& algorithm,
                      bool extractable,
                      WebCryptoKeyUsageMask usages,
                      WebCryptoKey* key) const {
    Status status = CheckKeyCreationUsages(kAllKeyUsages, usages);
    if (status.IsError()) {
      return status;
    }

    if (extractable) {
      return Status::ErrorImportExtractableKdfKey();
    }

    const WebCryptoKeyAlgorithm key_algorithm =
        WebCryptoKeyAlgorithm::CreateWithoutParams(kWebCryptoAlgorithmIdPbkdf2);

    return CreateWebCryptoSecretKey(key_data, key_algorithm, extractable,
                                    usages, key);
  }

  Status DeriveBits(const WebCryptoAlgorithm& algorithm,
                    const WebCryptoKey& base_key,
                    std::optional<unsigned int> length_bits,
                    std::vector<uint8_t>* derived_bytes) const override {
    crypto::OpenSSLErrStackTracer err_tracer(FROM_HERE);

    if (!length_bits.has_value()) {
      return Status::ErrorPbkdf2DeriveBitsLengthNotSpecified();
    }

    // Even though the RFC8018 states that length must be a "positive integer"
    // the spec considers that it's better to avoid discontinuity in the allowed
    // values of this parameter.
    // https://github.com/w3c/webcrypto/issues/370
    if (*length_bits % 8) {
      return Status::ErrorPbkdf2InvalidLength();
    }

    const WebCryptoPbkdf2Params* params = algorithm.Pbkdf2Params();

    if (params->Iterations() == 0) {
      return Status::ErrorPbkdf2Iterations0();
    }

    const EVP_MD* digest_algorithm = GetDigest(params->GetHash());
    if (!digest_algorithm) {
      return Status::ErrorUnsupported();
    }

    unsigned int keylen_bytes = *length_bits / 8;
    derived_bytes->resize(keylen_bytes);

    const std::vector<uint8_t>& password = GetSymmetricKeyData(base_key);

    if (!PKCS5_PBKDF2_HMAC(
            reinterpret_cast<const char*>(password.data()), password.size(),
            params->Salt().data(), params->Salt().size(), params->Iterations(),
            digest_algorithm, keylen_bytes, derived_bytes->data())) {
      return Status::OperationError();
    }
    return Status::Success();
  }

  bool Supports(WebCryptoOperation op,
                const WebCryptoAlgorithm& algorithm,
                std::optional<unsigned int> length_bits) const override {
    if (op == kWebCryptoOperationDeriveBits) {
      return length_bits.has_value() && (length_bits.value() % 8 == 0);
    } else {
      return true;
    }
  }

  Status DeserializeKeyForClone(const WebCryptoKeyAlgorithm& algorithm,
                                WebCryptoKeyType type,
                                bool extractable,
                                WebCryptoKeyUsageMask usages,
                                base::span<const uint8_t> key_data,
                                WebCryptoKey* key) const override {
    if (algorithm.ParamsType() != kWebCryptoKeyAlgorithmParamsTypeNone ||
        type != kWebCryptoKeyTypeSecret) {
      return Status::ErrorUnexpected();
    }

    // NOTE: Unlike ImportKeyRaw(), this does not enforce extractable==false.
    // This is intentional. Although keys cannot currently be created with
    // extractable==true, earlier implementations permitted this, so
    // de-serialization by structured clone should not reject them.
    return CreateWebCryptoSecretKey(key_data, algorithm, extractable, usages,
                                    key);
  }

  Status GetKeyLength(const WebCryptoAlgorithm& key_length_algorithm,
                      std::optional<unsigned int>* length_bits) const override {
    *length_bits = std::nullopt;
    return Status::Success();
  }
};

}  // namespace

std::unique_ptr<AlgorithmImplementation> CreatePbkdf2Implementation() {
  return std::make_unique<Pbkdf2Implementation>();
}

}  // namespace mitto::webcrypto
