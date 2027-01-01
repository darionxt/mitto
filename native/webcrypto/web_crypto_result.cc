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
// Upstream: third_party/blink/renderer/platform/exported/web_crypto_result.cc

#include "mitto/webcrypto/web_crypto_result.h"

#include <utility>

#include "base/check.h"
#include "base/functional/callback.h"

namespace mitto::webcrypto {

CryptoResultCancel::CryptoResultCancel() = default;

CryptoResultCancel::~CryptoResultCancel() = default;

WebCryptoResult::WebCryptoResult(CryptoResult* impl,
                                 scoped_refptr<CryptoResultCancel> cancel)
    : impl_(impl), cancel_(std::move(cancel)) {
  DCHECK(impl_);
  DCHECK(cancel_);
}

WebCryptoResult::WebCryptoResult(const WebCryptoResult&) = default;

WebCryptoResult& WebCryptoResult::operator=(const WebCryptoResult&) = default;

WebCryptoResult::~WebCryptoResult() = default;

void WebCryptoResult::CompleteWithError(WebCryptoErrorType error_type,
                                        const std::string& error_details) {
  if (!Cancelled()) {
    impl_->CompleteWithError(error_type, error_details);
  }
  Reset();
}

void WebCryptoResult::CompleteWithBuffer(base::span<const uint8_t> bytes) {
  if (!Cancelled()) {
    impl_->CompleteWithBuffer(bytes);
  }
  Reset();
}

void WebCryptoResult::CompleteWithJson(std::string_view utf8_data) {
  if (!Cancelled()) {
    impl_->CompleteWithJson(utf8_data);
  }
  Reset();
}

void WebCryptoResult::CompleteWithBoolean(bool value) {
  if (!Cancelled()) {
    impl_->CompleteWithBoolean(value);
  }
  Reset();
}

void WebCryptoResult::CompleteWithKey(const WebCryptoKey& key) {
  if (!Cancelled()) {
    impl_->CompleteWithKey(key);
  }
  Reset();
}

void WebCryptoResult::CompleteWithKeyPair(const WebCryptoKey& public_key,
                                          const WebCryptoKey& private_key) {
  if (!Cancelled()) {
    impl_->CompleteWithKeyPair(public_key, private_key);
  }
  Reset();
}

void WebCryptoResult::CompleteWithEncapsulatedKey(
    const WebCryptoKey& shared_key,
    base::span<const uint8_t> ciphertext) {
  if (!Cancelled()) {
    impl_->CompleteWithEncapsulatedKey(shared_key, ciphertext);
  }
  Reset();
}

void WebCryptoResult::CompleteWithEncapsulatedBits(
    base::span<const uint8_t> shared_key,
    base::span<const uint8_t> ciphertext) {
  if (!Cancelled()) {
    impl_->CompleteWithEncapsulatedBits(shared_key, ciphertext);
  }
  Reset();
}

void WebCryptoResult::RunReply(base::OnceClosure reply) {
  if (!Cancelled()) {
    impl_->RunReply(std::move(reply));
  }
}

bool WebCryptoResult::Cancelled() const {
  return cancel_->Cancelled();
}

void WebCryptoResult::Reset() {
  impl_.Clear();
  cancel_.reset();
}

}  // namespace mitto::webcrypto
