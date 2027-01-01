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
std::unique_ptr<AlgorithmImplementation> CreateAesCbcImplementation();
std::unique_ptr<AlgorithmImplementation> CreateAesCtrImplementation();
std::unique_ptr<AlgorithmImplementation> CreateAesGcmImplementation();
std::unique_ptr<AlgorithmImplementation> CreateAesKwImplementation();
std::unique_ptr<AlgorithmImplementation> CreateChaCha20Poly1305Implementation();
std::unique_ptr<AlgorithmImplementation> CreateHmacImplementation();
std::unique_ptr<AlgorithmImplementation> CreateRsaSsaImplementation();
std::unique_ptr<AlgorithmImplementation> CreateRsaOaepImplementation();
std::unique_ptr<AlgorithmImplementation> CreateRsaPssImplementation();
std::unique_ptr<AlgorithmImplementation> CreateEcdsaImplementation();
std::unique_ptr<AlgorithmImplementation> CreateEcdhImplementation();
std::unique_ptr<AlgorithmImplementation> CreateHkdfImplementation();
std::unique_ptr<AlgorithmImplementation> CreatePbkdf2Implementation();
std::unique_ptr<AlgorithmImplementation> CreateEd25519Implementation();
std::unique_ptr<AlgorithmImplementation> CreateX25519Implementation();
std::unique_ptr<AlgorithmImplementation> CreateMlDsaImplementation();
std::unique_ptr<AlgorithmImplementation> CreateMlKemImplementation();
std::unique_ptr<AlgorithmImplementation> CreateMlKem768X25519Implementation();

}  // namespace mitto::webcrypto

#endif  // MITTO_WEBCRYPTO_ALGORITHM_IMPLEMENTATIONS_H_
