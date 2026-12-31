// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: components/webcrypto/algorithm_registry.cc

#include "mitto/webcrypto/algorithm_registry.h"

#include <memory>

#include "base/no_destructor.h"
#include "mitto/webcrypto/algorithm_implementation.h"
#include "mitto/webcrypto/algorithm_implementations.h"
#include "mitto/webcrypto/status.h"

namespace mitto::webcrypto {

namespace {

// This class is used as a singleton. All methods must be threadsafe.
class AlgorithmRegistry {
 public:
  AlgorithmRegistry() : sha_(CreateShaImplementation()) {}

  const AlgorithmImplementation* GetAlgorithm(WebCryptoAlgorithmId id) const {
    switch (id) {
      case kWebCryptoAlgorithmIdSha1:
      case kWebCryptoAlgorithmIdSha256:
      case kWebCryptoAlgorithmIdSha384:
      case kWebCryptoAlgorithmIdSha512:
        return sha_.get();
      default:
        return nullptr;
    }
  }

 private:
  const std::unique_ptr<AlgorithmImplementation> sha_;
};

}  // namespace

Status GetAlgorithmImplementation(WebCryptoAlgorithmId id,
                                  const AlgorithmImplementation** impl) {
  static const base::NoDestructor<AlgorithmRegistry> algorithm_registry;
  *impl = algorithm_registry->GetAlgorithm(id);
  if (*impl) {
    return Status::Success();
  }
  return Status::ErrorUnsupported();
}

}  // namespace mitto::webcrypto
