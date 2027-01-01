// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The entry points of the DOM's SubtleCrypto: each runs its operation and
// completes the result, before it returns but for PBKDF2.
//
// Upstream: components/webcrypto/webcrypto_impl.h

#ifndef MITTO_WEBCRYPTO_WEBCRYPTO_IMPL_H_
#define MITTO_WEBCRYPTO_WEBCRYPTO_IMPL_H_

#include <stdint.h>

#include <optional>
#include <vector>

#include "base/containers/span.h"
#include "base/memory/scoped_refptr.h"
#include "mitto/webcrypto/web_crypto_algorithm.h"
#include "mitto/webcrypto/web_crypto_key.h"

namespace base {
class SingleThreadTaskRunner;
}  // namespace base

namespace mitto::webcrypto {

class WebCryptoResult;

// WebCryptoImpl is threadsafe, and holds nothing.
class WebCryptoImpl {
 public:
  WebCryptoImpl() = delete;

  static void Encrypt(const WebCryptoAlgorithm& algorithm,
                      const WebCryptoKey& key,
                      const std::vector<uint8_t>& data,
                      WebCryptoResult result);
  static void Decrypt(const WebCryptoAlgorithm& algorithm,
                      const WebCryptoKey& key,
                      const std::vector<uint8_t>& data,
                      WebCryptoResult result);
  static void Digest(const WebCryptoAlgorithm& algorithm,
                     const std::vector<uint8_t>& data,
                     WebCryptoResult result);
  // `task_runner` takes the result of what runs on the crypto thread.
  static void GenerateKey(
      const WebCryptoAlgorithm& algorithm,
      bool extractable,
      WebCryptoKeyUsageMask usages,
      WebCryptoResult result,
      scoped_refptr<base::SingleThreadTaskRunner> task_runner);
  static void ImportKey(WebCryptoKeyFormat format,
                        const std::vector<uint8_t>& key_data,
                        const WebCryptoAlgorithm& algorithm,
                        bool extractable,
                        WebCryptoKeyUsageMask usages,
                        WebCryptoResult result);
  static void ExportKey(WebCryptoKeyFormat format,
                        const WebCryptoKey& key,
                        WebCryptoResult result);
  static void Sign(const WebCryptoAlgorithm& algorithm,
                   const WebCryptoKey& key,
                   const std::vector<uint8_t>& data,
                   WebCryptoResult result);
  static void VerifySignature(const WebCryptoAlgorithm& algorithm,
                              const WebCryptoKey& key,
                              const std::vector<uint8_t>& signature,
                              const std::vector<uint8_t>& data,
                              WebCryptoResult result);
  static void WrapKey(WebCryptoKeyFormat format,
                      const WebCryptoKey& key,
                      const WebCryptoKey& wrapping_key,
                      const WebCryptoAlgorithm& wrap_algorithm,
                      WebCryptoResult result);
  static void UnwrapKey(WebCryptoKeyFormat format,
                        const std::vector<uint8_t>& wrapped_key,
                        const WebCryptoKey& wrapping_key,
                        const WebCryptoAlgorithm& unwrap_algorithm,
                        const WebCryptoAlgorithm& unwrapped_key_algorithm,
                        bool extractable,
                        WebCryptoKeyUsageMask usages,
                        WebCryptoResult result);
  // These two run PBKDF2 on a thread of its own, which hands the result to
  // `task_runner`, a runner of the thread that called.
  static void DeriveBits(
      const WebCryptoAlgorithm& algorithm,
      const WebCryptoKey& base_key,
      std::optional<unsigned int> length_bits,
      WebCryptoResult result,
      scoped_refptr<base::SingleThreadTaskRunner> task_runner);
  static void DeriveKey(
      const WebCryptoAlgorithm& algorithm,
      const WebCryptoKey& base_key,
      const WebCryptoAlgorithm& import_algorithm,
      const WebCryptoAlgorithm& key_length_algorithm,
      bool extractable,
      WebCryptoKeyUsageMask usages,
      WebCryptoResult result,
      scoped_refptr<base::SingleThreadTaskRunner> task_runner);

  static void EncapsulateKey(const WebCryptoAlgorithm& encapsulation_algorithm,
                             const WebCryptoKey& encapsulation_key,
                             const WebCryptoAlgorithm& shared_key_algorithm,
                             bool extractable,
                             WebCryptoKeyUsageMask usages,
                             WebCryptoResult result);
  static void EncapsulateBits(const WebCryptoAlgorithm& encapsulation_algorithm,
                              const WebCryptoKey& encapsulation_key,
                              WebCryptoResult result);
  static void DecapsulateKey(const WebCryptoAlgorithm& decapsulation_algorithm,
                             const WebCryptoKey& decapsulation_key,
                             const std::vector<uint8_t>& ciphertext,
                             const WebCryptoAlgorithm& shared_key_algorithm,
                             bool extractable,
                             WebCryptoKeyUsageMask usages,
                             WebCryptoResult result);
  static void DecapsulateBits(const WebCryptoAlgorithm& decapsulation_algorithm,
                              const WebCryptoKey& decapsulation_key,
                              const std::vector<uint8_t>& ciphertext,
                              WebCryptoResult result);
  static void GetPublicKey(const WebCryptoKey& key,
                           WebCryptoKeyUsageMask usages,
                           WebCryptoResult result);

  static bool Supports(WebCryptoOperation op,
                       const WebCryptoAlgorithm& algorithm,
                       std::optional<unsigned int> length_bits);
  // Returns false if there was an error getting the key length.
  static bool GetKeyLength(const WebCryptoAlgorithm& key_length_algorithm,
                           std::optional<unsigned int>* length_bits);

  // The key data of a structured clone, whose reader takes any bytes. Each
  // returns false on failure, and both run on any thread.
  static bool SerializeKeyForClone(const WebCryptoKey& key,
                                   std::vector<uint8_t>& key_data);
  static bool DeserializeKeyForClone(const WebCryptoKeyAlgorithm& algorithm,
                                     WebCryptoKeyType type,
                                     bool extractable,
                                     WebCryptoKeyUsageMask usages,
                                     base::span<const uint8_t> key_data,
                                     WebCryptoKey& key);
};

}  // namespace mitto::webcrypto

#endif  // MITTO_WEBCRYPTO_WEBCRYPTO_IMPL_H_
