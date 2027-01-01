// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The cases of components/webcrypto's sha_unittest.cc, with its vectors, and
// what an algorithm that computes no digest gives.
//
// Upstream: components/test/data/webcrypto/sha.json
// Upstream: components/webcrypto/algorithms/sha_unittest.cc

#include <stddef.h>
#include <stdint.h>

#include <string_view>
#include <vector>

#include "base/strings/string_number_conversions.h"
#include "mitto/test/unit_test.h"
#include "mitto/webcrypto/algorithm_dispatch.h"
#include "mitto/webcrypto/status.h"
#include "mitto/webcrypto/web_crypto_algorithm.h"
#include "mitto/webcrypto/web_crypto_algorithm_params.h"

namespace mitto::webcrypto {

namespace {

struct DigestSample {
  WebCryptoAlgorithmId algorithm;
  // The input in hexadecimal, and how many times it repeats.
  std::string_view input;
  size_t repeat;
  std::string_view output;
};

// The vectors of sha.json.
constexpr DigestSample kDigestSamples[] = {
    {kWebCryptoAlgorithmIdSha1, "", 1,
     "da39a3ee5e6b4b0d3255bfef95601890afd80709"},
    {kWebCryptoAlgorithmIdSha256, "", 1,
     "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855"},
    {kWebCryptoAlgorithmIdSha384, "", 1,
     "38b060a751ac96384cd9327eb1b1e36a21fdb71114be07434c0cc7bf63f6e1da274e"
     "debfe76f65fbd51ad2f14898b95b"},
    {kWebCryptoAlgorithmIdSha512, "", 1,
     "cf83e1357eefb8bdf1542850d66d8007d620e4050b5715dc83f4a921d36ce9ce47d0"
     "d13c5d85f2b0ff8318d2877eec2f63b931bd47417a81a538327af927da3e"},
    {kWebCryptoAlgorithmIdSha1, "00", 1,
     "5ba93c9db0cff93f52b521d7420e43f6eda2784f"},
    {kWebCryptoAlgorithmIdSha256, "00", 1,
     "6e340b9cffb37a989ca544e6bb780a2c78901d3fb33738768511a30617afa01d"},
    {kWebCryptoAlgorithmIdSha384, "00", 1,
     "bec021b4f368e3069134e012c2b4307083d3a9bdd206e24e5f0d86e13d6636655933"
     "ec2b413465966817a9c208a11717"},
    {kWebCryptoAlgorithmIdSha512, "00", 1,
     "b8244d028981d693af7b456af8efa4cad63d282e19ff14942c246e50d9351d22704a"
     "802a71c3580b6370de4ceb293c324a8423342557d4e5c38438f0e36910ee"},
    {kWebCryptoAlgorithmIdSha1, "000102030405", 1,
     "868460d98d09d8bbb93d7b6cdd15cc7fbec676b9"},
    {kWebCryptoAlgorithmIdSha256, "000102030405", 1,
     "17e88db187afd62c16e5debf3e6527cd006bc012bc90b51a810cd80c2d511f43"},
    {kWebCryptoAlgorithmIdSha384, "000102030405", 1,
     "79f4738706fce9650ac60266675c3cd07298b09923850d525604d040e6e448adc7dc"
     "22780d7e1b95bfeaa86a678e4552"},
    {kWebCryptoAlgorithmIdSha512, "000102030405", 1,
     "2f3831bccc94cf061bcfa5f8c23c1429d26e3bc6b76edad93d9025cb91c903af6cf9"
     "c935dc37193c04c2c66e7d9de17c358284418218afea2160147aaa912f4c"},
    {kWebCryptoAlgorithmIdSha1, "000102030405", 64,
     "e38fdf41b8041b07c24499afa61081766c8d0869"},
    {kWebCryptoAlgorithmIdSha256, "000102030405", 64,
     "73c5a698c25f1d72920d895d8dc2461cac9b73ec39ddbd1eda3ac74ffb530fd8"},
    {kWebCryptoAlgorithmIdSha384, "000102030405", 64,
     "92276ce0d63a013305d8d4a1b0fa99900fbff5d5f16d74b2340ac5ec996fc41cec76"
     "5d3abcd7d4bb0b7fd9354ab27c08"},
    {kWebCryptoAlgorithmIdSha512, "000102030405", 64,
     "3c898c2d185e74802bae5d9a5d562b079086e3bf5f982a2eea65a544b7d265e96a69"
     "09575a2218b5de3e7089ea9b9147386f88755299b4d407ee65de9ce0c85c"},
};

}  // namespace

TEST(WebCryptoShaTest, DigestSampleSets) {
  for (const DigestSample& sample : kDigestSamples) {
    SCOPED_TRACE(sample.output);
    std::vector<uint8_t> once;
    ASSERT_TRUE(sample.input.empty() ||
                base::HexStringToBytes(sample.input, &once));
    std::vector<uint8_t> input;
    for (size_t i = 0; i < sample.repeat; ++i) {
      input.insert(input.end(), once.begin(), once.end());
    }

    std::vector<uint8_t> output;
    const Status status =
        Digest(WebCryptoAlgorithm(sample.algorithm, nullptr), input, &output);
    ASSERT_TRUE(status.IsSuccess());
    EXPECT_EQ(sample.output, base::HexEncodeLower(output));
  }
}

TEST(WebCryptoShaTest, AnotherAlgorithmIsUnsupported) {
  std::vector<uint8_t> output;
  const Status status = Digest(
      WebCryptoAlgorithm(kWebCryptoAlgorithmIdHmac, nullptr), {}, &output);
  EXPECT_TRUE(status.IsError());
  EXPECT_EQ(kWebCryptoErrorTypeNotSupported, status.error_type());
  EXPECT_EQ("The requested operation is unsupported", status.error_details());
}

}  // namespace mitto::webcrypto
