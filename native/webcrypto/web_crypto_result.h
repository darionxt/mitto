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
// Where an operation of the Web Cryptography API leaves its result: the DOM
// implements CryptoResult, which settles the promise that a page has, and the
// operation holds a WebCryptoResult, which any thread may copy and drop.
//
// Upstream: third_party/blink/public/platform/web_crypto.h
// Upstream: third_party/blink/renderer/platform/crypto_result.h

#ifndef MITTO_WEBCRYPTO_WEB_CRYPTO_RESULT_H_
#define MITTO_WEBCRYPTO_WEB_CRYPTO_RESULT_H_

#include <stdint.h>

#include <string>
#include <string_view>

#include "base/containers/span.h"
#include "base/functional/callback_forward.h"
#include "base/memory/ref_counted.h"
#include "base/memory/scoped_refptr.h"
#include "base/synchronization/atomic_flag.h"
#include "v8/include/cppgc/cross-thread-persistent.h"
#include "v8/include/cppgc/garbage-collected.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto::webcrypto {

class WebCryptoKey;

enum WebCryptoErrorType {
  kWebCryptoErrorTypeType,
  kWebCryptoErrorTypeNotSupported,
  kWebCryptoErrorTypeSyntax,
  kWebCryptoErrorTypeInvalidAccess,
  kWebCryptoErrorTypeData,
  kWebCryptoErrorTypeOperation,
};

// Allows other threads to query for cancellation status.
class CryptoResultCancel
    : public base::RefCountedThreadSafe<CryptoResultCancel> {
 public:
  CryptoResultCancel();

  bool Cancelled() const { return cancelled_.IsSet(); }
  void Cancel() { cancelled_.Set(); }

 private:
  friend class base::RefCountedThreadSafe<CryptoResultCancel>;
  ~CryptoResultCancel();

  base::AtomicFlag cancelled_;
};

// Receives notification of completion of the crypto operation.
class CryptoResult : public cppgc::GarbageCollected<CryptoResult> {
 public:
  virtual ~CryptoResult() = default;

  virtual void CompleteWithError(WebCryptoErrorType, const std::string&) = 0;
  virtual void CompleteWithBuffer(base::span<const uint8_t> bytes) = 0;
  virtual void CompleteWithJson(std::string_view utf8_data) = 0;
  virtual void CompleteWithBoolean(bool) = 0;
  virtual void CompleteWithKey(const WebCryptoKey&) = 0;
  virtual void CompleteWithKeyPair(const WebCryptoKey& public_key,
                                   const WebCryptoKey& private_key) = 0;
  virtual void CompleteWithEncapsulatedKey(
      const WebCryptoKey& shared_key,
      base::span<const uint8_t> ciphertext) = 0;
  virtual void CompleteWithEncapsulatedBits(
      base::span<const uint8_t> shared_key,
      base::span<const uint8_t> ciphertext) = 0;

  // Runs `reply`, which completes this and came from the crypto thread, at
  // once, or once the context runs tasks again.
  virtual void RunReply(base::OnceClosure reply) = 0;

  virtual void Trace(cppgc::Visitor* visitor) const {}
};

// All methods other than the destructor and Cancelled() must be called from the
// thread that started the operation. Only a single result or error should be
// set, and none needs to be once the request was cancelled.
class WebCryptoResult {
 public:
  WebCryptoResult(CryptoResult*, scoped_refptr<CryptoResultCancel>);
  WebCryptoResult(const WebCryptoResult&);
  WebCryptoResult& operator=(const WebCryptoResult&);
  ~WebCryptoResult();

  // Error details are surfaced in an exception, and MUST NEVER reveal any
  // secret information such as bytes of the key or plain text. An
  // appropriate error would be something like:
  //   "iv must be 16 bytes long".
  void CompleteWithError(WebCryptoErrorType, const std::string&);

  // Makes a copy of the input data given as a span of bytes.
  void CompleteWithBuffer(base::span<const uint8_t>);
  // Makes a copy of the input data given as JSON in UTF-8.
  void CompleteWithJson(std::string_view utf8_data);
  void CompleteWithBoolean(bool);
  void CompleteWithKey(const WebCryptoKey&);
  void CompleteWithKeyPair(const WebCryptoKey& public_key,
                           const WebCryptoKey& private_key);
  void CompleteWithEncapsulatedKey(const WebCryptoKey& shared_key,
                                   base::span<const uint8_t> ciphertext);
  void CompleteWithEncapsulatedBits(base::span<const uint8_t> shared_key,
                                    base::span<const uint8_t> ciphertext);

  // Runs `reply`, which completes this, on the origin thread, once the context
  // runs tasks. A cancelled operation needs none.
  void RunReply(base::OnceClosure reply);

  // Returns true if the underlying operation was cancelled.
  // This method can be called from any thread.
  bool Cancelled() const;

 private:
  void Reset();

  cppgc::subtle::CrossThreadPersistent<CryptoResult> impl_;
  scoped_refptr<CryptoResultCancel> cancel_;
};

}  // namespace mitto::webcrypto

#endif  // MITTO_WEBCRYPTO_WEB_CRYPTO_RESULT_H_
