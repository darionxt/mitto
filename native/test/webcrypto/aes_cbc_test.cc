// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The cases of components/webcrypto's aes_cbc_unittest.cc, those of JWK among
// them, which every secret key shares.
//
// Upstream: components/webcrypto/algorithms/aes_cbc_unittest.cc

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

constexpr std::string_view kTestKey = "2b7e151628aed2a6abf7158809cf4f3c";
constexpr std::string_view kTestIv = "000102030405060708090a0b0c0d0e0f";

constexpr WebCryptoKeyUsageMask kEncryptDecrypt =
    kWebCryptoKeyUsageEncrypt | kWebCryptoKeyUsageDecrypt;

WebCryptoAlgorithm CreateAesCbcAlgorithm(std::string_view iv) {
  return WebCryptoAlgorithm(
      kWebCryptoAlgorithmIdAesCbc,
      std::make_unique<WebCryptoAesCbcParams>(HexStringToBytes(iv)));
}

struct AesCbcKnownAnswer {
  std::string_view key;
  std::string_view iv;
  std::string_view plaintext;
  std::string_view ciphertext;
};

constexpr AesCbcKnownAnswer kAesCbcKnownAnswers[] = {
    // F.2.1 (CBC-AES128.Encrypt)
    // http://csrc.nist.gov/publications/nistpubs/800-38a/sp800-38a.pdf
    {"2b7e151628aed2a6abf7158809cf4f3c", "000102030405060708090a0b0c0d0e0f",
     "6bc1bee22e409f96e93d7e117393172aae2d8a571e03ac9c9eb76fac45af8e5130c81c46a"
     "35ce411e5fbc1191a0a52eff69f2445df4f9b17ad2b417be66c3710",
     // Added a padding block: encryption of {0x10, 0x10, ... 0x10}) (not given
     // by the NIST test vector)
     "7649abac8119b246cee98e9b12e9197d5086cb9b507219ee95db113a917678b273bed6b8e"
     "3c1743b7116e69e222295163ff1caa1681fac09120eca307586e1a78cb82807230e1321d3"
     "fae00d18cc2012"},

    // F.2.6 CBC-AES256.Decrypt [*]
    // http://csrc.nist.gov/publications/nistpubs/800-38a/sp800-38a.pdf
    //
    // [*] Truncated 3 bytes off the plain text, so block 4 differs from the
    // NIST vector.
    {"603deb1015ca71be2b73aef0857d77811f352c073b6108d72d9810a30914dff4",
     "000102030405060708090a0b0c0d0e0f",
     // Truncated the last block to make it more interesting.
     "6bc1bee22e409f96e93d7e117393172aae2d8a571e03ac9c9eb76fac45af8e5130c81c46a"
     "35ce411e5fbc1191a0a52eff69f2445df4f9b17ad2b417be6",
     // Last block differs from source vector (due to truncation)
     "f58c4c04d6e5f1ba779eabfb5f7bfbd69cfc4e967edb808d679f777bc6702c7d39f23369a"
     "9d9bacfa530e26304231461c9aaf02a6a54e9e242ccbf48c59daca6"},

    // Taken from encryptor_unittest.cc (EncryptorTest.EmptyEncrypt())
    {"3132383d5369787465656e4279746573", "5377656574205369787465656e204956", "",
     "8518b8878d34e7185e300d0fcc426396"},
};

struct JwkImportFailureTest {
  std::string_view jwk;
  std::string_view error;
};

