// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Helpers that several of the algorithms share.
//
// Upstream: components/webcrypto/algorithms/util.h

#ifndef MITTO_WEBCRYPTO_ALGORITHMS_UTIL_H_
#define MITTO_WEBCRYPTO_ALGORITHMS_UTIL_H_

#include "mitto/webcrypto/web_crypto_algorithm.h"
#include "third_party/boringssl/src/include/openssl/base.h"

namespace mitto::webcrypto {

// Returns the EVP_MD that corresponds with |id|, or null on failure.
const EVP_MD* GetDigest(WebCryptoAlgorithmId id);

}  // namespace mitto::webcrypto

#endif  // MITTO_WEBCRYPTO_ALGORITHMS_UTIL_H_
