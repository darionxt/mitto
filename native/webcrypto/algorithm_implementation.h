// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// What executes the operations of an algorithm, on BoringSSL.
//
// Upstream: components/webcrypto/algorithm_implementation.h

#ifndef MITTO_WEBCRYPTO_ALGORITHM_IMPLEMENTATION_H_
#define MITTO_WEBCRYPTO_ALGORITHM_IMPLEMENTATION_H_

#include <stdint.h>

#include <vector>

#include "base/containers/span.h"

namespace mitto::webcrypto {

class Status;
class WebCryptoAlgorithm;

// AlgorithmImplementation is a base class for *executing* the operations of an
// algorithm (generating keys, encrypting, signing, etc.).
//
// This is in contrast to WebCryptoAlgorithm which instead *describes* the
// operation and its parameters.
//
// AlgorithmImplementation has reasonable default implementations for all
// methods which behave as if the operation is unsupported, so
// implementations need only override the applicable methods.
//
// Unless stated otherwise methods of AlgorithmImplementation are responsible
// for sanitizing their inputs. The following can be assumed:
//
//   * |algorithm.Id()| matches the algorithm under which the implementation was
//     registered.
//   * |algorithm| has the correct parameters type for the operation.
class AlgorithmImplementation {
 public:
  virtual ~AlgorithmImplementation();

  // This is what is run whenever the spec says:
  //    "Let result be the result of performing the digest operation"
  //
  // (crypto.subtle.digest() dispatches to this)
  virtual Status Digest(const WebCryptoAlgorithm& algorithm,
                        base::span<const uint8_t> data,
                        std::vector<uint8_t>* buffer) const;
};

}  // namespace mitto::webcrypto

#endif  // MITTO_WEBCRYPTO_ALGORITHM_IMPLEMENTATION_H_
