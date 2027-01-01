// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The cases of components/webcrypto's hmac_unittest.cc.
//
// Upstream: components/webcrypto/algorithms/hmac_unittest.cc

#include <stdint.h>

#include <limits>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "base/compiler_specific.h"
#include "base/containers/span.h"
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

constexpr WebCryptoKeyUsageMask kSignVerify =
    kWebCryptoKeyUsageSign | kWebCryptoKeyUsageVerify;

struct HmacKnownAnswer {
  WebCryptoAlgorithmId hash;
  std::string_view key;
  std::string_view message;
  std::string_view hmac;
};

constexpr HmacKnownAnswer kHmacKnownAnswers[] = {
    // A single byte key with an empty message, generated with:
    //   openssl dgst -sha{1,256} -hmac "" < /dev/null
    {kWebCryptoAlgorithmIdSha1, "00", "",
     "fbdb1d1b18aa6c08324b7d64b71fb76370690e1d"},
    {kWebCryptoAlgorithmIdSha256, "00", "",
     "b613679a0814d9ec772f95d778c35fc5ff1697c493715653c6c712144292c5ad"},

    // NIST test vectors from:
    // http://csrc.nist.gov/groups/STM/cavp/documents/mac/hmactestvectors.zip
    // L = 20, set 45:
    {kWebCryptoAlgorithmIdSha1, "59785928d72516e31272",
     "a3ce8899df1022e8d2d539b47bf0e309c66f84095e21438ec355bf119ce5fdcb4e73a619c"
     "df36f25b369d8c38ff419997f0c59830108223606e31223483fd39edeaa4d3f0d21198862"
     "d239c9fd26074130ff6c86493f5227ab895c8f244bd42c7afce5d147a20a590798c68e708"
     "e964902d124dadecdbda9dbd0051ed710e9bf",
     "3c8162589aafaee024fc9a5ca50dd2336fe3eb28"},
    // L = 20, set 299:
    {kWebCryptoAlgorithmIdSha1,
     "ceb9aedf8d6efcf0ae52bea0fa99a9e26ae81bacea0cff4d5eecf201e3bca3c3577480621"
     "b818fd717ba99d6ff958ea3d59b2527b019c343bb199e648090225867d994607962f5866a"
     "a62930d75b58f6",
     "99958aa459604657c7bf6e4cdfcc8785f0abf06ffe636b5b64ecd931bd8a456305592421f"
     "c28dbcccb8a82acea2be8e54161d7a78e0399a6067ebaca3f2510274dc9f92f2c8ae4265e"
     "ec13d7d42e9f8612d7bc258f913ecb5a3a5c610339b49fb90e9037b02d684fc60da835657"
     "cb24eab352750c8b463b1a8494660d36c3ab2",
     "4ac41ab89f625c60125ed65ffa958c6b490ea670"},
    // L = 32, set 30:
    {kWebCryptoAlgorithmIdSha256,
     "9779d9120642797f1747025d5b22b7ac607cab08e1758f2f3a46c8be1e25c53b8c6a8f58f"
     "fefa176",
     "b1689c2591eaf3c9e66070f8a77954ffb81749f1b00346f9dfe0b2ee905dcc288baf4a92d"
     "e3f4001dd9f44c468c3d07d6c6ee82faceafc97c2fc0fc0601719d2dcd0aa2aec92d1b0ae"
     "933c65eb06a03c9c935c2bad0459810241347ab87e9f11adb30415424c6c7f5f22a003b8a"
     "b8de54f6ded0e3ab9245fa79568451dfa258e",
     "769f00d3e6a6cc1fb426a14a4f76c6462e6149726e0dee0ec0cf97a16605ac8b"},
    // L = 32, set 224:
    {kWebCryptoAlgorithmIdSha256,
     "4b7ab133efe99e02fc89a28409ee187d579e774f4cba6fc223e13504e3511bef8d4f638b9"
     "aca55d4a43b8fbd64cf9d74dcc8c9e8d52034898c70264ea911a3fd70813fa73b08337128"
     "9b",
     "138efc832c64513d11b9873c6fd4d8a65dbf367092a826ddd587d141b401580b798c69025"
     "ad510cff05fcfbceb6cf0bb03201aaa32e423d5200925bddfadd418d8e30e18050eb4f061"
     "8eb9959d9f78c1157d4b3e02cd5961f138afd57459939917d9144c95d8e6a94c8f6d4eef3"
     "418c17b1ef0b46c2a7188305d9811dccb3d99",
     "4f1ee7cb36c58803a8721d4ac8c4cf8cae5d8832392eed2a96dc59694252801b"},
    // L = 48, count 50:
    {kWebCryptoAlgorithmIdSha384,
     "d137f3e6cc4af28554beb03ba7a97e60c9d3959cd3bb08068edbf68d402d0498c6ee0ae9e"
     "3a20dc7d8586e5c352f605cee19",
     "64a884670d1c1dff555483dcd3da305dfba54bdc4d817c33ccb8fe7eb2ebf623624103109"
     "ec41644fa078491900c59a0f666f0356d9bc0b45bcc79e5fc9850f4543d96bc68009044ad"
     "d0838ac1260e80592fbc557b2ddaf5ed1b86d3ed8f09e622e567f1d39a340857f6a850cce"
     "ef6060c48dac3dd0071fe68eb4ed2ed9aca01",
     "c550fa53514da34f15e7f98ea87226ab6896cdfae25d3ec2335839f755cdc9a4992092e70"
     "b7e5bd422784380b6396cf5"},
    // L = 64, count 65:
    {kWebCryptoAlgorithmIdSha512,
     "c367aeb5c02b727883ffe2a4ceebf911b01454beb328fb5d57fc7f11bf744576aba421e2a"
     "63426ea8109bd28ff21f53cd2bf1a11c6c989623d6ec27cdb0bbf458250857d819ff84408"
     "b4f3dce08b98b1587ee59683af8852a0a5f55bda3ab5e132b4010e",
     "1a7331c8ff1b748e3cee96952190fdbbe4ee2f79e5753bbb368255ee5b19c05a4ed9f1b2c"
     "72ff1e9b9cb0348205087befa501e7793770faf0606e9c901836a9bc8afa00d7db94ee29e"
     "b191d5cf3fc3e8da95a0f9f4a2a7964289c3129b512bd890de8700a9205420f28a8965b6c"
     "67be28ba7fe278e5fcd16f0f22cf2b2eacbb9",
     "4459066109cb11e6870fa9c6bfd251adfa304c0a2928ca915049704972edc560cc7c0bc38"
     "249e9101aae2f7d4da62eaff83fb07134efc277de72b9e4ab360425"},
};

