// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: components/webcrypto/algorithm_implementation.cc

#include "mitto/webcrypto/algorithm_implementation.h"

#include "mitto/webcrypto/status.h"

namespace mitto::webcrypto {

AlgorithmImplementation::~AlgorithmImplementation() = default;

Status AlgorithmImplementation::Digest(const WebCryptoAlgorithm& algorithm,
                                       base::span<const uint8_t> data,
                                       std::vector<uint8_t>* buffer) const {
  return Status::ErrorUnsupported();
}

}  // namespace mitto::webcrypto
