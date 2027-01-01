// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The cases of components/webcrypto's ecdsa_unittest.cc and ecdh_unittest.cc,
// and the signatures of RFC 6979.
//
// Upstream: components/webcrypto/algorithms/ecdsa_unittest.cc
// Upstream: components/webcrypto/algorithms/ecdh_unittest.cc

#include <stddef.h>
#include <stdint.h>

#include <memory>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "base/json/json_reader.h"
#include "base/json/json_writer.h"
#include "base/strings/string_number_conversions.h"
#include "base/values.h"
#include "mitto/test/unit_test.h"
#include "mitto/test/webcrypto/key_pair_test_data.h"
#include "mitto/test/webcrypto/test_helpers.h"
#include "mitto/webcrypto/web_crypto_algorithm.h"
#include "mitto/webcrypto/web_crypto_algorithm_params.h"
#include "mitto/webcrypto/web_crypto_key.h"
#include "mitto/webcrypto/web_crypto_key_algorithm.h"
#include "mitto/webcrypto/web_crypto_key_algorithm_params.h"

namespace mitto::webcrypto {

namespace {

constexpr WebCryptoKeyUsageMask kSign = kWebCryptoKeyUsageSign;
constexpr WebCryptoKeyUsageMask kVerify = kWebCryptoKeyUsageVerify;
constexpr WebCryptoKeyUsageMask kDerive =
    kWebCryptoKeyUsageDeriveKey | kWebCryptoKeyUsageDeriveBits;

constexpr std::string_view kBadUsages =
    "SyntaxError: Cannot create a key using the specified key usages.";
constexpr std::string_view kEmptyUsages =
    "SyntaxError: Usages cannot be empty when creating a key.";
constexpr std::string_view kWrongType =
    "InvalidAccessError: The key is not of the expected type";

constexpr WebCryptoNamedCurve kCurves[] = {kWebCryptoNamedCurveP256,
                                           kWebCryptoNamedCurveP384,
                                           kWebCryptoNamedCurveP521};
constexpr WebCryptoAlgorithmId kHashes[] = {
    kWebCryptoAlgorithmIdSha1, kWebCryptoAlgorithmIdSha256,
    kWebCryptoAlgorithmIdSha384, kWebCryptoAlgorithmIdSha512};

WebCryptoAlgorithm ImportEcdsa(WebCryptoNamedCurve curve) {
  return CreateEcImportAlgorithm(kWebCryptoAlgorithmIdEcdsa, curve);
}

WebCryptoAlgorithm ImportEcdh(WebCryptoNamedCurve curve) {
  return CreateEcImportAlgorithm(kWebCryptoAlgorithmIdEcdh, curve);
}

WebCryptoAlgorithm Ecdsa(WebCryptoAlgorithmId hash) {
  return WebCryptoAlgorithm(
      kWebCryptoAlgorithmIdEcdsa,
      std::make_unique<WebCryptoEcdsaParams>(CreateAlgorithm(hash)));
}

WebCryptoAlgorithm Ecdh(const WebCryptoKey& public_key) {
  return WebCryptoAlgorithm(
      kWebCryptoAlgorithmIdEcdh,
      std::make_unique<WebCryptoEcdhKeyDeriveParams>(public_key));
}

WebCryptoAlgorithm AesKeyOf(uint16_t length_bits) {
  return WebCryptoAlgorithm(
      kWebCryptoAlgorithmIdAesGcm,
      std::make_unique<WebCryptoAesDerivedKeyParams>(length_bits));
}

// The curve that `jwk` names.
WebCryptoNamedCurve CurveOf(std::string_view jwk) {
  if (jwk.find(R"("crv":"P-256")") != std::string_view::npos) {
    return kWebCryptoNamedCurveP256;
  }
  EXPECT_NE(std::string_view::npos, jwk.find(R"("crv":"P-521")"));
  return kWebCryptoNamedCurveP521;
}

// The public half of a private `jwk`, which Web Crypto itself has no way to
// ask a key for.
std::string PublicHalf(std::string_view jwk) {
  std::optional<base::DictValue> members =
      base::JSONReader::ReadDict(jwk, base::JSON_PARSE_RFC);
  if (!members) {
    return "no JSON";
  }
  EXPECT_TRUE(members->Remove("d"));
  members->Remove("key_ops");
  return base::WriteJson(*members).value_or("");
}

struct KeyPair {
  WebCryptoKey public_key;
  WebCryptoKey private_key;
};

KeyPair KeysOf(const EcdhCase& test_case) {
  return {ImportKeyOf(kWebCryptoKeyFormatJwk, test_case.public_key,
                      ImportEcdh(CurveOf(test_case.public_key)), 0),
          ImportKeyOf(kWebCryptoKeyFormatJwk, test_case.private_key,
                      ImportEcdh(CurveOf(test_case.private_key)), kDerive)};
}

// The signatures of "sample" in RFC 6979, A.2.5 and A.2.6.
struct EcdsaKnownAnswer {
  WebCryptoNamedCurve curve;
  WebCryptoAlgorithmId hash;
  std::string_view point;
  std::string_view compressed_point;
  std::string_view spki;
  std::string_view jwk;
  std::string_view signature;
};

constexpr std::string_view kSample = "73616d706c65";

constexpr EcdsaKnownAnswer kEcdsaKnownAnswers[] = {
    {kWebCryptoNamedCurveP256, kWebCryptoAlgorithmIdSha256,
     "0460fed4ba255a9d31c961eb74c6356d68c049b8923b61fa6ce669622e60f29fb6"
     "7903fe1008b8bc99a41ae9e95628bc64f2f1b20c2d7e9f5177a3c294d4462299",
     "0360fed4ba255a9d31c961eb74c6356d68c049b8923b61fa6ce669622e60f29fb6",
     "3059301306072a8648ce3d020106082a8648ce3d0301070342000460fed4ba255a"
     "9d31c961eb74c6356d68c049b8923b61fa6ce669622e60f29fb67903fe1008b8bc"
     "99a41ae9e95628bc64f2f1b20c2d7e9f5177a3c294d4462299",
     R"({"crv":"P-256","ext":true,"key_ops":["verify"],"kty":"EC","x":"YP7)"
     R"(UuiVanTHJYet0xjVtaMBJuJI7Yfps5mliLmDyn7Y","y":"eQP-EAi4vJmkGunpVii)"
     R"(8ZPLxsgwtfp9Rd6PClNRGIpk"})",
     "efd48b2aacb6a8fd1140dd9cd45e81d69d2c877b56aaf991c34d0ea84eaf3716f7"
     "cb1c942d657c41d436c7a1b6e29f65f3e900dbb9aff4064dc4ab2f843acda8"},
    {kWebCryptoNamedCurveP384, kWebCryptoAlgorithmIdSha384,
     "04ec3a4e415b4e19a4568618029f427fa5da9a8bc4ae92e02e06aae5286b300c64"
     "def8f0ea9055866064a254515480bc138015d9b72d7d57244ea8ef9ac0c6218967"
     "08a59367f9dfb9f54ca84b3f1c9db1288b231c3ae0d4fe7344fd2533264720",
     "02ec3a4e415b4e19a4568618029f427fa5da9a8bc4ae92e02e06aae5286b300c64"
     "def8f0ea9055866064a254515480bc13",
     "3076301006072a8648ce3d020106052b8104002203620004ec3a4e415b4e19a456"
     "8618029f427fa5da9a8bc4ae92e02e06aae5286b300c64def8f0ea9055866064a2"
     "54515480bc138015d9b72d7d57244ea8ef9ac0c621896708a59367f9dfb9f54ca8"
     "4b3f1c9db1288b231c3ae0d4fe7344fd2533264720",
     R"({"crv":"P-384","ext":true,"key_ops":["verify"],"kty":"EC","x":"7Dp)"
     R"(OQVtOGaRWhhgCn0J_pdqai8SukuAuBqrlKGswDGTe-PDqkFWGYGSiVFFUgLwT","y")"
     R"(:"gBXZty19VyROqO-awMYhiWcIpZNn-d-59UyoSz8cnbEoiyMcOuDU_nNE_SUzJkcg)"
     R"("})",
     "94edbb92a5ecb8aad4736e56c691916b3f88140666ce9fa73d64c4ea95ad133c81"
     "a648152e44acf96e36dd1e80fabe4699ef4aeb15f178cea1fe40db2603138f130e"
     "740a19624526203b6351d0a3a94fa329c145786e679e7b82c71a38628ac8"},
};

}  // namespace

