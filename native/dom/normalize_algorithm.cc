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
// Copyright (C) 2010 Google Inc. All rights reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions
// are met:
//
// 1.  Redistributions of source code must retain the above copyright
//     notice, this list of conditions and the following disclaimer.
// 2.  Redistributions in binary form must reproduce the above copyright
//     notice, this list of conditions and the following disclaimer in the
//     documentation and/or other materials provided with the distribution.
//
// THIS SOFTWARE IS PROVIDED BY APPLE AND ITS CONTRIBUTORS "AS IS" AND ANY
// EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED
// WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE
// DISCLAIMED. IN NO EVENT SHALL APPLE OR ITS CONTRIBUTORS BE LIABLE FOR ANY
// DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES
// (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES;
// LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND
// ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF
// THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.

#include "mitto/dom/normalize_algorithm.h"

#include <stddef.h>
#include <stdint.h>

#include <cmath>
#include <iterator>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#include "base/check.h"
#include "base/check_op.h"
#include "base/containers/span.h"
#include "base/containers/to_vector.h"
#include "base/memory/stack_allocated.h"
#include "base/notreached.h"
#include "base/strings/string_util.h"
#include "mitto/bindings/per_isolate_data.h"
#include "mitto/bindings/runtime_feature_set.h"
#include "mitto/bindings/v8_conversions.h"
#include "mitto/bindings/v8_crypto_key.h"
#include "mitto/dom/crypto_key.h"
#include "mitto/dom/stream_chunks.h"
#include "mitto/webcrypto/web_crypto_algorithm_params.h"
#include "mitto/webcrypto/web_crypto_key.h"
#include "v8/include/v8-array-buffer.h"
#include "v8/include/v8-context.h"
#include "v8/include/v8-exception.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-local-handle.h"
#include "v8/include/v8-object.h"
#include "v8/include/v8-primitive.h"
#include "v8/include/v8-typed-array.h"
#include "v8/include/v8-value.h"

namespace mitto {

namespace {

// As much of Blink's Dictionary as the parameters of an algorithm are read
// with: the properties of an object that a page gave, or none.
class Dictionary {
  STACK_ALLOCATED();

 public:
  explicit Dictionary(v8::Isolate* isolate) : isolate_(isolate) {}
  Dictionary(v8::Isolate* isolate, v8::Local<v8::Object> dictionary_object)
      : isolate_(isolate), dictionary_object_(dictionary_object) {}

  v8::Isolate* GetIsolate() const { return isolate_; }
  v8::Local<v8::Context> V8Context() const {
    return isolate_->GetCurrentContext();
  }

  // Dictionary::Get() without an ExceptionState: the value of `key`, which may
  // be undefined, or false if the object has no such property. What a getter
  // throws is swallowed, and the property counts as missing.
  bool Get(std::string_view key, v8::Local<v8::Value>& result) const {
    if (dictionary_object_.IsEmpty()) {
      return false;
    }
    const v8::TryCatch try_catch(isolate_);
    return GetProperty(key, result);
  }

  // Dictionary::Get<IDLString>(): the string that the value of `key` converts
  // to, or nothing if it is missing or undefined, or if a getter or the
  // conversion throws, which `exception_state` then has.
  std::optional<std::u16string> GetString(
      std::string_view key,
      bindings::ExceptionState& exception_state) const {
    if (dictionary_object_.IsEmpty()) {
      return std::nullopt;
    }
    const bindings::TryRethrowScope rethrow_scope(isolate_, exception_state);
    v8::Local<v8::Value> v8_value;
    std::u16string string;
    if (!GetProperty(key, v8_value) || v8_value->IsUndefined() ||
        !bindings::FromV8String(isolate_, v8_value, &string)) {
      return std::nullopt;
    }
    return string;
  }

 private:
  bool GetProperty(std::string_view key, v8::Local<v8::Value>& result) const {
    const v8::Local<v8::String> v8_key =
        bindings::ToV8StringFromUtf8(isolate_, key);
    return dictionary_object_->Has(V8Context(), v8_key).FromMaybe(false) &&
           dictionary_object_->Get(V8Context(), v8_key).ToLocal(&result);
  }

  v8::Isolate* const isolate_;
  // Empty for no object.
  const v8::Local<v8::Object> dictionary_object_;
};

std::optional<webcrypto::WebCryptoAlgorithmId> LookupAlgorithmIdByName(
    v8::Isolate* isolate,
    std::u16string_view algorithm_name) {
  // Blink searches a sorted table of the names in upper case. The table of what
  // each algorithm takes has them too.
  std::optional<webcrypto::WebCryptoAlgorithmId> id;
  for (int i = 0; i <= webcrypto::kWebCryptoAlgorithmIdLast; ++i) {
    const auto candidate = static_cast<webcrypto::WebCryptoAlgorithmId>(i);
    if (base::EqualsCaseInsensitiveASCII(
            algorithm_name,
            webcrypto::WebCryptoAlgorithm::LookupAlgorithmInfo(candidate)
                ->name)) {
      id = candidate;
      break;
    }
  }
  if (!id) {
    return std::nullopt;
  }

  if ((id == webcrypto::kWebCryptoAlgorithmIdChaCha20Poly1305 ||
       webcrypto::WebCryptoAlgorithm::IsMlDsa(*id) ||
       webcrypto::WebCryptoAlgorithm::IsMlKem(*id) ||
       id == webcrypto::kWebCryptoAlgorithmIdMlKem768X25519) &&
      !bindings::PerIsolateData::From(isolate)->features().IsEnabled(
          bindings::RuntimeFeature::kWebCryptoPQC)) {
    return std::nullopt;
  }
  return id;
}

void SetTypeError(std::string_view message,
                  bindings::ExceptionState& exception_state) {
  exception_state.ThrowTypeError(message);
}

void SetNotSupportedError(std::string_view message,
                          bindings::ExceptionState& exception_state) {
  exception_state.ThrowDOMException("NotSupportedError", message);
}

// ErrorContext holds a stack of string literals which describe what was
// happening at the time the error occurred. This is helpful because
// parsing of the algorithm dictionary can be recursive and it is difficult to
// tell what went wrong from a failure alone.
class ErrorContext {
  STACK_ALLOCATED();

