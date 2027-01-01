// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The cases of components/webcrypto's aes_ctr_unittest.cc.
//
// Upstream: components/webcrypto/algorithms/aes_ctr_unittest.cc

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

constexpr std::string_view k128BitTestKey = "7691be035e5020a8ac6e618529f9a0dc";
constexpr std::string_view k256BitTestKey =
    "f6d66d6bd52d59bb0796365879eff886c66dd51a5b6a99744b50590c87a23884";

// A counter of zeros but for its last byte.
std::vector<uint8_t> CounterOf(uint8_t last) {
  std::vector<uint8_t> counter(16);
  counter[15] = last;
  return counter;
}

WebCryptoAlgorithm CreateAesCtrAlgorithm(std::vector<uint8_t> counter,
                                         uint8_t length_bits) {
  return WebCryptoAlgorithm(
      kWebCryptoAlgorithmIdAesCtr,
      std::make_unique<WebCryptoAesCtrParams>(length_bits, std::move(counter)));
}

WebCryptoKey ImportAesCtrKey(std::string_view key) {
  return ImportRawKey(key, CreateAlgorithm(kWebCryptoAlgorithmIdAesCtr),
                      kWebCryptoKeyUsageEncrypt | kWebCryptoKeyUsageDecrypt);
}

struct AesCtrKnownAnswer {
  std::string_view key;
  std::string_view plaintext;
  std::string_view counter;
  uint8_t counter_length;
  std::string_view ciphertext;
};

constexpr AesCtrKnownAnswer kAesCtrKnownAnswers[] = {
    // RFC 3686 test vector #3:
    {k128BitTestKey,
     "000102030405060708090a0b0c0d0e0f101112131415161718191a1b1c1d1e1f20212223",
     "00e0017b27777f3f4a1786f000000001", 32,
     "c1cf48a89f2ffdd9cf4652e9efdb72d74540a42bde6d7836d59a5ceaaef3105325b2072"
     "f"},
    // RFC 3686 test vector #8:
    {k256BitTestKey,
     "000102030405060708090a0b0c0d0e0f101112131415161718191a1b1c1d1e1f",
     "00faac24c1585ef15a43d87500000001", 32,
     "f05e231b3894612c49ee000b804eb2a9b8306b508f839d6a5530831d9344af1c"},
    // Empty plaintext, same key as above:
    {k256BitTestKey, "", "00faac24c1585ef15a43d87500000001", 32, ""},
    // 32-bit counter wraparound:
    {k256BitTestKey,
     "f05e231b3894612c49ee000b804eb2a9b8306b508f839d6a5530831d9344af1cc1cf48a89"
     "f2ffdd9cf4652e9efdb72d7",
     "00faac24c1585ef15a43d875ffffffff", 32,
     "2e32e02ff9e69a1d6b78ac4308a67592c5dd5505589b79183d4189619a1467e4319069b0a"
     "3be9af28ea158e96398ce71"},
    // 1-bit counter wraparound:
    {k128BitTestKey,
     "c05e231b3894612c49ee000b804eb2a6b8306b508f839d6a5530831d9344af1c",
     "00faac24c1585ef15a43d875000000ff", 1,
     "52334727723a84f4278fb319386cd7b5587dd8b2d9aa394d83ef8a826c4761aa"},
    // 4-bit counter wraparound:
    {k128BitTestKey,
     "c05e231b3894612c49ee000b804eb2a6b8306b508f839d6a5530831d9344af1c141516171"
     "8191a1b1c1d1e1f20212223",
     "00faac24c1585ef15a43d8750000111e", 4,
     "5573894046def46162ed54966a22d8f0517b61a0ce7e657a5a5124a7f62aae149a3c78567"
     "11c59d67f34f31374cf7a72"},
    // same, but plaintext is not a multiple of block size:
    {k128BitTestKey,
     "c05e231b3894612c49ee000b804eb2a6b8306b508f839d6a5530831d9344af1c141516171"
     "8191a1b1c1d1e1f20",
     "00faac24c1585ef15a43d8750000111e", 4,
     "5573894046def46162ed54966a22d8f0517b61a0ce7e657a5a5124a7f62aae149a3c78567"
     "11c59d67f34f31374"},
    // 128-bit counter wraparound:
    {k128BitTestKey,
     "c05e231b3894612c49ee000b804eb2a6b8306b508f839d6a5530831d9344af1c141516171"
     "8191a1b1c1d1e1f20212223",
     "fffffffffffffffffffffffffffffffe", 128,
     "d2c49b275bc73814dc90ece98959041c9a3481f2247e08b0af5d8de3f521c9daf535b0a81"
     "56df9d2370ee7328103c8ad"},
};

}  // namespace