TEST(WebCryptoEcdsaTest, GeneratesRandomKeyPairs) {
  std::set<std::string> jwks;
  size_t count = 0;
  for (const WebCryptoNamedCurve curve : kCurves) {
    for (int i = 0; i < 3; ++i) {
      WebCryptoKey public_key;
      WebCryptoKey private_key;
      ASSERT_EQ("Success",
                GenerateKeyPairStatus(
                    CreateEcKeyGenAlgorithm(kWebCryptoAlgorithmIdEcdsa, curve),
                    /*extractable=*/true, kSign | kVerify, &public_key,
                    &private_key));
      EXPECT_EQ(kWebCryptoKeyTypePublic, public_key.GetType());
      EXPECT_EQ(kWebCryptoKeyTypePrivate, private_key.GetType());
      EXPECT_EQ(kVerify, public_key.Usages());
      EXPECT_EQ(kSign, private_key.Usages());
      for (const WebCryptoKey& key : {public_key, private_key}) {
        EXPECT_EQ(kWebCryptoAlgorithmIdEcdsa, key.Algorithm().Id());
        EXPECT_EQ(curve, key.Algorithm().EcParams()->NamedCurve());
        jwks.insert(ExportKeyAs(kWebCryptoKeyFormatJwk, key));
        ++count;
      }
    }
  }
  EXPECT_EQ(count, jwks.size());
}

