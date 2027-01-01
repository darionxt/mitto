// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The steps of the algorithms' tests.
//
// Upstream: components/webcrypto/algorithms/test_helpers.cc

#include "mitto/test/webcrypto/test_helpers.h"

#include <memory>
#include <utility>

#include "base/base64url.h"
#include "base/containers/span.h"
#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/string_view_util.h"
#include "mitto/test/unit_test.h"
#include "mitto/webcrypto/algorithm_dispatch.h"
#include "mitto/webcrypto/generate_key_result.h"
#include "mitto/webcrypto/web_crypto_algorithm_params.h"
#include "mitto/webcrypto/web_crypto_key_algorithm.h"
#include "mitto/webcrypto/web_crypto_result.h"

namespace mitto::webcrypto {

namespace {

std::string_view NameOf(WebCryptoErrorType type) {
  switch (type) {
    case kWebCryptoErrorTypeType:
      return "TypeError";
    case kWebCryptoErrorTypeNotSupported:
      return "NotSupportedError";
    case kWebCryptoErrorTypeSyntax:
      return "SyntaxError";
    case kWebCryptoErrorTypeInvalidAccess:
      return "InvalidAccessError";
    case kWebCryptoErrorTypeData:
      return "DataError";
    case kWebCryptoErrorTypeOperation:
      return "OperationError";
  }
}

// What an operation gave: its `output`, or the error of `status`.
std::string OutcomeOf(const Status& status,
                      const std::vector<uint8_t>& output) {
  return status.IsSuccess() ? base::HexEncodeLower(output)
                            : StatusToString(status);
}

// `key`, or `unused` for a test that wants none.
WebCryptoKey* KeyOr(WebCryptoKey* key, WebCryptoKey& unused) {
  return key ? key : &unused;
}

}  // namespace

std::string StatusToString(const Status& status) {
  if (status.IsSuccess()) {
    return "Success";
  }
  if (status.error_details().empty()) {
    return std::string(NameOf(status.error_type()));
  }
  return base::StrCat(
      {NameOf(status.error_type()), ": ", status.error_details()});
}

std::vector<uint8_t> HexStringToBytes(std::string_view hex) {
  std::vector<uint8_t> bytes;
  EXPECT_TRUE(hex.empty() || base::HexStringToBytes(hex, &bytes));
  return bytes;
}

std::vector<uint8_t> Corrupted(const std::vector<uint8_t>& input) {
  std::vector<uint8_t> corrupted_data(input);
  if (corrupted_data.empty()) {
    corrupted_data.push_back(0);
  }
  corrupted_data[corrupted_data.size() / 2] ^= 0x01;
  return corrupted_data;
}

std::string CorruptedHex(std::string_view hex) {
  return base::HexEncodeLower(Corrupted(HexStringToBytes(hex)));
}

WebCryptoAlgorithm CreateAlgorithm(WebCryptoAlgorithmId id) {
  return WebCryptoAlgorithm(id, nullptr);
}

WebCryptoAlgorithm CreateAesKeyGenAlgorithm(WebCryptoAlgorithmId id,
                                            uint16_t length_bits) {
  return WebCryptoAlgorithm(
      id, std::make_unique<WebCryptoAesKeyGenParams>(length_bits));
}

WebCryptoAlgorithm CreateHmacImportAlgorithm(
    WebCryptoAlgorithmId hash,
    std::optional<unsigned> length_bits) {
  return WebCryptoAlgorithm(kWebCryptoAlgorithmIdHmac,
                            std::make_unique<WebCryptoHmacImportParams>(
                                CreateAlgorithm(hash), length_bits.has_value(),
                                length_bits.value_or(0)));
}

WebCryptoAlgorithm CreateRsaHashedImportAlgorithm(WebCryptoAlgorithmId id,
                                                  WebCryptoAlgorithmId hash) {
  return WebCryptoAlgorithm(
      id,
      std::make_unique<WebCryptoRsaHashedImportParams>(CreateAlgorithm(hash)));
}

WebCryptoAlgorithm CreateRsaHashedKeyGenAlgorithm(
    WebCryptoAlgorithmId id,
    WebCryptoAlgorithmId hash,
    unsigned modulus_length_bits,
    std::string_view public_exponent) {
  return WebCryptoAlgorithm(id,
                            std::make_unique<WebCryptoRsaHashedKeyGenParams>(
                                CreateAlgorithm(hash), modulus_length_bits,
                                HexStringToBytes(public_exponent)));
}

WebCryptoAlgorithm CreateEcImportAlgorithm(WebCryptoAlgorithmId id,
                                           WebCryptoNamedCurve named_curve) {
  return WebCryptoAlgorithm(
      id, std::make_unique<WebCryptoEcKeyImportParams>(named_curve));
}

WebCryptoAlgorithm CreateEcKeyGenAlgorithm(WebCryptoAlgorithmId id,
                                           WebCryptoNamedCurve named_curve) {
  return WebCryptoAlgorithm(
      id, std::make_unique<WebCryptoEcKeyGenParams>(named_curve));
}

std::string ImportKeyStatus(WebCryptoKeyFormat format,
                            base::span<const uint8_t> key_data,
                            const WebCryptoAlgorithm& algorithm,
                            bool extractable,
                            WebCryptoKeyUsageMask usages,
                            WebCryptoKey* key) {
  WebCryptoKey unused;
  return StatusToString(ImportKey(format, key_data, algorithm, extractable,
                                  usages, KeyOr(key, unused)));
}

std::string ImportJwkStatus(std::string_view jwk,
                            const WebCryptoAlgorithm& algorithm,
                            bool extractable,
                            WebCryptoKeyUsageMask usages,
                            WebCryptoKey* key) {
  return ImportKeyStatus(kWebCryptoKeyFormatJwk, base::as_byte_span(jwk),
                         algorithm, extractable, usages, key);
}

std::string GenerateSecretKeyStatus(const WebCryptoAlgorithm& algorithm,
                                    WebCryptoKeyUsageMask usages,
                                    WebCryptoKey* key) {
  GenerateKeyResult result;
  const Status status =
      GenerateKey(algorithm, /*extractable=*/true, usages, &result);
  if (status.IsSuccess()) {
    EXPECT_TRUE(result.type() == GenerateKeyResult::TYPE_SECRET_KEY);
    if (key) {
      *key = result.secret_key();
    }
  }
  return StatusToString(status);
}

std::string GenerateKeyPairStatus(const WebCryptoAlgorithm& algorithm,
                                  bool extractable,
                                  WebCryptoKeyUsageMask usages,
                                  WebCryptoKey* public_key,
                                  WebCryptoKey* private_key) {
  GenerateKeyResult result;
  const Status status = GenerateKey(algorithm, extractable, usages, &result);
  if (status.IsSuccess()) {
    EXPECT_TRUE(result.type() ==
                GenerateKeyResult::TYPE_PUBLIC_PRIVATE_KEY_PAIR);
    if (public_key) {
      *public_key = result.public_key();
    }
    if (private_key) {
      *private_key = result.private_key();
    }
  }
  return StatusToString(status);
}

std::string UnwrapKeyStatus(WebCryptoKeyFormat format,
                            std::string_view wrapped_key,
                            const WebCryptoKey& wrapping_key,
                            const WebCryptoAlgorithm& wrapping_algorithm,
                            const WebCryptoAlgorithm& algorithm,
                            WebCryptoKeyUsageMask usages,
                            WebCryptoKey* key) {
  WebCryptoKey unused;
  return StatusToString(UnwrapKey(
      format, HexStringToBytes(wrapped_key), wrapping_key, wrapping_algorithm,
      algorithm, /*extractable=*/true, usages, KeyOr(key, unused)));
}

WebCryptoKey ImportRawKey(std::string_view hex,
                          const WebCryptoAlgorithm& algorithm,
                          WebCryptoKeyUsageMask usages) {
  WebCryptoKey key;
  EXPECT_EQ("Success",
            ImportKeyStatus(kWebCryptoKeyFormatRawSecret, HexStringToBytes(hex),
                            algorithm, /*extractable=*/true, usages, &key));
  EXPECT_EQ(kWebCryptoKeyTypeSecret, key.GetType());
  EXPECT_EQ(algorithm.Id(), key.Algorithm().Id());
  EXPECT_TRUE(key.Extractable());
  EXPECT_EQ(usages, key.Usages());
  return key;
}

std::string ExportRawKey(const WebCryptoKey& key) {
  std::vector<uint8_t> output;
  const Status status = ExportKey(kWebCryptoKeyFormatRawSecret, key, &output);
  return OutcomeOf(status, output);
}

std::string ExportKeyStatus(WebCryptoKeyFormat format,
                            const WebCryptoKey& key) {
  std::vector<uint8_t> output;
  return StatusToString(ExportKey(format, key, &output));
}

WebCryptoKey ImportKeyOf(WebCryptoKeyFormat format,
                         std::string_view data,
                         const WebCryptoAlgorithm& algorithm,
                         WebCryptoKeyUsageMask usages) {
  WebCryptoKey key;
  EXPECT_EQ(
      "Success",
      format == kWebCryptoKeyFormatJwk
          ? ImportJwkStatus(data, algorithm, /*extractable=*/true, usages, &key)
          : ImportKeyStatus(format, HexStringToBytes(data), algorithm,
                            /*extractable=*/true, usages, &key));
  EXPECT_EQ(algorithm.Id(), key.Algorithm().Id());
  EXPECT_TRUE(key.Extractable());
  EXPECT_EQ(usages, key.Usages());
  return key;
}

std::string ExportKeyAs(WebCryptoKeyFormat format, const WebCryptoKey& key) {
  std::vector<uint8_t> output;
  const Status status = ExportKey(format, key, &output);
  return status.IsSuccess() && format == kWebCryptoKeyFormatJwk
             ? std::string(base::as_string_view(output))
             : OutcomeOf(status, output);
}

std::string EncryptHex(const WebCryptoAlgorithm& algorithm,
                       const WebCryptoKey& key,
                       std::string_view plaintext) {
  std::vector<uint8_t> output;
  const Status status =
      Encrypt(algorithm, key, HexStringToBytes(plaintext), &output);
  return OutcomeOf(status, output);
}

std::string DecryptHex(const WebCryptoAlgorithm& algorithm,
                       const WebCryptoKey& key,
                       std::string_view ciphertext) {
  std::vector<uint8_t> output;
  const Status status =
      Decrypt(algorithm, key, HexStringToBytes(ciphertext), &output);
  return OutcomeOf(status, output);
}

std::string SignHex(const WebCryptoAlgorithm& algorithm,
                    const WebCryptoKey& key,
                    std::string_view data) {
  std::vector<uint8_t> output;
  const Status status = Sign(algorithm, key, HexStringToBytes(data), &output);
  return OutcomeOf(status, output);
}

std::string VerifyHex(const WebCryptoAlgorithm& algorithm,
                      const WebCryptoKey& key,
                      std::string_view signature,
                      std::string_view data) {
  bool match = false;
  const Status status = Verify(algorithm, key, HexStringToBytes(signature),
                               HexStringToBytes(data), &match);
  if (status.IsError()) {
    return StatusToString(status);
  }
  return match ? "true" : "false";
}

std::string WrapKeyHex(WebCryptoKeyFormat format,
                       const WebCryptoKey& key,
                       const WebCryptoKey& wrapping_key,
                       const WebCryptoAlgorithm& wrapping_algorithm) {
  std::vector<uint8_t> output;
  const Status status =
      WrapKey(format, key, wrapping_key, wrapping_algorithm, &output);
  return OutcomeOf(status, output);
}

std::string DeriveKeyStatus(const WebCryptoAlgorithm& algorithm,
                            const WebCryptoKey& base_key,
                            const WebCryptoAlgorithm& import_algorithm,
                            const WebCryptoAlgorithm& key_length_algorithm,
                            WebCryptoKeyUsageMask usages,
                            WebCryptoKey* key) {
  WebCryptoKey unused;
  return StatusToString(DeriveKey(algorithm, base_key, import_algorithm,
                                  key_length_algorithm, /*extractable=*/true,
                                  usages, KeyOr(key, unused)));
}

std::string DeriveBitsHex(const WebCryptoAlgorithm& algorithm,
                          const WebCryptoKey& base_key,
                          std::optional<unsigned> length_bits) {
  std::vector<uint8_t> output;
  const Status status = DeriveBits(algorithm, base_key, length_bits, &output);
  return OutcomeOf(status, output);
}

void ImportExportJwkSymmetricKey(size_t bytes,
                                 const WebCryptoAlgorithm& import_algorithm,
                                 WebCryptoKeyUsageMask usages,
                                 std::string_view key_ops,
                                 std::string_view alg) {
  SCOPED_TRACE(alg);
  // Bytes whose base64 needs the alphabet for URLs.
  std::vector<uint8_t> data(bytes);
  for (size_t i = 0; i < bytes; ++i) {
    data[i] = static_cast<uint8_t>(0xFB + 0x33 * i);
  }
  const std::string hex = base::HexEncodeLower(data);
  const WebCryptoKey key = ImportRawKey(hex, import_algorithm, usages);

  std::vector<uint8_t> output;
  ASSERT_TRUE(ExportKey(kWebCryptoKeyFormatJwk, key, &output).IsSuccess());
  const std::string jwk(base::as_string_view(output));
  std::string encoded;
  base::Base64UrlEncode(data, base::Base64UrlEncodePolicy::OMIT_PADDING,
                        &encoded);
  EXPECT_EQ(base::StrCat({R"({"alg":")", alg, R"(","ext":true,"k":")", encoded,
                          R"(","key_ops":[)", key_ops, R"(],"kty":"oct"})"}),
            jwk);

  WebCryptoKey again;
  ASSERT_EQ("Success", ImportJwkStatus(jwk, import_algorithm,
                                       /*extractable=*/true, usages, &again));
  EXPECT_EQ(import_algorithm.Id(), again.Algorithm().Id());
  EXPECT_EQ(usages, again.Usages());
  EXPECT_EQ(hex, ExportRawKey(again));
}

}  // namespace mitto::webcrypto
