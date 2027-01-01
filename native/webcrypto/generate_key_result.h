// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: components/webcrypto/generate_key_result.h

#ifndef MITTO_WEBCRYPTO_GENERATE_KEY_RESULT_H_
#define MITTO_WEBCRYPTO_GENERATE_KEY_RESULT_H_

#include "mitto/webcrypto/web_crypto_key.h"

namespace mitto::webcrypto {

class WebCryptoResult;

// This is the result object when generating keys. It holds a secret
// key.
class GenerateKeyResult {
 public:
  enum Type {
    // An empty (or "null") result.
    TYPE_NULL,

    // The result is a secret key, accessible through secret_key()
    TYPE_SECRET_KEY,
  };

  // Initializes a "null" instance.
  GenerateKeyResult();

  Type type() const;

  const WebCryptoKey& secret_key() const;

  void AssignSecretKey(const WebCryptoKey& key);

  // Sends the key to the DOM's result. Should not be called for "null"
  // results.
  void Complete(WebCryptoResult* out) const;

 private:
  Type type_;

  WebCryptoKey secret_key_;
};

}  // namespace mitto::webcrypto

#endif  // MITTO_WEBCRYPTO_GENERATE_KEY_RESULT_H_
