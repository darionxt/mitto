// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The algorithms that the Runtime has. The definitions for these functions live
// in the algorithms/ directory.
//
// Upstream: components/webcrypto/algorithm_implementations.h

#ifndef MITTO_WEBCRYPTO_ALGORITHM_IMPLEMENTATIONS_H_
#define MITTO_WEBCRYPTO_ALGORITHM_IMPLEMENTATIONS_H_

#include <memory>

namespace mitto::webcrypto {

class AlgorithmImplementation;

std::unique_ptr<AlgorithmImplementation> CreateShaImplementation();

}  // namespace mitto::webcrypto

#endif  // MITTO_WEBCRYPTO_ALGORITHM_IMPLEMENTATIONS_H_
