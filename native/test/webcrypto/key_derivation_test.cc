// HKDF with the vectors of RFC 5869, and with SHA-384 and SHA-512 for the same
// input, and PBKDF2 with those of RFC 6070 and RFC 7914, and with the other two
// hashes.

#include <stdint.h>

#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "mitto/test/unit_test.h"
#include "mitto/test/webcrypto/test_helpers.h"
#include "mitto/webcrypto/status.h"
#include "mitto/webcrypto/web_crypto_algorithm.h"
#include "mitto/webcrypto/web_crypto_algorithm_params.h"
#include "mitto/webcrypto/web_crypto_key.h"

namespace mitto::webcrypto {

namespace {

constexpr WebCryptoKeyUsageMask kDerive =
    kWebCryptoKeyUsageDeriveKey | kWebCryptoKeyUsageDeriveBits;

WebCryptoKey ImportBaseKey(WebCryptoAlgorithmId id, std::string_view hex) {
  WebCryptoKey key;
  EXPECT_EQ("Success",
            ImportKeyStatus(kWebCryptoKeyFormatRaw, HexStringToBytes(hex),
                            CreateAlgorithm(id), /*extractable=*/false, kDerive,
                            &key));
  return key;
}

WebCryptoAlgorithm CreateHkdfAlgorithm(WebCryptoAlgorithmId hash,
                                       std::string_view salt,
                                       std::string_view info) {
  return WebCryptoAlgorithm(kWebCryptoAlgorithmIdHkdf,
                            std::make_unique<WebCryptoHkdfParams>(
                                CreateAlgorithm(hash), HexStringToBytes(salt),
                                HexStringToBytes(info)));
}

WebCryptoAlgorithm CreatePbkdf2Algorithm(WebCryptoAlgorithmId hash,
                                         std::string_view salt,
                                         unsigned iterations) {
  return WebCryptoAlgorithm(
      kWebCryptoAlgorithmIdPbkdf2,
      std::make_unique<WebCryptoPbkdf2Params>(
          CreateAlgorithm(hash), HexStringToBytes(salt), iterations));
}

struct HkdfKnownAnswer {
  WebCryptoAlgorithmId hash;
  std::string_view key;
  std::string_view salt;
  std::string_view info;
  std::string_view output;
};

constexpr HkdfKnownAnswer kHkdfKnownAnswers[] = {
    {kWebCryptoAlgorithmIdSha256,
     "0b0b0b0b0b0b0b0b0b0b0b0b0b0b0b0b0b0b0b0b0b0b",
     "000102030405060708090a0b0c", "f0f1f2f3f4f5f6f7f8f9",
     "3cb25f25faacd57a90434f64d0362f2a2d2d0a90cf1a5a4c5db02d56ecc4c5bf34007208"
     "d5b887185865"},
    {kWebCryptoAlgorithmIdSha256,
     "0b0b0b0b0b0b0b0b0b0b0b0b0b0b0b0b0b0b0b0b0b0b", "", "",
     "8da4e775a563c18f715f802a063c5a31b8a11f5c5ee1879ec3454e5f3c738d2d9d201395"
     "faa4b61a96c8"},
    {kWebCryptoAlgorithmIdSha1, "0b0b0b0b0b0b0b0b0b0b0b",
     "000102030405060708090a0b0c", "f0f1f2f3f4f5f6f7f8f9",
     "085a01ea1b10f36933068b56efa5ad81a4f14b822f5b091568a9cdd4f155fda2c22e4224"
     "78d305f3f896"},
    {kWebCryptoAlgorithmIdSha384,
     "0b0b0b0b0b0b0b0b0b0b0b0b0b0b0b0b0b0b0b0b0b0b",
     "000102030405060708090a0b0c", "f0f1f2f3f4f5f6f7f8f9",
     "9b5097a86038b805309076a44b3a9f38063e25b516dcbf369f394cfab43685f748b64577"
     "63e4f0204fc5"},
    {kWebCryptoAlgorithmIdSha512,
     "0b0b0b0b0b0b0b0b0b0b0b0b0b0b0b0b0b0b0b0b0b0b",
     "000102030405060708090a0b0c", "f0f1f2f3f4f5f6f7f8f9",
     "832390086cda71fb47625bb5ceb168e4c8e26a1a16ed34d9fc7fe92c1481579338da362c"
     "b8d9f925d7cb"},
};

struct Pbkdf2KnownAnswer {
  WebCryptoAlgorithmId hash;
  std::string_view password;
  std::string_view salt;
  unsigned iterations;
  std::string_view output;
};

constexpr Pbkdf2KnownAnswer kPbkdf2KnownAnswers[] = {
    {kWebCryptoAlgorithmIdSha1, "70617373776f7264", "73616c74", 1,
     "0c60c80f961f0e71f3a9b524af6012062fe037a6"},
    {kWebCryptoAlgorithmIdSha1, "70617373776f7264", "73616c74", 4096,
     "4b007901b765489abead49d926f721d065a429c1"},
    {kWebCryptoAlgorithmIdSha1,
     "70617373776f726450415353574f524470617373776f7264",
     "73616c7453414c5473616c7453414c5473616c7453414c5473616c7453414c5473616c74",
     4096, "3d2eec4fe41c849b80c8d83662c0e44a8b291a964cf2f07038"},
    {kWebCryptoAlgorithmIdSha256, "706173737764", "73616c74", 1,
     "55ac046e56e3089fec1691c22544b605f94185216dde0465e68b9d57c20dacbc49ca9ccc"
     "f179b645991664b39d77ef317c71b845b1e30bd509112041d3a19783"},
    {kWebCryptoAlgorithmIdSha384, "", "", 1,
     "4bb042a5c28cee6f66f991c717fd7702"},
    {kWebCryptoAlgorithmIdSha512, "70617373776f7264", "73616c74", 2,
     "e1d9c16aa681708a45f5c7c4e215ceb66e011a2e9f0040713f18aefdb866d53cf76cab28"
     "68a39b9f7840edce4fef5a82be67335c77a6068e04112754f27ccf4e"},
};

}  // namespace

TEST(WebCryptoHkdfTest, KnownAnswers) {
  for (const HkdfKnownAnswer& test : kHkdfKnownAnswers) {
    SCOPED_TRACE(test.output);
    EXPECT_EQ(
        test.output,
        DeriveBitsHex(CreateHkdfAlgorithm(test.hash, test.salt, test.info),
                      ImportBaseKey(kWebCryptoAlgorithmIdHkdf, test.key),
                      test.output.size() * 4));
  }
}

TEST(WebCryptoHkdfTest, RefusesOtherLengths) {
  const WebCryptoKey key = ImportBaseKey(kWebCryptoAlgorithmIdHkdf, "0b");
  const WebCryptoAlgorithm algorithm =
      CreateHkdfAlgorithm(kWebCryptoAlgorithmIdSha256, "", "");
  EXPECT_EQ("", DeriveBitsHex(algorithm, key, 0));
  EXPECT_EQ(StatusToString(Status::ErrorHkdfDeriveBitsLengthNotSpecified()),
            DeriveBitsHex(algorithm, key, std::nullopt));
  EXPECT_EQ(StatusToString(Status::ErrorHkdfLengthNotWholeByte()),
            DeriveBitsHex(algorithm, key, 12));
  // At most 255 times the hash.
  EXPECT_EQ(size_t{255 * 64}, DeriveBitsHex(algorithm, key, 255 * 256).size());
  EXPECT_EQ(StatusToString(Status::ErrorHkdfLengthTooLong()),
            DeriveBitsHex(algorithm, key, 255 * 256 + 8));
}

TEST(WebCryptoPbkdf2Test, KnownAnswers) {
  for (const Pbkdf2KnownAnswer& test : kPbkdf2KnownAnswers) {
    SCOPED_TRACE(test.output);
    EXPECT_EQ(test.output,
              DeriveBitsHex(
                  CreatePbkdf2Algorithm(test.hash, test.salt, test.iterations),
                  ImportBaseKey(kWebCryptoAlgorithmIdPbkdf2, test.password),
                  test.output.size() * 4));
  }
}

TEST(WebCryptoPbkdf2Test, RefusesOtherLengthsAndNoIterations) {
  const WebCryptoKey key = ImportBaseKey(kWebCryptoAlgorithmIdPbkdf2, "70");
  const WebCryptoAlgorithm algorithm =
      CreatePbkdf2Algorithm(kWebCryptoAlgorithmIdSha256, "", 1);
  EXPECT_EQ("", DeriveBitsHex(algorithm, key, 0));
  EXPECT_EQ(StatusToString(Status::ErrorPbkdf2DeriveBitsLengthNotSpecified()),
            DeriveBitsHex(algorithm, key, std::nullopt));
  EXPECT_EQ(StatusToString(Status::ErrorPbkdf2InvalidLength()),
            DeriveBitsHex(algorithm, key, 12));
  EXPECT_EQ(
      StatusToString(Status::ErrorPbkdf2Iterations0()),
      DeriveBitsHex(CreatePbkdf2Algorithm(kWebCryptoAlgorithmIdSha256, "", 0),
                    key, 128));
}

TEST(WebCryptoKeyDerivationTest, ImportsNoExtractableKey) {
  for (const WebCryptoAlgorithmId id :
       {kWebCryptoAlgorithmIdHkdf, kWebCryptoAlgorithmIdPbkdf2}) {
    EXPECT_EQ(
        StatusToString(Status::ErrorImportExtractableKdfKey()),
        ImportKeyStatus(kWebCryptoKeyFormatRaw, std::vector<uint8_t>(16),
                        CreateAlgorithm(id), /*extractable=*/true, kDerive));
    EXPECT_EQ(StatusToString(Status::ErrorCreateKeyBadUsages()),
              ImportKeyStatus(kWebCryptoKeyFormatRaw, std::vector<uint8_t>(16),
                              CreateAlgorithm(id), /*extractable=*/false,
                              kWebCryptoKeyUsageSign));
    EXPECT_EQ(
        StatusToString(Status::ErrorUnsupportedImportKeyFormat()),
        ImportKeyStatus(kWebCryptoKeyFormatJwk, std::vector<uint8_t>(16),
                        CreateAlgorithm(id), /*extractable=*/false, kDerive));
  }
}

}  // namespace mitto::webcrypto
