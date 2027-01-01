// Ed25519 with the vectors of RFC 8032 and X25519 with those of RFC 7748.

#include <stdint.h>

#include <memory>
#include <optional>
#include <string>
#include <string_view>

#include "base/strings/strcat.h"
#include "mitto/test/unit_test.h"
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

// What comes before the bytes of a key in SPKI and in PKCS8.
constexpr std::string_view kEd25519Spki = "302a300506032b6570032100";
constexpr std::string_view kEd25519Pkcs8 = "302e020100300506032b657004220420";
constexpr std::string_view kX25519Spki = "302a300506032b656e032100";
constexpr std::string_view kX25519Pkcs8 = "302e020100300506032b656e04220420";

struct Ed25519KnownAnswer {
  std::string_view private_key;
  std::string_view public_key;
  std::string_view message;
  std::string_view signature;
};

constexpr Ed25519KnownAnswer kEd25519KnownAnswers[] = {
    {"9d61b19deffd5a60ba844af492ec2cc44449c5697b326919703bac031cae7f60",
     "d75a980182b10ab7d54bfed3c964073a0ee172f3daa62325af021a68f707511a", "",
     "e5564300c360ac729086e2cc806e828a84877f1eb8e5d974d873e065224901555f"
     "b8821590a33bacc61e39701cf9b46bd25bf5f0595bbe24655141438e7a100b"},
    {"4ccd089b28ff96da9db6c346ec114e0f5b8a319f35aba624da8cf6ed4fb8a6fb",
     "3d4017c3e843895a92b70aa74d1b7ebc9c982ccf2ec4968cc0cd55f12af4660c", "72",
     "92a009a9f0d4cab8720e820b5f642540a2b27b5416503f8fb3762223ebdb69da08"
     "5ac1e43e15996e458f3613d0f11d8c387b2eaeb4302aeeb00d291612bb0c00"},
    {"c5aa8df43f9f837bedb7442f31dcb7b166d38535076f094b85ce3a2e0b4458f7",
     "fc51cd8e6218a1a38da47ed00230f0580816ed13ba3303ac5deb911548908025", "af82",
     "6291d657deec24024827e69c3abe01a30ce548a284743a445e3680d7db5ac3ac18"
     "ff9b538d16f290ae67f760984dc6594a7c15e9716ed28dc027beceea1ec40a"},
};

// The first of them as an export writes it.
constexpr std::string_view kEd25519Jwk =
    R"({"alg":"Ed25519","crv":"Ed25519","ext":true,"key_ops":["verify"],")"
    R"(kty":"OKP","x":"11qYAYKxCrfVS_7TyWQHOg7hcvPapiMlrwIaaPcHURo"})";
constexpr std::string_view kEd25519PrivateJwk =
    R"({"alg":"Ed25519","crv":"Ed25519","d":"nWGxne_9WmC6hEr0kuwsxERJxWl7)"
    R"(MmkZcDusAxyuf2A","ext":true,"key_ops":["sign"],"kty":"OKP","x":"11)"
    R"(qYAYKxCrfVS_7TyWQHOg7hcvPapiMlrwIaaPcHURo"})";

// The two pairs, and what they share.
constexpr std::string_view kAlicePrivate =
    "77076d0a7318a57d3c16c17251b26645df4c2f87ebc0992ab177fba51db92c2a";
constexpr std::string_view kAlicePublic =
    "8520f0098930a754748b7ddcb43ef75a0dbf3a0d26381af4eba4a98eaa9b4e6a";
constexpr std::string_view kBobPrivate =
    "5dab087e624a8a4b79e17f8b83800ee66f3bb1292618b6fd1c2f8b27ff88e0eb";
constexpr std::string_view kBobPublic =
    "de9edb7d7b7dc1b4d35b61c2ece435373f8343c85b78674dadfc7e146f882b4f";
constexpr std::string_view kShared =
    "4a5d9d5ba4ce2de1728e3bf480350f25e07e21c947d19e3376f09b3c1e161742";

