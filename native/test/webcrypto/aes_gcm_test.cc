// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The cases of components/webcrypto's aes_gcm_unittest.cc.
//
// Upstream: components/webcrypto/algorithms/aes_gcm_unittest.cc

#include <stdint.h>

#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "mitto/test/unit_test.h"
#include "mitto/test/webcrypto/test_helpers.h"
#include "mitto/webcrypto/status.h"
#include "mitto/webcrypto/web_crypto_algorithm.h"
#include "mitto/webcrypto/web_crypto_algorithm_params.h"
#include "mitto/webcrypto/web_crypto_key.h"

namespace mitto::webcrypto {

namespace {

WebCryptoAlgorithm CreateAesGcmAlgorithm(std::vector<uint8_t> iv,
                                         std::vector<uint8_t> additional_data,
                                         uint8_t tag_length_bits) {
  return WebCryptoAlgorithm(kWebCryptoAlgorithmIdAesGcm,
                            std::make_unique<WebCryptoAeadParams>(
                                std::move(iv), true, std::move(additional_data),
                                true, tag_length_bits));
}

struct AesGcmKnownAnswer {
  std::string_view key;
  std::string_view iv;
  std::string_view plaintext;
  std::string_view additional;
  // With the authentication tag at its end.
  std::string_view ciphertext;
  uint8_t tagbits;
};

// NIST GCM test vectors:
// http://csrc.nist.gov/groups/STM/cavp/documents/mac/gcmtestvectors.zip
constexpr AesGcmKnownAnswer kAesGcmKnownAnswers[] = {
    {"cf063a34d4a9a76c2c86787d3f96db71", "113b9785971864c83b01c787", "", "",
     "72ac8493e3a5228b5d130a69d2510e42", 128},
    {"6dfa1a07c14f978020ace450ad663d18", "34edfa462a14c6969a680ec1", "",
     "2a35c7f5f8578e919a581c60500c04f6", "751f3098d59cf4ea1d2fb0853bde1c", 120},
    {"ed6cd876ceba555706674445c229c12d", "92ecbf74b765bc486383ca2e",
     "bfaaaea3880d72d4378561e2597a9b35", "95bd10d77dbe0e87fb34217f1a2e5efe",
     "bdd2ed6c66fa087dce617d7fd1ff6d93ba82e49c55a22ed02ca67da4ec6f", 112},
    {"e03548984a7ec8eaf0870637df0ac6bc17f7159315d0ae26a764fd224e483810",
     "f4feb26b846be4cd224dbc5133a5ae13814ebe19d3032acdd3a006463fdb71e83a9d5d966"
     "79f26cc1719dd6b4feb3bab5b4b7993d0c0681f36d105ad3002fb66b201538e2b7479838a"
     "b83402b0d816cd6e0fe5857e6f4adf92de8ee72b122ba1ac81795024943b7d0151bbf84ce"
     "87c8911f512c397d14112296da7ecdd0da52a",
     "69fd0c9da10b56ec6786333f8d76d4b74f8a434195f2f241f088b2520fb5fa29455df9893"
     "164fb1638abe6617915d9497a8fe2",
     "aab26eb3e7acd09a034a9e2651636ab3868e51281590ecc948355e457da42b7ad1391c7be"
     "0d9e82895e506173a81857c3226829fbd6dfb3f9657a71a2934445d7c05fa9401cddd5109"
     "016ba32c3856afaadc48de80b8a01b57cb",
     "fda718aa1ec163487e21afc34f5a3a34795a9ee71dd3e7ee9a18fdb24181dc982b29c6ec7"
     "23294a130ca2234952bb0ef68c0f34795fbe0",
     32},
};

}  // namespace

TEST(WebCryptoAesGcmTest, KnownAnswers) {
  for (const AesGcmKnownAnswer& test : kAesGcmKnownAnswers) {
    SCOPED_TRACE(test.ciphertext);
    const WebCryptoKey key =
        ImportRawKey(test.key, CreateAlgorithm(kWebCryptoAlgorithmIdAesGcm),
                     kWebCryptoKeyUsageEncrypt | kWebCryptoKeyUsageDecrypt);
    const std::vector<uint8_t> iv = HexStringToBytes(test.iv);
    const std::vector<uint8_t> additional = HexStringToBytes(test.additional);
    const WebCryptoAlgorithm algorithm =
        CreateAesGcmAlgorithm(iv, additional, test.tagbits);

    EXPECT_EQ(test.ciphertext, EncryptHex(algorithm, key, test.plaintext));
    EXPECT_EQ(test.plaintext, DecryptHex(algorithm, key, test.ciphertext));

    // Decryption should fail if any of the inputs are tampered with.
    EXPECT_EQ("OperationError",
              DecryptHex(CreateAesGcmAlgorithm(Corrupted(iv), additional,
                                               test.tagbits),
                         key, test.ciphertext));
    EXPECT_EQ("OperationError",
              DecryptHex(CreateAesGcmAlgorithm(iv, Corrupted(additional),
                                               test.tagbits),
                         key, test.ciphertext));
    EXPECT_EQ("OperationError",
              DecryptHex(algorithm, key, CorruptedHex(test.ciphertext)));

    // Try different incorrect tag lengths.
    for (const uint8_t length : {0, 8, 96, 120, 128, 160, 255}) {
      if (length != test.tagbits) {
        EXPECT_NE(test.plaintext,
                  DecryptHex(CreateAesGcmAlgorithm(iv, additional, length), key,
                             test.ciphertext));
      }
    }
  }
}

TEST(WebCryptoAesGcmTest, RefusesOtherTagLengths) {
  const WebCryptoKey key = ImportRawKey(
      kAesGcmKnownAnswers[0].key, CreateAlgorithm(kWebCryptoAlgorithmIdAesGcm),
      kWebCryptoKeyUsageEncrypt | kWebCryptoKeyUsageDecrypt);
  for (const uint8_t length : {0, 8, 33, 160}) {
    const WebCryptoAlgorithm algorithm =
        CreateAesGcmAlgorithm(std::vector<uint8_t>(12), {}, length);
    EXPECT_EQ(StatusToString(Status::ErrorInvalidAesGcmTagLength()),
              EncryptHex(algorithm, key, "00"));
    EXPECT_EQ(StatusToString(Status::ErrorInvalidAesGcmTagLength()),
              DecryptHex(algorithm, key, "00"));
  }
}

TEST(WebCryptoAesGcmTest, ImportExportJwk) {
  const WebCryptoAlgorithm algorithm =
      CreateAlgorithm(kWebCryptoAlgorithmIdAesGcm);
  ImportExportJwkSymmetricKey(
      16, algorithm, kWebCryptoKeyUsageEncrypt | kWebCryptoKeyUsageDecrypt,
      R"("encrypt","decrypt")", "A128GCM");
  ImportExportJwkSymmetricKey(32, algorithm, kWebCryptoKeyUsageDecrypt,
                              R"("decrypt")", "A256GCM");
}

}  // namespace mitto::webcrypto
