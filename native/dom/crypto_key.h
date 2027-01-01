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
// Web Cryptography's CryptoKey: a key's type, whether it can be exported, its
// algorithm and what it may be used for. The key itself stays in the
// WebCryptoKey, where no script can read it.
//
// Upstream: third_party/blink/renderer/modules/crypto/crypto_key.h
// Upstream: third_party/blink/renderer/modules/crypto/crypto_key.cc

#ifndef MITTO_DOM_CRYPTO_KEY_H_
#define MITTO_DOM_CRYPTO_KEY_H_

#include <string>
#include <string_view>
#include <vector>

#include "mitto/bindings/script_wrappable.h"
#include "mitto/webcrypto/web_crypto_key.h"
#include "v8/include/v8-container.h"
#include "v8/include/v8-local-handle.h"
#include "v8/include/v8-object.h"
#include "v8/include/v8-traced-handle.h"

namespace mitto {

namespace bindings {
class ExceptionState;
}  // namespace bindings

namespace webcrypto {
class CryptoResult;
class WebCryptoAlgorithm;
}  // namespace webcrypto

class CryptoKey final : public bindings::ScriptWrappable {
 public:
  explicit CryptoKey(const webcrypto::WebCryptoKey& key);
  ~CryptoKey() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
  void Trace(cppgc::Visitor* visitor) const override;

  // The members of the interface. `algorithm` and `usages` give the same
  // object each time ([SaveSameObject]), which a script may change without
  // changing the key.
  std::u16string Type() const;
  bool Extractable() const;
  v8::Local<v8::Object> Algorithm();
  v8::Local<v8::Object> Usages();

  const webcrypto::WebCryptoKey& Key() const { return key_; }

  // If the key cannot be used with the indicated algorithm, returns false
  // and completes the CryptoResult with an error.
  bool CanBeUsedForAlgorithm(const webcrypto::WebCryptoAlgorithm& algorithm,
                             webcrypto::WebCryptoKeyUsage usage,
                             webcrypto::CryptoResult* result) const;

  // On failure, these return false and throw an exception. On success, they
  // write the parsed value to the output parameter and return true.
  static bool ParseFormat(std::u16string_view format_string,
                          webcrypto::WebCryptoKeyFormat& format,
                          bindings::ExceptionState& exception_state);
  static bool ParseUsageMask(const std::vector<std::u16string>& usages,
                             webcrypto::WebCryptoKeyUsageMask& mask,
                             bindings::ExceptionState& exception_state);

 private:
  const webcrypto::WebCryptoKey key_;
  v8::TracedReference<v8::Object> algorithm_;
  v8::TracedReference<v8::Array> usages_;
};

}  // namespace mitto

#endif  // MITTO_DOM_CRYPTO_KEY_H_
