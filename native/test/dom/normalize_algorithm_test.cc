// What Blink's normalisation of an algorithm takes for each operation and
// refuses, with the messages that web_tests/crypto/subtle expects of Chrome.
// No script can reach most of the operations before the members of SubtleCrypto
// that use them come.

#include "mitto/dom/normalize_algorithm.h"

#include <stdint.h>
#include <stdio.h>

#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "mitto/bindings/exception_state.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/bindings/v8_conversions.h"
#include "mitto/dom/crypto_key.h"
#include "mitto/test/dom/script_context.h"
#include "mitto/test/unit_test.h"
#include "mitto/webcrypto/web_crypto_algorithm.h"
#include "mitto/webcrypto/web_crypto_algorithm_params.h"
#include "mitto/webcrypto/web_crypto_key.h"
#include "mitto/webcrypto/web_crypto_key_algorithm.h"
#include "v8/include/v8-exception.h"
#include "v8/include/v8-local-handle.h"
#include "v8/include/v8-object.h"
#include "v8/include/v8-value.h"

namespace mitto {

namespace {

using webcrypto::kWebCryptoOperationDecrypt;
using webcrypto::kWebCryptoOperationDeriveBits;
using webcrypto::kWebCryptoOperationDigest;
using webcrypto::kWebCryptoOperationEncrypt;
using webcrypto::kWebCryptoOperationExportKey;
using webcrypto::kWebCryptoOperationGenerateKey;
using webcrypto::kWebCryptoOperationGetKeyLength;
using webcrypto::kWebCryptoOperationImportKey;
using webcrypto::kWebCryptoOperationSign;
using webcrypto::kWebCryptoOperationUnwrapKey;
using webcrypto::kWebCryptoOperationWrapKey;
using webcrypto::WebCryptoAlgorithm;
using webcrypto::WebCryptoOperation;

// The algorithm that the value of `source` normalises to, or none and what it
// throws.
struct Normalized {
  WebCryptoAlgorithm algorithm;
  std::string error;
};

Normalized Normalize(const ScriptContext& context,
                     WebCryptoOperation operation,
                     std::string_view source) {
  v8::Isolate* const isolate = context.GetIsolate();
  const v8::Local<v8::Value> value = context.Evaluate(source);
  bindings::ObjectOrDOMString raw;
  if (value->IsObject()) {
    raw = value.As<v8::Object>();
  } else {
    std::u16string name;
    EXPECT_TRUE(bindings::FromV8String(isolate, value, &name));
    raw = std::move(name);
  }
  const v8::TryCatch try_catch(isolate);
  bindings::ExceptionState exception_state(isolate);
  Normalized result;
  if (!NormalizeAlgorithm(isolate, raw, operation, result.algorithm,
                          exception_state)) {
    result.error = context.ToString(try_catch.Exception());
  }
  EXPECT_EQ(result.error.empty(), !exception_state.HadException());
  return result;
}

std::vector<uint8_t> Bytes(std::vector<uint8_t> bytes) {
  return bytes;
}

}  // namespace

TEST(NormalizeAlgorithmTest, RefusesWithBlinksMessages) {
  const struct {
    WebCryptoOperation operation;
    std::string_view source;
    std::string_view error;
  } kCases[] = {
      {kWebCryptoOperationDigest, "{}",
       "TypeError: Algorithm: name: Missing or not a string"},
      {kWebCryptoOperationDigest, "{name: undefined}",
       "TypeError: Algorithm: name: Missing or not a string"},
      {kWebCryptoOperationDigest, "{name: null}",
       "NotSupportedError: Algorithm: Unrecognized name"},
      {kWebCryptoOperationDigest, "'sha'",
       "NotSupportedError: Algorithm: Unrecognized name"},
      {kWebCryptoOperationDigest, "{name: 'SHA-256 '}",
       "NotSupportedError: Algorithm: Unrecognized name"},
      // Only ASCII letters match in either case: this has a long s.
      {kWebCryptoOperationDigest, R"('\u017fHA-1')",
       "NotSupportedError: Algorithm: Unrecognized name"},
      {kWebCryptoOperationDigest, "'aes-cbc'",
       "NotSupportedError: AES-CBC: Unsupported operation: digest"},
      {kWebCryptoOperationSign, "'SHA-1'",
       "NotSupportedError: SHA-1: Unsupported operation: sign"},
      {kWebCryptoOperationSign, "{name: 'AES-CBC'}",
       "NotSupportedError: AES-CBC: Unsupported operation: sign"},
      {kWebCryptoOperationImportKey, "'SHA-1'",
       "NotSupportedError: SHA-1: Unsupported operation: importKey"},
      {kWebCryptoOperationWrapKey, "'SHA-1'",
       "NotSupportedError: SHA-1: Unsupported operation: wrapKey"},
      {kWebCryptoOperationUnwrapKey, "'SHA-1'",
       "NotSupportedError: SHA-1: Unsupported operation: unwrapKey"},
      {kWebCryptoOperationExportKey, "'HKDF'",
       "NotSupportedError: HKDF: Unsupported operation: exportKey"},
      {kWebCryptoOperationGetKeyLength, "'RSA-OAEP'",
       "NotSupportedError: RSA-OAEP: Unsupported operation: get key length"},
      {kWebCryptoOperationGetKeyLength, "'ECDH'",
       "NotSupportedError: ECDH: Unsupported operation: get key length"},
      {kWebCryptoOperationGetKeyLength, "'AES-CBC'",
       "TypeError: AesDerivedKeyParams: length: Missing required property"},

      {kWebCryptoOperationGenerateKey, "'AES-CBC'",
       "TypeError: AesKeyGenParams: length: Missing required property"},
      {kWebCryptoOperationGenerateKey, "{name: 'AES-CBC', length: 'x'}",
       "TypeError: AesKeyGenParams: length: Is not a number"},
      {kWebCryptoOperationGenerateKey, "{name: 'AES-CBC', length: undefined}",
       "TypeError: AesKeyGenParams: length: Is not a number"},
      {kWebCryptoOperationGenerateKey, "{name: 'AES-CBC', length: Symbol()}",
       "TypeError: AesKeyGenParams: length: Is not a number"},
      {kWebCryptoOperationGenerateKey, "{name: 'AES-CBC', length: 70000}",
       "TypeError: AesKeyGenParams: length: Outside of numeric range"},
      {kWebCryptoOperationGenerateKey, "{name: 'AES-CBC', length: -3}",
       "TypeError: AesKeyGenParams: length: Outside of numeric range"},
      {kWebCryptoOperationGenerateKey, "{name: 'AES-CBC', length: -Infinity}",
       "TypeError: AesKeyGenParams: length: Outside of numeric range"},
      {kWebCryptoOperationGenerateKey, "{name: 'HMAC'}",
       "TypeError: HmacKeyGenParams: hash: Missing or not an "
       "AlgorithmIdentifier"},
      {kWebCryptoOperationGenerateKey, "{name: 'HMAC', hash: 'foo'}",
       "NotSupportedError: HmacKeyGenParams: hash: Algorithm: Unrecognized "
       "name"},
      {kWebCryptoOperationGenerateKey, "{name: 'HMAC', hash: {}}",
       "TypeError: HmacKeyGenParams: hash: Algorithm: name: Missing or not a "
       "string"},
      {kWebCryptoOperationGenerateKey,
       "{name: 'HMAC', hash: 'sha-1', length: undefined}",
       "TypeError: HmacKeyGenParams: length: Is not a number"},
      {kWebCryptoOperationGenerateKey,
       "{name: 'HMAC', hash: 'sha-1', length: 5000000000}",
       "TypeError: HmacKeyGenParams: length: Outside of numeric range"},
      {kWebCryptoOperationGenerateKey, "{name: 'RSASSA-PKCS1-v1_5'}",
       "TypeError: RsaHashedKeyGenParams: modulusLength: Missing required "
       "property"},
      {kWebCryptoOperationGenerateKey,
       "{name: 'RSASSA-PKCS1-v1_5', modulusLength: 1024, publicExponent: 10}",
       "TypeError: RsaHashedKeyGenParams: publicExponent: Missing or not a "
       "Uint8Array"},
      {kWebCryptoOperationGenerateKey,
       "{name: 'RSA-PSS', modulusLength: 1024, "
       "publicExponent: new Uint8Array(new ArrayBuffer(3, {maxByteLength: "
       "4}))}",
       "TypeError: The provided Uint8Array value must not be resizable."},
      {kWebCryptoOperationGenerateKey,
       "{name: 'RSA-OAEP', modulusLength: 1024, "
       "publicExponent: new Uint8Array([1, 0, 1])}",
       "TypeError: RsaHashedKeyGenParams: hash: Missing or not an "
       "AlgorithmIdentifier"},
      {kWebCryptoOperationGenerateKey, "{name: 'ECDSA'}",
       "TypeError: EcKeyGenParams: namedCurve: Missing or not a string"},
      // Unlike an algorithm's, a curve's name matches as it is.
      {kWebCryptoOperationGenerateKey, "{name: 'ECDH', namedCurve: 'p-256'}",
       "NotSupportedError: EcKeyGenParams: Unrecognized namedCurve"},

      {kWebCryptoOperationDecrypt, "{name: 'AES-CBC'}",
       "TypeError: AesCbcParams: iv: Missing required property"},
      {kWebCryptoOperationEncrypt, "{name: 'AES-CBC', iv: 3}",
       "TypeError: AesCbcParams: iv: Not a BufferSource"},
      {kWebCryptoOperationEncrypt, "{name: 'AES-CBC', iv: undefined}",
       "TypeError: AesCbcParams: iv: Not a BufferSource"},
      {kWebCryptoOperationEncrypt,
       "{name: 'AES-CBC', iv: new Uint8Array(new SharedArrayBuffer(16))}",
       "TypeError: The provided ArrayBufferView value must not be shared."},
      {kWebCryptoOperationEncrypt, "{name: 'AES-CTR', length: 1}",
       "TypeError: AesCtrParams: counter: Missing required property"},
      {kWebCryptoOperationEncrypt,
       "{name: 'AES-CTR', counter: new Uint8Array(16), length: 256}",
       "TypeError: AesCtrParams: length: Outside of numeric range"},
      {kWebCryptoOperationEncrypt,
       "{name: 'AES-GCM', iv: new ArrayBuffer(16), additionalData: '5'}",
       "TypeError: AeadParams: additionalData: Not a BufferSource"},
      {kWebCryptoOperationEncrypt,
       "{name: 'AES-GCM', iv: new ArrayBuffer(16), tagLength: 'foo'}",
       "TypeError: AeadParams: tagLength: Is not a number"},
      {kWebCryptoOperationEncrypt,
       "{name: 'AES-GCM', iv: new ArrayBuffer(16), tagLength: 8000}",
       "TypeError: AeadParams: tagLength: Outside of numeric range"},
      {kWebCryptoOperationEncrypt, "{name: 'RSA-OAEP', label: null}",
       "TypeError: RsaOaepParams: label: Not a BufferSource"},
      {kWebCryptoOperationSign, "{name: 'RSA-PSS'}",
       "TypeError: RsaPssParams: saltLength: Missing required property"},
      {kWebCryptoOperationSign, "{name: 'ML-DSA-44', context: 3}",
       "TypeError: ContextParams: context: Not a BufferSource"},

      {kWebCryptoOperationDeriveBits, "{name: 'ECDH'}",
       "TypeError: EcdhKeyDeriveParams: public: Missing required property"},
      {kWebCryptoOperationDeriveBits, "{name: 'ECDH', public: {}}",
       "TypeError: EcdhKeyDeriveParams: public: Must be a CryptoKey"},
      {kWebCryptoOperationDeriveBits, "{name: 'HKDF', hash: 'HMAC'}",
       "NotSupportedError: HkdfParams: hash: HMAC: Unsupported operation: "
       "digest"},
      {kWebCryptoOperationDeriveBits,
       "{name: 'PBKDF2', hash: 'SHA-1', salt: new Uint8Array(1), "
       "iterations: -1}",
       "TypeError: Pbkdf2Params: iterations: Outside of numeric range"},
      // The salt comes before the hash.
      {kWebCryptoOperationDeriveBits, "{name: 'PBKDF2', hash: 'foo'}",
       "TypeError: Pbkdf2Params: salt: Missing required property"},
  };
  const ScriptContext context;
  for (const auto& test : kCases) {
    SCOPED_TRACE(test.source);
    EXPECT_EQ(test.error,
              Normalize(context, test.operation, test.source).error);
  }
}

TEST(NormalizeAlgorithmTest, RefusesAnExponentOfTooManyBytes) {
  const ScriptContext context;
  // One byte more than Blink takes. Nothing touches this memory, but Windows
  // may refuse it, as it counts all of it as in use.
  const v8::Local<v8::Value> exponent = context.Evaluate(
      "(() => { try { return new Uint8Array(2 ** 31 - 2 ** 21 + 1); } "
      "catch (error) { return String(error); } })()");
  if (!exponent->IsUint8Array()) {
    EXPECT_EQ(std::string_view("RangeError: Array buffer allocation failed"),
              context.ToString(exponent));
    printf(
        "SKIPPED NormalizeAlgorithmTest.RefusesAnExponentOfTooManyBytes: no "
        "memory for an array of 2 GiB\n");
    return;
  }
  context.SetGlobal("exponent", exponent);

  EXPECT_EQ(std::string_view("RangeError: The ArrayBuffer/ArrayBufferView size "
                             "exceeds the supported range."),
            Normalize(context, kWebCryptoOperationGenerateKey,
                      "{name: 'RSA-PSS', modulusLength: 1024, "
                      "publicExponent: exponent}")
                .error);
}

TEST(NormalizeAlgorithmTest, FindsEachAlgorithmInEitherCase) {
  const ScriptContext context;
  for (int i = 0; i <= webcrypto::kWebCryptoAlgorithmIdLast; ++i) {
    const auto id = static_cast<webcrypto::WebCryptoAlgorithmId>(i);
    const webcrypto::WebCryptoAlgorithmInfo* const info =
        WebCryptoAlgorithm::LookupAlgorithmInfo(id);
    SCOPED_TRACE(info->name);
    // One of the operations that need no parameters.
    std::optional<WebCryptoOperation> operation;
    for (int j = 0; j <= webcrypto::kWebCryptoOperationLast && !operation;
         ++j) {
      if (info->operation_to_params_type[j] ==
          webcrypto::kWebCryptoAlgorithmParamsTypeNone) {
        operation = static_cast<WebCryptoOperation>(j);
      }
    }
    ASSERT_TRUE(operation.has_value());
    context.SetGlobal("algorithm_name", bindings::ToV8StringFromUtf8(
                                            context.GetIsolate(), info->name));
    for (const std::string_view source :
         {"algorithm_name", "algorithm_name.toLowerCase()",
          "{name: algorithm_name.toUpperCase()}"}) {
      const Normalized result = Normalize(context, *operation, source);
      EXPECT_EQ("", result.error);
      ASSERT_FALSE(result.algorithm.IsNull());
      EXPECT_EQ(id, result.algorithm.Id());
    }
  }
}

TEST(NormalizeAlgorithmTest, ReadsTheParameters) {
  const ScriptContext context;

  const WebCryptoAlgorithm rsa =
      Normalize(context, kWebCryptoOperationGenerateKey,
                "{name: 'RSA-PSS', modulusLength: '2048.9', "
                "publicExponent: new Uint8Array([1, 0, 1]), "
                "hash: {name: 'SHA-384'}}")
          .algorithm;
  ASSERT_TRUE(rsa.RsaHashedKeyGenParams());
  EXPECT_EQ(2048u, rsa.RsaHashedKeyGenParams()->ModulusLengthBits());
  EXPECT_EQ(Bytes({1, 0, 1}), rsa.RsaHashedKeyGenParams()->PublicExponent());
  EXPECT_EQ(webcrypto::kWebCryptoAlgorithmIdSha384,
            rsa.RsaHashedKeyGenParams()->GetHash().Id());

  // An empty exponent is 0, and one in a shared buffer is taken.
  const WebCryptoAlgorithm zero =
      Normalize(context, kWebCryptoOperationGenerateKey,
                "{name: 'RSA-PSS', modulusLength: 0, "
                "publicExponent: new Uint8Array(new SharedArrayBuffer(0)), "
                "hash: 'SHA-1'}")
          .algorithm;
  ASSERT_TRUE(zero.RsaHashedKeyGenParams());
  EXPECT_EQ(Bytes({0}), zero.RsaHashedKeyGenParams()->PublicExponent());

  const WebCryptoAlgorithm gcm =
      Normalize(context, kWebCryptoOperationEncrypt,
                "{name: 'AES-GCM', iv: new Uint8Array([9, 8, 7]).subarray(1), "
                "tagLength: 96}")
          .algorithm;
  ASSERT_TRUE(gcm.AeadParams());
  EXPECT_EQ(Bytes({8, 7}), gcm.AeadParams()->Iv());
  EXPECT_FALSE(gcm.AeadParams()->HasAdditionalData());
  ASSERT_TRUE(gcm.AeadParams()->HasTagLengthBits());
  EXPECT_EQ(96u, gcm.AeadParams()->OptionalTagLengthBits());

  const WebCryptoAlgorithm hmac =
      Normalize(context, kWebCryptoOperationImportKey,
                "{name: 'HMAC', hash: 'SHA-512'}")
          .algorithm;
  ASSERT_TRUE(hmac.HmacImportParams());
  EXPECT_EQ(webcrypto::kWebCryptoAlgorithmIdSha512,
            hmac.HmacImportParams()->GetHash().Id());
  EXPECT_FALSE(hmac.HmacImportParams()->HasLengthBits());

  const WebCryptoAlgorithm hkdf =
      Normalize(context, kWebCryptoOperationDeriveBits,
                "{name: 'HKDF', hash: 'SHA-1', salt: new Uint8Array([4]), "
                "info: new Uint8Array([5]).buffer}")
          .algorithm;
  ASSERT_TRUE(hkdf.HkdfParams());
  EXPECT_EQ(Bytes({4}), hkdf.HkdfParams()->Salt());
  EXPECT_EQ(Bytes({5}), hkdf.HkdfParams()->Info());

  const WebCryptoAlgorithm curve =
      Normalize(context, kWebCryptoOperationImportKey,
                "{name: 'ECDSA', namedCurve: 'P-521'}")
          .algorithm;
  ASSERT_TRUE(curve.EcKeyImportParams());
  EXPECT_EQ(webcrypto::kWebCryptoNamedCurveP521,
            curve.EcKeyImportParams()->NamedCurve());
}

TEST(NormalizeAlgorithmTest, TakesTheKeyOfACryptoKey) {
  const ScriptContext context;
  auto* const key =
      bindings::MakeGarbageCollected<CryptoKey>(webcrypto::WebCryptoKey::Create(
          nullptr, webcrypto::kWebCryptoKeyTypePublic, /*extractable=*/true,
          webcrypto::WebCryptoKeyAlgorithm::CreateEc(
              webcrypto::kWebCryptoAlgorithmIdEcdh,
              webcrypto::kWebCryptoNamedCurveP384),
          0));
  context.SetGlobal("key", key->ToV8(context.GetIsolate()));

  const WebCryptoAlgorithm ecdh =
      Normalize(context, kWebCryptoOperationDeriveBits,
                "{name: 'ECDH', public: key}")
          .algorithm;
  ASSERT_TRUE(ecdh.EcdhKeyDeriveParams());
  const webcrypto::WebCryptoKey& peer = ecdh.EcdhKeyDeriveParams()->PublicKey();
  EXPECT_EQ(webcrypto::kWebCryptoKeyTypePublic, peer.GetType());
  EXPECT_EQ(webcrypto::kWebCryptoNamedCurveP384,
            peer.Algorithm().EcParams()->NamedCurve());
}

// Blink reads a string `hash` twice, and swallows what a getter throws where it
// expects anything but a string (http://crbug.com/438060).
TEST(NormalizeAlgorithmTest, CallsGettersAsBlinkDoes) {
  const ScriptContext context;
  context.SetGlobal("log", context.Evaluate("[]"));
  context.SetGlobal("logging", context.Evaluate(R"(parameters => new Proxy(
      parameters, {
        has(target, key) { log.push('has ' + key); return key in target; },
        get(target, key) { log.push(key); return target[key]; },
      }))"));

  EXPECT_EQ("", Normalize(context, kWebCryptoOperationGenerateKey,
                          "logging({name: 'HMAC', hash: 'SHA-1', length: 8})")
                    .error);
  EXPECT_EQ("has name,name,has hash,hash,has hash,hash,has length,length",
            context.ToString(context.Evaluate("log.splice(0).join()")));
  EXPECT_EQ("", Normalize(context, kWebCryptoOperationGenerateKey,
                          "logging({name: 'HMAC', hash: {name: 'SHA-1'}})")
                    .error);
  EXPECT_EQ("has name,name,has hash,hash,has length",
            context.ToString(context.Evaluate("log.splice(0).join()")));

  EXPECT_EQ("Error: name",
            Normalize(context, kWebCryptoOperationDigest,
                      "{get name() { throw new Error('name'); }}")
                .error);
  EXPECT_EQ("Error: hash",
            Normalize(context, kWebCryptoOperationImportKey,
                      "{name: 'HMAC', get hash() { throw new Error('hash'); }}")
                .error);
  EXPECT_EQ("TypeError: AesCbcParams: iv: Missing required property",
            Normalize(context, kWebCryptoOperationEncrypt,
                      "{name: 'AES-CBC', get iv() { throw new Error('iv'); }}")
                .error);
  EXPECT_EQ(
      "TypeError: AesKeyGenParams: length: Is not a number",
      Normalize(context, kWebCryptoOperationGenerateKey,
                "{name: 'AES-CBC', length: {valueOf() { throw new Error(); }}}")
          .error);
}

}  // namespace mitto