WebCryptoAlgorithm CreateHmacKeyGenAlgorithm(WebCryptoAlgorithmId hash,
                                             std::optional<unsigned> length) {
  return WebCryptoAlgorithm(
      kWebCryptoAlgorithmIdHmac,
      std::make_unique<WebCryptoHmacKeyGenParams>(
          CreateAlgorithm(hash), length.has_value(), length.value_or(0)));
}

// Imports `bytes` bytes as a key of `length` bits.
std::string ImportOfLength(size_t bytes, std::optional<unsigned> length) {
  return ImportKeyStatus(
      kWebCryptoKeyFormatRaw, std::vector<uint8_t>(bytes),
      CreateHmacImportAlgorithm(kWebCryptoAlgorithmIdSha1, length),
      /*extractable=*/true, kWebCryptoKeyUsageSign);
}

}  // namespace

TEST(WebCryptoHmacTest, KnownAnswers) {
  const WebCryptoAlgorithm algorithm =
      CreateAlgorithm(kWebCryptoAlgorithmIdHmac);
  for (const HmacKnownAnswer& test : kHmacKnownAnswers) {
    SCOPED_TRACE(test.hmac);
    const WebCryptoKey key = ImportRawKey(
        test.key, CreateHmacImportAlgorithm(test.hash), kSignVerify);

    EXPECT_EQ(test.hash, key.Algorithm().HmacParams()->GetHash().Id());
    EXPECT_EQ(test.key.size() * 4, key.Algorithm().HmacParams()->LengthBits());
    EXPECT_EQ(test.key, ExportRawKey(key));
    EXPECT_EQ(test.hmac, SignHex(algorithm, key, test.message));

    EXPECT_EQ("true", VerifyHex(algorithm, key, test.hmac, test.message));
    EXPECT_EQ("false", VerifyHex(algorithm, key,
                                 test.hmac.substr(0, test.hmac.size() - 2),
                                 test.message));
    EXPECT_EQ("false", VerifyHex(algorithm, key, "", test.message));
    EXPECT_EQ("false",
              VerifyHex(algorithm, key, std::string(2048, '0'), test.message));
    EXPECT_EQ("false",
              VerifyHex(algorithm, key, CorruptedHex(test.hmac), test.message));
  }
}