TEST(WebCryptoEcdsaTest, GeneratesAPrivateKeyThatStays) {
  WebCryptoKey public_key;
  WebCryptoKey private_key;
  ASSERT_EQ("Success",
            GenerateKeyPairStatus(
                CreateEcKeyGenAlgorithm(kWebCryptoAlgorithmIdEcdsa,
                                        kWebCryptoNamedCurveP256),
                /*extractable=*/false, kSign, &public_key, &private_key));
  EXPECT_TRUE(public_key.Extractable());
  EXPECT_EQ(0, public_key.Usages());
  EXPECT_FALSE(private_key.Extractable());
  EXPECT_EQ("InvalidAccessError: They key is not extractable",
            ExportKeyStatus(kWebCryptoKeyFormatPkcs8, private_key));
}

TEST(WebCryptoEcdsaTest, ChecksUsages) {
  const WebCryptoAlgorithm generate = CreateEcKeyGenAlgorithm(
      kWebCryptoAlgorithmIdEcdsa, kWebCryptoNamedCurveP256);
  EXPECT_EQ(kEmptyUsages, GenerateKeyPairStatus(generate, true, 0));
  EXPECT_EQ(kEmptyUsages, GenerateKeyPairStatus(generate, true, kVerify));
  EXPECT_EQ(kBadUsages, GenerateKeyPairStatus(generate, true, kDerive));

  const WebCryptoAlgorithm importing = ImportEcdsa(kWebCryptoNamedCurveP256);
  const EcdsaKnownAnswer& known = kEcdsaKnownAnswers[0];
  for (const auto& [format, data] :
       {std::pair(kWebCryptoKeyFormatRaw, known.point),
        std::pair(kWebCryptoKeyFormatSpki, known.spki)}) {
    EXPECT_EQ("Success", ImportKeyStatus(format, HexStringToBytes(data),
                                         importing, true, 0));
    EXPECT_EQ(kBadUsages, ImportKeyStatus(format, HexStringToBytes(data),
                                          importing, true, kSign));
  }
  const std::vector<uint8_t> pkcs8 = HexStringToBytes(kEcPrivateKeys[0].pkcs8);
  const WebCryptoAlgorithm import_private =
      ImportEcdsa(kEcPrivateKeys[0].curve);
  EXPECT_EQ(kBadUsages, ImportKeyStatus(kWebCryptoKeyFormatPkcs8, pkcs8,
                                        import_private, true, kVerify));
  EXPECT_EQ(kEmptyUsages, ImportKeyStatus(kWebCryptoKeyFormatPkcs8, pkcs8,
                                          import_private, true, 0));
  EXPECT_EQ(kEmptyUsages,
            ImportJwkStatus(kEcPrivateKeys[0].jwk, import_private, true, 0));
}