constexpr std::string_view kX25519Jwk =
    R"({"crv":"X25519","ext":true,"key_ops":[],"kty":"OKP","x":"hSDwCYkwp)"
    R"(1R0i33ctD73Wg2_Og0mOBr066SpjqqbTmo"})";
constexpr std::string_view kX25519PrivateJwk =
    R"({"crv":"X25519","d":"dwdtCnMYpX08FsFyUbJmRd9ML4frwJkqsXf7pR25LCo",)"
    R"("ext":true,"key_ops":["deriveKey","deriveBits"],"kty":"OKP","x":"h)"
    R"(SDwCYkwp1R0i33ctD73Wg2_Og0mOBr066SpjqqbTmo"})";

WebCryptoAlgorithm Ed25519() {
  return CreateAlgorithm(kWebCryptoAlgorithmIdEd25519);
}

WebCryptoAlgorithm X25519() {
  return CreateAlgorithm(kWebCryptoAlgorithmIdX25519);
}

WebCryptoAlgorithm X25519With(const WebCryptoKey& public_key) {
  return WebCryptoAlgorithm(
      kWebCryptoAlgorithmIdX25519,
      std::make_unique<WebCryptoEcdhKeyDeriveParams>(public_key));
}

WebCryptoKey PublicX25519(std::string_view hex) {
  return ImportKeyOf(kWebCryptoKeyFormatRaw, hex, X25519(), 0);
}

WebCryptoKey PrivateX25519(std::string_view hex) {
  return ImportKeyOf(kWebCryptoKeyFormatPkcs8,
                     base::StrCat({kX25519Pkcs8, hex}), X25519(), kDerive);
}

// `text` with `to` in the place of its one `from`.
std::string With(std::string_view text,
                 std::string_view from,
                 std::string_view to) {
  const size_t position = text.find(from);
  if (position == std::string_view::npos) {
    EXPECT_TRUE(false);
    return std::string();
  }
  return base::StrCat(
      {text.substr(0, position), to, text.substr(position + from.size())});
}

}  // namespace

TEST(WebCryptoEd25519Test, SignsAndVerifiesKnownAnswers) {
  for (const Ed25519KnownAnswer& known : kEd25519KnownAnswers) {
    SCOPED_TRACE(known.message);
    const WebCryptoKey private_key = ImportKeyOf(
        kWebCryptoKeyFormatPkcs8,
        base::StrCat({kEd25519Pkcs8, known.private_key}), Ed25519(), kSign);
    const WebCryptoKey public_key = ImportKeyOf(
        kWebCryptoKeyFormatRaw, known.public_key, Ed25519(), kVerify);
    EXPECT_EQ(known.signature, SignHex(Ed25519(), private_key, known.message));
    EXPECT_EQ("true",
              VerifyHex(Ed25519(), public_key, known.signature, known.message));
    EXPECT_EQ("false", VerifyHex(Ed25519(), public_key, known.signature,
                                 CorruptedHex(known.message)));
    const std::string signature(known.signature);
    for (const std::string& bad : {CorruptedHex(signature), signature.substr(2),
                                   signature + "00", std::string()}) {
      EXPECT_EQ("false", VerifyHex(Ed25519(), public_key, bad, known.message));
    }
  }
}

