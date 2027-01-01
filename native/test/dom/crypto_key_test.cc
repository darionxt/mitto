// What a CryptoKey shows of its key.

#include "mitto/dom/crypto_key.h"

#include <stdint.h>

#include <array>

#include "mitto/bindings/script_wrappable.h"
#include "mitto/test/dom/script_context.h"
#include "mitto/test/unit_test.h"
#include "mitto/webcrypto/web_crypto_algorithm.h"
#include "mitto/webcrypto/web_crypto_key.h"
#include "mitto/webcrypto/web_crypto_key_algorithm.h"

namespace mitto {

namespace {

CryptoKey* MakeKey(const webcrypto::WebCryptoKeyAlgorithm& algorithm,
                   webcrypto::WebCryptoKeyUsageMask usages) {
  return bindings::MakeGarbageCollected<CryptoKey>(
      webcrypto::WebCryptoKey::Create(
          nullptr, webcrypto::kWebCryptoKeyTypePrivate,
          /*extractable=*/false, algorithm, usages));
}

}  // namespace

TEST(CryptoKeyTest, ShowsTheAlgorithm) {
  const ScriptContext context;
  constexpr std::array<uint8_t, 3> kExponent = {1, 0, 1};

  EXPECT_EQ(
      R"({"name":"AES-GCM","length":128})",
      context.ToJson(MakeKey(webcrypto::WebCryptoKeyAlgorithm::CreateAes(
                                 webcrypto::kWebCryptoAlgorithmIdAesGcm, 128),
                             0)
                         ->Algorithm()));
  EXPECT_EQ(
      R"({"name":"HMAC","hash":{"name":"SHA-1"},"length":512})",
      context.ToJson(MakeKey(webcrypto::WebCryptoKeyAlgorithm::CreateHmac(
                                 webcrypto::kWebCryptoAlgorithmIdSha1, 512),
                             0)
                         ->Algorithm()));
  EXPECT_EQ(
      R"({"name":"RSA-PSS","hash":{"name":"SHA-256"},"modulusLength":2048,)"
      R"("publicExponent":{"0":1,"1":0,"2":1}})",
      context.ToJson(
          MakeKey(webcrypto::WebCryptoKeyAlgorithm::CreateRsaHashed(
                      webcrypto::kWebCryptoAlgorithmIdRsaPss, 2048, kExponent,
                      webcrypto::kWebCryptoAlgorithmIdSha256),
                  0)
              ->Algorithm()));
  EXPECT_EQ(R"({"name":"ECDSA","namedCurve":"P-256"})",
            context.ToJson(MakeKey(webcrypto::WebCryptoKeyAlgorithm::CreateEc(
                                       webcrypto::kWebCryptoAlgorithmIdEcdsa,
                                       webcrypto::kWebCryptoNamedCurveP256),
                                   0)
                               ->Algorithm()));
}

TEST(CryptoKeyTest, ShowsTheTypeAndTheUsagesInTheirOrder) {
  const ScriptContext context;
  CryptoKey* const key =
      MakeKey(webcrypto::WebCryptoKeyAlgorithm::CreateWithoutParams(
                  webcrypto::kWebCryptoAlgorithmIdHkdf),
              webcrypto::kWebCryptoKeyUsageUnwrapKey |
                  webcrypto::kWebCryptoKeyUsageDeriveBits |
                  webcrypto::kWebCryptoKeyUsageDeriveKey);

  EXPECT_EQ(u"private", key->Type());
  EXPECT_FALSE(key->Extractable());
  EXPECT_EQ(R"(["deriveKey","deriveBits","unwrapKey"])",
            context.ToJson(key->Usages()));
}

TEST(CryptoKeyTest, GivesTheSameObjectsEachTime) {
  const ScriptContext context;
  CryptoKey* const key =
      MakeKey(webcrypto::WebCryptoKeyAlgorithm::CreateAes(
                  webcrypto::kWebCryptoAlgorithmIdAesKw, 256),
              webcrypto::kWebCryptoKeyUsageWrapKey);
  context.SetGlobal("key", key->ToV8(context.GetIsolate()));

  EXPECT_EQ("true,true,wrapKey,length", context.ToString(context.Evaluate(R"([
                key.algorithm === key.algorithm,
                key.usages === key.usages,
                key.usages,
                Object.keys(key.algorithm)[1],
              ].join())")));
}

}  // namespace mitto