TEST(WebCryptoAesCtrTest, EncryptDecryptKnownAnswer) {
  for (const AesCtrKnownAnswer& test : kAesCtrKnownAnswers) {
    SCOPED_TRACE(test.ciphertext);
    const WebCryptoKey key = ImportAesCtrKey(test.key);
    const WebCryptoAlgorithm algorithm = CreateAesCtrAlgorithm(
        HexStringToBytes(test.counter), test.counter_length);

    EXPECT_EQ(test.ciphertext, EncryptHex(algorithm, key, test.plaintext));
    EXPECT_EQ(test.plaintext, DecryptHex(algorithm, key, test.ciphertext));
  }
}

TEST(WebCryptoAesCtrTest, RefusesOtherCounters) {
  const WebCryptoKey key = ImportAesCtrKey(k128BitTestKey);
  // The counter block must be exactly 16 bytes.
  for (const size_t bad_length : {0, 15, 17}) {
    const WebCryptoAlgorithm algorithm =
        CreateAesCtrAlgorithm(std::vector<uint8_t>(bad_length), 128);
    EXPECT_EQ(StatusToString(Status::ErrorIncorrectSizeAesCtrCounter()),
              EncryptHex(algorithm, key, "00"));
    EXPECT_EQ(StatusToString(Status::ErrorIncorrectSizeAesCtrCounter()),
              DecryptHex(algorithm, key, "00"));
  }
  // The counter length cannot be less than 1 or greater than 128.
  for (const uint8_t bad_length : {0, 129}) {
    const WebCryptoAlgorithm algorithm =
        CreateAesCtrAlgorithm(CounterOf(0), bad_length);
    EXPECT_EQ(StatusToString(Status::ErrorInvalidAesCtrCounterLength()),
              EncryptHex(algorithm, key, "00"));
    EXPECT_EQ(StatusToString(Status::ErrorInvalidAesCtrCounterLength()),
              DecryptHex(algorithm, key, "00"));
  }
}

// Wrap-around is allowed, however if the counter repeats itself an error should
// be thrown.
//
// Using a 4-bit counter it is possible to encrypt 16 blocks. However the 17th
// block would end up wrapping back to the starting value.
TEST(WebCryptoAesCtrTest, OverflowAndRepeatCounter) {
  const WebCryptoKey key = ImportAesCtrKey(k128BitTestKey);
  const std::string blocks_16(512, '0');
  const std::string blocks_17(544, '0');
  for (const uint8_t start : {0, 1, 15}) {
    const WebCryptoAlgorithm algorithm =
        CreateAesCtrAlgorithm(CounterOf(start), 4);
    EXPECT_EQ(blocks_16.size(), EncryptHex(algorithm, key, blocks_16).size());
    EXPECT_EQ(StatusToString(Status::ErrorAesCtrInputTooLongCounterRepeated()),
              EncryptHex(algorithm, key, blocks_17));
    EXPECT_EQ(StatusToString(Status::ErrorAesCtrInputTooLongCounterRepeated()),
              DecryptHex(algorithm, key, blocks_17));
  }
}

}  // namespace mitto::webcrypto