TEST(WebCryptoHmacTest, GeneratesKeysOfTheBlockSizeOrTheLengthAskedFor) {
  struct Case {
    WebCryptoAlgorithmId hash;
    std::optional<unsigned> length;
    unsigned bits;
  };
  const Case cases[] = {
      {kWebCryptoAlgorithmIdSha1, std::nullopt, 512},
      {kWebCryptoAlgorithmIdSha256, std::nullopt, 512},
      {kWebCryptoAlgorithmIdSha384, std::nullopt, 1024},
      {kWebCryptoAlgorithmIdSha512, std::nullopt, 1024},
      {kWebCryptoAlgorithmIdSha256, 1, 1},
      {kWebCryptoAlgorithmIdSha256, 13, 13},
  };
  for (const Case& test : cases) {
    WebCryptoKey key;
    ASSERT_EQ("Success", GenerateSecretKeyStatus(
                             CreateHmacKeyGenAlgorithm(test.hash, test.length),
                             kSignVerify, &key));
    EXPECT_EQ(test.bits, key.Algorithm().HmacParams()->LengthBits());
    const std::vector<uint8_t> data = HexStringToBytes(ExportRawKey(key));
    ASSERT_EQ((test.bits + 7) / 8, data.size());
    // The bits after the last are zero.
    if (test.bits % 8 != 0) {
      EXPECT_EQ(0, data.back() & (0xFF >> (test.bits % 8)));
    }
  }
  EXPECT_EQ(StatusToString(Status::ErrorGenerateHmacKeyLengthZero()),
            GenerateSecretKeyStatus(
                CreateHmacKeyGenAlgorithm(kWebCryptoAlgorithmIdSha1, 0),
                kSignVerify));
  EXPECT_EQ(StatusToString(Status::ErrorCreateKeyEmptyUsages()),
            GenerateSecretKeyStatus(
                CreateHmacKeyGenAlgorithm(kWebCryptoAlgorithmIdSha1, 512), 0));
}

TEST(WebCryptoHmacTest, ComparesTheLengthWithTheData) {
  EXPECT_EQ(StatusToString(Status::ErrorHmacImportEmptyKey()),
            ImportOfLength(0, std::nullopt));
  EXPECT_EQ("Success", ImportOfLength(16, std::nullopt));
  EXPECT_EQ("Success", ImportOfLength(16, 128));
  EXPECT_EQ("Success", ImportOfLength(16, 121));
  EXPECT_EQ(StatusToString(Status::ErrorHmacImportBadLength()),
            ImportOfLength(1, 0));
  EXPECT_EQ(StatusToString(Status::ErrorHmacImportBadLength()),
            ImportOfLength(15, 128));
  EXPECT_EQ(StatusToString(Status::ErrorHmacImportBadLength()),
            ImportOfLength(16, 120));
}

// Import a huge hmac key (UINT_MAX bytes).
TEST(WebCryptoHmacTest, ImportRawKeyTooLarge) {
  // Invalid data of big length. This span is invalid, but ImportKey should fail
  // before actually reading the bytes, as the key is too large. The pointer is
  // not null, which the constructor of `span` checks.
  // SAFETY: Nothing reads the span.
  const base::span<const uint8_t> big_data =
      UNSAFE_BUFFERS(base::span(reinterpret_cast<const uint8_t*>(1),
                                size_t{std::numeric_limits<unsigned>::max()}));
  EXPECT_EQ(
      StatusToString(Status::ErrorDataTooLarge()),
      ImportKeyStatus(kWebCryptoKeyFormatRaw, big_data,
                      CreateHmacImportAlgorithm(kWebCryptoAlgorithmIdSha1),
                      /*extractable=*/true, kWebCryptoKeyUsageSign));
}

// Import an HMAC key with 16 bits of data and request a 12 bit key: the last 4
// bits have been set to zero.
TEST(WebCryptoHmacTest, TruncatesTheLastByte) {
  const WebCryptoAlgorithm algorithm =
      CreateHmacImportAlgorithm(kWebCryptoAlgorithmIdSha1, 12);
  EXPECT_EQ("b1f0", ExportRawKey(ImportRawKey("b1ff", algorithm,
                                              kWebCryptoKeyUsageSign)));

  WebCryptoKey key;
  ASSERT_EQ("Success", ImportJwkStatus(R"({"kty":"oct","k":"sf8"})", algorithm,
                                       /*extractable=*/true,
                                       kWebCryptoKeyUsageSign, &key));
  EXPECT_EQ("b1f0", ExportRawKey(key));
}

