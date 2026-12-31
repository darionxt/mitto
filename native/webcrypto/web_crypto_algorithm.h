// Copyright (C) 2013 Google Inc. All rights reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions are
// met:
//
//     * Redistributions of source code must retain the above copyright
// notice, this list of conditions and the following disclaimer.
//     * Redistributions in binary form must reproduce the above
// copyright notice, this list of conditions and the following disclaimer
// in the documentation and/or other materials provided with the
// distribution.
//     * Neither the name of Google Inc. nor the names of its
// contributors may be used to endorse or promote products derived from
// this software without specific prior written permission.
//
// THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS
// "AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT
// LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR
// A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT
// OWNER OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL,
// SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT
// LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE,
// DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
// THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
//
// A normalized algorithm of the Web Cryptography API with its parameters, as
// Blink hands it to the implementation of the algorithms.
//
// Upstream: third_party/blink/public/platform/web_crypto_algorithm.h

#ifndef MITTO_WEBCRYPTO_WEB_CRYPTO_ALGORITHM_H_
#define MITTO_WEBCRYPTO_WEB_CRYPTO_ALGORITHM_H_

#include <stdint.h>

#include <array>
#include <memory>

#include "base/memory/scoped_refptr.h"

namespace mitto::webcrypto {

enum WebCryptoOperation {
  kWebCryptoOperationEncrypt,
  kWebCryptoOperationDecrypt,
  kWebCryptoOperationSign,
  kWebCryptoOperationVerify,
  kWebCryptoOperationDigest,
  kWebCryptoOperationGenerateKey,
  kWebCryptoOperationImportKey,
  kWebCryptoOperationGetKeyLength,
  kWebCryptoOperationDeriveBits,
  kWebCryptoOperationWrapKey,
  kWebCryptoOperationUnwrapKey,
  kWebCryptoOperationEncapsulate,
  kWebCryptoOperationDecapsulate,
  kWebCryptoOperationGetPublicKey,
  kWebCryptoOperationExportKey,
  kWebCryptoOperationLast = kWebCryptoOperationExportKey,
};

enum WebCryptoAlgorithmId {
  kWebCryptoAlgorithmIdAesCbc,
  kWebCryptoAlgorithmIdHmac,
  kWebCryptoAlgorithmIdRsaSsaPkcs1v1_5,
  kWebCryptoAlgorithmIdSha1,
  kWebCryptoAlgorithmIdSha256,
  kWebCryptoAlgorithmIdSha384,
  kWebCryptoAlgorithmIdSha512,
  kWebCryptoAlgorithmIdAesGcm,
  kWebCryptoAlgorithmIdRsaOaep,
  kWebCryptoAlgorithmIdAesCtr,
  kWebCryptoAlgorithmIdAesKw,
  kWebCryptoAlgorithmIdRsaPss,
  kWebCryptoAlgorithmIdEcdsa,
  kWebCryptoAlgorithmIdEcdh,
  kWebCryptoAlgorithmIdHkdf,
  kWebCryptoAlgorithmIdPbkdf2,
  kWebCryptoAlgorithmIdEd25519,
  kWebCryptoAlgorithmIdX25519,
  kWebCryptoAlgorithmIdChaCha20Poly1305,
  kWebCryptoAlgorithmIdMlDsa44,
  kWebCryptoAlgorithmIdMlDsa65,
  kWebCryptoAlgorithmIdMlDsa87,
  kWebCryptoAlgorithmIdMlKem768,
  kWebCryptoAlgorithmIdMlKem1024,
  kWebCryptoAlgorithmIdMlKem768X25519,
  kWebCryptoAlgorithmIdLast = kWebCryptoAlgorithmIdMlKem768X25519,
};

enum WebCryptoNamedCurve {
  kWebCryptoNamedCurveP256,
  kWebCryptoNamedCurveP384,
  kWebCryptoNamedCurveP521,
  kWebCryptoNamedCurveLast = kWebCryptoNamedCurveP521,
};

enum WebCryptoAlgorithmParamsType {
  kWebCryptoAlgorithmParamsTypeNone,
  kWebCryptoAlgorithmParamsTypeAesCbcParams,
  kWebCryptoAlgorithmParamsTypeAesKeyGenParams,
  kWebCryptoAlgorithmParamsTypeHmacImportParams,
  kWebCryptoAlgorithmParamsTypeHmacKeyGenParams,
  kWebCryptoAlgorithmParamsTypeRsaHashedKeyGenParams,
  kWebCryptoAlgorithmParamsTypeRsaHashedImportParams,
  kWebCryptoAlgorithmParamsTypeAeadParams,
  kWebCryptoAlgorithmParamsTypeRsaOaepParams,
  kWebCryptoAlgorithmParamsTypeAesCtrParams,
  kWebCryptoAlgorithmParamsTypeRsaPssParams,
  kWebCryptoAlgorithmParamsTypeEcdsaParams,
  kWebCryptoAlgorithmParamsTypeEcKeyGenParams,
  kWebCryptoAlgorithmParamsTypeEcKeyImportParams,
  kWebCryptoAlgorithmParamsTypeEcdhKeyDeriveParams,
  kWebCryptoAlgorithmParamsTypeAesDerivedKeyParams,
  kWebCryptoAlgorithmParamsTypeHkdfParams,
  kWebCryptoAlgorithmParamsTypePbkdf2Params,
  kWebCryptoAlgorithmParamsTypeContextParams,
};

struct WebCryptoAlgorithmInfo {
  using ParamsTypeOrUndefined = int8_t;
  static constexpr ParamsTypeOrUndefined kUndefined = -1;

