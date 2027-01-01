// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The operations of the Web Cryptography API, each run at once on the thread
// that calls it.
//
// Upstream: components/webcrypto/algorithm_dispatch.h

#ifndef MITTO_WEBCRYPTO_ALGORITHM_DISPATCH_H_
#define MITTO_WEBCRYPTO_ALGORITHM_DISPATCH_H_

#include <stdint.h>

#include <optional>
#include <vector>

#include "base/containers/span.h"
#include "mitto/webcrypto/web_crypto_algorithm.h"
#include "mitto/webcrypto/web_crypto_key.h"

namespace mitto::webcrypto {

class EncapsulateBitsResult;
class EncapsulateKeyResult;
class GenerateKeyResult;
class Status;
class WebCryptoKeyAlgorithm;

// These functions provide an entry point for synchronous webcrypto operations.
//
// The inputs to these methods come from the DOM, whose validations can be
// assumed:
//
//   * The algorithm parameters are consistent with the algorithm
//   * The key contains the required usage for the operation

Status Encrypt(const WebCryptoAlgorithm& algorithm,
               const WebCryptoKey& key,
               base::span<const uint8_t> data,
               std::vector<uint8_t>* buffer);

Status Decrypt(const WebCryptoAlgorithm& algorithm,
               const WebCryptoKey& key,
               base::span<const uint8_t> data,
               std::vector<uint8_t>* buffer);

Status Digest(const WebCryptoAlgorithm& algorithm,
              base::span<const uint8_t> data,
              std::vector<uint8_t>* buffer);

Status GenerateKey(const WebCryptoAlgorithm& algorithm,
                   bool extractable,
                   WebCryptoKeyUsageMask usages,
                   GenerateKeyResult* result);

Status ImportKey(WebCryptoKeyFormat format,
                 base::span<const uint8_t> key_data,
                 const WebCryptoAlgorithm& algorithm,
                 bool extractable,
                 WebCryptoKeyUsageMask usages,
                 WebCryptoKey* key);

Status ExportKey(WebCryptoKeyFormat format,
                 const WebCryptoKey& key,
                 std::vector<uint8_t>* buffer);

Status Sign(const WebCryptoAlgorithm& algorithm,
            const WebCryptoKey& key,
            base::span<const uint8_t> data,
            std::vector<uint8_t>* buffer);

Status Verify(const WebCryptoAlgorithm& algorithm,
              const WebCryptoKey& key,
              base::span<const uint8_t> signature,
              base::span<const uint8_t> data,
              bool* signature_match);

Status WrapKey(WebCryptoKeyFormat format,
               const WebCryptoKey& key_to_wrap,
               const WebCryptoKey& wrapping_key,
               const WebCryptoAlgorithm& wrapping_algorithm,
               std::vector<uint8_t>* buffer);

Status UnwrapKey(WebCryptoKeyFormat format,
                 base::span<const uint8_t> wrapped_key_data,
                 const WebCryptoKey& wrapping_key,
                 const WebCryptoAlgorithm& wrapping_algorithm,
                 const WebCryptoAlgorithm& algorithm,
                 bool extractable,
                 WebCryptoKeyUsageMask usages,
                 WebCryptoKey* key);

Status DeriveBits(const WebCryptoAlgorithm& algorithm,
                  const WebCryptoKey& base_key,
                  std::optional<unsigned int> length_bits,
                  std::vector<uint8_t>* derived_bytes);

// Derives a key by calling the underlying deriveBits/getKeyLength/importKey
// operations.
//
// Note that whereas the WebCrypto spec uses a single "derivedKeyType"
// AlgorithmIdentifier in its specification of deriveKey(), here two separate
// AlgorithmIdentifiers are used:
//
//   * |import_algorithm|  -- The parameters required by the derived key's
//                            "importKey" operation.
//
//   * |key_length_algorithm| -- The parameters required by the derived key's
//                               "get key length" operation.
//
// WebCryptoAlgorithm is not a flexible type like AlgorithmIdentifier (it cannot
// be easily re-interpreted as a different parameter type).
//
// Therefore being provided with separate parameter types for the import
// parameters and the key length parameters simplifies passing the right
// parameters onto ImportKey() and GetKeyLength() respectively.
Status DeriveKey(const WebCryptoAlgorithm& algorithm,
                 const WebCryptoKey& base_key,
                 const WebCryptoAlgorithm& import_algorithm,
                 const WebCryptoAlgorithm& key_length_algorithm,
                 bool extractable,
                 WebCryptoKeyUsageMask usages,
                 WebCryptoKey* derived_key);

// Encapsulate and Decapsulate functions are implemented by calling the
// underlying encapsulate/decapsulate/importKey operations, as per the spec
// (https://wicg.github.io/webcrypto-modern-algos/).
Status EncapsulateKey(const WebCryptoAlgorithm& algorithm,
                      const WebCryptoKey& encapsulation_key,
                      const WebCryptoAlgorithm& shared_key_algorithm,
                      bool extractable,
                      WebCryptoKeyUsageMask usages,
                      EncapsulateKeyResult* result);

Status EncapsulateBits(const WebCryptoAlgorithm& algorithm,
                       const WebCryptoKey& encapsulation_key,
                       EncapsulateBitsResult* result);

Status DecapsulateKey(const WebCryptoAlgorithm& algorithm,
                      const WebCryptoKey& decapsulation_key,
                      base::span<const uint8_t> ciphertext,
                      const WebCryptoAlgorithm& shared_key_algorithm,
                      bool extractable,
                      WebCryptoKeyUsageMask usages,
                      WebCryptoKey* shared_key);

Status DecapsulateBits(const WebCryptoAlgorithm& algorithm,
                       const WebCryptoKey& decapsulation_key,
                       base::span<const uint8_t> ciphertext,
                       std::vector<uint8_t>* shared_bits);

Status GetPublicKey(const WebCryptoKey& key,
                    WebCryptoKeyUsageMask usages,
                    WebCryptoKey* public_key);

bool SerializeKeyForClone(const WebCryptoKey& key,
                          std::vector<uint8_t>* key_data);

bool DeserializeKeyForClone(const WebCryptoKeyAlgorithm& algorithm,
                            WebCryptoKeyType type,
                            bool extractable,
                            WebCryptoKeyUsageMask usages,
                            base::span<const uint8_t> key_data,
                            WebCryptoKey* key);

bool Supports(WebCryptoOperation op,
              const WebCryptoAlgorithm& algorithm,
              std::optional<unsigned int> length_bits);

Status GetKeyLength(const WebCryptoAlgorithm& key_length_algorithm,
                    std::optional<unsigned int>* length_bits);

}  // namespace mitto::webcrypto

#endif  // MITTO_WEBCRYPTO_ALGORITHM_DISPATCH_H_