TEST(WebCryptoEd25519Test, ImportsAndExportsKeys) {
  const std::string spki =
      base::StrCat({kEd25519Spki, kEd25519KnownAnswers[0].public_key});
  for (const WebCryptoKey& key :
       {ImportKeyOf(kWebCryptoKeyFormatRaw, kEd25519KnownAnswers[0].public_key,
                    Ed25519(), kVerify),
        ImportKeyOf(kWebCryptoKeyFormatRawPublic,
                    kEd25519KnownAnswers[0].public_key, Ed25519(), kVerify),
        ImportKeyOf(kWebCryptoKeyFormatSpki, spki, Ed25519(), kVerify),
        ImportKeyOf(kWebCryptoKeyFormatJwk, kEd25519Jwk, Ed25519(), kVerify),
        ImportKeyOf(kWebCryptoKeyFormatJwk,
                    With(kEd25519Jwk, R"("alg":"Ed25519")", R"("alg":"EdDSA")"),
                    Ed25519(), kVerify)}) {
    EXPECT_EQ(kWebCryptoKeyTypePublic, key.GetType());
    EXPECT_EQ(kEd25519KnownAnswers[0].public_key,
              ExportKeyAs(kWebCryptoKeyFormatRaw, key));
    EXPECT_EQ(kEd25519KnownAnswers[0].public_key,
              ExportKeyAs(kWebCryptoKeyFormatRawPublic, key));
    EXPECT_EQ(spki, ExportKeyAs(kWebCryptoKeyFormatSpki, key));
    EXPECT_EQ(kEd25519Jwk, ExportKeyAs(kWebCryptoKeyFormatJwk, key));
    EXPECT_EQ(kWrongType, ExportKeyStatus(kWebCryptoKeyFormatPkcs8, key));
  }
  const std::string pkcs8 =
      base::StrCat({kEd25519Pkcs8, kEd25519KnownAnswers[0].private_key});
  for (const WebCryptoKey& key :
       {ImportKeyOf(kWebCryptoKeyFormatPkcs8, pkcs8, Ed25519(), kSign),
        ImportKeyOf(kWebCryptoKeyFormatJwk, kEd25519PrivateJwk, Ed25519(),
                    kSign)}) {
    EXPECT_EQ(kWebCryptoKeyTypePrivate, key.GetType());
    EXPECT_EQ(pkcs8, ExportKeyAs(kWebCryptoKeyFormatPkcs8, key));
    EXPECT_EQ(kEd25519PrivateJwk, ExportKeyAs(kWebCryptoKeyFormatJwk, key));
    EXPECT_EQ(kWrongType, ExportKeyStatus(kWebCryptoKeyFormatRaw, key));
    EXPECT_EQ(kWrongType, ExportKeyStatus(kWebCryptoKeyFormatSpki, key));
  }
}

TEST(WebCryptoEd25519Test, GeneratesKeyPairs) {
  WebCryptoKey public_key;
  WebCryptoKey private_key;
  ASSERT_EQ("Success",
            GenerateKeyPairStatus(Ed25519(), /*extractable=*/false,
                                  kSign | kVerify, &public_key, &private_key));
  EXPECT_EQ(kWebCryptoKeyTypePublic, public_key.GetType());
  EXPECT_TRUE(public_key.Extractable());
  EXPECT_EQ(kVerify, public_key.Usages());
  EXPECT_EQ(kWebCryptoKeyTypePrivate, private_key.GetType());
  EXPECT_FALSE(private_key.Extractable());
  EXPECT_EQ(kSign, private_key.Usages());
  EXPECT_EQ("true", VerifyHex(Ed25519(), public_key,
                              SignHex(Ed25519(), private_key, "0102"), "0102"));
  WebCryptoKey other;
  ASSERT_EQ("Success",
            GenerateKeyPairStatus(Ed25519(), false, kSign | kVerify, &other));
  EXPECT_NE(ExportKeyAs(kWebCryptoKeyFormatRaw, public_key),
            ExportKeyAs(kWebCryptoKeyFormatRaw, other));
  EXPECT_EQ(kEmptyUsages, GenerateKeyPairStatus(Ed25519(), true, 0));
  EXPECT_EQ(kEmptyUsages, GenerateKeyPairStatus(Ed25519(), true, kVerify));
  EXPECT_EQ(kBadUsages, GenerateKeyPairStatus(Ed25519(), true, kDerive));
}