constexpr JwkImportFailureTest kJwkImportFailureTests[] = {
    {R"({
        "kty": "oct",
        "k": "GADWrMRHwQfoNaXU5fZvTg",
        "key_ops": [ "encrypt", "decrypt", "encrypt" ]
      })",
     "DataError: The \"key_ops\" member of the JWK dictionary contains "
     "duplicate usages."},
    {R"({
        "kty": "oct",
        "k": "GADWrMRHwQfoNaXU5fZvTg",
        "key_ops": [ "foopy", "decrypt", "foopy" ]
    })",
     "DataError: The \"key_ops\" member of the JWK dictionary contains "
     "duplicate usages."},
    {R"({
        "kty": "oct",
        "alg": "A127CBC",
        "k": "GADWrMRHwQfoNaXU5fZvTg"
    })",
     "DataError: The JWK \"alg\" member was inconsistent with that specified "
     "by the Web Crypto call"},
    {R"({
        "kty": "foo",
        "k": "GADWrMRHwQfoNaXU5fZvTg"
      })",
     "DataError: The JWK \"kty\" member was not \"oct\""},
    {R"({
        "k": "GADWrMRHwQfoNaXU5fZvTg"
      })",
     "DataError: The required JWK member \"kty\" was missing"},
    {R"({
        "kty": 0.1,
        "k": "GADWrMRHwQfoNaXU5fZvTg"
      })",
     "DataError: The JWK member \"kty\" must be a string"},
    {R"({
        "kty": "oct",
        "use": "foo",
        "k": "GADWrMRHwQfoNaXU5fZvTg"
      })",
     "DataError: The JWK \"use\" member could not be parsed"},
    {R"({
        "kty": "oct",
        "use": true,
        "k": "GADWrMRHwQfoNaXU5fZvTg"
      })",
     "DataError: The JWK member \"use\" must be a string"},
    {R"({
        "kty": "oct",
        "k": "GADWrMRHwQfoNaXU5fZvTg",
        "ext": 0
      })",
     "DataError: The JWK member \"ext\" must be a boolean"},
    {R"({
        "kty": "oct",
        "k": "GADWrMRHwQfoNaXU5fZvTg",
        "key_ops": true
      })",
     "DataError: The JWK member \"key_ops\" must be a list"},
    {R"({
        "kty": "oct",
        "k": "GADWrMRHwQfoNaXU5fZvTg",
        "key_ops": ["encrypt", 3]
      })",
     "DataError: The JWK member \"key_ops[1]\" must be a string"},
    {R"({
        "kty": "oct"
      })",
     "DataError: The required JWK member \"k\" was missing"},
    {R"({
        "kty": "oct",
        "k": "Qk3f0DsytU8lfza2au #$% Htaw2xpop9GYyTuH0p5GghxTI="
      })",
     "DataError: The JWK member \"k\" could not be base64url decoded or "
     "contained padding"},
    {R"({
        "kty": "oct",
        "k": ""
      })",
     "DataError: AES key data must be 128 or 256 bits"},
    {R"({
        "kty": "oct",
        "alg": "A128CBC",
        "k": ""
      })",
     "DataError: The JWK \"k\" member did not include the right length of key "
     "data for the given algorithm."},
    {R"({
        "kty": "oct",
        "alg": "A128CBC",
        "k": "AVj42h0Y5aqGtE3yluKL"
      })",
     "DataError: The JWK \"k\" member did not include the right length of key "
     "data for the given algorithm."},
    {R"({
        "kty": "oct",
        "alg": "A128CBC",
        "k": "dGhpcyAgaXMgIDI0ICBieXRlcyBsb25n"
      })",
     "DataError: The JWK \"k\" member did not include the right length of key "
     "data for the given algorithm."},
    {R"({
        "kty": "oct",
        "alg": "A192CBC",
        "k": "YWFhYWFhYWFhYWFhYWFhYWFhYWFhYWFh"
      })",
     "OperationError: 192-bit AES keys are not supported"},
};

}  // namespace

TEST(WebCryptoAesCbcTest, KnownAnswers) {
  for (const AesCbcKnownAnswer& test : kAesCbcKnownAnswers) {
    SCOPED_TRACE(test.ciphertext);
    const WebCryptoKey key =
        ImportRawKey(test.key, CreateAlgorithm(kWebCryptoAlgorithmIdAesCbc),
                     kEncryptDecrypt);
    const WebCryptoAlgorithm algorithm = CreateAesCbcAlgorithm(test.iv);

    EXPECT_EQ(test.key, ExportRawKey(key));
    EXPECT_EQ(test.ciphertext, EncryptHex(algorithm, key, test.plaintext));
    EXPECT_EQ(test.plaintext, DecryptHex(algorithm, key, test.ciphertext));
  }
}

TEST(WebCryptoAesCbcTest, IVIsWrongSize) {
  const WebCryptoKey key = ImportRawKey(
      kTestKey, CreateAlgorithm(kWebCryptoAlgorithmIdAesCbc), kEncryptDecrypt);
  for (const std::string_view iv : {"", "000102030405060708090a0b0c0d0e",
                                    "000102030405060708090a0b0c0d0e0f00"}) {
    SCOPED_TRACE(iv);
    const WebCryptoAlgorithm algorithm = CreateAesCbcAlgorithm(iv);
    EXPECT_EQ(StatusToString(Status::ErrorIncorrectSizeAesCbcIv()),
              EncryptHex(algorithm, key, "00"));
    EXPECT_EQ(StatusToString(Status::ErrorIncorrectSizeAesCbcIv()),
              DecryptHex(algorithm, key, "00"));
  }
}

TEST(WebCryptoAesCbcTest, DecryptTruncatedCiphertextFails) {
  const WebCryptoKey key = ImportRawKey(
      kTestKey, CreateAlgorithm(kWebCryptoAlgorithmIdAesCbc), kEncryptDecrypt);
  const WebCryptoAlgorithm algorithm = CreateAesCbcAlgorithm(kTestIv);
  const std::string plaintext(128, '0');
  const std::string ciphertext = EncryptHex(algorithm, key, plaintext);
  ASSERT_EQ(160u, ciphertext.size());
  ASSERT_EQ(plaintext, DecryptHex(algorithm, key, ciphertext));

  // Without 3 bytes, without the rest of the trailing block, and empty.
  for (const size_t digits : {154, 128, 0}) {
    EXPECT_EQ("OperationError",
              DecryptHex(algorithm, key, ciphertext.substr(0, digits)));
  }
}