// The same message twice, for each curve and hash.
TEST(WebCryptoEcdsaTest, SignsAtRandom) {
  for (const EcPrivateKey& test_case : kEcPrivateKeys) {
    const WebCryptoAlgorithm importing = ImportEcdsa(test_case.curve);
    const WebCryptoKey private_key =
        ImportKeyOf(kWebCryptoKeyFormatJwk, test_case.jwk, importing, kSign);
    const WebCryptoKey public_key = ImportKeyOf(
        kWebCryptoKeyFormatJwk, PublicHalf(test_case.jwk), importing, kVerify);
    for (const WebCryptoAlgorithmId hash : kHashes) {
      const WebCryptoAlgorithm algorithm = Ecdsa(hash);
      const std::string first = SignHex(algorithm, private_key, kSample);
      const std::string second = SignHex(algorithm, private_key, kSample);
      EXPECT_NE(first, second);
      EXPECT_EQ("true", VerifyHex(algorithm, public_key, first, kSample));
      EXPECT_EQ("true", VerifyHex(algorithm, public_key, second, kSample));
      // Two numbers of the curve's length, one after the other.
      const size_t bytes = test_case.curve == kWebCryptoNamedCurveP256   ? 32
                           : test_case.curve == kWebCryptoNamedCurveP384 ? 48
                                                                         : 66;
      EXPECT_EQ(2 * 2 * bytes, first.size());
    }
  }
}

TEST(WebCryptoEcdsaTest, VerifiesKnownAnswers) {
  for (const EcdsaKnownAnswer& known : kEcdsaKnownAnswers) {
    const WebCryptoKey key = ImportKeyOf(kWebCryptoKeyFormatRaw, known.point,
                                         ImportEcdsa(known.curve), kVerify);
    const WebCryptoAlgorithm algorithm = Ecdsa(known.hash);
    EXPECT_EQ("true", VerifyHex(algorithm, key, known.signature, kSample));
    EXPECT_EQ("false", VerifyHex(algorithm, key, known.signature,
                                 CorruptedHex(kSample)));
    EXPECT_EQ("false", VerifyHex(Ecdsa(kWebCryptoAlgorithmIdSha1), key,
                                 known.signature, kSample));
    // One of a wrong length is no error.
    const std::string signature(known.signature);
    for (const std::string& bad :
         {CorruptedHex(signature), signature.substr(2), signature + "00",
          std::string(), std::string(signature.size(), '0')}) {
      EXPECT_EQ("false", VerifyHex(algorithm, key, bad, kSample));
    }
  }
}