TEST(WebCryptoEd25519Test, RefusesBadKeys) {
  const std::string raw(kEd25519KnownAnswers[0].public_key);
  const auto import_hex = [](WebCryptoKeyFormat format, std::string_view hex,
                             WebCryptoKeyUsageMask usages) {
    return ImportKeyStatus(format, HexStringToBytes(hex), Ed25519(), true,
                           usages);
  };
  for (const std::string& bad : {std::string(), raw.substr(2), raw + "00"}) {
    EXPECT_EQ("DataError: Ed25519 key data must be 256 bits",
              import_hex(kWebCryptoKeyFormatRaw, bad, kVerify));
  }
  const std::string spki = base::StrCat({kEd25519Spki, raw});
  for (const std::string& bad :
       {std::string(), spki.substr(0, spki.size() - 2), spki + "00",
        base::StrCat({kX25519Spki, kAlicePublic})}) {
    EXPECT_EQ("DataError", import_hex(kWebCryptoKeyFormatSpki, bad, kVerify));
  }
  const std::string pkcs8 =
      base::StrCat({kEd25519Pkcs8, kEd25519KnownAnswers[0].private_key});
  for (const std::string& bad :
       {std::string(), pkcs8.substr(0, pkcs8.size() - 2), pkcs8 + "00",
        base::StrCat({kX25519Pkcs8, kAlicePrivate})}) {
    EXPECT_EQ("DataError", import_hex(kWebCryptoKeyFormatPkcs8, bad, kSign));
  }
  EXPECT_EQ(kBadUsages, import_hex(kWebCryptoKeyFormatRaw, raw, kSign));
  EXPECT_EQ(kBadUsages, import_hex(kWebCryptoKeyFormatSpki, spki, kSign));
  EXPECT_EQ(kBadUsages, import_hex(kWebCryptoKeyFormatPkcs8, pkcs8, kVerify));
  EXPECT_EQ(kEmptyUsages, import_hex(kWebCryptoKeyFormatPkcs8, pkcs8, 0));
  EXPECT_EQ("NotSupportedError: Unsupported import key format for algorithm",
            import_hex(kWebCryptoKeyFormatRawSeed, raw, kVerify));
}

TEST(WebCryptoEd25519Test, RefusesBadJwks) {
  const auto import_public = [](std::string_view from, std::string_view to) {
    return ImportJwkStatus(With(kEd25519Jwk, from, to), Ed25519(), true,
                           kVerify);
  };
  const auto import_private = [](std::string_view from, std::string_view to) {
    return ImportJwkStatus(With(kEd25519PrivateJwk, from, to), Ed25519(), true,
                           kSign);
  };
  EXPECT_EQ("DataError: The JWK \"kty\" member was not \"OKP\"",
            import_public("OKP", "EC"));
  EXPECT_EQ("DataError: The required JWK member \"crv\" was missing",
            import_public("crv", "other"));
  EXPECT_EQ(
      "DataError: The JWK's \"crv\" member specifies a different curve than "
      "requested",
      import_public(R"("crv":"Ed25519")", R"("crv":"X25519")"));
  EXPECT_EQ(
      "DataError: The JWK \"alg\" member was inconsistent with that specified "
      "by the Web Crypto call",
      import_public(R"("alg":"Ed25519")", R"("alg":"ES256")"));
  EXPECT_EQ("DataError: The required JWK member \"x\" was missing",
            import_public(R"("x")", R"("z")"));
  // Its last byte away, and one more.
  EXPECT_EQ(
      "DataError: The JWK's \"x\" member defines an octet string of length 31 "
      "bytes but should be 32",
      import_public("HURo", "HUQ"));
  EXPECT_EQ(
      "DataError: The JWK's \"d\" member defines an octet string of length 33 "
      "bytes but should be 32",
      import_private("yuf2A", "yuf2AA"));
  // The key of another pair.
  EXPECT_EQ("DataError", import_private("nWGxne", "nWGxnf"));
  EXPECT_EQ(kBadUsages,
            ImportJwkStatus(With(kEd25519PrivateJwk, "sign", "verify"),
                            Ed25519(), true, kVerify));
}

