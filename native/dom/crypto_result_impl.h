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
// The end of an operation of SubtleCrypto: settles the operation's promise with
// what the algorithm gave, or with the error that Blink gives for it, unless
// the context that asked has gone by then.
//
// Upstream: third_party/blink/renderer/modules/crypto/crypto_result_impl.h
// Upstream: third_party/blink/renderer/modules/crypto/crypto_result_impl.cc

#ifndef MITTO_DOM_CRYPTO_RESULT_IMPL_H_
#define MITTO_DOM_CRYPTO_RESULT_IMPL_H_

#include <stddef.h>
#include <stdint.h>

#include <string>
#include <string_view>

#include "base/containers/span.h"
#include "base/functional/callback_forward.h"
#include "base/memory/scoped_refptr.h"
#include "mitto/webcrypto/web_crypto_result.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"
#include "v8/include/v8-forward.h"

namespace mitto {

namespace bindings {
class ScriptPromiseResolver;
}  // namespace bindings

class ExecutionContext;

// Wrapper around a Promise to notify completion of the crypto operation.
//
// The thread on which CryptoResultImpl was created on is referred to as the
// "origin thread".
//
//  * All methods of the CryptoResult implementation must be called from
//    the origin thread.
//  * One of the CompleteWith***() functions must be called, or the
//    `resolver_` will be leaked until the ExecutionContext is destroyed.
class CryptoResultImpl final : public webcrypto::CryptoResult {
 public:
  // `resolver` is of the realm of `context`.
  CryptoResultImpl(ExecutionContext& context,
                   bindings::ScriptPromiseResolver* resolver);
  ~CryptoResultImpl() override;

  // How many operations of this thread's contexts have not settled, for the
  // command line, which ends once nothing waits. Only one that runs on the
  // crypto thread is still unsettled when its task ends.
  static size_t UnsettledCount();

  // webcrypto::CryptoResult:
  void CompleteWithError(webcrypto::WebCryptoErrorType error_type,
                         const std::string& error_details) override;
  void CompleteWithBuffer(base::span<const uint8_t> bytes) override;
  void CompleteWithJson(std::string_view utf8_data) override;
  void CompleteWithBoolean(bool value) override;
  void CompleteWithKey(const webcrypto::WebCryptoKey& key) override;
  void CompleteWithKeyPair(const webcrypto::WebCryptoKey& public_key,
                           const webcrypto::WebCryptoKey& private_key) override;
  void CompleteWithEncapsulatedKey(
      const webcrypto::WebCryptoKey& shared_key,
      base::span<const uint8_t> ciphertext) override;
  void CompleteWithEncapsulatedBits(
      base::span<const uint8_t> shared_key,
      base::span<const uint8_t> ciphertext) override;
  void RunReply(base::OnceClosure reply) override;
  void Trace(cppgc::Visitor* visitor) const override;

  webcrypto::WebCryptoResult Result();

 private:
  // The context has gone, so the operation need not go on.
  void Cancel();
  void ClearResolver();

  // Null once this is cancelled.
  cppgc::Member<ExecutionContext> context_;
  cppgc::Member<bindings::ScriptPromiseResolver> resolver_;
  const scoped_refptr<webcrypto::CryptoResultCancel> cancel_;
  uint64_t context_destroyed_callback_ = 0;
};

}  // namespace mitto

#endif  // MITTO_DOM_CRYPTO_RESULT_IMPL_H_