  // The canonical (case-sensitive) name for the algorithm as a
  // null-terminated C-string literal.
  const char* name;

  // A map from the operation to the expected parameter type of the algorithm.
  // If an operation is not applicable for the algorithm, set to Undefined.
  std::array<ParamsTypeOrUndefined, kWebCryptoOperationLast + 1>
      operation_to_params_type;
};

class WebCryptoAesCbcParams;
class WebCryptoAesKeyGenParams;
class WebCryptoHmacImportParams;
class WebCryptoHmacKeyGenParams;
class WebCryptoAeadParams;
class WebCryptoRsaOaepParams;
class WebCryptoAesCtrParams;
class WebCryptoRsaHashedKeyGenParams;
class WebCryptoRsaHashedImportParams;
class WebCryptoRsaPssParams;
class WebCryptoEcdsaParams;
class WebCryptoEcKeyGenParams;
class WebCryptoEcKeyImportParams;
class WebCryptoEcdhKeyDeriveParams;
class WebCryptoAesDerivedKeyParams;
class WebCryptoHkdfParams;
class WebCryptoPbkdf2Params;
class WebCryptoContextParams;

class WebCryptoAlgorithmParams;
class WebCryptoAlgorithmPrivate;

// The WebCryptoAlgorithm represents a normalized algorithm and its parameters.
//   * Immutable
//   * Threadsafe
//   * Copiable (cheaply)
//
// If WebCryptoAlgorithm "IsNull()" then it is invalid to call any of the other
// methods on it (other than destruction, assignment, or IsNull()).
class WebCryptoAlgorithm {
 public:
  WebCryptoAlgorithm();
  WebCryptoAlgorithm(WebCryptoAlgorithmId,
                     std::unique_ptr<WebCryptoAlgorithmParams>);
  WebCryptoAlgorithm(const WebCryptoAlgorithm&);
  WebCryptoAlgorithm& operator=(const WebCryptoAlgorithm&);
  ~WebCryptoAlgorithm();

  // Returns a WebCryptoAlgorithmInfo for the algorithm with the given ID. If
  // the ID is invalid, returns null. The caller can assume the pointer will be
  // valid for the program's entire runtime.
  static const WebCryptoAlgorithmInfo* LookupAlgorithmInfo(
      WebCryptoAlgorithmId);

  bool IsNull() const;

  WebCryptoAlgorithmId Id() const;

  WebCryptoAlgorithmParamsType ParamsType() const;

  // Retrieves the type-specific parameters. The algorithm contains at most 1
  // type of parameters. Retrieving an invalid parameter will return null.
  const WebCryptoAesCbcParams* AesCbcParams() const;
  const WebCryptoAesKeyGenParams* AesKeyGenParams() const;
  const WebCryptoHmacImportParams* HmacImportParams() const;
  const WebCryptoHmacKeyGenParams* HmacKeyGenParams() const;
  const WebCryptoAeadParams* AeadParams() const;
  const WebCryptoRsaOaepParams* RsaOaepParams() const;
  const WebCryptoAesCtrParams* AesCtrParams() const;
  const WebCryptoRsaHashedImportParams* RsaHashedImportParams() const;
  const WebCryptoRsaHashedKeyGenParams* RsaHashedKeyGenParams() const;
  const WebCryptoRsaPssParams* RsaPssParams() const;
  const WebCryptoEcdsaParams* EcdsaParams() const;
  const WebCryptoEcKeyGenParams* EcKeyGenParams() const;
  const WebCryptoEcKeyImportParams* EcKeyImportParams() const;
  const WebCryptoEcdhKeyDeriveParams* EcdhKeyDeriveParams() const;
  const WebCryptoAesDerivedKeyParams* AesDerivedKeyParams() const;
  const WebCryptoHkdfParams* HkdfParams() const;
  const WebCryptoPbkdf2Params* Pbkdf2Params() const;
  const WebCryptoContextParams* ContextParams() const;

  // Returns true if the provided algorithm ID is for a hash (in other words,
  // SHA-*)
  static bool IsHash(WebCryptoAlgorithmId);
  // Returns true if the provided algorithm ID is for a key derivation function
  static bool IsKdf(WebCryptoAlgorithmId);
  // Returns true if the provided algorithm ID is for a ML-DSA algorithm
  static bool IsMlDsa(WebCryptoAlgorithmId);
  // Returns true if the provided algorithm ID is for a ML-KEM algorithm
  static bool IsMlKem(WebCryptoAlgorithmId);

  static bool IsAsymmetric(WebCryptoAlgorithmId);

 private:
  scoped_refptr<const WebCryptoAlgorithmPrivate> private_;
};

}  // namespace mitto::webcrypto

#endif  // MITTO_WEBCRYPTO_WEB_CRYPTO_ALGORITHM_H_
