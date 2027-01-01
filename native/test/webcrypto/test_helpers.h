// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Steps of the tests of the algorithms, whose data goes in and comes out in
// hexadecimal of lower case. What fails gives its error instead, as a script
// sees it: "DataError: AES key data must be 128 or 256 bits".
//
// Upstream: components/webcrypto/algorithms/test_helpers.h
// Upstream: components/webcrypto/algorithms/test_helpers.cc

#ifndef MITTO_TEST_WEBCRYPTO_TEST_HELPERS_H_
#define MITTO_TEST_WEBCRYPTO_TEST_HELPERS_H_

#include <stddef.h>
#include <stdint.h>

#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "base/containers/span.h"
#include "mitto/webcrypto/status.h"
#include "mitto/webcrypto/web_crypto_algorithm.h"
#include "mitto/webcrypto/web_crypto_key.h"

namespace mitto::webcrypto {

// "Success", or the name of the error and its message.
std::string StatusToString(const Status& status);

std::vector<uint8_t> HexStringToBytes(std::string_view hex);

// `input` with a bit in its middle turned, or a byte for one without any.
std::vector<uint8_t> Corrupted(const std::vector<uint8_t>& input);
std::string CorruptedHex(std::string_view hex);

// An algorithm without params.
WebCryptoAlgorithm CreateAlgorithm(WebCryptoAlgorithmId id);
WebCryptoAlgorithm CreateAesKeyGenAlgorithm(WebCryptoAlgorithmId id,
                                            uint16_t length_bits);
WebCryptoAlgorithm CreateHmacImportAlgorithm(
    WebCryptoAlgorithmId hash,
    std::optional<unsigned> length_bits = std::nullopt);

WebCryptoAlgorithm CreateRsaHashedImportAlgorithm(WebCryptoAlgorithmId id,
                                                  WebCryptoAlgorithmId hash);
WebCryptoAlgorithm CreateRsaHashedKeyGenAlgorithm(
    WebCryptoAlgorithmId id,
    WebCryptoAlgorithmId hash,
    unsigned modulus_length_bits,
    std::string_view public_exponent = "010001");
WebCryptoAlgorithm CreateEcImportAlgorithm(WebCryptoAlgorithmId id,
                                           WebCryptoNamedCurve named_curve);
WebCryptoAlgorithm CreateEcKeyGenAlgorithm(WebCryptoAlgorithmId id,
                                           WebCryptoNamedCurve named_curve);

// Each of these takes a `key` to put the new key into, or none.
std::string ImportKeyStatus(WebCryptoKeyFormat format,
                            base::span<const uint8_t> key_data,
                            const WebCryptoAlgorithm& algorithm,
                            bool extractable,
                            WebCryptoKeyUsageMask usages,
                            WebCryptoKey* key = nullptr);
std::string ImportJwkStatus(std::string_view jwk,
                            const WebCryptoAlgorithm& algorithm,
                            bool extractable,
                            WebCryptoKeyUsageMask usages,
                            WebCryptoKey* key = nullptr);
std::string GenerateSecretKeyStatus(const WebCryptoAlgorithm& algorithm,
                                    WebCryptoKeyUsageMask usages,
                                    WebCryptoKey* key = nullptr);
std::string GenerateKeyPairStatus(const WebCryptoAlgorithm& algorithm,
                                  bool extractable,
                                  WebCryptoKeyUsageMask usages,
                                  WebCryptoKey* public_key = nullptr,
                                  WebCryptoKey* private_key = nullptr);
std::string UnwrapKeyStatus(WebCryptoKeyFormat format,
                            std::string_view wrapped_key,
                            const WebCryptoKey& wrapping_key,
                            const WebCryptoAlgorithm& wrapping_algorithm,
                            const WebCryptoAlgorithm& algorithm,
                            WebCryptoKeyUsageMask usages,
                            WebCryptoKey* key = nullptr);

// An extractable secret key of the bytes of `hex`, which the test needs.
WebCryptoKey ImportRawKey(std::string_view hex,
                          const WebCryptoAlgorithm& algorithm,
                          WebCryptoKeyUsageMask usages);
std::string ExportRawKey(const WebCryptoKey& key);
std::string ExportKeyStatus(WebCryptoKeyFormat format, const WebCryptoKey& key);

// An extractable key of `data`, which the test needs: hexadecimal, or the text
// of a JWK.
WebCryptoKey ImportKeyOf(WebCryptoKeyFormat format,
                         std::string_view data,
                         const WebCryptoAlgorithm& algorithm,
                         WebCryptoKeyUsageMask usages);
// The same of `key`, or the error.
std::string ExportKeyAs(WebCryptoKeyFormat format, const WebCryptoKey& key);

std::string EncryptHex(const WebCryptoAlgorithm& algorithm,
                       const WebCryptoKey& key,
                       std::string_view plaintext);
std::string DecryptHex(const WebCryptoAlgorithm& algorithm,
                       const WebCryptoKey& key,
                       std::string_view ciphertext);
std::string SignHex(const WebCryptoAlgorithm& algorithm,
                    const WebCryptoKey& key,
                    std::string_view data);
// "true" or "false".
std::string VerifyHex(const WebCryptoAlgorithm& algorithm,
                      const WebCryptoKey& key,
                      std::string_view signature,
                      std::string_view data);
std::string WrapKeyHex(WebCryptoKeyFormat format,
                       const WebCryptoKey& key,
                       const WebCryptoKey& wrapping_key,
                       const WebCryptoAlgorithm& wrapping_algorithm);
std::string DeriveKeyStatus(const WebCryptoAlgorithm& algorithm,
                            const WebCryptoKey& base_key,
                            const WebCryptoAlgorithm& import_algorithm,
                            const WebCryptoAlgorithm& key_length_algorithm,
                            WebCryptoKeyUsageMask usages,
                            WebCryptoKey* key = nullptr);
std::string DeriveBitsHex(const WebCryptoAlgorithm& algorithm,
                          const WebCryptoKey& base_key,
                          std::optional<unsigned> length_bits);

// Exports a key of `bytes` bytes as a JWK, whose whole text has `alg` and the
// members of "key_ops" in `key_ops`, and imports that again.
void ImportExportJwkSymmetricKey(size_t bytes,
                                 const WebCryptoAlgorithm& import_algorithm,
                                 WebCryptoKeyUsageMask usages,
                                 std::string_view key_ops,
                                 std::string_view alg);

}  // namespace mitto::webcrypto

#endif  // MITTO_TEST_WEBCRYPTO_TEST_HELPERS_H_
