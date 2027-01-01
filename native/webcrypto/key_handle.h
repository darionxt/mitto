// Copyright 2014 The Chromium Authors
// Copyright 2015 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: components/webcrypto/blink_key_handle.h

#ifndef MITTO_WEBCRYPTO_KEY_HANDLE_H_
#define MITTO_WEBCRYPTO_KEY_HANDLE_H_

#include <stdint.h>

#include <memory>
#include <vector>

#include "base/containers/span.h"
#include "mitto/webcrypto/web_crypto_key.h"
#include "third_party/boringssl/src/include/openssl/base.h"

// Keys (WebCryptoKey) have an associated key handle (WebCryptoKeyHandle), where
// the bytes of a symmetric key are, or the EVP_PKEY of an asymmetric one.
//
// This file contains helpers for creating the key handles, and extracting
// properties from it.

namespace mitto::webcrypto {

// Returns a reference to the symmetric key data wrapped by the given key. The
// returned reference is owned by |key|. This function must only be called on
// secret keys (HMAC, AES, etc).
const std::vector<uint8_t>& GetSymmetricKeyData(const WebCryptoKey& key);

// Returns the EVP_PKEY* wrapped by the given key. The returned pointer is owned
// by |key|. This function must only be called on asymmetric keys (RSA, EC,
// etc).
EVP_PKEY* GetEVP_PKEY(const WebCryptoKey& key);

// Creates the handle of a symmetric key.
std::unique_ptr<WebCryptoKeyHandle> CreateSymmetricKeyHandle(
    base::span<const uint8_t> key_bytes);

// Creates an asymmetric key handle that can be passed to the DOM.
std::unique_ptr<WebCryptoKeyHandle> CreateAsymmetricKeyHandle(
    bssl::UniquePtr<EVP_PKEY> pkey);

}  // namespace mitto::webcrypto

#endif  // MITTO_WEBCRYPTO_KEY_HANDLE_H_
