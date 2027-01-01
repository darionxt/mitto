// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: components/webcrypto/algorithms/aes_gcm.cc

#include <stddef.h>
#include <stdint.h>

#include <memory>
#include <vector>

#include "crypto/openssl_util.h"
#include "mitto/webcrypto/algorithms/aes.h"
#include "mitto/webcrypto/algorithms/util.h"
#include "mitto/webcrypto/key_handle.h"
#include "mitto/webcrypto/status.h"
#include "mitto/webcrypto/web_crypto_algorithm_params.h"
#include "third_party/boringssl/src/include/openssl/aead.h"

namespace mitto::webcrypto {

namespace {

const EVP_AEAD* GetAesGcmAlgorithmFromKeySize(size_t key_size_bytes) {
  switch (key_size_bytes) {
    case 16:
      return EVP_aead_aes_128_gcm();
    case 32:
      return EVP_aead_aes_256_gcm();
    default:
      return nullptr;
  }
}

bool TagLengthValid(unsigned int tag_length_bits) {
  return tag_length_bits == 32 || tag_length_bits == 64 ||
         tag_length_bits == 96 || tag_length_bits == 104 ||
         tag_length_bits == 112 || tag_length_bits == 120 ||
         tag_length_bits == 128;
}

Status AesGcmEncryptDecrypt(EncryptOrDecrypt mode,
                            const WebCryptoAlgorithm& algorithm,
                            const WebCryptoKey& key,
                            base::span<const uint8_t> data,
                            std::vector<uint8_t>* buffer) {
  const std::vector<uint8_t>& raw_key = GetSymmetricKeyData(key);
  const WebCryptoAeadParams* params = algorithm.AeadParams();

  // The WebCrypto spec defines the default value for the tag length, as well as
  // the allowed values for tag length.
  unsigned int tag_length_bits = 128;
  if (params->HasTagLengthBits()) {
    tag_length_bits = params->OptionalTagLengthBits();
    if (!TagLengthValid(tag_length_bits)) {
      return Status::ErrorInvalidAesGcmTagLength();
    }
  }

  return AeadEncryptDecrypt(mode, raw_key, data, tag_length_bits / 8,
                            params->Iv(), params->OptionalAdditionalData(),
                            GetAesGcmAlgorithmFromKeySize(raw_key.size()),
                            buffer);
}

class AesGcmImplementation : public AesAlgorithm {
 public:
  AesGcmImplementation() : AesAlgorithm("GCM") {}

  Status Encrypt(const WebCryptoAlgorithm& algorithm,
                 const WebCryptoKey& key,
                 base::span<const uint8_t> data,
                 std::vector<uint8_t>* buffer) const override {
    return AesGcmEncryptDecrypt(ENCRYPT, algorithm, key, data, buffer);
  }

  Status Decrypt(const WebCryptoAlgorithm& algorithm,
                 const WebCryptoKey& key,
                 base::span<const uint8_t> data,
                 std::vector<uint8_t>* buffer) const override {
    return AesGcmEncryptDecrypt(DECRYPT, algorithm, key, data, buffer);
  }

  bool Supports(WebCryptoOperation op,
                const WebCryptoAlgorithm& algorithm,
                std::optional<unsigned int> length_bits) const override {
    if (op == kWebCryptoOperationEncrypt || op == kWebCryptoOperationDecrypt) {
      const WebCryptoAeadParams* params = algorithm.AeadParams();
      unsigned int tag_length_bits = 128;
      if (params->HasTagLengthBits()) {
        tag_length_bits = params->OptionalTagLengthBits();
      }
      return TagLengthValid(tag_length_bits);
    } else {
      return AesAlgorithm::Supports(op, algorithm, length_bits);
    }
  }
};

}  // namespace

std::unique_ptr<AlgorithmImplementation> CreateAesGcmImplementation() {
  return std::make_unique<AesGcmImplementation>();
}

}  // namespace mitto::webcrypto
