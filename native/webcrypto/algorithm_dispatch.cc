// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: components/webcrypto/algorithm_dispatch.cc

#include "mitto/webcrypto/algorithm_dispatch.h"

#include "mitto/webcrypto/algorithm_implementation.h"
#include "mitto/webcrypto/algorithm_registry.h"
#include "mitto/webcrypto/status.h"
#include "mitto/webcrypto/web_crypto_algorithm.h"

namespace mitto::webcrypto {

Status Digest(const WebCryptoAlgorithm& algorithm,
              base::span<const uint8_t> data,
              std::vector<uint8_t>* buffer) {
  const AlgorithmImplementation* impl = nullptr;
  Status status = GetAlgorithmImplementation(algorithm.Id(), &impl);
  if (status.IsError()) {
    return status;
  }

  return impl->Digest(algorithm, data, buffer);
}

}  // namespace mitto::webcrypto
