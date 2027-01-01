// Copyright 2015 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: components/webcrypto/algorithms/asymmetric_key_util.cc

#include "mitto/webcrypto/algorithms/asymmetric_key_util.h"

#include <stdint.h>

#include <utility>

#include "crypto/evp.h"
#include "crypto/openssl_util.h"
#include "mitto/webcrypto/algorithms/util.h"
#include "mitto/webcrypto/key_handle.h"
#include "mitto/webcrypto/status.h"
#include "third_party/boringssl/src/include/openssl/evp.h"

namespace mitto::webcrypto {

Status CreateWebCryptoPublicKey(bssl::UniquePtr<EVP_PKEY> public_key,
                                const WebCryptoKeyAlgorithm& algorithm,
                                bool extractable,
                                WebCryptoKeyUsageMask usages,
                                WebCryptoKey* key) {
  *key = WebCryptoKey::Create(CreateAsymmetricKeyHandle(std::move(public_key)),
                              kWebCryptoKeyTypePublic, extractable, algorithm,
                              usages);
  return Status::Success();
}

Status CreateWebCryptoPrivateKey(bssl::UniquePtr<EVP_PKEY> private_key,
                                 const WebCryptoKeyAlgorithm& algorithm,
                                 bool extractable,
                                 WebCryptoKeyUsageMask usages,
                                 WebCryptoKey* key) {
  *key = WebCryptoKey::Create(CreateAsymmetricKeyHandle(std::move(private_key)),
                              kWebCryptoKeyTypePrivate, extractable, algorithm,
                              usages);
  return Status::Success();
}

Status ImportUnverifiedPkeyFromSpki(base::span<const uint8_t> key_data,
                                    int expected_pkey_id,
                                    bssl::UniquePtr<EVP_PKEY>* out_pkey) {
  crypto::OpenSSLErrStackTracer err_tracer(FROM_HERE);

  bssl::UniquePtr<EVP_PKEY> pkey = crypto::evp::PublicKeyFromBytes(key_data);
  if (!pkey) {
    return Status::DataError();
  }

  if (EVP_PKEY_id(pkey.get()) != expected_pkey_id) {
    return Status::DataError();  // Data did not define expected key type.
  }

  *out_pkey = std::move(pkey);
  return Status::Success();
}

Status ImportUnverifiedPkeyFromPkcs8(base::span<const uint8_t> key_data,
                                     int expected_pkey_id,
                                     bssl::UniquePtr<EVP_PKEY>* out_pkey) {
  crypto::OpenSSLErrStackTracer err_tracer(FROM_HERE);

  bssl::UniquePtr<EVP_PKEY> pkey = crypto::evp::PrivateKeyFromBytes(key_data);
  if (!pkey) {
    return Status::DataError();
  }

  if (EVP_PKEY_id(pkey.get()) != expected_pkey_id) {
    return Status::DataError();  // Data did not define expected key type.
  }

  *out_pkey = std::move(pkey);
  return Status::Success();
}

Status GetUsagesForGenerateAsymmetricKey(
    WebCryptoKeyUsageMask combined_usages,
    WebCryptoKeyUsageMask all_public_usages,
    WebCryptoKeyUsageMask all_private_usages,
    WebCryptoKeyUsageMask* public_usages,
    WebCryptoKeyUsageMask* private_usages) {
  // Ensure that the combined usages is a subset of the total possible usages.
  Status status = CheckKeyCreationUsages(all_public_usages | all_private_usages,
                                         combined_usages);
  if (status.IsError()) {
    return status;
  }

  *public_usages = combined_usages & all_public_usages;
  *private_usages = combined_usages & all_private_usages;

  // NOTE: empty private_usages is allowed at this layer. Such keys will be
  // rejected at a higher layer.

  return Status::Success();
}

}  // namespace mitto::webcrypto
