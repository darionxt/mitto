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
// A key of the Web Cryptography API, whose handle holds what the algorithms
// work with: a secret key's bytes, or a key pair's half as BoringSSL has it.
//
// Upstream: third_party/blink/public/platform/web_crypto_key.h

#ifndef MITTO_WEBCRYPTO_WEB_CRYPTO_KEY_H_
#define MITTO_WEBCRYPTO_WEB_CRYPTO_KEY_H_

#include <memory>

#include "base/memory/scoped_refptr.h"

namespace mitto::webcrypto {

enum WebCryptoKeyType {
  kWebCryptoKeyTypeSecret,
  kWebCryptoKeyTypePublic,
  kWebCryptoKeyTypePrivate,
};

enum WebCryptoKeyUsage {
  kWebCryptoKeyUsageEncrypt = 1 << 0,
  kWebCryptoKeyUsageDecrypt = 1 << 1,
  kWebCryptoKeyUsageSign = 1 << 2,
  kWebCryptoKeyUsageVerify = 1 << 3,
  kWebCryptoKeyUsageDeriveKey = 1 << 4,
  kWebCryptoKeyUsageWrapKey = 1 << 5,
  kWebCryptoKeyUsageUnwrapKey = 1 << 6,
  kWebCryptoKeyUsageDeriveBits = 1 << 7,
  kWebCryptoKeyUsageEncapsulateKey = 1 << 8,
  kWebCryptoKeyUsageEncapsulateBits = 1 << 9,
  kWebCryptoKeyUsageDecapsulateKey = 1 << 10,
  kWebCryptoKeyUsageDecapsulateBits = 1 << 11,
  kEndOfWebCryptoKeyUsage,
};

// A bitfield of WebCryptoKeyUsage
using WebCryptoKeyUsageMask = int;

enum WebCryptoKeyFormat {
  kWebCryptoKeyFormatRaw,
  kWebCryptoKeyFormatPkcs8,
  kWebCryptoKeyFormatSpki,
  kWebCryptoKeyFormatJwk,
  kWebCryptoKeyFormatRawPublic,
  kWebCryptoKeyFormatRawPrivate,
  kWebCryptoKeyFormatRawSeed,
  kWebCryptoKeyFormatRawSecret,
};

class WebCryptoKeyAlgorithm;
class WebCryptoKeyPrivate;
class WebCryptoKeyHandle;

// The WebCryptoKey represents a key from the Web Crypto API:
//
// https://dvcs.w3.org/hg/webcrypto-api/raw-file/tip/spec/Overview.html#key-interface
//
// WebCryptoKey is just a reference-counted wrapper that manages the lifetime of
// a WebCryptoKeyHandle.
//
// WebCryptoKey is:
//   * Copiable (cheaply)
//   * Threadsafe, as the handles are.
//
// If WebCryptoKey "IsNull()" then it is invalid to call any of the other
// methods on it (other than destruction, assignment, or IsNull()).
class WebCryptoKey {
 public:
  // Constructs a "null" key (One for which IsNull() returns true).
  WebCryptoKey();
  WebCryptoKey(const WebCryptoKey&);
  WebCryptoKey& operator=(const WebCryptoKey&);
  ~WebCryptoKey();

  // For an explanation of these parameters see:
  // https://dvcs.w3.org/hg/webcrypto-api/raw-file/tip/spec/Overview.html#key-interface-members
  static WebCryptoKey Create(std::unique_ptr<WebCryptoKeyHandle>,
                             WebCryptoKeyType,
                             bool extractable,
                             const WebCryptoKeyAlgorithm&,
                             WebCryptoKeyUsageMask);

  // Returns the opaque key handle, whose lifetime is bound to this key's.
  WebCryptoKeyHandle* Handle() const;

  WebCryptoKeyType GetType() const;
  bool Extractable() const;
  const WebCryptoKeyAlgorithm& Algorithm() const;
  WebCryptoKeyUsageMask Usages() const;

  bool IsNull() const;

  bool KeyUsageAllows(WebCryptoKeyUsage) const;

 private:
  scoped_refptr<const WebCryptoKeyPrivate> private_;
};

// Base class of what a key holds for its algorithm. The lifetime of this object
// is controlled by WebCryptoKey using reference counting.
class WebCryptoKeyHandle {
 public:
  virtual ~WebCryptoKeyHandle() = default;
};

}  // namespace mitto::webcrypto

#endif  // MITTO_WEBCRYPTO_WEB_CRYPTO_KEY_H_
