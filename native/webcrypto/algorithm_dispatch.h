// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The operations of the Web Cryptography API, each run at once on the thread
// that calls it.
//
// Upstream: components/webcrypto/algorithm_dispatch.h

#ifndef MITTO_WEBCRYPTO_ALGORITHM_DISPATCH_H_
#define MITTO_WEBCRYPTO_ALGORITHM_DISPATCH_H_

#include <stdint.h>

#include <vector>

#include "base/containers/span.h"

namespace mitto::webcrypto {

class Status;
class WebCryptoAlgorithm;

// These functions provide an entry point for synchronous webcrypto operations.
//
// The inputs to these methods come from the DOM, which has validated that the
// algorithm has the parameters that the operation takes.
Status Digest(const WebCryptoAlgorithm& algorithm,
              base::span<const uint8_t> data,
              std::vector<uint8_t>* buffer);

}  // namespace mitto::webcrypto

#endif  // MITTO_WEBCRYPTO_ALGORITHM_DISPATCH_H_
