// Copyright 2026 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: components/webcrypto/algorithms/mlkem768_x25519.cc

#include "mitto/webcrypto/algorithms/mlkem768_x25519.h"

#include <memory>
#include <utility>
#include <vector>

#include "base/containers/span.h"
#include "crypto/openssl_util.h"
#include "mitto/webcrypto/algorithms/asymmetric_key_util.h"
#include "mitto/webcrypto/algorithms/util.h"
#include "mitto/webcrypto/generate_key_result.h"
#include "mitto/webcrypto/jwk.h"
#include "mitto/webcrypto/key_handle.h"
#include "mitto/webcrypto/status.h"
#include "mitto/webcrypto/web_crypto_algorithm_params.h"
#include "mitto/webcrypto/web_crypto_key_algorithm.h"
#include "third_party/boringssl/src/include/openssl/evp.h"

namespace mitto::webcrypto {

namespace {

WebCryptoAlgorithm SynthesizeImportAlgorithmForClone(
    const WebCryptoKeyAlgorithm& algorithm) {
  return WebCryptoAlgorithm(algorithm.Id(), nullptr);
}

}  // namespace

Status MlKem768X25519Implementation::GenerateKey(
    const WebCryptoAlgorithm& algorithm,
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

  const EVP_PKEY_ALG* alg = EVP_pkey_xwing();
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

Status MlKem768X25519Implementation::ImportKey(
    WebCryptoKeyFormat format,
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
    case kWebCryptoKeyFormatJwk:
      return ImportKeyJwk(key_data, algorithm, extractable, usages, key);
    default:
      return Status::ErrorUnsupportedImportKeyFormat();
  }
}

Status MlKem768X25519Implementation::ExportKey(
    WebCryptoKeyFormat format,
    const WebCryptoKey& key,
    std::vector<uint8_t>* buffer) const {
  switch (format) {
    case kWebCryptoKeyFormatRawPublic:
      return ExportKeyRawPublic(key, buffer);
    case kWebCryptoKeyFormatRawSeed:
      return ExportKeyRawSeed(key, buffer);
    case kWebCryptoKeyFormatJwk:
      return ExportKeyJwk(key, buffer);
    default:
      return Status::ErrorUnsupportedExportKeyFormat();
  }
}

Status MlKem768X25519Implementation::GetPublicKey(
    const WebCryptoKey& key,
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

Status MlKem768X25519Implementation::Encapsulate(
    const WebCryptoAlgorithm& algorithm,
    const WebCryptoKey& encapsulation_key,
    std::vector<uint8_t>* out_shared_secret,
    std::vector<uint8_t>* out_ciphertext) const {
  if (encapsulation_key.GetType() != kWebCryptoKeyTypePublic) {
    return Status::ErrorUnexpectedKeyType();
  }

  crypto::OpenSSLErrStackTracer err_tracer(FROM_HERE);

  const EVP_KEM* kem = EVP_kem_xwing();
  out_ciphertext->resize(EVP_KEM_ciphertext_len(kem));
  out_shared_secret->resize(EVP_KEM_secret_len(kem));

  if (!EVP_KEM_encap(kem, out_ciphertext->data(), out_ciphertext->size(),
                     out_shared_secret->data(), out_shared_secret->size(),
                     GetEVP_PKEY(encapsulation_key))) {
    return Status::OperationError();
  }

  return Status::Success();
}

Status MlKem768X25519Implementation::Decapsulate(
    const WebCryptoAlgorithm& algorithm,
    const WebCryptoKey& decapsulation_key,
    base::span<const uint8_t> ciphertext,
    std::vector<uint8_t>* out_shared_secret) const {
  if (decapsulation_key.GetType() != kWebCryptoKeyTypePrivate) {
    return Status::ErrorUnexpectedKeyType();
  }

  crypto::OpenSSLErrStackTracer err_tracer(FROM_HERE);

  const EVP_KEM* kem = EVP_kem_xwing();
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

Status MlKem768X25519Implementation::SerializeKeyForClone(
    const WebCryptoKey& key,
    std::vector<uint8_t>* key_data) const {
  switch (key.GetType()) {
    case kWebCryptoKeyTypePublic:
      return ExportKeyRawPublic(key, key_data);
    case kWebCryptoKeyTypePrivate:
      return ExportKeyRawSeed(key, key_data);
    default:
      return Status::ErrorUnexpected();
  }
}

Status MlKem768X25519Implementation::DeserializeKeyForClone(
    const WebCryptoKeyAlgorithm& algorithm,
    WebCryptoKeyType type,
    bool extractable,
    WebCryptoKeyUsageMask usages,
    base::span<const uint8_t> key_data,
    WebCryptoKey* key) const {
  WebCryptoAlgorithm import_algorithm =
      SynthesizeImportAlgorithmForClone(algorithm);

  switch (type) {
    case kWebCryptoKeyTypePublic:
      return ImportKeyRawPublic(key_data, import_algorithm, extractable, usages,
                                key);
    case kWebCryptoKeyTypePrivate:
      return ImportKeyRawSeed(key_data, import_algorithm, extractable, usages,
                              key);
    default:
      return Status::ErrorUnexpected();
  }
}

Status MlKem768X25519Implementation::ImportKeyRawPublic(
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

  const EVP_PKEY_ALG* alg = EVP_pkey_xwing();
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

Status MlKem768X25519Implementation::ImportKeyRawSeed(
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

  const EVP_PKEY_ALG* alg = EVP_pkey_xwing();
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

Status MlKem768X25519Implementation::ExportKeyRawPublic(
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

Status MlKem768X25519Implementation::ExportKeyRawSeed(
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

Status MlKem768X25519Implementation::ImportKeyJwk(
    base::span<const uint8_t> key_data,
    const WebCryptoAlgorithm& algorithm,
    bool extractable,
    WebCryptoKeyUsageMask usages,
    WebCryptoKey* key) const {
  crypto::OpenSSLErrStackTracer err_tracer(FROM_HERE);
  JwkReader jwk;
  Status status =
      jwk.Init(key_data, extractable, usages, "AKP", "MLKEM768-X25519");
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
  const EVP_PKEY_ALG* alg = EVP_pkey_xwing();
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

Status MlKem768X25519Implementation::ExportKeyJwk(
    const WebCryptoKey& key,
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

  JwkWriter jwk("MLKEM768-X25519", key.Extractable(), key.Usages(), "AKP");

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

std::unique_ptr<AlgorithmImplementation> CreateMlKem768X25519Implementation() {
  return std::make_unique<MlKem768X25519Implementation>();
}

}  // namespace mitto::webcrypto
