// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: components/webcrypto/algorithms/rsa_oaep.cc

#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include <memory>
#include <vector>

#include "base/containers/span.h"
#include "crypto/openssl_util.h"
#include "mitto/webcrypto/algorithms/rsa.h"
#include "mitto/webcrypto/algorithms/util.h"
#include "mitto/webcrypto/key_handle.h"
#include "mitto/webcrypto/status.h"
#include "mitto/webcrypto/web_crypto_algorithm_params.h"
#include "mitto/webcrypto/web_crypto_key_algorithm.h"
#include "third_party/boringssl/src/include/openssl/evp.h"
#include "third_party/boringssl/src/include/openssl/mem.h"
#include "third_party/boringssl/src/include/openssl/rsa.h"

namespace mitto::webcrypto {

namespace {

typedef int (*InitFunc)(EVP_PKEY_CTX* ctx);
typedef int (*EncryptDecryptFunc)(EVP_PKEY_CTX* ctx,
                                  unsigned char* out,
                                  size_t* outlen,
                                  const unsigned char* in,
                                  size_t inlen);

// Helper for doing either RSA-OAEP encryption or decryption.
//
// To encrypt call with:
//   init_func=EVP_PKEY_encrypt_init, encrypt_decrypt_func=EVP_PKEY_encrypt
//
// To decrypt call with:
//   init_func=EVP_PKEY_decrypt_init, encrypt_decrypt_func=EVP_PKEY_decrypt
Status CommonEncryptDecrypt(InitFunc init_func,
                            EncryptDecryptFunc encrypt_decrypt_func,
                            const WebCryptoAlgorithm& algorithm,
                            const WebCryptoKey& key,
                            base::span<const uint8_t> data,
                            std::vector<uint8_t>* buffer) {
  crypto::OpenSSLErrStackTracer err_tracer(FROM_HERE);

  EVP_PKEY* pkey = GetEVP_PKEY(key);
  const EVP_MD* digest =
      GetDigest(key.Algorithm().RsaHashedParams()->GetHash());
  if (!digest) {
    return Status::ErrorUnsupported();
  }

  bssl::UniquePtr<EVP_PKEY_CTX> ctx(EVP_PKEY_CTX_new(pkey, nullptr));

  if (!init_func(ctx.get()) ||
      !EVP_PKEY_CTX_set_rsa_padding(ctx.get(), RSA_PKCS1_OAEP_PADDING) ||
      !EVP_PKEY_CTX_set_rsa_oaep_md(ctx.get(), digest) ||
      !EVP_PKEY_CTX_set_rsa_mgf1_md(ctx.get(), digest)) {
    return Status::OperationError();
  }

  const std::vector<uint8_t>& label =
      algorithm.RsaOaepParams()->OptionalLabel();

  if (label.size()) {
    // Make a copy of the label, since the ctx takes ownership of it when
    // calling set0_rsa_oaep_label().
    bssl::UniquePtr<uint8_t> label_copy(
        static_cast<uint8_t*>(OPENSSL_memdup(label.data(), label.size())));

    if (1 != EVP_PKEY_CTX_set0_rsa_oaep_label(ctx.get(), label_copy.release(),
                                              label.size())) {
      return Status::OperationError();
    }
  }

  // Determine the maximum length of the output.
  size_t outlen = 0;
  if (!encrypt_decrypt_func(ctx.get(), nullptr, &outlen, data.data(),
                            data.size())) {
    return Status::OperationError();
  }
  buffer->resize(outlen);

  // Do the actual encryption/decryption.
  if (!encrypt_decrypt_func(ctx.get(), buffer->data(), &outlen, data.data(),
                            data.size())) {
    return Status::OperationError();
  }
  buffer->resize(outlen);

  return Status::Success();
}

class RsaOaepImplementation : public RsaHashedAlgorithm {
 public:
  RsaOaepImplementation()
      : RsaHashedAlgorithm(
            kWebCryptoKeyUsageEncrypt | kWebCryptoKeyUsageWrapKey,
            kWebCryptoKeyUsageDecrypt | kWebCryptoKeyUsageUnwrapKey) {}

  const char* GetJwkAlgorithm(const WebCryptoAlgorithmId hash) const override {
    switch (hash) {
      case kWebCryptoAlgorithmIdSha1:
        return "RSA-OAEP";
      case kWebCryptoAlgorithmIdSha256:
        return "RSA-OAEP-256";
      case kWebCryptoAlgorithmIdSha384:
        return "RSA-OAEP-384";
      case kWebCryptoAlgorithmIdSha512:
        return "RSA-OAEP-512";
      default:
        return nullptr;
    }
  }

  Status Encrypt(const WebCryptoAlgorithm& algorithm,
                 const WebCryptoKey& key,
                 base::span<const uint8_t> data,
                 std::vector<uint8_t>* buffer) const override {
    if (key.GetType() != kWebCryptoKeyTypePublic) {
      return Status::ErrorUnexpectedKeyType();
    }

    return CommonEncryptDecrypt(EVP_PKEY_encrypt_init, EVP_PKEY_encrypt,
                                algorithm, key, data, buffer);
  }

  Status Decrypt(const WebCryptoAlgorithm& algorithm,
                 const WebCryptoKey& key,
                 base::span<const uint8_t> data,
                 std::vector<uint8_t>* buffer) const override {
    if (key.GetType() != kWebCryptoKeyTypePrivate) {
      return Status::ErrorUnexpectedKeyType();
    }

    return CommonEncryptDecrypt(EVP_PKEY_decrypt_init, EVP_PKEY_decrypt,
                                algorithm, key, data, buffer);
  }

  bool Supports(WebCryptoOperation op,
                const WebCryptoAlgorithm& algorithm,
                std::optional<unsigned int> length_bits) const override {
    // Hash algorithm already checked earlier when algorithm is parsed.
    return (op == kWebCryptoOperationEncrypt) ||
           (op == kWebCryptoOperationDecrypt) ||
           RsaHashedAlgorithm::Supports(op, algorithm, length_bits);
  }
};

}  // namespace

std::unique_ptr<AlgorithmImplementation> CreateRsaOaepImplementation() {
  return std::make_unique<RsaOaepImplementation>();
}

}  // namespace mitto::webcrypto