TEST(WebCryptoAesCbcTest, ImportsKeysOf16And32BytesOnly) {
  const WebCryptoAlgorithm algorithm =
      CreateAlgorithm(kWebCryptoAlgorithmIdAesCbc);
  const auto import_bytes = [&algorithm](size_t bytes,
                                         WebCryptoKeyFormat format) {
    return ImportKeyStatus(format, std::vector<uint8_t>(bytes), algorithm,
                           /*extractable=*/true, kWebCryptoKeyUsageEncrypt);
  };

  EXPECT_EQ("Success", import_bytes(16, kWebCryptoKeyFormatRaw));
  EXPECT_EQ("Success", import_bytes(32, kWebCryptoKeyFormatRaw));
  EXPECT_EQ(StatusToString(Status::ErrorImportAesKeyLength()),
            import_bytes(1, kWebCryptoKeyFormatRaw));
  // 192-bit AES is intentionally unsupported (http://crbug.com/533699).
  EXPECT_EQ(StatusToString(Status::ErrorAes192BitUnsupported()),
            import_bytes(24, kWebCryptoKeyFormatRaw));
  EXPECT_EQ(StatusToString(Status::ErrorUnsupportedImportKeyFormat()),
            import_bytes(16, kWebCryptoKeyFormatSpki));
  EXPECT_EQ(StatusToString(Status::ErrorUnsupportedImportKeyFormat()),
            import_bytes(16, kWebCryptoKeyFormatPkcs8));
}

TEST(WebCryptoAesCbcTest, ExportKeyUnsupportedFormat) {
  const WebCryptoKey key = ImportRawKey(
      kTestKey, CreateAlgorithm(kWebCryptoAlgorithmIdAesCbc), kEncryptDecrypt);
  for (const WebCryptoKeyFormat format :
       {kWebCryptoKeyFormatSpki, kWebCryptoKeyFormatPkcs8}) {
    EXPECT_EQ(StatusToString(Status::ErrorUnsupportedExportKeyFormat()),
              ExportKeyStatus(format, key));
  }
}

TEST(WebCryptoAesCbcTest, RefusesOtherUsagesAndNone) {
  const WebCryptoAlgorithm algorithm =
      CreateAlgorithm(kWebCryptoAlgorithmIdAesCbc);
  const WebCryptoAlgorithm generate =
      CreateAesKeyGenAlgorithm(kWebCryptoAlgorithmIdAesCbc, 128);
  for (const WebCryptoKeyUsageMask usages :
       {WebCryptoKeyUsageMask{kWebCryptoKeyUsageSign},
        kWebCryptoKeyUsageSign | kWebCryptoKeyUsageDecrypt,
        WebCryptoKeyUsageMask{kWebCryptoKeyUsageDeriveBits},
        kWebCryptoKeyUsageUnwrapKey | kWebCryptoKeyUsageVerify}) {
    EXPECT_EQ(StatusToString(Status::ErrorCreateKeyBadUsages()),
              ImportKeyStatus(kWebCryptoKeyFormatRaw, std::vector<uint8_t>(16),
                              algorithm, /*extractable=*/true, usages));
    EXPECT_EQ(StatusToString(Status::ErrorCreateKeyBadUsages()),
              GenerateSecretKeyStatus(generate, usages));
  }
  EXPECT_EQ(StatusToString(Status::ErrorCreateKeyEmptyUsages()),
            ImportKeyStatus(kWebCryptoKeyFormatRaw, std::vector<uint8_t>(16),
                            algorithm, /*extractable=*/true, 0));
  EXPECT_EQ(StatusToString(Status::ErrorCreateKeyEmptyUsages()),
            GenerateSecretKeyStatus(generate, 0));
}

TEST(WebCryptoAesCbcTest, GeneratesKeysOf128And256Bits) {
  for (const uint16_t length : {128, 256}) {
    WebCryptoKey first;
    WebCryptoKey second;
    const WebCryptoAlgorithm algorithm =
        CreateAesKeyGenAlgorithm(kWebCryptoAlgorithmIdAesCbc, length);
    ASSERT_EQ("Success",
              GenerateSecretKeyStatus(algorithm, kEncryptDecrypt, &first));
    ASSERT_EQ("Success",
              GenerateSecretKeyStatus(algorithm, kEncryptDecrypt, &second));
    EXPECT_EQ(length, first.Algorithm().AesParams()->LengthBits());
    EXPECT_EQ(size_t{length} / 4, ExportRawKey(first).size());
    EXPECT_NE(ExportRawKey(first), ExportRawKey(second));
  }
  for (const uint16_t length : {0, 127, 257}) {
    EXPECT_EQ(StatusToString(Status::ErrorGenerateAesKeyLength()),
              GenerateSecretKeyStatus(
                  CreateAesKeyGenAlgorithm(kWebCryptoAlgorithmIdAesCbc, length),
                  kEncryptDecrypt));
  }
  EXPECT_EQ(StatusToString(Status::ErrorAes192BitUnsupported()),
            GenerateSecretKeyStatus(
                CreateAesKeyGenAlgorithm(kWebCryptoAlgorithmIdAesCbc, 192),
                kEncryptDecrypt));
}

