// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: components/webcrypto/algorithm_registry.h

#ifndef MITTO_WEBCRYPTO_ALGORITHM_REGISTRY_H_
#define MITTO_WEBCRYPTO_ALGORITHM_REGISTRY_H_

#include "mitto/webcrypto/web_crypto_algorithm.h"

namespace mitto::webcrypto {

class AlgorithmImplementation;
class Status;

// Retrieves the AlgorithmImplementation applicable for |id|.
//
// If there is no available implementation, then an error is returned, and
// *impl is set to null.
//
// Otherwise Success is returned and *impl is set to a non-null value. The
// AlgorithmImplementation pointer will remain valid until the program's
// termination.
Status GetAlgorithmImplementation(WebCryptoAlgorithmId id,
                                  const AlgorithmImplementation** impl);

}  // namespace mitto::webcrypto

#endif  // MITTO_WEBCRYPTO_ALGORITHM_REGISTRY_H_