 public:
  void Add(std::string_view message) { messages_.push_back(message); }

  void RemoveLast() { messages_.pop_back(); }

  // Join all of the string literals into a single String.
  std::string ToString() const { return base::JoinString(messages_, ": "); }

  std::string ToString(std::string_view message) const {
    ErrorContext stack(*this);
    stack.Add(message);
    return stack.ToString();
  }

  std::string ToString(std::string_view message1,
                       std::string_view message2) const {
    ErrorContext stack(*this);
    stack.Add(message1);
    stack.Add(message2);
    return stack.ToString();
  }

 private:
  std::vector<std::string_view> messages_;
};

// Defined by the WebCrypto spec as:
//
//     typedef (ArrayBuffer or ArrayBufferView) BufferSource;
//
bool GetOptionalBufferSource(const Dictionary& raw,
                             std::string_view property_name,
                             bool& has_property,
                             std::vector<uint8_t>& bytes,
                             const ErrorContext& context,
                             bindings::ExceptionState& exception_state) {
  has_property = false;
  v8::Local<v8::Value> v8_value;
  if (!raw.Get(property_name, v8_value)) {
    return true;
  }
  has_property = true;

  if (v8_value->IsArrayBufferView() || v8_value->IsArrayBuffer()) {
    base::span<const uint8_t> span;
    if (!BytesOfBufferSource(raw.GetIsolate(), v8_value, exception_state,
                             &span)) {
      return false;
    }
    bytes = base::ToVector(span);
    return true;
  }

  SetTypeError(context.ToString(property_name, "Not a BufferSource"),
               exception_state);
  return false;
}

bool GetBufferSource(const Dictionary& raw,
                     std::string_view property_name,
                     std::vector<uint8_t>& bytes,
                     const ErrorContext& context,
                     bindings::ExceptionState& exception_state) {
  bool has_property;
  bool ok = GetOptionalBufferSource(raw, property_name, has_property, bytes,
                                    context, exception_state);
  if (!has_property) {
    SetTypeError(context.ToString(property_name, "Missing required property"),
                 exception_state);
    return false;
  }
  return ok;
}

bool GetUint8Array(const Dictionary& raw,
                   std::string_view property_name,
                   std::vector<uint8_t>& bytes,
                   const ErrorContext& context,
                   bindings::ExceptionState& exception_state) {
  v8::Local<v8::Value> v8_value;
  if (!raw.Get(property_name, v8_value) || !v8_value->IsUint8Array()) {
    SetTypeError(context.ToString(property_name, "Missing or not a Uint8Array"),
                 exception_state);
    return false;
  }

  // Blink takes it as a MaybeShared<DOMUint8Array>, so its buffer may be
  // shared, but not resizable.
  const auto array = v8_value.As<v8::Uint8Array>();
  if (array->HasBuffer() && array->Buffer()->IsResizableByUserJavaScript()) {
    exception_state.ThrowTypeError(
        "The provided Uint8Array value must not be resizable.");
    return false;
  }
  bytes.resize(array->ByteLength());
  array->CopyContents(bytes.data(), bytes.size());
  return true;
}

// Defined by the WebCrypto spec as:
//
//     typedef Uint8Array BigInteger;
bool GetBigInteger(const Dictionary& raw,
                   std::string_view property_name,
                   std::vector<uint8_t>& bytes,
                   const ErrorContext& context,
                   bindings::ExceptionState& exception_state) {
  if (!GetUint8Array(raw, property_name, bytes, context, exception_state)) {
    return false;
  }

  if (bytes.empty()) {
    // Empty BigIntegers represent 0 according to the spec
    bytes = std::vector<uint8_t>(static_cast<size_t>(1u));
    DCHECK_EQ(0u, bytes[0]);
  }

  return true;
}

// Gets an integer according to WebIDL's [EnforceRange].
bool GetOptionalInteger(const Dictionary& raw,
                        std::string_view property_name,
                        bool& has_property,
                        double& value,
                        double min_value,
                        double max_value,
                        const ErrorContext& context,
                        bindings::ExceptionState& exception_state) {
  v8::Local<v8::Value> v8_value;
  if (!raw.Get(property_name, v8_value)) {
    has_property = false;
    return true;
  }

  has_property = true;
  double number;
  bool ok = v8_value->NumberValue(raw.V8Context()).To(&number);

  if (!ok || std::isnan(number)) {
    SetTypeError(context.ToString(property_name, "Is not a number"),
                 exception_state);
    return false;
  }

  number = std::trunc(number);

  if (std::isinf(number) || number < min_value || number > max_value) {
    SetTypeError(context.ToString(property_name, "Outside of numeric range"),
                 exception_state);
    return false;
  }

  value = number;
  return true;
}

bool GetInteger(const Dictionary& raw,
                std::string_view property_name,
                double& value,
                double min_value,
                double max_value,
                const ErrorContext& context,
                bindings::ExceptionState& exception_state) {
  bool has_property;
  if (!GetOptionalInteger(raw, property_name, has_property, value, min_value,
                          max_value, context, exception_state)) {
    return false;
  }

  if (!has_property) {
    SetTypeError(context.ToString(property_name, "Missing required property"),
                 exception_state);
    return false;
  }

  return true;
}

bool GetUint32(const Dictionary& raw,
               std::string_view property_name,
               uint32_t& value,
               const ErrorContext& context,
               bindings::ExceptionState& exception_state) {
  double number;
  if (!GetInteger(raw, property_name, number, 0, 0xFFFFFFFF, context,
                  exception_state)) {
    return false;
  }
  value = number;
  return true;
}

bool GetUint16(const Dictionary& raw,
               std::string_view property_name,
               uint16_t& value,
               const ErrorContext& context,
               bindings::ExceptionState& exception_state) {
  double number;
  if (!GetInteger(raw, property_name, number, 0, 0xFFFF, context,
                  exception_state)) {
    return false;
  }
  value = number;
  return true;
}

bool GetUint8(const Dictionary& raw,
              std::string_view property_name,
              uint8_t& value,
              const ErrorContext& context,
              bindings::ExceptionState& exception_state) {
  double number;
  if (!GetInteger(raw, property_name, number, 0, 0xFF, context,
                  exception_state)) {
    return false;
  }
  value = number;
  return true;
}

bool GetOptionalUint32(const Dictionary& raw,
                       std::string_view property_name,
                       bool& has_value,
                       uint32_t& value,
                       const ErrorContext& context,
                       bindings::ExceptionState& exception_state) {
  double number;
  if (!GetOptionalInteger(raw, property_name, has_value, number, 0, 0xFFFFFFFF,
                          context, exception_state)) {
    return false;
  }
  if (has_value) {
    value = number;
  }
  return true;
}

bool GetOptionalUint8(const Dictionary& raw,
                      std::string_view property_name,
                      bool& has_value,
                      uint8_t& value,
                      const ErrorContext& context,
                      bindings::ExceptionState& exception_state) {
  double number;
  if (!GetOptionalInteger(raw, property_name, has_value, number, 0, 0xFF,
                          context, exception_state)) {
    return false;
  }
  if (has_value) {
    value = number;
  }
  return true;
}

std::optional<bindings::ObjectOrDOMString> GetAlgorithmIdentifier(
    const Dictionary& raw,
    std::string_view property_name,
    const ErrorContext& context,
    bindings::ExceptionState& exception_state) {
  // As Blink does (http://crbug.com/438060), which the spec does not:
  //   (1) It may retrieve the property twice from the dictionary, whereas it
  //       should be reading the v8 value once to avoid issues with getters.
  //   (2) The value is stringified (whereas the spec says it should be an
  //       instance of DOMString).
  v8::Local<v8::Value> v8_value;
  if (raw.Get(property_name, v8_value) && v8_value->IsObject()) {
    return v8_value.As<v8::Object>();
  }

  std::optional<std::u16string> algorithm_name =
      raw.GetString(property_name, exception_state);
  if (exception_state.HadException()) {
    return std::nullopt;
  }

  if (!algorithm_name.has_value()) {
    SetTypeError(context.ToString(property_name,
                                  "Missing or not an AlgorithmIdentifier"),
                 exception_state);
    return std::nullopt;
  }

  return *std::move(algorithm_name);
}

// Defined by the WebCrypto spec as:
//
//    dictionary AesCbcParams : Algorithm {
//      required BufferSource iv;
//    };
bool ParseAesCbcParams(
    const Dictionary& raw,
    std::unique_ptr<webcrypto::WebCryptoAlgorithmParams>& params,
    const ErrorContext& context,
    bindings::ExceptionState& exception_state) {
  std::vector<uint8_t> iv;
  if (!GetBufferSource(raw, "iv", iv, context, exception_state)) {
    return false;
  }

  params = std::make_unique<webcrypto::WebCryptoAesCbcParams>(std::move(iv));
  return true;
}

// Defined by the WebCrypto spec as:
//
//    dictionary AesKeyGenParams : Algorithm {
//      [EnforceRange] required unsigned short length;
//    };
bool ParseAesKeyGenParams(
    const Dictionary& raw,
    std::unique_ptr<webcrypto::WebCryptoAlgorithmParams>& params,
    const ErrorContext& context,
    bindings::ExceptionState& exception_state) {
  uint16_t length;
  if (!GetUint16(raw, "length", length, context, exception_state)) {
    return false;
  }

  params = std::make_unique<webcrypto::WebCryptoAesKeyGenParams>(length);
  return true;
}

bool ParseAlgorithmIdentifier(v8::Isolate* isolate,
                              const bindings::ObjectOrDOMString& raw,
                              webcrypto::WebCryptoOperation op,
                              webcrypto::WebCryptoAlgorithm& algorithm,
                              ErrorContext context,
                              bindings::ExceptionState& exception_state);

bool ParseHash(v8::Isolate* isolate,
               const Dictionary& raw,
               webcrypto::WebCryptoAlgorithm& hash,
               ErrorContext context,
               bindings::ExceptionState& exception_state) {
  const std::optional<bindings::ObjectOrDOMString> raw_hash =
      GetAlgorithmIdentifier(raw, "hash", context, exception_state);
  if (!raw_hash) {
    DCHECK(exception_state.HadException());
    return false;
  }

  context.Add("hash");
  return ParseAlgorithmIdentifier(isolate, *raw_hash,
                                  webcrypto::kWebCryptoOperationDigest, hash,
                                  context, exception_state);
}

// Defined by the WebCrypto spec as:
//
//    dictionary HmacImportParams : Algorithm {
//      required HashAlgorithmIdentifier hash;
//      [EnforceRange] unsigned long length;
//    };
bool ParseHmacImportParams(
    v8::Isolate* isolate,
    const Dictionary& raw,
    std::unique_ptr<webcrypto::WebCryptoAlgorithmParams>& params,
    const ErrorContext& context,
    bindings::ExceptionState& exception_state) {
  webcrypto::WebCryptoAlgorithm hash;
  if (!ParseHash(isolate, raw, hash, context, exception_state)) {
    return false;
  }

  bool has_length;
  uint32_t length = 0;
  if (!GetOptionalUint32(raw, "length", has_length, length, context,
                         exception_state)) {
    return false;
  }

  params = std::make_unique<webcrypto::WebCryptoHmacImportParams>(
      hash, has_length, length);
  return true;
}

// Defined by the WebCrypto spec as:
//
//    dictionary HmacKeyGenParams : Algorithm {
//      required HashAlgorithmIdentifier hash;
//      [EnforceRange] unsigned long length;
//    };
bool ParseHmacKeyGenParams(
    v8::Isolate* isolate,
    const Dictionary& raw,
    std::unique_ptr<webcrypto::WebCryptoAlgorithmParams>& params,
    const ErrorContext& context,
    bindings::ExceptionState& exception_state) {
  webcrypto::WebCryptoAlgorithm hash;
  if (!ParseHash(isolate, raw, hash, context, exception_state)) {
    return false;
  }

  bool has_length;
  uint32_t length = 0;
  if (!GetOptionalUint32(raw, "length", has_length, length, context,
                         exception_state)) {
    return false;
  }

  params = std::make_unique<webcrypto::WebCryptoHmacKeyGenParams>(
      hash, has_length, length);
  return true;
}

// Defined by the WebCrypto spec as:
//
//    dictionary RsaHashedImportParams : Algorithm {
//      required HashAlgorithmIdentifier hash;
//    };
bool ParseRsaHashedImportParams(
    v8::Isolate* isolate,
    const Dictionary& raw,
    std::unique_ptr<webcrypto::WebCryptoAlgorithmParams>& params,
    const ErrorContext& context,
    bindings::ExceptionState& exception_state) {
  webcrypto::WebCryptoAlgorithm hash;
  if (!ParseHash(isolate, raw, hash, context, exception_state)) {
    return false;
  }

  params = std::make_unique<webcrypto::WebCryptoRsaHashedImportParams>(hash);
  return true;
}

// Defined by the WebCrypto spec as:
//
//    dictionary RsaKeyGenParams : Algorithm {
//      [EnforceRange] required unsigned long modulusLength;
//      required BigInteger publicExponent;
//    };
//
//    dictionary RsaHashedKeyGenParams : RsaKeyGenParams {
//      required HashAlgorithmIdentifier hash;
//    };
bool ParseRsaHashedKeyGenParams(
    v8::Isolate* isolate,
    const Dictionary& raw,
    std::unique_ptr<webcrypto::WebCryptoAlgorithmParams>& params,
    const ErrorContext& context,
    bindings::ExceptionState& exception_state) {
  uint32_t modulus_length;
  if (!GetUint32(raw, "modulusLength", modulus_length, context,
                 exception_state)) {
    return false;
  }

  std::vector<uint8_t> public_exponent;
  if (!GetBigInteger(raw, "publicExponent", public_exponent, context,
                     exception_state)) {
    return false;
  }

  webcrypto::WebCryptoAlgorithm hash;
  if (!ParseHash(isolate, raw, hash, context, exception_state)) {
    return false;
  }

  params = std::make_unique<webcrypto::WebCryptoRsaHashedKeyGenParams>(
      hash, modulus_length, std::move(public_exponent));
  return true;
}

// Defined by the WebCrypto spec as:
//
//    dictionary AesCtrParams : Algorithm {
//      required BufferSource counter;
//      [EnforceRange] required octet length;
//    };
bool ParseAesCtrParams(
    const Dictionary& raw,
    std::unique_ptr<webcrypto::WebCryptoAlgorithmParams>& params,
    const ErrorContext& context,
    bindings::ExceptionState& exception_state) {
  std::vector<uint8_t> counter;
  if (!GetBufferSource(raw, "counter", counter, context, exception_state)) {
    return false;
  }

  uint8_t length;
  if (!GetUint8(raw, "length", length, context, exception_state)) {
    return false;
  }

  params = std::make_unique<webcrypto::WebCryptoAesCtrParams>(
      length, std::move(counter));
  return true;
}

// Defined by the WebCrypto spec as:
//
//     dictionary AeadParams : Algorithm {
//       required BufferSource iv;
//       BufferSource additionalData;
//       [EnforceRange] octet tagLength;
//     }
bool ParseAeadParams(
    const Dictionary& raw,
    std::unique_ptr<webcrypto::WebCryptoAlgorithmParams>& params,
    const ErrorContext& context,
    bindings::ExceptionState& exception_state) {
  std::vector<uint8_t> iv;
  if (!GetBufferSource(raw, "iv", iv, context, exception_state)) {
    return false;
  }

  bool has_additional_data;
  std::vector<uint8_t> additional_data;
  if (!GetOptionalBufferSource(raw, "additionalData", has_additional_data,
                               additional_data, context, exception_state)) {
    return false;
  }

  uint8_t tag_length = 0;
  bool has_tag_length;
  if (!GetOptionalUint8(raw, "tagLength", has_tag_length, tag_length, context,
                        exception_state)) {
    return false;
  }

  params = std::make_unique<webcrypto::WebCryptoAeadParams>(
      std::move(iv), has_additional_data, std::move(additional_data),
      has_tag_length, tag_length);
  return true;
}

// Defined by the WebCrypto spec as:
//
//     dictionary RsaOaepParams : Algorithm {
//       BufferSource label;
//     };
bool ParseRsaOaepParams(
    const Dictionary& raw,
    std::unique_ptr<webcrypto::WebCryptoAlgorithmParams>& params,
    const ErrorContext& context,
    bindings::ExceptionState& exception_state) {
  bool has_label;
  std::vector<uint8_t> label;
  if (!GetOptionalBufferSource(raw, "label", has_label, label, context,
                               exception_state)) {
    return false;
  }

  params = std::make_unique<webcrypto::WebCryptoRsaOaepParams>(
      has_label, std::move(label));
  return true;
}

// Defined by the WebCrypto spec as:
//
//     dictionary RsaPssParams : Algorithm {
//       [EnforceRange] required unsigned long saltLength;
//     };
bool ParseRsaPssParams(
    const Dictionary& raw,
    std::unique_ptr<webcrypto::WebCryptoAlgorithmParams>& params,
    const ErrorContext& context,
    bindings::ExceptionState& exception_state) {
  uint32_t salt_length_bytes;
  if (!GetUint32(raw, "saltLength", salt_length_bytes, context,
                 exception_state)) {
    return false;
  }

  params =
      std::make_unique<webcrypto::WebCryptoRsaPssParams>(salt_length_bytes);
  return true;
}

// Defined by the WebCrypto spec as:
//
//     dictionary EcdsaParams : Algorithm {
//       required HashAlgorithmIdentifier hash;
//     };
bool ParseEcdsaParams(
    v8::Isolate* isolate,
    const Dictionary& raw,
    std::unique_ptr<webcrypto::WebCryptoAlgorithmParams>& params,
    const ErrorContext& context,
    bindings::ExceptionState& exception_state) {
  webcrypto::WebCryptoAlgorithm hash;
  if (!ParseHash(isolate, raw, hash, context, exception_state)) {
    return false;
  }

  params = std::make_unique<webcrypto::WebCryptoEcdsaParams>(hash);
  return true;
}

struct CurveNameMapping {
  std::string_view name;
  webcrypto::WebCryptoNamedCurve value;
};

constexpr CurveNameMapping kCurveNameMappings[] = {
    {"P-256", webcrypto::kWebCryptoNamedCurveP256},
    {"P-384", webcrypto::kWebCryptoNamedCurveP384},
    {"P-521", webcrypto::kWebCryptoNamedCurveP521}};

// Reminder to update curveNameMappings when adding a new curve.
static_assert(webcrypto::kWebCryptoNamedCurveLast + 1 ==
                  std::size(kCurveNameMappings),
              "curveNameMappings needs to be updated");

bool ParseNamedCurve(const Dictionary& raw,
                     webcrypto::WebCryptoNamedCurve& named_curve,
                     ErrorContext context,
                     bindings::ExceptionState& exception_state) {
  std::optional<std::u16string> named_curve_string =
      raw.GetString("namedCurve", exception_state);
  if (exception_state.HadException()) {
    return false;
  }

  if (!named_curve_string.has_value()) {
    SetTypeError(context.ToString("namedCurve", "Missing or not a string"),
                 exception_state);
    return false;
  }

  for (const auto& curve_name_mapping : kCurveNameMappings) {
    if (base::EqualsASCII(*named_curve_string, curve_name_mapping.name)) {
      named_curve = curve_name_mapping.value;
      return true;
    }
  }

  SetNotSupportedError(context.ToString("Unrecognized namedCurve"),
                       exception_state);
  return false;
}

// Defined by the WebCrypto spec as:
//
//     dictionary EcKeyGenParams : Algorithm {
//       required NamedCurve namedCurve;
//     };
bool ParseEcKeyGenParams(
    const Dictionary& raw,
    std::unique_ptr<webcrypto::WebCryptoAlgorithmParams>& params,
    const ErrorContext& context,
    bindings::ExceptionState& exception_state) {
  webcrypto::WebCryptoNamedCurve named_curve;
  if (!ParseNamedCurve(raw, named_curve, context, exception_state)) {
    return false;
  }

  params = std::make_unique<webcrypto::WebCryptoEcKeyGenParams>(named_curve);
  return true;
}

// Defined by the WebCrypto spec as:
//
//     dictionary EcKeyImportParams : Algorithm {
//       required NamedCurve namedCurve;
//     };
bool ParseEcKeyImportParams(
    const Dictionary& raw,
    std::unique_ptr<webcrypto::WebCryptoAlgorithmParams>& params,
    const ErrorContext& context,
    bindings::ExceptionState& exception_state) {
  webcrypto::WebCryptoNamedCurve named_curve;
  if (!ParseNamedCurve(raw, named_curve, context, exception_state)) {
    return false;
  }

  params = std::make_unique<webcrypto::WebCryptoEcKeyImportParams>(named_curve);
  return true;
}

bool GetPeerPublicKey(const Dictionary& raw,
                      const ErrorContext& context,
                      webcrypto::WebCryptoKey* peer_public_key,
                      bindings::ExceptionState& exception_state) {
  v8::Local<v8::Value> v8_value;
  if (!raw.Get("public", v8_value)) {
    SetTypeError(context.ToString("public", "Missing required property"),
                 exception_state);
    return false;
  }

  const CryptoKey* const crypto_key =
      bindings::V8CryptoKey::ToWrappable(raw.GetIsolate(), v8_value);
  if (!crypto_key) {
    SetTypeError(context.ToString("public", "Must be a CryptoKey"),
                 exception_state);
    return false;
  }

  *peer_public_key = crypto_key->Key();
  return true;
}

// Defined by the WebCrypto spec as:
//
//     dictionary EcdhKeyDeriveParams : Algorithm {
//       required CryptoKey public;
//     };
bool ParseEcdhKeyDeriveParams(
    const Dictionary& raw,
    std::unique_ptr<webcrypto::WebCryptoAlgorithmParams>& params,
    const ErrorContext& context,
    bindings::ExceptionState& exception_state) {
  webcrypto::WebCryptoKey peer_public_key;
  if (!GetPeerPublicKey(raw, context, &peer_public_key, exception_state)) {
    return false;
  }

  DCHECK(!peer_public_key.IsNull());
  params = std::make_unique<webcrypto::WebCryptoEcdhKeyDeriveParams>(
      peer_public_key);
  return true;
}

// Defined by the WebCrypto spec as:
//
//     dictionary Pbkdf2Params : Algorithm {
//       required BufferSource salt;
//       [EnforceRange] required unsigned long iterations;
//       required HashAlgorithmIdentifier hash;
//     };
bool ParsePbkdf2Params(
    v8::Isolate* isolate,
    const Dictionary& raw,
    std::unique_ptr<webcrypto::WebCryptoAlgorithmParams>& params,
    const ErrorContext& context,
    bindings::ExceptionState& exception_state) {
  std::vector<uint8_t> salt;
  if (!GetBufferSource(raw, "salt", salt, context, exception_state)) {
    return false;
  }

  uint32_t iterations;
  if (!GetUint32(raw, "iterations", iterations, context, exception_state)) {
    return false;
  }

  webcrypto::WebCryptoAlgorithm hash;
  if (!ParseHash(isolate, raw, hash, context, exception_state)) {
    return false;
  }
  params = std::make_unique<webcrypto::WebCryptoPbkdf2Params>(
      hash, std::move(salt), iterations);
  return true;
}

// Defined by the WebCrypto spec as:
//
//    dictionary AesDerivedKeyParams : Algorithm {
//      [EnforceRange] required unsigned short length;
//    };
bool ParseAesDerivedKeyParams(
    const Dictionary& raw,
    std::unique_ptr<webcrypto::WebCryptoAlgorithmParams>& params,
    const ErrorContext& context,
    bindings::ExceptionState& exception_state) {
  uint16_t length;
  if (!GetUint16(raw, "length", length, context, exception_state)) {
    return false;
  }

  params = std::make_unique<webcrypto::WebCryptoAesDerivedKeyParams>(length);
  return true;
}

// Defined by the WebCrypto spec as:
//
//    dictionary HkdfParams : Algorithm {
//      required HashAlgorithmIdentifier hash;
//      required BufferSource salt;
//      required BufferSource info;
//    };
bool ParseHkdfParams(
    v8::Isolate* isolate,
    const Dictionary& raw,
    std::unique_ptr<webcrypto::WebCryptoAlgorithmParams>& params,
    const ErrorContext& context,
    bindings::ExceptionState& exception_state) {
  webcrypto::WebCryptoAlgorithm hash;
  if (!ParseHash(isolate, raw, hash, context, exception_state)) {
    return false;
  }
  std::vector<uint8_t> salt;
  if (!GetBufferSource(raw, "salt", salt, context, exception_state)) {
    return false;
  }
  std::vector<uint8_t> info;
  if (!GetBufferSource(raw, "info", info, context, exception_state)) {
    return false;
  }

  params = std::make_unique<webcrypto::WebCryptoHkdfParams>(
      hash, std::move(salt), std::move(info));
  return true;
}

// Defined by the WebCrypto spec as:
//
//     dictionary ContextParams : Algorithm {
//       BufferSource context;
//     };
bool ParseContextParams(
    const Dictionary& raw,
    std::unique_ptr<webcrypto::WebCryptoAlgorithmParams>& params,
    const ErrorContext& error_context,
    bindings::ExceptionState& exception_state) {
  bool has_param_context;
  std::vector<uint8_t> param_context;

  if (!GetOptionalBufferSource(raw, "context", has_param_context, param_context,
                               error_context, exception_state)) {
    return false;
  }

  if (has_param_context) {
    params = std::make_unique<webcrypto::WebCryptoContextParams>(
        std::move(param_context));
  } else {
    params = std::make_unique<webcrypto::WebCryptoContextParams>(std::nullopt);
  }

  return true;
}

bool ParseAlgorithmParams(
    v8::Isolate* isolate,
    const Dictionary& raw,
    webcrypto::WebCryptoAlgorithmParamsType type,
    std::unique_ptr<webcrypto::WebCryptoAlgorithmParams>& params,
    ErrorContext& context,
    bindings::ExceptionState& exception_state) {
  switch (type) {
    case webcrypto::kWebCryptoAlgorithmParamsTypeNone:
      return true;
    case webcrypto::kWebCryptoAlgorithmParamsTypeAesCbcParams:
      context.Add("AesCbcParams");
      return ParseAesCbcParams(raw, params, context, exception_state);
    case webcrypto::kWebCryptoAlgorithmParamsTypeAesKeyGenParams:
      context.Add("AesKeyGenParams");
      return ParseAesKeyGenParams(raw, params, context, exception_state);
    case webcrypto::kWebCryptoAlgorithmParamsTypeHmacImportParams:
      context.Add("HmacImportParams");
      return ParseHmacImportParams(isolate, raw, params, context,
                                   exception_state);
    case webcrypto::kWebCryptoAlgorithmParamsTypeHmacKeyGenParams:
      context.Add("HmacKeyGenParams");
      return ParseHmacKeyGenParams(isolate, raw, params, context,
                                   exception_state);
    case webcrypto::kWebCryptoAlgorithmParamsTypeRsaHashedKeyGenParams:
      context.Add("RsaHashedKeyGenParams");
      return ParseRsaHashedKeyGenParams(isolate, raw, params, context,
                                        exception_state);
    case webcrypto::kWebCryptoAlgorithmParamsTypeRsaHashedImportParams:
      context.Add("RsaHashedImportParams");
      return ParseRsaHashedImportParams(isolate, raw, params, context,
                                        exception_state);
    case webcrypto::kWebCryptoAlgorithmParamsTypeAesCtrParams:
      context.Add("AesCtrParams");
      return ParseAesCtrParams(raw, params, context, exception_state);
    case webcrypto::kWebCryptoAlgorithmParamsTypeAeadParams:
      context.Add("AeadParams");
      return ParseAeadParams(raw, params, context, exception_state);
    case webcrypto::kWebCryptoAlgorithmParamsTypeRsaOaepParams:
      context.Add("RsaOaepParams");
      return ParseRsaOaepParams(raw, params, context, exception_state);
    case webcrypto::kWebCryptoAlgorithmParamsTypeRsaPssParams:
      context.Add("RsaPssParams");
      return ParseRsaPssParams(raw, params, context, exception_state);
    case webcrypto::kWebCryptoAlgorithmParamsTypeEcdsaParams:
      context.Add("EcdsaParams");
      return ParseEcdsaParams(isolate, raw, params, context, exception_state);
    case webcrypto::kWebCryptoAlgorithmParamsTypeEcKeyGenParams:
      context.Add("EcKeyGenParams");
      return ParseEcKeyGenParams(raw, params, context, exception_state);
    case webcrypto::kWebCryptoAlgorithmParamsTypeEcKeyImportParams:
      context.Add("EcKeyImportParams");
      return ParseEcKeyImportParams(raw, params, context, exception_state);
    case webcrypto::kWebCryptoAlgorithmParamsTypeEcdhKeyDeriveParams:
      context.Add("EcdhKeyDeriveParams");
      return ParseEcdhKeyDeriveParams(raw, params, context, exception_state);
    case webcrypto::kWebCryptoAlgorithmParamsTypeAesDerivedKeyParams:
      context.Add("AesDerivedKeyParams");
      return ParseAesDerivedKeyParams(raw, params, context, exception_state);
    case webcrypto::kWebCryptoAlgorithmParamsTypeHkdfParams:
      context.Add("HkdfParams");
      return ParseHkdfParams(isolate, raw, params, context, exception_state);
    case webcrypto::kWebCryptoAlgorithmParamsTypePbkdf2Params:
      context.Add("Pbkdf2Params");
      return ParsePbkdf2Params(isolate, raw, params, context, exception_state);
    case webcrypto::kWebCryptoAlgorithmParamsTypeContextParams:
      context.Add("ContextParams");
      return ParseContextParams(raw, params, context, exception_state);
  }
  NOTREACHED();
}

std::string_view OperationToString(webcrypto::WebCryptoOperation op) {
  switch (op) {
    case webcrypto::kWebCryptoOperationEncrypt:
      return "encrypt";
    case webcrypto::kWebCryptoOperationDecrypt:
      return "decrypt";
    case webcrypto::kWebCryptoOperationSign:
      return "sign";
    case webcrypto::kWebCryptoOperationVerify:
      return "verify";
    case webcrypto::kWebCryptoOperationDigest:
      return "digest";
    case webcrypto::kWebCryptoOperationGenerateKey:
      return "generateKey";
    case webcrypto::kWebCryptoOperationImportKey:
      return "importKey";
    case webcrypto::kWebCryptoOperationGetKeyLength:
      return "get key length";
    case webcrypto::kWebCryptoOperationDeriveBits:
      return "deriveBits";
    case webcrypto::kWebCryptoOperationWrapKey:
      return "wrapKey";
    case webcrypto::kWebCryptoOperationUnwrapKey:
      return "unwrapKey";
    case webcrypto::kWebCryptoOperationEncapsulate:
      return "encapsulate";
    case webcrypto::kWebCryptoOperationDecapsulate:
      return "decapsulate";
    case webcrypto::kWebCryptoOperationGetPublicKey:
      return "getPublicKey";
    case webcrypto::kWebCryptoOperationExportKey:
      return "exportKey";
  }
  NOTREACHED();
}

bool ParseAlgorithmDictionary(v8::Isolate* isolate,
                              std::u16string_view algorithm_name,
                              const Dictionary& raw,
                              webcrypto::WebCryptoOperation op,
                              webcrypto::WebCryptoAlgorithm& algorithm,
                              ErrorContext context,
                              bindings::ExceptionState& exception_state) {
  std::optional<webcrypto::WebCryptoAlgorithmId> algorithm_id =
      LookupAlgorithmIdByName(isolate, algorithm_name);
  if (!algorithm_id) {
    SetNotSupportedError(context.ToString("Unrecognized name"),
                         exception_state);
    return false;
  }

  // Remove the "Algorithm:" prefix for all subsequent errors.
  context.RemoveLast();

  const webcrypto::WebCryptoAlgorithmInfo* algorithm_info =
      webcrypto::WebCryptoAlgorithm::LookupAlgorithmInfo(*algorithm_id);

  if (algorithm_info->operation_to_params_type[op] ==
      webcrypto::WebCryptoAlgorithmInfo::kUndefined) {
    context.Add(algorithm_info->name);
    SetNotSupportedError(
        context.ToString("Unsupported operation", OperationToString(op)),
        exception_state);
    return false;
  }

  webcrypto::WebCryptoAlgorithmParamsType params_type =
      static_cast<webcrypto::WebCryptoAlgorithmParamsType>(
          algorithm_info->operation_to_params_type[op]);

  std::unique_ptr<webcrypto::WebCryptoAlgorithmParams> params;
  if (!ParseAlgorithmParams(isolate, raw, params_type, params, context,
                            exception_state)) {
    return false;
  }

  algorithm = webcrypto::WebCryptoAlgorithm(*algorithm_id, std::move(params));
  return true;
}

bool ParseAlgorithmIdentifier(v8::Isolate* isolate,
                              const bindings::ObjectOrDOMString& raw,
                              webcrypto::WebCryptoOperation op,
                              webcrypto::WebCryptoAlgorithm& algorithm,
                              ErrorContext context,
                              bindings::ExceptionState& exception_state) {
  context.Add("Algorithm");

  // If the AlgorithmIdentifier is a String, treat it the same as a Dictionary
  // with a "name" attribute and nothing else.
  if (const auto* const name = std::get_if<std::u16string>(&raw)) {
    return ParseAlgorithmDictionary(isolate, *name, Dictionary(isolate), op,
                                    algorithm, context, exception_state);
  }

  // Get the name of the algorithm from the AlgorithmIdentifier.
  const Dictionary params(isolate, std::get<v8::Local<v8::Object>>(raw));
  std::optional<std::u16string> algorithm_name =
      params.GetString("name", exception_state);
  if (exception_state.HadException()) {
    return false;
  }

  if (!algorithm_name.has_value()) {
    SetTypeError(context.ToString("name", "Missing or not a string"),
                 exception_state);
    return false;
  }

  return ParseAlgorithmDictionary(isolate, *algorithm_name, params, op,
                                  algorithm, context, exception_state);
}

}  // namespace

bool NormalizeAlgorithm(v8::Isolate* isolate,
                        const bindings::ObjectOrDOMString& raw,
                        webcrypto::WebCryptoOperation op,
                        webcrypto::WebCryptoAlgorithm& algorithm,
                        bindings::ExceptionState& exception_state) {
  return ParseAlgorithmIdentifier(isolate, raw, op, algorithm, ErrorContext(),
                                  exception_state);
}

}  // namespace mitto