TEST(WebCryptoAesCbcTest, JwkImportFailures) {
  for (const JwkImportFailureTest& test : kJwkImportFailureTests) {
    SCOPED_TRACE(test.jwk);
    EXPECT_EQ(
        test.error,
        ImportJwkStatus(test.jwk, CreateAlgorithm(kWebCryptoAlgorithmIdAesCbc),
                        /*extractable=*/true, kEncryptDecrypt));
  }
}

TEST(WebCryptoAesCbcTest, ImportJwkInvalidJson) {
  for (const std::string_view jwk :
       {"", R"({ "kty": "oct", "alg": "HS256", "use": )", "[]", "null"}) {
    SCOPED_TRACE(jwk);
    EXPECT_EQ(
        StatusToString(Status::ErrorJwkNotDictionary()),
        ImportJwkStatus(jwk, CreateAlgorithm(kWebCryptoAlgorithmIdAesCbc),
                        /*extractable=*/false, kWebCryptoKeyUsageEncrypt));
  }
}

// The usages asked for must be among those of "key_ops", or of "use", if the
// JWK has them.
TEST(WebCryptoAesCbcTest, ImportJwkComparesTheUsages) {
  const std::string inconsistent =
      StatusToString(Status::ErrorJwkKeyopsInconsistent());
  const std::string bad = StatusToString(Status::ErrorCreateKeyBadUsages());
  struct Case {
    std::string_view members;
    WebCryptoKeyUsageMask usages;
    std::string_view status;
  };
  const Case cases[] = {
      {"", kWebCryptoKeyUsageEncrypt, "Success"},
      {"", kWebCryptoKeyUsageVerify, bad},
      {R"(,"key_ops":[])", kWebCryptoKeyUsageEncrypt, inconsistent},
      {R"(,"key_ops":[])", kWebCryptoKeyUsageSign, bad},
      {R"(,"key_ops":["foo"])", kWebCryptoKeyUsageEncrypt, inconsistent},
      {R"(,"key_ops":["encrypt"])", kWebCryptoKeyUsageEncrypt, "Success"},
      {R"(,"key_ops":["encrypt"])", kEncryptDecrypt, inconsistent},
      {R"(,"key_ops":["encrypt","decrypt"])", kWebCryptoKeyUsageDecrypt,
       "Success"},
      {R"(,"key_ops":["foo","bar","encrypt","decrypt"])", kEncryptDecrypt,
       "Success"},
      {R"(,"alg":"A128CBC","use":"enc")",
       kEncryptDecrypt | kWebCryptoKeyUsageWrapKey |
           kWebCryptoKeyUsageUnwrapKey,
       "Success"},
  };
  for (const Case& test : cases) {
    SCOPED_TRACE(test.members);
    const std::string jwk =
        std::string(R"({"kty":"oct","k":"GADWrMRHwQfoNaXU5fZvTg")") +
        std::string(test.members) + "}";
    WebCryptoKey key;
    EXPECT_EQ(test.status,
              ImportJwkStatus(jwk, CreateAlgorithm(kWebCryptoAlgorithmIdAesCbc),
                              /*extractable=*/false, test.usages, &key));
    if (test.status == "Success") {
      EXPECT_EQ(test.usages, key.Usages());
    }
  }
}

TEST(WebCryptoAesCbcTest, ImportExportJwk) {
  const WebCryptoAlgorithm algorithm =
      CreateAlgorithm(kWebCryptoAlgorithmIdAesCbc);
  ImportExportJwkSymmetricKey(16, algorithm, kEncryptDecrypt,
                              R"("encrypt","decrypt")", "A128CBC");
  ImportExportJwkSymmetricKey(32, algorithm, kWebCryptoKeyUsageDecrypt,
                              R"("decrypt")", "A256CBC");
  ImportExportJwkSymmetricKey(
      32, algorithm,
      kEncryptDecrypt | kWebCryptoKeyUsageWrapKey | kWebCryptoKeyUsageUnwrapKey,
      R"("encrypt","decrypt","wrapKey","unwrapKey")", "A256CBC");
}

}  // namespace mitto::webcrypto
