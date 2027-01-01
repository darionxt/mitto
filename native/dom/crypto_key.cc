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

#include "mitto/dom/crypto_key.h"

#include <stdint.h>

#include <string_view>
#include <vector>

#include "base/check_op.h"
#include "base/memory/stack_allocated.h"
#include "base/notreached.h"
#include "base/strings/utf_string_conversions.h"
#include "mitto/bindings/v8_conversions.h"
#include "mitto/bindings/v8_crypto_key.h"
#include "mitto/dom/performance_entry.h"
#include "mitto/dom/stream_chunks.h"
#include "mitto/webcrypto/web_crypto_algorithm.h"
#include "mitto/webcrypto/web_crypto_key_algorithm.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-primitive.h"
#include "v8/include/v8-typed-array.h"

namespace mitto {

namespace {

std::u16string KeyTypeToString(webcrypto::WebCryptoKeyType type) {
  switch (type) {
    case webcrypto::kWebCryptoKeyTypeSecret:
      return u"secret";
    case webcrypto::kWebCryptoKeyTypePublic:
      return u"public";
    case webcrypto::kWebCryptoKeyTypePrivate:
      return u"private";
  }
  NOTREACHED();
}

struct KeyUsageMapping {
  webcrypto::WebCryptoKeyUsage value;
  std::string_view name;
};

// The order of this array is the same order that will appear in
// CryptoKey.usages. It must be kept ordered as described by the Web Crypto
// spec.
constexpr KeyUsageMapping kKeyUsageMappings[] = {
    {webcrypto::kWebCryptoKeyUsageEncrypt, "encrypt"},
    {webcrypto::kWebCryptoKeyUsageDecrypt, "decrypt"},
    {webcrypto::kWebCryptoKeyUsageSign, "sign"},
    {webcrypto::kWebCryptoKeyUsageVerify, "verify"},
    {webcrypto::kWebCryptoKeyUsageDeriveKey, "deriveKey"},
    {webcrypto::kWebCryptoKeyUsageDeriveBits, "deriveBits"},
    {webcrypto::kWebCryptoKeyUsageWrapKey, "wrapKey"},
    {webcrypto::kWebCryptoKeyUsageUnwrapKey, "unwrapKey"},
    {webcrypto::kWebCryptoKeyUsageEncapsulateKey, "encapsulateKey"},
    {webcrypto::kWebCryptoKeyUsageEncapsulateBits, "encapsulateBits"},
    {webcrypto::kWebCryptoKeyUsageDecapsulateKey, "decapsulateKey"},
    {webcrypto::kWebCryptoKeyUsageDecapsulateBits, "decapsulateBits"},
};

static_assert(webcrypto::kEndOfWebCryptoKeyUsage == (1 << 11) + 1,
              "keyUsageMappings needs to be updated");

class DictionaryBuilder final
    : public webcrypto::WebCryptoKeyAlgorithmDictionary {
  STACK_ALLOCATED();

 public:
  explicit DictionaryBuilder(V8ObjectBuilder& builder) : builder_(builder) {}

  void SetString(const char* property_name, const char* value) override {
    builder_.AddString(property_name, base::ASCIIToUTF16(value));
  }

  void SetUint(const char* property_name, unsigned value) override {
    builder_.AddNumber(property_name, value);
  }

  void SetAlgorithm(const char* property_name,
                    const webcrypto::WebCryptoAlgorithm& algorithm) override {
    DCHECK_EQ(algorithm.ParamsType(),
              webcrypto::kWebCryptoAlgorithmParamsTypeNone);

    V8ObjectBuilder algorithm_value(builder_.isolate());
    algorithm_value.AddString(
        "name",
        base::ASCIIToUTF16(
            webcrypto::WebCryptoAlgorithm::LookupAlgorithmInfo(algorithm.Id())
                ->name));
    builder_.Add(property_name, algorithm_value.Result());
  }

  void SetUint8Array(const char* property_name,
                     const std::vector<uint8_t>& vector) override {
    builder_.Add(property_name, NewUint8Array(builder_.isolate(), vector));
  }

 private:
  V8ObjectBuilder& builder_;
};

}  // namespace

CryptoKey::CryptoKey(const webcrypto::WebCryptoKey& key) : key_(key) {}

CryptoKey::~CryptoKey() = default;

const bindings::WrapperTypeInfo* CryptoKey::GetWrapperTypeInfo() const {
  return &bindings::V8CryptoKey::kWrapperTypeInfo;
}

void CryptoKey::Trace(cppgc::Visitor* visitor) const {
  bindings::ScriptWrappable::Trace(visitor);
  visitor->Trace(algorithm_);
  visitor->Trace(usages_);
}

std::u16string CryptoKey::Type() const {
  return KeyTypeToString(key_.GetType());
}

bool CryptoKey::Extractable() const {
  return key_.Extractable();
}

v8::Local<v8::Object> CryptoKey::Algorithm() {
  v8::Isolate* const isolate = v8::Isolate::GetCurrent();
  if (algorithm_.IsEmpty()) {
    V8ObjectBuilder object_builder(isolate);
    DictionaryBuilder dictionary_builder(object_builder);
    key_.Algorithm().WriteToDictionary(&dictionary_builder);
    algorithm_.Reset(isolate, object_builder.Result());
  }
  return algorithm_.Get(isolate);
}

v8::Local<v8::Object> CryptoKey::Usages() {
  v8::Isolate* const isolate = v8::Isolate::GetCurrent();
  if (usages_.IsEmpty()) {
    std::vector<v8::Local<v8::Value>> result;
    for (const KeyUsageMapping& mapping : kKeyUsageMappings) {
      if (key_.Usages() & mapping.value) {
        result.push_back(bindings::ToV8StringFromUtf8(isolate, mapping.name));
      }
    }
    usages_.Reset(isolate,
                  v8::Array::New(isolate, result.data(), result.size()));
  }
  return usages_.Get(isolate);
}

}  // namespace mitto
