// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The entry points of the DOM's SubtleCrypto: each runs its operation and
// completes the result.
//
// Upstream: components/webcrypto/webcrypto_impl.h

#ifndef MITTO_WEBCRYPTO_WEBCRYPTO_IMPL_H_
#define MITTO_WEBCRYPTO_WEBCRYPTO_IMPL_H_

#include <stdint.h>

#include <vector>

namespace mitto::webcrypto {

class WebCryptoAlgorithm;
class WebCryptoResult;

// WebCryptoImpl is threadsafe, and holds nothing.
class WebCryptoImpl {
 public:
  WebCryptoImpl() = delete;

  static void Digest(const WebCryptoAlgorithm& algorithm,
                     const std::vector<uint8_t>& data,
                     WebCryptoResult result);
};

}  // namespace mitto::webcrypto

#endif  // MITTO_WEBCRYPTO_WEBCRYPTO_IMPL_H_