TEST(WebCryptoX25519Test, DerivesKnownBits) {
  const WebCryptoKey alice_public = PublicX25519(kAlicePublic);
  const WebCryptoKey alice_private = PrivateX25519(kAlicePrivate);
  const WebCryptoKey bob_public = PublicX25519(kBobPublic);
  const WebCryptoKey bob_private = PrivateX25519(kBobPrivate);
  EXPECT_EQ(kShared,
            DeriveBitsHex(X25519With(bob_public), alice_private, std::nullopt));
  EXPECT_EQ(kShared, DeriveBitsHex(X25519With(alice_public), bob_private, 256));
  EXPECT_EQ(kShared.substr(0, 32),
            DeriveBitsHex(X25519With(bob_public), alice_private, 128));
  // 0x42 without its last 3 bits.
  EXPECT_EQ(base::StrCat({kShared.substr(0, 62), "40"}),
            DeriveBitsHex(X25519With(bob_public), alice_private, 253));
  EXPECT_EQ("", DeriveBitsHex(X25519With(bob_public), alice_private, 0));
  EXPECT_EQ("OperationError: The length provided for X25519 is too large.",
            DeriveBitsHex(X25519With(bob_public), alice_private, 257));
}

TEST(WebCryptoX25519Test, ChecksThePublicKey) {
  const WebCryptoKey private_key = PrivateX25519(kAlicePrivate);
  EXPECT_EQ(
      "InvalidAccessError: The public parameter for X25519 key derivation is "
      "not a public key",
      DeriveBitsHex(X25519With(private_key), private_key, 256));
  EXPECT_EQ(
      "InvalidAccessError: The public parameter for X25519 key derivation must "
      "be for X25519",
      DeriveBitsHex(X25519With(ImportKeyOf(kWebCryptoKeyFormatRaw,
                                           kEd25519KnownAnswers[0].public_key,
                                           Ed25519(), kVerify)),
                    private_key, 256));
  // Points of a small order, 0 and 1, which come in and give nothing.
  for (const std::string_view first : {"00", "01"}) {
    EXPECT_EQ("OperationError",
              DeriveBitsHex(X25519With(PublicX25519(
                                base::StrCat({first, std::string(62, '0')}))),
                            private_key, 256));
  }
}

TEST(WebCryptoX25519Test, ImportsAndExportsKeys) {
  const std::string spki = base::StrCat({kX25519Spki, kAlicePublic});
  for (const WebCryptoKey& key :
       {PublicX25519(kAlicePublic),
        ImportKeyOf(kWebCryptoKeyFormatSpki, spki, X25519(), 0),
        ImportKeyOf(kWebCryptoKeyFormatJwk, kX25519Jwk, X25519(), 0)}) {
    EXPECT_EQ(kWebCryptoKeyTypePublic, key.GetType());
    EXPECT_EQ(kAlicePublic, ExportKeyAs(kWebCryptoKeyFormatRaw, key));
    EXPECT_EQ(spki, ExportKeyAs(kWebCryptoKeyFormatSpki, key));
    EXPECT_EQ(kX25519Jwk, ExportKeyAs(kWebCryptoKeyFormatJwk, key));
    EXPECT_EQ(kWrongType, ExportKeyStatus(kWebCryptoKeyFormatPkcs8, key));
  }
  const std::string pkcs8 = base::StrCat({kX25519Pkcs8, kAlicePrivate});
  for (const WebCryptoKey& key :
       {PrivateX25519(kAlicePrivate),
        ImportKeyOf(kWebCryptoKeyFormatJwk, kX25519PrivateJwk, X25519(),
                    kDerive)}) {
    EXPECT_EQ(kWebCryptoKeyTypePrivate, key.GetType());
    EXPECT_EQ(pkcs8, ExportKeyAs(kWebCryptoKeyFormatPkcs8, key));
    EXPECT_EQ(kX25519PrivateJwk, ExportKeyAs(kWebCryptoKeyFormatJwk, key));
    EXPECT_EQ(kWrongType, ExportKeyStatus(kWebCryptoKeyFormatRaw, key));
  }
}

