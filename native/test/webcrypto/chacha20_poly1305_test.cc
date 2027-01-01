// ChaCha20-Poly1305 with the vector of RFC 8439, 2.8.2, and one without data.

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

namespace mitto::webcrypto {

namespace {

constexpr std::string_view kTestKey =
    "808182838485868788898a8b8c8d8e8f909192939495969798999a9b9c9d9e9f";
constexpr std::string_view kTestIv = "070000004041424344454647";

constexpr WebCryptoKeyUsageMask kEncryptDecrypt =
    kWebCryptoKeyUsageEncrypt | kWebCryptoKeyUsageDecrypt;

WebCryptoAlgorithm CreateChaCha20Algorithm(std::string_view iv,
                                           std::string_view additional_data,
                                           uint8_t tag_length_bits = 128) {
  return WebCryptoAlgorithm(
      kWebCryptoAlgorithmIdChaCha20Poly1305,
      std::make_unique<WebCryptoAeadParams>(HexStringToBytes(iv), true,
                                            HexStringToBytes(additional_data),
                                            true, tag_length_bits));
}

WebCryptoKey ImportTestKey() {
  return ImportRawKey(kTestKey,
                      CreateAlgorithm(kWebCryptoAlgorithmIdChaCha20Poly1305),
                      kEncryptDecrypt);
}

struct ChaCha20KnownAnswer {
  std::string_view additional;
  std::string_view plaintext;
  std::string_view ciphertext;
};

constexpr ChaCha20KnownAnswer kChaCha20KnownAnswers[] = {
    {"50515253c0c1c2c3c4c5c6c7",
     "4c616469657320616e642047656e746c656d656e206f662074686520636c617373206f66"
     "202739393a204966204920636f756c64206f6666657220796f75206f6e6c79206f6e6520"
     "74697020666f7220746865206675747572652c2073756e73637265656e20776f756c6420"
     "62652069742e",
     "d31a8d34648e60db7b86afbc53ef7ec2a4aded51296e08fea9e2b5a736ee62d63dbea45e"
     "8ca9671282fafb69da92728b1a71de0a9e060b2905d6a5b67ecd3b3692ddbd7f2d778b8c"
     "9803aee328091b58fab324e4fad675945585808b4831d7bc3ff4def08e4b7a9de576d265"
     "86cec64b61161ae10b594f09e26a7e902ecbd0600691"},
    {"", "", "a0784d7a4716f3feb4f64e7f4b39bf04"},
};

}  // namespace

TEST(WebCryptoChaCha20Poly1305Test, KnownAnswers) {
  const WebCryptoKey key = ImportTestKey();
  for (const ChaCha20KnownAnswer& test : kChaCha20KnownAnswers) {
    SCOPED_TRACE(test.ciphertext);
    const WebCryptoAlgorithm algorithm =
        CreateChaCha20Algorithm(kTestIv, test.additional);

    EXPECT_EQ(test.ciphertext, EncryptHex(algorithm, key, test.plaintext));
    EXPECT_EQ(test.plaintext, DecryptHex(algorithm, key, test.ciphertext));
    EXPECT_EQ("OperationError",
              DecryptHex(algorithm, key, CorruptedHex(test.ciphertext)));
    EXPECT_EQ("OperationError",
              DecryptHex(CreateChaCha20Algorithm(kTestIv, "00"), key,
                         test.ciphertext));
    EXPECT_EQ(StatusToString(Status::ErrorDataTooSmall()),
              DecryptHex(algorithm, key, test.ciphertext.substr(0, 30)));
  }
}

TEST(WebCryptoChaCha20Poly1305Test, RefusesOtherParams) {
  const WebCryptoKey key = ImportTestKey();
  for (const std::string_view iv :
       {"", "0700000040414243444546", "07000000404142434445464748"}) {
    EXPECT_EQ(StatusToString(Status::ErrorIncorrectSizeChaCha20Poly1305Iv()),
              EncryptHex(CreateChaCha20Algorithm(iv, ""), key, ""));
    EXPECT_EQ(StatusToString(Status::ErrorIncorrectSizeChaCha20Poly1305Iv()),
              DecryptHex(CreateChaCha20Algorithm(iv, ""), key, ""));
  }
  for (const uint8_t length : {0, 96, 120, 129}) {
    EXPECT_EQ(
        StatusToString(Status::ErrorInvalidChaCha20Poly1305TagLength()),
        EncryptHex(CreateChaCha20Algorithm(kTestIv, "", length), key, ""));
    EXPECT_EQ(
        StatusToString(Status::ErrorInvalidChaCha20Poly1305TagLength()),
        DecryptHex(CreateChaCha20Algorithm(kTestIv, "", length), key, ""));
  }
}

TEST(WebCryptoChaCha20Poly1305Test, ImportExportJwk) {
  const WebCryptoAlgorithm algorithm =
      CreateAlgorithm(kWebCryptoAlgorithmIdChaCha20Poly1305);
  ImportExportJwkSymmetricKey(32, algorithm, kEncryptDecrypt,
                              R"("encrypt","decrypt")", "C20P");
  EXPECT_EQ(StatusToString(Status::ErrorJwkAlgorithmInconsistent()),
            ImportJwkStatus(R"({"kty":"oct","alg":"A256GCM","k":""})",
                            algorithm, /*extractable=*/true, kEncryptDecrypt));
}

TEST(WebCryptoChaCha20Poly1305Test, ImportsKeysOf32BytesOnly) {
  const WebCryptoAlgorithm algorithm =
      CreateAlgorithm(kWebCryptoAlgorithmIdChaCha20Poly1305);
  for (const size_t bytes : {0, 16, 31, 33}) {
    EXPECT_EQ(StatusToString(Status::ErrorImportChaCha20Poly1305KeyLength()),
              ImportKeyStatus(kWebCryptoKeyFormatRawSecret,
                              std::vector<uint8_t>(bytes), algorithm,
                              /*extractable=*/true, kEncryptDecrypt));
  }
  EXPECT_EQ("Success", ImportKeyStatus(kWebCryptoKeyFormatRawSecret,
                                       std::vector<uint8_t>(32), algorithm,
                                       /*extractable=*/true, kEncryptDecrypt));
  EXPECT_EQ(StatusToString(Status::ErrorCreateKeyBadUsages()),
            ImportKeyStatus(kWebCryptoKeyFormatRawSecret,
                            std::vector<uint8_t>(32), algorithm,
                            /*extractable=*/true, kWebCryptoKeyUsageSign));
}

}  // namespace mitto::webcrypto
