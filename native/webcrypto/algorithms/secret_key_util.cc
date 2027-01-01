// Copyright 2014 The Chromium Authors
// Copyright 2015 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: components/webcrypto/algorithms/secret_key_util.cc

#include "mitto/webcrypto/algorithms/secret_key_util.h"

#include "crypto/openssl_util.h"
#include "mitto/webcrypto/algorithms/util.h"
#include "mitto/webcrypto/generate_key_result.h"
#include "mitto/webcrypto/jwk.h"
#include "mitto/webcrypto/key_handle.h"
#include "mitto/webcrypto/status.h"
#include "third_party/boringssl/src/include/openssl/rand.h"

namespace mitto::webcrypto {

Status GenerateWebCryptoSecretKey(const WebCryptoKeyAlgorithm& algorithm,
                                  bool extractable,
                                  WebCryptoKeyUsageMask usages,
                                  unsigned int keylen_bits,
                                  GenerateKeyResult* result) {
  crypto::OpenSSLErrStackTracer err_tracer(FROM_HERE);

  unsigned int keylen_bytes = NumBitsToBytes(keylen_bits);
  std::vector<uint8_t> random_bytes(keylen_bytes, 0);

  if (keylen_bytes > 0) {
    if (!RAND_bytes(random_bytes.data(), keylen_bytes)) {
      return Status::OperationError();
    }
    TruncateToBitLength(keylen_bits, &random_bytes);
  }

  result->AssignSecretKey(WebCryptoKey::Create(
      CreateSymmetricKeyHandle(random_bytes), kWebCryptoKeyTypeSecret,
      extractable, algorithm, usages));

  return Status::Success();
}

Status CreateWebCryptoSecretKey(base::span<const uint8_t> key_data,
                                const WebCryptoKeyAlgorithm& algorithm,
                                bool extractable,
                                WebCryptoKeyUsageMask usages,
                                WebCryptoKey* key) {
  *key = WebCryptoKey::Create(CreateSymmetricKeyHandle(key_data),
                              kWebCryptoKeyTypeSecret, extractable, algorithm,
                              usages);
  return Status::Success();
}

void WriteSecretKeyJwk(base::span<const uint8_t> raw_key_data,
                       std::string_view algorithm,
                       bool extractable,
                       WebCryptoKeyUsageMask usages,
                       std::vector<uint8_t>* jwk_key_data) {
  JwkWriter writer(algorithm, extractable, usages, "oct");
  writer.SetBytes("k", raw_key_data);
  writer.ToJson(jwk_key_data);
}

Status ReadSecretKeyNoExpectedAlgJwk(base::span<const uint8_t> key_data,
                                     bool expected_extractable,
                                     WebCryptoKeyUsageMask expected_usages,
                                     std::vector<uint8_t>* raw_key_data,
                                     JwkReader* jwk) {
  Status status = jwk->Init(key_data, expected_extractable, expected_usages,
                            "oct", std::string());
  if (status.IsError()) {
    return status;
  }

  return jwk->GetBytes("k", raw_key_data);
}

}  // namespace mitto::webcrypto