TEST(WebCryptoX25519Test, GeneratesPairsThatAgree) {
  WebCryptoKey our_public;
  WebCryptoKey our_private;
  WebCryptoKey their_public;
  WebCryptoKey their_private;
  ASSERT_EQ("Success", GenerateKeyPairStatus(X25519(), false, kDerive,
                                             &our_public, &our_private));
  ASSERT_EQ("Success", GenerateKeyPairStatus(X25519(), true, kDerive,
                                             &their_public, &their_private));
  EXPECT_EQ(0, our_public.Usages());
  EXPECT_TRUE(our_public.Extractable());
  EXPECT_EQ(kDerive, our_private.Usages());
  EXPECT_FALSE(our_private.Extractable());
  EXPECT_TRUE(their_private.Extractable());
  const std::string bits =
      DeriveBitsHex(X25519With(their_public), our_private, std::nullopt);
  EXPECT_EQ(64u, bits.size());
  EXPECT_EQ(bits,
            DeriveBitsHex(X25519With(our_public), their_private, std::nullopt));
  EXPECT_EQ(kEmptyUsages, GenerateKeyPairStatus(X25519(), true, 0));
  EXPECT_EQ(kBadUsages, GenerateKeyPairStatus(X25519(), true, kSign));
}

TEST(WebCryptoX25519Test, DerivesAKey) {
  WebCryptoKey key;
  ASSERT_EQ(
      "Success",
      DeriveKeyStatus(X25519With(PublicX25519(kBobPublic)),
                      PrivateX25519(kAlicePrivate),
                      CreateAlgorithm(kWebCryptoAlgorithmIdAesGcm),
                      WebCryptoAlgorithm(
                          kWebCryptoAlgorithmIdAesGcm,
                          std::make_unique<WebCryptoAesDerivedKeyParams>(128)),
                      kWebCryptoKeyUsageEncrypt, &key));
  EXPECT_EQ(kShared.substr(0, 32), ExportRawKey(key));
}

TEST(WebCryptoX25519Test, RefusesBadKeys) {
  const std::string raw(kAlicePublic);
  const auto import_hex = [](WebCryptoKeyFormat format, std::string_view hex,
                             WebCryptoKeyUsageMask usages) {
    return ImportKeyStatus(format, HexStringToBytes(hex), X25519(), true,
                           usages);
  };
  for (const std::string& bad : {std::string(), raw.substr(2), raw + "00"}) {
    EXPECT_EQ("DataError: X25519 key data must be 256 bits",
              import_hex(kWebCryptoKeyFormatRaw, bad, 0));
  }
  const std::string spki = base::StrCat({kX25519Spki, raw});
  for (const std::string& bad :
       {std::string(), spki + "00",
        base::StrCat({kEd25519Spki, kEd25519KnownAnswers[0].public_key})}) {
    EXPECT_EQ("DataError", import_hex(kWebCryptoKeyFormatSpki, bad, 0));
  }
  const std::string pkcs8 = base::StrCat({kX25519Pkcs8, kAlicePrivate});
  for (const std::string& bad :
       {std::string(), pkcs8 + "00",
        base::StrCat({kEd25519Pkcs8, kEd25519KnownAnswers[0].private_key})}) {
    EXPECT_EQ("DataError", import_hex(kWebCryptoKeyFormatPkcs8, bad, kDerive));
  }
  EXPECT_EQ(kBadUsages, import_hex(kWebCryptoKeyFormatRaw, raw, kDerive));
  EXPECT_EQ(kBadUsages, import_hex(kWebCryptoKeyFormatPkcs8, pkcs8, kSign));
  EXPECT_EQ(kEmptyUsages, import_hex(kWebCryptoKeyFormatPkcs8, pkcs8, 0));

  const auto import_jwk = [](std::string_view from, std::string_view to) {
    return ImportJwkStatus(With(kX25519PrivateJwk, from, to), X25519(), true,
                           kDerive);
  };
  EXPECT_EQ("DataError: The JWK \"kty\" member was not \"OKP\"",
            import_jwk("OKP", "EC"));
  EXPECT_EQ(
      "DataError: The JWK's \"crv\" member specifies a different curve than "
      "requested",
      import_jwk(R"("crv":"X25519")", R"("crv":"Ed25519")"));
  EXPECT_EQ(
      "DataError: The JWK's \"d\" member defines an octet string of length 33 "
      "bytes but should be 32",
      import_jwk("R25LCo", "R25LCoA"));
  EXPECT_EQ("DataError", import_jwk("dwdtCn", "dwdtCo"));
}

}  // namespace mitto::webcrypto
