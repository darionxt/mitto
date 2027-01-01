// Copyright 2026 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: components/webcrypto/algorithms/ml_kem.cc

#include "mitto/webcrypto/algorithms/ml_kem.h"

#include <memory>
#include <utility>
#include <vector>

#include "base/containers/span.h"
#include "base/notreached.h"
#include "crypto/evp.h"
#include "crypto/openssl_util.h"
#include "mitto/webcrypto/algorithm_dispatch.h"
#include "mitto/webcrypto/algorithms/asymmetric_key_util.h"
#include "mitto/webcrypto/algorithms/util.h"
#include "mitto/webcrypto/encapsulate_result.h"
#include "mitto/webcrypto/generate_key_result.h"
#include "mitto/webcrypto/jwk.h"
#include "mitto/webcrypto/key_handle.h"
#include "mitto/webcrypto/status.h"
#include "mitto/webcrypto/web_crypto_algorithm_params.h"
#include "mitto/webcrypto/web_crypto_key_algorithm.h"
#include "third_party/boringssl/src/include/openssl/evp.h"

namespace mitto::webcrypto {

namespace {

const EVP_KEM* GetEvpKem(WebCryptoAlgorithmId id) {
  switch (id) {
    case kWebCryptoAlgorithmIdMlKem768:
      return EVP_kem_ml_kem_768();
    case kWebCryptoAlgorithmIdMlKem1024:
      return EVP_kem_ml_kem_1024();
    default:
      NOTREACHED();
  }
}

const EVP_PKEY_ALG* GetEvpPkeyAlg(WebCryptoAlgorithmId id) {
  switch (id) {
    case kWebCryptoAlgorithmIdMlKem768:
      return EVP_pkey_ml_kem_768();
    case kWebCryptoAlgorithmIdMlKem1024:
      return EVP_pkey_ml_kem_1024();
    default:
      NOTREACHED();
  }
}

const char* GetJwkAlg(WebCryptoAlgorithmId id) {
  switch (id) {
    case kWebCryptoAlgorithmIdMlKem768:
      return "ML-KEM-768";
    case kWebCryptoAlgorithmIdMlKem1024:
      return "ML-KEM-1024";
    default:
      NOTREACHED();
  }
}

// Synthesizes an import algorithm given a key algorithm, so that
// deserialization can reuse the ImportKey*() methods.
WebCryptoAlgorithm SynthesizeImportAlgorithmForClone(
    const WebCryptoKeyAlgorithm& algorithm) {
  return WebCryptoAlgorithm(algorithm.Id(), nullptr);
}

}  // namespace

Status MlKemImplementation::GenerateKey(const WebCryptoAlgorithm& algorithm,
                                        bool extractable,
                                        WebCryptoKeyUsageMask combined_usages,
                                        GenerateKeyResult* result) const {
  WebCryptoKeyUsageMask public_usages = 0;
  WebCryptoKeyUsageMask private_usages = 0;

  Status status = GetUsagesForGenerateAsymmetricKey(
      combined_usages, all_public_key_usages_, all_private_key_usages_,
      &public_usages, &private_usages);
  if (status.IsError()) {
    return status;
  }

  crypto::OpenSSLErrStackTracer err_tracer(FROM_HERE);

  const EVP_PKEY_ALG* alg = GetEvpPkeyAlg(algorithm.Id());
  bssl::UniquePtr<EVP_PKEY> pkey(EVP_PKEY_generate_from_alg(alg));
  if (!pkey) {
    return Status::OperationError();
  }

  WebCryptoKeyAlgorithm key_algorithm =
      WebCryptoKeyAlgorithm::CreateWithoutParams(algorithm.Id());

  WebCryptoKey public_key;
  bssl::UniquePtr<EVP_PKEY> pkey_public(EVP_PKEY_copy_public(pkey.get()));
  if (!pkey_public) {
    return Status::OperationError();
  }
  // Note that extractable is unconditionally set to true. This is because per
  // the WebCrypto spec generated public keys are always extractable.
  status = CreateWebCryptoPublicKey(std::move(pkey_public), key_algorithm,
                                    /*extractable=*/true, public_usages,
                                    &public_key);
  if (status.IsError()) {
    return status;
  }

  WebCryptoKey private_key;
  status = CreateWebCryptoPrivateKey(std::move(pkey), key_algorithm,
                                     extractable, private_usages, &private_key);
  if (status.IsError()) {
    return status;
  }

  result->AssignKeyPair(/*public_key=*/public_key, /*private_key=*/private_key);
  return Status::Success();
}

Status MlKemImplementation::ImportKey(WebCryptoKeyFormat format,
                                      base::span<const uint8_t> key_data,
                                      const WebCryptoAlgorithm& algorithm,
                                      bool extractable,
                                      WebCryptoKeyUsageMask usages,
                                      WebCryptoKey* key) const {
  switch (format) {
    case kWebCryptoKeyFormatRawPublic:
      return ImportKeyRawPublic(key_data, algorithm, extractable, usages, key);
    case kWebCryptoKeyFormatRawSeed:
      return ImportKeyRawSeed(key_data, algorithm, extractable, usages, key);
    case kWebCryptoKeyFormatPkcs8:
      return ImportKeyPkcs8(key_data, algorithm, extractable, usages, key);
    case kWebCryptoKeyFormatSpki:
      return ImportKeySpki(key_data, algorithm, extractable, usages, key);
    case kWebCryptoKeyFormatJwk:
      return ImportKeyJwk(key_data, algorithm, extractable, usages, key);
    default:
      return Status::ErrorUnsupportedImportKeyFormat();
  }
}

Status MlKemImplementation::ExportKey(WebCryptoKeyFormat format,
                                      const WebCryptoKey& key,
                                      std::vector<uint8_t>* buffer) const {
  switch (format) {
    case kWebCryptoKeyFormatRawPublic:
      return ExportKeyRawPublic(key, buffer);
    case kWebCryptoKeyFormatRawSeed:
      return ExportKeyRawSeed(key, buffer);
    case kWebCryptoKeyFormatPkcs8:
      return ExportKeyPkcs8(key, buffer);
    case kWebCryptoKeyFormatSpki:
      return ExportKeySpki(key, buffer);
    case kWebCryptoKeyFormatJwk:
      return ExportKeyJwk(key, buffer);
    default:
      return Status::ErrorUnsupportedExportKeyFormat();
  }
}

Status MlKemImplementation::GetPublicKey(const WebCryptoKey& key,
                                         WebCryptoKeyUsageMask usages,
                                         WebCryptoKey* public_key) const {
  Status status = CheckKeyCreationUsages(all_public_key_usages_, usages);
  if (status.IsError()) {
    return status;
  }

  bssl::UniquePtr<EVP_PKEY> pub_pkey(EVP_PKEY_copy_public(GetEVP_PKEY(key)));
  if (!pub_pkey) {
    return Status::OperationError();
  }

  return CreateWebCryptoPublicKey(std::move(pub_pkey), key.Algorithm(), true,
                                  usages, public_key);
}

Status MlKemImplementation::Encapsulate(
    const WebCryptoAlgorithm& algorithm,
    const WebCryptoKey& encapsulation_key,
    std::vector<uint8_t>* out_shared_secret,
    std::vector<uint8_t>* out_ciphertext) const {
  if (encapsulation_key.GetType() != kWebCryptoKeyTypePublic) {
    return Status::ErrorUnexpectedKeyType();
  }

  crypto::OpenSSLErrStackTracer err_tracer(FROM_HERE);

  const EVP_KEM* kem = GetEvpKem(algorithm.Id());
  out_ciphertext->resize(EVP_KEM_ciphertext_len(kem));
  out_shared_secret->resize(EVP_KEM_secret_len(kem));

  if (!EVP_KEM_encap(kem, out_ciphertext->data(), out_ciphertext->size(),
                     out_shared_secret->data(), out_shared_secret->size(),
                     GetEVP_PKEY(encapsulation_key))) {
    return Status::OperationError();
  }

  return Status::Success();
}

Status MlKemImplementation::Decapsulate(
    const WebCryptoAlgorithm& algorithm,
    const WebCryptoKey& decapsulation_key,
    base::span<const uint8_t> ciphertext,
    std::vector<uint8_t>* out_shared_secret) const {
  if (decapsulation_key.GetType() != kWebCryptoKeyTypePrivate) {
    return Status::ErrorUnexpectedKeyType();
  }

  crypto::OpenSSLErrStackTracer err_tracer(FROM_HERE);

  const EVP_KEM* kem = GetEvpKem(algorithm.Id());
  if (ciphertext.size() != EVP_KEM_ciphertext_len(kem)) {
    return Status::DataError();
  }

  out_shared_secret->resize(EVP_KEM_secret_len(kem));

  if (!EVP_KEM_decap(kem, out_shared_secret->data(), out_shared_secret->size(),
                     ciphertext.data(), ciphertext.size(),
                     GetEVP_PKEY(decapsulation_key))) {
    return Status::OperationError();
  }

  return Status::Success();
}

Status MlKemImplementation::ImportKeyRawPublic(
    base::span<const uint8_t> key_data,
    const WebCryptoAlgorithm& algorithm,
    bool extractable,
    WebCryptoKeyUsageMask usages,
    WebCryptoKey* key) const {
  crypto::OpenSSLErrStackTracer err_tracer(FROM_HERE);

  Status status = CheckKeyCreationUsages(all_public_key_usages_, usages);
  if (status.IsError()) {
    return status;
  }

  const EVP_PKEY_ALG* alg = GetEvpPkeyAlg(algorithm.Id());
  bssl::UniquePtr<EVP_PKEY> pkey(
      EVP_PKEY_from_raw_public_key(alg, key_data.data(), key_data.size()));
  if (!pkey) {
    return Status::DataError();
  }

  return CreateWebCryptoPublicKey(
      std::move(pkey),
      WebCryptoKeyAlgorithm::CreateWithoutParams(algorithm.Id()), extractable,
      usages, key);
}

Status MlKemImplementation::ImportKeyRawSeed(
    base::span<const uint8_t> key_data,
    const WebCryptoAlgorithm& algorithm,
    bool extractable,
    WebCryptoKeyUsageMask usages,
    WebCryptoKey* key) const {
  crypto::OpenSSLErrStackTracer err_tracer(FROM_HERE);

  Status status = CheckKeyCreationUsages(all_private_key_usages_, usages);
  if (status.IsError()) {
    return status;
  }

  const EVP_PKEY_ALG* alg = GetEvpPkeyAlg(algorithm.Id());
  bssl::UniquePtr<EVP_PKEY> pkey(
      EVP_PKEY_from_private_seed(alg, key_data.data(), key_data.size()));
  if (!pkey) {
    return Status::DataError();
  }

  return CreateWebCryptoPrivateKey(
      std::move(pkey),
      WebCryptoKeyAlgorithm::CreateWithoutParams(algorithm.Id()), extractable,
      usages, key);
}

Status MlKemImplementation::ImportKeyPkcs8(base::span<const uint8_t> key_data,
                                           const WebCryptoAlgorithm& algorithm,
                                           bool extractable,
                                           WebCryptoKeyUsageMask usages,
                                           WebCryptoKey* key) const {
  Status status = CheckKeyCreationUsages(all_private_key_usages_, usages);
  if (status.IsError()) {
    return status;
  }

  const EVP_PKEY_ALG* alg = GetEvpPkeyAlg(algorithm.Id());
  bssl::UniquePtr<EVP_PKEY> private_key(EVP_PKEY_from_private_key_info(
      key_data.data(), key_data.size(), &alg, 1));
  if (!private_key) {
    return Status::DataError();
  }

  return CreateWebCryptoPrivateKey(
      std::move(private_key),
      WebCryptoKeyAlgorithm::CreateWithoutParams(algorithm.Id()), extractable,
      usages, key);
}

Status MlKemImplementation::ImportKeySpki(base::span<const uint8_t> key_data,
                                          const WebCryptoAlgorithm& algorithm,
                                          bool extractable,
                                          WebCryptoKeyUsageMask usages,
                                          WebCryptoKey* key) const {
  Status status = CheckKeyCreationUsages(all_public_key_usages_, usages);
  if (status.IsError()) {
    return status;
  }

  const EVP_PKEY_ALG* alg = GetEvpPkeyAlg(algorithm.Id());
  bssl::UniquePtr<EVP_PKEY> public_key(EVP_PKEY_from_subject_public_key_info(
      key_data.data(), key_data.size(), &alg, 1));
  if (!public_key) {
    return Status::DataError();
  }

  return CreateWebCryptoPublicKey(
      std::move(public_key),
      WebCryptoKeyAlgorithm::CreateWithoutParams(algorithm.Id()), extractable,
      usages, key);
}

Status MlKemImplementation::ImportKeyJwk(base::span<const uint8_t> key_data,
                                         const WebCryptoAlgorithm& algorithm,
                                         bool extractable,
                                         WebCryptoKeyUsageMask usages,
                                         WebCryptoKey* key) const {
  crypto::OpenSSLErrStackTracer err_tracer(FROM_HERE);
  JwkReader jwk;
  const char* expected_alg = GetJwkAlg(algorithm.Id());
  Status status = jwk.Init(key_data, extractable, usages, "AKP", expected_alg);
  if (status.IsError()) {
    return status;
  }

  bool is_private_key = jwk.HasMember("priv");
  status = is_private_key
               ? CheckKeyCreationUsages(all_private_key_usages_, usages)
               : CheckKeyCreationUsages(all_public_key_usages_, usages);
  if (status.IsError()) {
    return status;
  }

  std::vector<uint8_t> raw_public_key;
  status = jwk.GetBytes("pub", &raw_public_key);
  if (status.IsError()) {
    return status;
  }

  WebCryptoKeyAlgorithm key_algorithm =
      WebCryptoKeyAlgorithm::CreateWithoutParams(algorithm.Id());
  const EVP_PKEY_ALG* alg = GetEvpPkeyAlg(algorithm.Id());
  bssl::UniquePtr<EVP_PKEY> public_evp_pkey(EVP_PKEY_from_raw_public_key(
      alg, raw_public_key.data(), raw_public_key.size()));
  if (!public_evp_pkey) {
    return Status::DataError();
  }

  if (!is_private_key) {
    return CreateWebCryptoPublicKey(std::move(public_evp_pkey), key_algorithm,
                                    extractable, usages, key);
  }

  std::vector<uint8_t> raw_private_key;
  status = jwk.GetBytes("priv", &raw_private_key);
  if (status.IsError()) {
    return status;
  }
  bssl::UniquePtr<EVP_PKEY> private_evp_pkey(EVP_PKEY_from_private_seed(
      alg, raw_private_key.data(), raw_private_key.size()));
  if (!private_evp_pkey) {
    return Status::DataError();
  }

  // Check the public key matches the private key by comparing the JWK's public
  // key to the JWK's private key, which ensures the public key generated from
  // the private key matches.
  if (!EVP_PKEY_cmp(private_evp_pkey.get(), public_evp_pkey.get())) {
    return Status::DataError();
  }

  return CreateWebCryptoPrivateKey(std::move(private_evp_pkey), key_algorithm,
                                   extractable, usages, key);
}

Status MlKemImplementation::ExportKeyRawPublic(
    const WebCryptoKey& key,
    std::vector<uint8_t>* buffer) const {
  if (key.GetType() != kWebCryptoKeyTypePublic) {
    return Status::ErrorUnexpectedKeyType();
  }

  size_t len = 0;
  if (!EVP_PKEY_get_raw_public_key(GetEVP_PKEY(key), nullptr, &len)) {
    return Status::OperationError();
  }
  buffer->resize(len);
  if (!EVP_PKEY_get_raw_public_key(GetEVP_PKEY(key), buffer->data(), &len)) {
    return Status::OperationError();
  }
  buffer->resize(len);

  return Status::Success();
}

Status MlKemImplementation::ExportKeyRawSeed(
    const WebCryptoKey& key,
    std::vector<uint8_t>* buffer) const {
  if (key.GetType() != kWebCryptoKeyTypePrivate) {
    return Status::ErrorUnexpectedKeyType();
  }

  size_t len = 0;
  if (!EVP_PKEY_get_private_seed(GetEVP_PKEY(key), nullptr, &len)) {
    return Status::OperationError();
  }
  buffer->resize(len);
  if (!EVP_PKEY_get_private_seed(GetEVP_PKEY(key), buffer->data(), &len)) {
    return Status::OperationError();
  }
  buffer->resize(len);

  return Status::Success();
}

Status MlKemImplementation::ExportKeyPkcs8(const WebCryptoKey& key,
                                           std::vector<uint8_t>* buffer) const {
  if (key.GetType() != kWebCryptoKeyTypePrivate) {
    return Status::ErrorUnexpectedKeyType();
  }
  *buffer = crypto::evp::PrivateKeyToBytes(GetEVP_PKEY(key));
  return Status::Success();
}

Status MlKemImplementation::ExportKeySpki(const WebCryptoKey& key,
                                          std::vector<uint8_t>* buffer) const {
  if (key.GetType() != kWebCryptoKeyTypePublic) {
    return Status::ErrorUnexpectedKeyType();
  }
  *buffer = crypto::evp::PublicKeyToBytes(GetEVP_PKEY(key));
  return Status::Success();
}

Status MlKemImplementation::ExportKeyJwk(const WebCryptoKey& key,
                                         std::vector<uint8_t>* buffer) const {
  EVP_PKEY* pkey = GetEVP_PKEY(key);
  size_t keylen = 0;
  if (!EVP_PKEY_get_raw_public_key(pkey, nullptr, &keylen)) {
    return Status::OperationError();
  }

  std::vector<uint8_t> raw_public_key(keylen);
  if (!EVP_PKEY_get_raw_public_key(pkey, raw_public_key.data(), &keylen)) {
    return Status::OperationError();
  }
  raw_public_key.resize(keylen);

  const char* jwk_alg = GetJwkAlg(key.Algorithm().Id());
  JwkWriter jwk(jwk_alg, key.Extractable(), key.Usages(), "AKP");

  jwk.SetBytes("pub", raw_public_key);
  if (key.GetType() == kWebCryptoKeyTypePrivate) {
    if (!EVP_PKEY_get_private_seed(pkey, nullptr, &keylen)) {
      return Status::OperationError();
    }

    std::vector<uint8_t> raw_private_key(keylen);
    if (!EVP_PKEY_get_private_seed(pkey, raw_private_key.data(), &keylen)) {
      return Status::OperationError();
    }
    raw_private_key.resize(keylen);

    jwk.SetBytes("priv", raw_private_key);
  }

  jwk.ToJson(buffer);
  return Status::Success();
}

Status MlKemImplementation::DeserializeKeyForClone(
    const WebCryptoKeyAlgorithm& algorithm,
    WebCryptoKeyType type,
    bool extractable,
    WebCryptoKeyUsageMask usages,
    base::span<const uint8_t> key_data,
    WebCryptoKey* key) const {
  WebCryptoAlgorithm import_algorithm =
      SynthesizeImportAlgorithmForClone(algorithm);

  Status status;

  switch (type) {
    case kWebCryptoKeyTypePublic:
      status =
          ImportKeySpki(key_data, import_algorithm, extractable, usages, key);
      break;
    case kWebCryptoKeyTypePrivate:
      status =
          ImportKeyPkcs8(key_data, import_algorithm, extractable, usages, key);
      break;
    default:
      return Status::ErrorUnexpected();
  }

  if (!status.IsSuccess()) {
    return status;
  }

  if (algorithm.Id() != key->Algorithm().Id()) {
    return Status::ErrorUnexpected();
  }

  if (type != key->GetType()) {
    return Status::ErrorUnexpected();
  }

  return Status::Success();
}

std::unique_ptr<AlgorithmImplementation> CreateMlKemImplementation() {
  return std::make_unique<MlKemImplementation>();
}

}  // namespace mitto::webcrypto