TEST(WebCryptoEcdsaTest, ImportsAndExportsPublicKeys) {
  for (const EcdsaKnownAnswer& known : kEcdsaKnownAnswers) {
    const WebCryptoAlgorithm importing = ImportEcdsa(known.curve);
    for (const WebCryptoKey& key :
         {ImportKeyOf(kWebCryptoKeyFormatRaw, known.point, importing, kVerify),
          ImportKeyOf(kWebCryptoKeyFormatRaw, known.compressed_point, importing,
                      kVerify),
          ImportKeyOf(kWebCryptoKeyFormatRawPublic, known.point, importing,
                      kVerify),
          ImportKeyOf(kWebCryptoKeyFormatSpki, known.spki, importing, kVerify),
          ImportKeyOf(kWebCryptoKeyFormatJwk, known.jwk, importing, kVerify)}) {
      EXPECT_EQ(kWebCryptoKeyTypePublic, key.GetType());
      EXPECT_EQ(known.curve, key.Algorithm().EcParams()->NamedCurve());
      EXPECT_EQ(known.point, ExportKeyAs(kWebCryptoKeyFormatRaw, key));
      EXPECT_EQ(known.point, ExportKeyAs(kWebCryptoKeyFormatRawPublic, key));
      EXPECT_EQ(known.spki, ExportKeyAs(kWebCryptoKeyFormatSpki, key));
      EXPECT_EQ(known.jwk, ExportKeyAs(kWebCryptoKeyFormatJwk, key));
      EXPECT_EQ(kWrongType, ExportKeyStatus(kWebCryptoKeyFormatPkcs8, key));
      EXPECT_EQ(
          "NotSupportedError: Unsupported export key format for algorithm",
          ExportKeyStatus(kWebCryptoKeyFormatRawSeed, key));
    }
  }
}

// Each comes in as a JWK and as PKCS8, and goes out as both.
TEST(WebCryptoEcdsaTest, ImportsAndExportsPrivateKeys) {
  for (const EcPrivateKey& test_case : kEcPrivateKeys) {
    SCOPED_TRACE(test_case.jwk);
    const WebCryptoAlgorithm importing = ImportEcdsa(test_case.curve);
    const WebCryptoKey from_jwk =
        ImportKeyOf(kWebCryptoKeyFormatJwk, test_case.jwk, importing, kSign);
    const std::string jwk = ExportKeyAs(kWebCryptoKeyFormatJwk, from_jwk);
    for (const WebCryptoKey& key :
         {from_jwk, ImportKeyOf(kWebCryptoKeyFormatJwk, jwk, importing, kSign),
          ImportKeyOf(kWebCryptoKeyFormatPkcs8, test_case.pkcs8, importing,
                      kSign)}) {
      EXPECT_EQ(kWebCryptoKeyTypePrivate, key.GetType());
      EXPECT_EQ(jwk, ExportKeyAs(kWebCryptoKeyFormatJwk, key));
      EXPECT_EQ(test_case.exported_pkcs8,
                ExportKeyAs(kWebCryptoKeyFormatPkcs8, key));
      EXPECT_EQ(kWrongType, ExportKeyStatus(kWebCryptoKeyFormatSpki, key));
      EXPECT_EQ(kWrongType, ExportKeyStatus(kWebCryptoKeyFormatRaw, key));
    }
  }
}

TEST(WebCryptoEcdsaTest, RefusesBadKeys) {
  for (const BadEcKey& bad : kBadEcKeys) {
    SCOPED_TRACE(bad.what);
    const WebCryptoAlgorithm importing = ImportEcdsa(bad.curve);
    if (bad.format == kWebCryptoKeyFormatJwk) {
      const bool is_private = bad.key.find(R"("d":)") != std::string_view::npos;
      EXPECT_EQ(bad.error, ImportJwkStatus(bad.key, importing, true,
                                           is_private ? kSign : kVerify));
      continue;
    }
    EXPECT_EQ(bad.error,
              ImportKeyStatus(
                  bad.format, HexStringToBytes(bad.key), importing, true,
                  bad.format == kWebCryptoKeyFormatPkcs8 ? kSign : kVerify));
  }
}

TEST(WebCryptoEcdsaTest, RefusesBadPoints) {
  const WebCryptoAlgorithm importing = ImportEcdsa(kWebCryptoNamedCurveP256);
  const std::string point(kEcdsaKnownAnswers[0].point);
  for (const std::string& bad :
       {std::string(), std::string("00"), std::string("04"),
        // Not on the curve, a byte too few and a byte too many.
        CorruptedHex(point), point.substr(0, point.size() - 2), point + "00",
        // A form that is neither compressed nor uncompressed.
        "07" + point.substr(2), std::string(kEcdsaKnownAnswers[1].point)}) {
    SCOPED_TRACE(bad);
    EXPECT_EQ("DataError",
              ImportKeyStatus(kWebCryptoKeyFormatRaw, HexStringToBytes(bad),
                              importing, true, kVerify));
  }
  EXPECT_EQ(
      "DataError: The imported EC key specifies a different curve than "
      "requested",
      ImportKeyStatus(kWebCryptoKeyFormatSpki,
                      HexStringToBytes(kEcdsaKnownAnswers[1].spki), importing,
                      true, kVerify));
  EXPECT_EQ("NotSupportedError: Unsupported import key format for algorithm",
            ImportKeyStatus(kWebCryptoKeyFormatRawSeed, HexStringToBytes(point),
                            importing, true, kVerify));
}

