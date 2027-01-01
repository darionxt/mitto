// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The cases of components/webcrypto's aes_kw_unittest.cc for secret keys.
//
// Upstream: components/webcrypto/algorithms/aes_kw_unittest.cc

#include <stdint.h>

#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "mitto/test/unit_test.h"
#include "mitto/test/webcrypto/test_helpers.h"
#include "mitto/webcrypto/status.h"
#include "mitto/webcrypto/web_crypto_algorithm.h"
#include "mitto/webcrypto/web_crypto_algorithm_params.h"
#include "mitto/webcrypto/web_crypto_key.h"
#include "mitto/webcrypto/web_crypto_key_algorithm.h"
#include "mitto/webcrypto/web_crypto_key_algorithm_params.h"

namespace mitto::webcrypto {

namespace {

constexpr WebCryptoKeyUsageMask kWrapUnwrap =
    kWebCryptoKeyUsageWrapKey | kWebCryptoKeyUsageUnwrapKey;

struct AesKwKnownAnswer {
  std::string_view kek;
  std::string_view key;
  std::string_view ciphertext;
};

constexpr AesKwKnownAnswer kAesKwKnownAnswers[] = {
    // AES-KW test vectors from http://www.ietf.org/rfc/rfc3394.txt
    // 4.1 Wrap 128 bits of Key Data with a 128-bit KEK
    {"000102030405060708090a0b0c0d0e0f", "00112233445566778899aabbccddeeff",
     "1fa68b0a8112b447aef34bd8fb5a7b829d3e862371d2cfe5"},
    // 4.3 Wrap 128 bits of Key Data with a 256-bit KEK
    {"000102030405060708090a0b0c0d0e0f101112131415161718191a1b1c1d1e1f",
     "00112233445566778899aabbccddeeff",
     "64e8c3f9ce0f5ba263e9777905818a2a93c8191e7d6e8ae7"},
    // 4.5 Wrap 192 bits of Key Data with a 256-bit KEK
    {"000102030405060708090a0b0c0d0e0f101112131415161718191a1b1c1d1e1f",
     "00112233445566778899aabbccddeeff0001020304050607",
     "a8f9bc1612c68b3ff6e6f4fbe30e71e4769c8b80a32cb8958cd5d17d6b254da1"},
    // 4.6 Wrap 256 bits of Key Data with a 256-bit KEK
    {"000102030405060708090a0b0c0d0e0f101112131415161718191a1b1c1d1e1f",
     "00112233445566778899aabbccddeeff000102030405060708090a0b0c0d0e0f",
     "28c9f404c4b810f4cbccb35cfb87f8263f5786e2d80ed326cbc7f0e71a99f43bfb988b9b7"
     "a02dd21"},
};

WebCryptoKey ImportWrappingKey(std::string_view kek) {
  return ImportRawKey(kek, CreateAlgorithm(kWebCryptoAlgorithmIdAesKw),
                      kWrapUnwrap);
}

}  // namespace

TEST(WebCryptoAesKwTest, AesKwRawSymkeyWrapUnwrapKnownAnswer) {
  const WebCryptoAlgorithm aes_kw = CreateAlgorithm(kWebCryptoAlgorithmIdAesKw);
  const WebCryptoAlgorithm hmac =
      CreateHmacImportAlgorithm(kWebCryptoAlgorithmIdSha1);
  for (const AesKwKnownAnswer& test : kAesKwKnownAnswers) {
    SCOPED_TRACE(test.ciphertext);
    const WebCryptoKey wrapping_key = ImportWrappingKey(test.kek);
    const WebCryptoKey key =
        ImportRawKey(test.key, hmac, kWebCryptoKeyUsageSign);

    EXPECT_EQ(test.ciphertext,
              WrapKeyHex(kWebCryptoKeyFormatRaw, key, wrapping_key, aes_kw));

    WebCryptoKey unwrapped_key;
    ASSERT_EQ(
        "Success",
        UnwrapKeyStatus(kWebCryptoKeyFormatRaw, test.ciphertext, wrapping_key,
                        aes_kw, hmac, kWebCryptoKeyUsageSign, &unwrapped_key));
    EXPECT_EQ(kWebCryptoKeyTypeSecret, unwrapped_key.GetType());
    EXPECT_EQ(kWebCryptoAlgorithmIdHmac, unwrapped_key.Algorithm().Id());
    EXPECT_TRUE(unwrapped_key.Extractable());
    EXPECT_TRUE(unwrapped_key.Usages() == kWebCryptoKeyUsageSign);
    EXPECT_EQ(test.key, ExportRawKey(unwrapped_key));
  }
}

TEST(WebCryptoAesKwTest, UnwrapFailures) {
  const WebCryptoAlgorithm aes_kw = CreateAlgorithm(kWebCryptoAlgorithmIdAesKw);
  const WebCryptoAlgorithm aes_cbc =
      CreateAlgorithm(kWebCryptoAlgorithmIdAesCbc);
  const AesKwKnownAnswer& test = kAesKwKnownAnswers[3];
  const WebCryptoKey wrapping_key = ImportWrappingKey(test.kek);
  const auto unwrap = [&](std::string_view data,
                          const WebCryptoAlgorithm& wrapping_algorithm) {
    return UnwrapKeyStatus(kWebCryptoKeyFormatRaw, data, wrapping_key,
                           wrapping_algorithm, aes_cbc,
                           kWebCryptoKeyUsageEncrypt);
  };

  EXPECT_EQ("Success", unwrap(test.ciphertext, aes_kw));
  // Using a wrapping algorithm that does not match the wrapping key algorithm
  // should fail.
  EXPECT_EQ(StatusToString(Status::ErrorUnexpected()),
            unwrap(test.ciphertext, aes_cbc));
  // Unwrap with wrapped data too small must fail.
  EXPECT_EQ(StatusToString(Status::ErrorDataTooSmall()),
            unwrap(test.ciphertext.substr(0, 46), aes_kw));
  // Unwrap with wrapped data size not a multiple of 8 bytes must fail.
  EXPECT_EQ(
      StatusToString(Status::ErrorInvalidAesKwDataLength()),
      unwrap(test.ciphertext.substr(0, test.ciphertext.size() - 4), aes_kw));
  // Unwrap of a corrupted version of the known ciphertext should fail, due to
  // AES-KW's built-in integrity check.
  EXPECT_EQ("OperationError", unwrap(CorruptedHex(test.ciphertext), aes_kw));
  // 192-bit AES is intentionally unsupported (http://crbug.com/533699).
  EXPECT_EQ(
      StatusToString(Status::ErrorAes192BitUnsupported()),
      UnwrapKeyStatus(
          kWebCryptoKeyFormatRaw,
          "1a07acab6c906e50883173c29441db1de91d34f45c435b5f99c822867fb3956f",
          ImportWrappingKey("00000000000000000000000000000000"), aes_kw,
          aes_cbc, kWebCryptoKeyUsageEncrypt));
}

TEST(WebCryptoAesKwTest, AesKwJwkSymkeyUnwrapKnownData) {
  // The following data lists a known HMAC SHA-256 key, then a JWK
  // representation of this key which was encrypted ("wrapped") using AES-KW and
  // the following wrapping key.
  // For reference, the intermediate clear JWK is
  // {"alg":"HS256","ext":true,"k":<b64urlKey>,"key_ops":["verify"],"kty":"oct"}
  // (Not shown is space padding to ensure the cleartext meets the size
  // requirements of the AES-KW algorithm.)
  WebCryptoKey unwrapped_key;
  ASSERT_EQ(
      "Success",
      UnwrapKeyStatus(kWebCryptoKeyFormatJwk,
                      "14e6380b35fdc5b72e1994764b6cb7bfdd64e7832894356aaee6c376"
                      "8fc3d0f115e6b0"
                      "6729756225f999aa99fdf81fd6a359f1576d3d23de6cb69c3937054e"
                      "b497ac1e8c38d5"
                      "5e01b9783a20c8d930020932cf25926103002213d0fc37279888154f"
                      "ebcedf31832158"
                      "97938c5cfe5b10b4254d0c399f39d0",
                      ImportWrappingKey("000102030405060708090a0b0c0d0e0f"),
                      CreateAlgorithm(kWebCryptoAlgorithmIdAesKw),
                      CreateHmacImportAlgorithm(kWebCryptoAlgorithmIdSha256),
                      kWebCryptoKeyUsageVerify, &unwrapped_key));
  EXPECT_EQ(kWebCryptoAlgorithmIdSha256,
            unwrapped_key.Algorithm().HmacParams()->GetHash().Id());
  EXPECT_EQ(256u, unwrapped_key.Algorithm().HmacParams()->LengthBits());
  EXPECT_TRUE(unwrapped_key.Usages() == kWebCryptoKeyUsageVerify);
  EXPECT_EQ("000102030405060708090a0b0c0d0e0f000102030405060708090a0b0c0d0e0f",
            ExportRawKey(unwrapped_key));
}

TEST(WebCryptoAesKwTest, RefusesOtherUsagesAndNone) {
  const WebCryptoAlgorithm algorithm =
      CreateAlgorithm(kWebCryptoAlgorithmIdAesKw);
  for (const WebCryptoKeyUsageMask usages :
       {WebCryptoKeyUsageMask{kWebCryptoKeyUsageEncrypt},
        WebCryptoKeyUsageMask{kWebCryptoKeyUsageDecrypt},
        kWebCryptoKeyUsageSign | kWebCryptoKeyUsageUnwrapKey}) {
    EXPECT_EQ(StatusToString(Status::ErrorCreateKeyBadUsages()),
              ImportKeyStatus(kWebCryptoKeyFormatRaw, std::vector<uint8_t>(16),
                              algorithm, /*extractable=*/true, usages));
  }
  EXPECT_EQ(StatusToString(Status::ErrorCreateKeyEmptyUsages()),
            ImportKeyStatus(kWebCryptoKeyFormatRaw, std::vector<uint8_t>(16),
                            algorithm, /*extractable=*/true, 0));
}

TEST(WebCryptoAesKwTest, ImportExportJwk) {
  const WebCryptoAlgorithm algorithm =
      CreateAlgorithm(kWebCryptoAlgorithmIdAesKw);
  ImportExportJwkSymmetricKey(16, algorithm, kWrapUnwrap,
                              R"("wrapKey","unwrapKey")", "A128KW");
  ImportExportJwkSymmetricKey(32, algorithm, kWrapUnwrap,
                              R"("wrapKey","unwrapKey")", "A256KW");
}

}  // namespace mitto::webcrypto