// The Web Crypto spec says that if a JWK value is present, but is inconsistent
// with the input value, the operation must fail.
TEST(WebCryptoHmacTest, ImportJwkInputConsistency) {
  const WebCryptoAlgorithm sha256 =
      CreateHmacImportAlgorithm(kWebCryptoAlgorithmIdSha256);
  const WebCryptoAlgorithm sha1 =
      CreateHmacImportAlgorithm(kWebCryptoAlgorithmIdSha1);
  const WebCryptoAlgorithm aes_cbc =
      CreateAlgorithm(kWebCryptoAlgorithmIdAesCbc);
  const std::string algorithm_error =
      StatusToString(Status::ErrorJwkAlgorithmInconsistent());
  const std::string use_error =
      StatusToString(Status::ErrorJwkUseInconsistent());
  const std::string both_error =
      StatusToString(Status::ErrorJwkUseAndKeyopsInconsistent());
  const std::string ext_error =
      StatusToString(Status::ErrorJwkExtInconsistent());
  const std::string usage_error =
      StatusToString(Status::ErrorCreateKeyBadUsages());

  struct Case {
    std::string_view members;
    WebCryptoAlgorithm algorithm;
    bool extractable;
    WebCryptoKeyUsageMask usages;
    std::string_view status;
  };
  const Case cases[] = {
      {"", sha256, false, kWebCryptoKeyUsageVerify, "Success"},
      {R"(,"alg":"HS256","use":"sig","ext":false)", sha256, false, kSignVerify,
       "Success"},
      {R"(,"ext":false)", sha256, true, kSignVerify, ext_error},
      {R"(,"ext":true)", sha256, true, kSignVerify, "Success"},
      {R"(,"ext":true)", sha256, false, kSignVerify, "Success"},
      {R"(,"alg":"HS256")", sha1, false, kSignVerify, algorithm_error},
      {R"(,"alg":"HS256")", aes_cbc, false, kWebCryptoKeyUsageEncrypt,
       algorithm_error},
      {R"(,"alg":"HS256","use":"sig")", aes_cbc, false,
       kWebCryptoKeyUsageEncrypt, use_error},
      {R"(,"use":"sig","key_ops":["sign","verify","encrypt"])", sha256, false,
       kSignVerify, both_error},
      {R"(,"alg":"HS256","use":"sig")", sha256, false,
       kWebCryptoKeyUsageEncrypt, usage_error},
      {R"(,"alg":"HS256")", sha256, false,
       kWebCryptoKeyUsageEncrypt | kSignVerify, usage_error},
  };
  for (const Case& test : cases) {
    SCOPED_TRACE(test.members);
    const std::string jwk =
        std::string(R"({"kty":"oct","k":"l3nZEgZCeX8XRwJdWyK3rGB8qwjhdY8v)"
                    R"(OkbIvh4lxTuMao9Y_--hdg")") +
        std::string(test.members) + "}";
    WebCryptoKey key;
    EXPECT_EQ(test.status,
              ImportJwkStatus(jwk, test.algorithm, test.extractable,
                              test.usages, &key));
    if (test.status == "Success") {
      EXPECT_EQ(test.extractable, key.Extractable());
      EXPECT_EQ(test.usages, key.Usages());
      EXPECT_EQ(320u, key.Algorithm().HmacParams()->LengthBits());
    }
  }
}

TEST(WebCryptoHmacTest, ImportExportJwk) {
  ImportExportJwkSymmetricKey(
      32, CreateHmacImportAlgorithm(kWebCryptoAlgorithmIdSha1), kSignVerify,
      R"("sign","verify")", "HS1");
  ImportExportJwkSymmetricKey(
      48, CreateHmacImportAlgorithm(kWebCryptoAlgorithmIdSha384),
      kWebCryptoKeyUsageSign, R"("sign")", "HS384");
  ImportExportJwkSymmetricKey(
      64, CreateHmacImportAlgorithm(kWebCryptoAlgorithmIdSha512),
      kWebCryptoKeyUsageVerify, R"("verify")", "HS512");
}

}  // namespace mitto::webcrypto
