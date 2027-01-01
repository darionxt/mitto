// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: components/webcrypto/algorithms/util.cc

#include "mitto/webcrypto/algorithms/util.h"

#include "third_party/boringssl/src/include/openssl/digest.h"

namespace mitto::webcrypto {

const EVP_MD* GetDigest(WebCryptoAlgorithmId id) {
  switch (id) {
    case kWebCryptoAlgorithmIdSha1:
      return EVP_sha1();
    case kWebCryptoAlgorithmIdSha256:
      return EVP_sha256();
    case kWebCryptoAlgorithmIdSha384:
      return EVP_sha384();
    case kWebCryptoAlgorithmIdSha512:
      return EVP_sha512();
    default:
      return nullptr;
  }
}

}  // namespace mitto::webcrypto