TEST(WebCryptoEcdhTest, DerivesKnownBits) {
  for (const EcdhCase& test_case : kEcdhCases) {
    SCOPED_TRACE(test_case.what);
    const KeyPair keys = KeysOf(test_case);
    EXPECT_EQ(test_case.outcome,
              DeriveBitsHex(Ecdh(keys.public_key), keys.private_key,
                            test_case.length_bits));
  }
}

// Without a length these are all that the curve gives, in whole bytes.
TEST(WebCryptoEcdhTest, DerivesAllBitsWithoutALength) {
  const KeyPair small = KeysOf(kEcdhCases[0]);
  EXPECT_EQ(
      kEcdhCases[0].outcome,
      DeriveBitsHex(Ecdh(small.public_key), small.private_key, std::nullopt));
  const KeyPair large = KeysOf(kP521Keys);
  const std::string bits =
      DeriveBitsHex(Ecdh(large.public_key), large.private_key, std::nullopt);
  EXPECT_EQ(2u * 66, bits.size());
  EXPECT_EQ(bits,
            DeriveBitsHex(Ecdh(large.public_key), large.private_key, 528));
}

TEST(WebCryptoEcdhTest, GeneratesPairsThatAgree) {
  constexpr std::pair<WebCryptoNamedCurve, size_t> kSizes[] = {
      {kWebCryptoNamedCurveP256, 32},
      {kWebCryptoNamedCurveP384, 48},
      {kWebCryptoNamedCurveP521, 66},
  };
  for (const auto& [curve, size] : kSizes) {
    const WebCryptoAlgorithm generate =
        CreateEcKeyGenAlgorithm(kWebCryptoAlgorithmIdEcdh, curve);
    KeyPair ours;
    KeyPair theirs;
    for (KeyPair* const keys : {&ours, &theirs}) {
      ASSERT_EQ("Success",
                GenerateKeyPairStatus(generate, /*extractable=*/false, kDerive,
                                      &keys->public_key, &keys->private_key));
      EXPECT_EQ(0, keys->public_key.Usages());
      EXPECT_EQ(kDerive, keys->private_key.Usages());
    }
    const std::string bits =
        DeriveBitsHex(Ecdh(theirs.public_key), ours.private_key, std::nullopt);
    EXPECT_EQ(2 * size, bits.size());
    EXPECT_EQ(bits, DeriveBitsHex(Ecdh(ours.public_key), theirs.private_key,
                                  std::nullopt));
  }
}

TEST(WebCryptoEcdhTest, ChecksThePublicKey) {
  const KeyPair keys = KeysOf(kEcdhCases[0]);
  EXPECT_EQ(
      "InvalidAccessError: The public parameter for ECDH key derivation is not "
      "a public EC key",
      DeriveBitsHex(Ecdh(keys.private_key), keys.private_key, 8));
  EXPECT_EQ(
      "InvalidAccessError: The public parameter for ECDH key derivation is not "
      "a public EC key",
      DeriveBitsHex(Ecdh(ImportKeyOf(kWebCryptoKeyFormatSpki, kPublicKeySpki,
                                     CreateRsaHashedImportAlgorithm(
                                         kWebCryptoAlgorithmIdRsaSsaPkcs1v1_5,
                                         kWebCryptoAlgorithmIdSha256),
                                     kVerify)),
                    keys.private_key, 8));
  EXPECT_EQ(
      "InvalidAccessError: The public parameter for ECDH key derivation must "
      "be for ECDH",
      DeriveBitsHex(
          Ecdh(ImportKeyOf(kWebCryptoKeyFormatRaw, kEcdsaKnownAnswers[0].point,
                           ImportEcdsa(kWebCryptoNamedCurveP256), kVerify)),
          keys.private_key, 8));
}

TEST(WebCryptoEcdhTest, ChecksUsages) {
  const WebCryptoAlgorithm importing = ImportEcdh(kWebCryptoNamedCurveP256);
  EXPECT_EQ(kBadUsages, ImportJwkStatus(kEcdhCases[0].public_key, importing,
                                        true, kWebCryptoKeyUsageDeriveBits));
  EXPECT_EQ(kEmptyUsages,
            ImportJwkStatus(kEcdhCases[0].private_key, importing, true, 0));
  const WebCryptoAlgorithm generate = CreateEcKeyGenAlgorithm(
      kWebCryptoAlgorithmIdEcdh, kWebCryptoNamedCurveP256);
  EXPECT_EQ(kEmptyUsages, GenerateKeyPairStatus(generate, true, 0));
  EXPECT_EQ(kBadUsages, GenerateKeyPairStatus(generate, true, kSign));
}

TEST(WebCryptoEcdhTest, DerivesKeys) {
  const KeyPair keys = KeysOf(kP521Keys);
  const WebCryptoAlgorithm algorithm = Ecdh(keys.public_key);
  const std::string bits =
      DeriveBitsHex(algorithm, keys.private_key, std::nullopt);
  const WebCryptoAlgorithm aes = CreateAlgorithm(kWebCryptoAlgorithmIdAesGcm);
  const auto derive_aes = [&](uint16_t length_bits, WebCryptoKey* key) {
    return DeriveKeyStatus(algorithm, keys.private_key, aes,
                           AesKeyOf(length_bits), kWebCryptoKeyUsageEncrypt,
                           key);
  };
  const auto derive_hmac = [&](WebCryptoAlgorithmId hash,
                               std::optional<unsigned> length_bits,
                               WebCryptoKey* key) {
    const WebCryptoAlgorithm hmac =
        CreateHmacImportAlgorithm(hash, length_bits);
    return DeriveKeyStatus(algorithm, keys.private_key, hmac, hmac, kSign, key);
  };

  WebCryptoKey key;
  ASSERT_EQ("Success", derive_aes(128, &key));
  EXPECT_EQ(128, key.Algorithm().AesParams()->LengthBits());
  EXPECT_EQ(bits.substr(0, 2 * 16), ExportRawKey(key));
  EXPECT_EQ("OperationError: AES key length must be 128 or 256 bits",
            derive_aes(129, nullptr));
  EXPECT_EQ("OperationError: 192-bit AES keys are not supported",
            derive_aes(192, nullptr));

  ASSERT_EQ("Success", derive_hmac(kWebCryptoAlgorithmIdSha1, 19, &key));
  EXPECT_EQ(19u, key.Algorithm().HmacParams()->LengthBits());
  // The last 5 bits are none of the key's.
  std::vector<uint8_t> first = HexStringToBytes(bits.substr(0, 2 * 3));
  first[2] &= 0xe0;
  EXPECT_EQ(base::HexEncodeLower(first), ExportRawKey(key));

  ASSERT_EQ("Success",
            derive_hmac(kWebCryptoAlgorithmIdSha256, std::nullopt, &key));
  EXPECT_EQ(512u, key.Algorithm().HmacParams()->LengthBits());
  EXPECT_EQ(bits.substr(0, 2 * 64), ExportRawKey(key));

  EXPECT_EQ("TypeError: HMAC key length must not be zero",
            derive_hmac(kWebCryptoAlgorithmIdSha1, 0, nullptr));
  // SHA-512 wants 1,024 bits.
  EXPECT_EQ(
      "OperationError: Length specified for ECDH key derivation is too large. "
      "Maximum allowed is 528 bits",
      derive_hmac(kWebCryptoAlgorithmIdSha512, std::nullopt, nullptr));
}

}  // namespace mitto::webcrypto
