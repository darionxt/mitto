// ML-DSA, ML-KEM and MLKEM768-X25519, with keys made for each test. The known
// answers are those that the Page tests have from Chrome.

#include <stddef.h>
#include <stdint.h>

#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "base/containers/span.h"
#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "mitto/test/unit_test.h"
#include "mitto/test/webcrypto/test_helpers.h"
#include "mitto/webcrypto/algorithm_dispatch.h"
#include "mitto/webcrypto/encapsulate_result.h"
#include "mitto/webcrypto/status.h"
#include "mitto/webcrypto/web_crypto_algorithm.h"
#include "mitto/webcrypto/web_crypto_algorithm_params.h"
#include "mitto/webcrypto/web_crypto_key.h"
#include "mitto/webcrypto/web_crypto_key_algorithm.h"

namespace mitto::webcrypto {

namespace {

constexpr WebCryptoKeyUsageMask kSign = kWebCryptoKeyUsageSign;
constexpr WebCryptoKeyUsageMask kVerify = kWebCryptoKeyUsageVerify;
constexpr WebCryptoKeyUsageMask kEncapsulate =
    kWebCryptoKeyUsageEncapsulateKey | kWebCryptoKeyUsageEncapsulateBits;
constexpr WebCryptoKeyUsageMask kDecapsulate =
    kWebCryptoKeyUsageDecapsulateKey | kWebCryptoKeyUsageDecapsulateBits;
constexpr WebCryptoKeyUsageMask kEncrypt = kWebCryptoKeyUsageEncrypt;
constexpr WebCryptoKeyUsageMask kDecrypt = kWebCryptoKeyUsageDecrypt;

constexpr std::string_view kBadUsages =
    "SyntaxError: Cannot create a key using the specified key usages.";
constexpr std::string_view kEmptyUsages =
    "SyntaxError: Usages cannot be empty when creating a key.";
constexpr std::string_view kWrongType =
    "InvalidAccessError: The key is not of the expected type";

// What the object identifiers of both families start with, in an
// AlgorithmIdentifier without parameters.
constexpr std::string_view kAlgorithmIdentifier = "300b0609608648016503040";

struct Algorithm {
  WebCryptoAlgorithmId id;
  std::string_view name;
  size_t public_bytes;
  size_t seed_bytes;
  // Of a signature, or of what an encapsulation gives beside the secret.
  size_t result_bytes;
  // The last digits of its object identifier, or none, for one without SPKI
  // and PKCS8.
  std::string_view identifier;

  bool Signs() const { return WebCryptoAlgorithm::IsMlDsa(id); }
  WebCryptoKeyUsageMask PublicUsages() const {
    return Signs() ? kVerify : kEncapsulate;
  }
  WebCryptoKeyUsageMask PrivateUsages() const {
    return Signs() ? kSign : kDecapsulate;
  }
};

constexpr Algorithm kAlgorithms[] = {
    {kWebCryptoAlgorithmIdMlDsa44, "ML-DSA-44", 1312, 32, 2420, "311"},
    {kWebCryptoAlgorithmIdMlDsa65, "ML-DSA-65", 1952, 32, 3309, "312"},
    {kWebCryptoAlgorithmIdMlDsa87, "ML-DSA-87", 2592, 32, 4627, "313"},
    {kWebCryptoAlgorithmIdMlKem768, "ML-KEM-768", 1184, 64, 1088, "402"},
    {kWebCryptoAlgorithmIdMlKem1024, "ML-KEM-1024", 1568, 64, 1568, "403"},
    {kWebCryptoAlgorithmIdMlKem768X25519, "MLKEM768-X25519", 1216, 32, 1120,
     ""},
};

struct KeyPair {
  WebCryptoKey public_key;
  WebCryptoKey private_key;
};

KeyPair Generate(const Algorithm& algorithm) {
  KeyPair pair;
  EXPECT_EQ("Success", GenerateKeyPairStatus(
                           CreateAlgorithm(algorithm.id), /*extractable=*/true,
                           algorithm.PublicUsages() | algorithm.PrivateUsages(),
                           &pair.public_key, &pair.private_key));
  return pair;
}

WebCryptoAlgorithm WithContext(WebCryptoAlgorithmId id,
                               std::vector<uint8_t> context) {
  return WebCryptoAlgorithm(
      id, std::make_unique<WebCryptoContextParams>(std::move(context)));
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

TEST(WebCryptoPostQuantumTest, GeneratesKeyPairs) {
  for (const Algorithm& algorithm : kAlgorithms) {
    SCOPED_TRACE(algorithm.name);
    const WebCryptoAlgorithm params = CreateAlgorithm(algorithm.id);
    const WebCryptoKeyUsageMask usages =
        algorithm.PublicUsages() | algorithm.PrivateUsages();
    WebCryptoKey public_key;
    WebCryptoKey private_key;
    ASSERT_EQ("Success",
              GenerateKeyPairStatus(params, /*extractable=*/false, usages,
                                    &public_key, &private_key));
    EXPECT_EQ(algorithm.id, public_key.Algorithm().Id());
    EXPECT_EQ(kWebCryptoKeyTypePublic, public_key.GetType());
    EXPECT_TRUE(public_key.Extractable());
    EXPECT_EQ(algorithm.PublicUsages(), public_key.Usages());
    EXPECT_EQ(algorithm.id, private_key.Algorithm().Id());
    EXPECT_EQ(kWebCryptoKeyTypePrivate, private_key.GetType());
    EXPECT_FALSE(private_key.Extractable());
    EXPECT_EQ(algorithm.PrivateUsages(), private_key.Usages());
    EXPECT_EQ(kEmptyUsages, GenerateKeyPairStatus(params, true, 0));
    EXPECT_EQ(kEmptyUsages,
              GenerateKeyPairStatus(params, true, algorithm.PublicUsages()));
    EXPECT_EQ(kBadUsages, GenerateKeyPairStatus(params, true,
                                                kWebCryptoKeyUsageDeriveBits));
  }
}

TEST(WebCryptoPostQuantumTest, ImportsAndExportsKeys) {
  for (const Algorithm& algorithm : kAlgorithms) {
    SCOPED_TRACE(algorithm.name);
    const WebCryptoAlgorithm params = CreateAlgorithm(algorithm.id);
    const KeyPair pair = Generate(algorithm);
    const std::string raw =
        ExportKeyAs(kWebCryptoKeyFormatRawPublic, pair.public_key);
    const std::string seed =
        ExportKeyAs(kWebCryptoKeyFormatRawSeed, pair.private_key);
    EXPECT_EQ(algorithm.public_bytes * 2, raw.size());
    EXPECT_EQ(algorithm.seed_bytes * 2, seed.size());

    std::vector<WebCryptoKeyFormat> public_formats = {
        kWebCryptoKeyFormatRawPublic, kWebCryptoKeyFormatJwk};
    std::vector<WebCryptoKeyFormat> private_formats = {
        kWebCryptoKeyFormatRawSeed, kWebCryptoKeyFormatJwk};
    if (!algorithm.identifier.empty()) {
      public_formats.push_back(kWebCryptoKeyFormatSpki);
      private_formats.push_back(kWebCryptoKeyFormatPkcs8);
      const std::string identifier =
          base::StrCat({kAlgorithmIdentifier, algorithm.identifier});
      const std::string spki =
          ExportKeyAs(kWebCryptoKeyFormatSpki, pair.public_key);
      EXPECT_EQ(8u, spki.find(identifier));
      EXPECT_TRUE(spki.ends_with(raw));
      const std::string pkcs8 =
          ExportKeyAs(kWebCryptoKeyFormatPkcs8, pair.private_key);
      // Version 0, and the seed alone, tagged 0 as the key's first choice.
      EXPECT_EQ(4u, pkcs8.find(base::StrCat({"020100", identifier})));
      EXPECT_TRUE(pkcs8.ends_with(
          base::StrCat({algorithm.seed_bytes == 32 ? "8020" : "8040", seed})));
    }
    for (const WebCryptoKeyFormat format : public_formats) {
      SCOPED_TRACE(base::NumberToString(static_cast<int>(format)));
      const std::string data = ExportKeyAs(format, pair.public_key);
      const WebCryptoKey key =
          ImportKeyOf(format, data, params, algorithm.PublicUsages());
      EXPECT_EQ(kWebCryptoKeyTypePublic, key.GetType());
      EXPECT_EQ(raw, ExportKeyAs(kWebCryptoKeyFormatRawPublic, key));
      EXPECT_EQ(data, ExportKeyAs(format, key));
      if (format != kWebCryptoKeyFormatJwk) {
        EXPECT_EQ(kWrongType, ExportKeyStatus(format, pair.private_key));
      }
    }
    for (const WebCryptoKeyFormat format : private_formats) {
      SCOPED_TRACE(base::NumberToString(static_cast<int>(format)));
      const std::string data = ExportKeyAs(format, pair.private_key);
      const WebCryptoKey key =
          ImportKeyOf(format, data, params, algorithm.PrivateUsages());
      EXPECT_EQ(kWebCryptoKeyTypePrivate, key.GetType());
      EXPECT_EQ(seed, ExportKeyAs(kWebCryptoKeyFormatRawSeed, key));
      EXPECT_EQ(data, ExportKeyAs(format, key));
      if (format != kWebCryptoKeyFormatJwk) {
        EXPECT_EQ(kWrongType, ExportKeyStatus(format, pair.public_key));
      }
    }
    EXPECT_EQ("NotSupportedError: Unsupported export key format for algorithm",
              ExportKeyStatus(kWebCryptoKeyFormatRaw, pair.public_key));
  }
  const KeyPair hybrid = Generate(kAlgorithms[5]);
  for (const WebCryptoKeyFormat format :
       {kWebCryptoKeyFormatSpki, kWebCryptoKeyFormatPkcs8}) {
    EXPECT_EQ("NotSupportedError: Unsupported export key format for algorithm",
              ExportKeyStatus(format, hybrid.public_key));
    EXPECT_EQ("NotSupportedError: Unsupported export key format for algorithm",
              ExportKeyStatus(format, hybrid.private_key));
  }
}

TEST(WebCryptoPostQuantumTest, RefusesBadKeys) {
  for (const Algorithm& algorithm : kAlgorithms) {
    SCOPED_TRACE(algorithm.name);
    const KeyPair pair = Generate(algorithm);
    const auto import_hex = [&](WebCryptoKeyFormat format, std::string_view hex,
                                WebCryptoKeyUsageMask usages) {
      return ImportKeyStatus(format, HexStringToBytes(hex),
                             CreateAlgorithm(algorithm.id), true, usages);
    };
    std::vector<WebCryptoKeyFormat> formats = {kWebCryptoKeyFormatRawPublic,
                                               kWebCryptoKeyFormatRawSeed};
    if (!algorithm.identifier.empty()) {
      formats.push_back(kWebCryptoKeyFormatSpki);
      formats.push_back(kWebCryptoKeyFormatPkcs8);
    }
    for (const WebCryptoKeyFormat format : formats) {
      SCOPED_TRACE(base::NumberToString(static_cast<int>(format)));
      const bool is_public = format == kWebCryptoKeyFormatRawPublic ||
                             format == kWebCryptoKeyFormatSpki;
      const std::string data =
          ExportKeyAs(format, is_public ? pair.public_key : pair.private_key);
      const WebCryptoKeyUsageMask usages =
          is_public ? algorithm.PublicUsages() : algorithm.PrivateUsages();
      const WebCryptoKeyUsageMask other_usages =
          is_public ? algorithm.PrivateUsages() : algorithm.PublicUsages();
      for (const std::string& bad :
           {std::string(), data.substr(0, data.size() - 2), data + "00"}) {
        EXPECT_EQ("DataError", import_hex(format, bad, usages));
      }
      EXPECT_EQ(kBadUsages, import_hex(format, data, other_usages));
      if (!is_public) {
        EXPECT_EQ(kEmptyUsages, import_hex(format, data, 0));
      }
      // Of every other algorithm. A seed has no name of its own, so one of the
      // right length is a key.
      for (const Algorithm& other : kAlgorithms) {
        if (other.id == algorithm.id ||
            (format == kWebCryptoKeyFormatRawSeed &&
             other.seed_bytes == algorithm.seed_bytes) ||
            (other.identifier.empty() && format != kWebCryptoKeyFormatRawSeed &&
             format != kWebCryptoKeyFormatRawPublic)) {
          continue;
        }
        EXPECT_EQ(
            "DataError",
            ImportKeyStatus(
                format, HexStringToBytes(data), CreateAlgorithm(other.id), true,
                is_public ? other.PublicUsages() : other.PrivateUsages()));
      }
    }
    EXPECT_EQ(
        "NotSupportedError: Unsupported import key format for algorithm",
        import_hex(kWebCryptoKeyFormatRaw, "00", algorithm.PublicUsages()));
  }
}

TEST(WebCryptoPostQuantumTest, RefusesBadJwks) {
  for (const Algorithm& algorithm : kAlgorithms) {
    SCOPED_TRACE(algorithm.name);
    const WebCryptoAlgorithm params = CreateAlgorithm(algorithm.id);
    const KeyPair pair = Generate(algorithm);
    const std::string public_jwk =
        ExportKeyAs(kWebCryptoKeyFormatJwk, pair.public_key);
    const std::string private_jwk =
        ExportKeyAs(kWebCryptoKeyFormatJwk, pair.private_key);
    const auto import_public = [&](std::string_view from, std::string_view to) {
      return ImportJwkStatus(With(public_jwk, from, to), params, true,
                             algorithm.PublicUsages());
    };
    EXPECT_EQ("DataError: The JWK \"kty\" member was not \"AKP\"",
              import_public("AKP", "OKP"));
    EXPECT_EQ(
        "DataError: The JWK \"alg\" member was inconsistent with that "
        "specified by the Web Crypto call",
        import_public(algorithm.name, "ML-DSA-45"));
    EXPECT_EQ("DataError: The required JWK member \"pub\" was missing",
              import_public(R"("pub")", R"("bup")"));
    EXPECT_EQ(
        "DataError: The JWK member \"pub\" could not be base64url decoded or "
        "contained padding",
        import_public(R"("pub":")", R"("pub":"=)"));
    // Three bytes more.
    EXPECT_EQ("DataError", import_public(R"("pub":")", R"("pub":"AAAA)"));

    const auto import_private = [&](std::string_view jwk) {
      return ImportJwkStatus(jwk, params, true, algorithm.PrivateUsages());
    };
    EXPECT_EQ("Success", import_private(private_jwk));
    EXPECT_EQ(
        "DataError: The JWK member \"priv\" could not be base64url decoded or "
        "contained padding",
        import_private(With(private_jwk, R"("priv":")", R"("priv":"=)")));
    EXPECT_EQ("DataError", import_private(With(private_jwk, R"("priv":")",
                                               R"("priv":"AAAA)")));
    EXPECT_EQ("DataError: The JWK member \"priv\" must be a string",
              import_private(
                  With(private_jwk, R"("priv":")", R"("priv":1,"other":")")));
    // The public key of another pair.
    const auto pub_of = [](std::string_view jwk) {
      const size_t start = jwk.find(R"("pub":")");
      return std::string(jwk.substr(start, jwk.find('"', start + 7) - start));
    };
    const KeyPair other = Generate(algorithm);
    EXPECT_EQ("DataError",
              import_private(With(private_jwk, pub_of(private_jwk),
                                  pub_of(ExportKeyAs(kWebCryptoKeyFormatJwk,
                                                     other.public_key)))));
    EXPECT_EQ(kEmptyUsages, ImportJwkStatus(private_jwk, params, true, 0));
  }
}

TEST(WebCryptoPostQuantumTest, SignsAndVerifies) {
  for (const Algorithm& algorithm : kAlgorithms) {
    if (!algorithm.Signs()) {
      continue;
    }
    SCOPED_TRACE(algorithm.name);
    const WebCryptoAlgorithm params = CreateAlgorithm(algorithm.id);
    const KeyPair pair = Generate(algorithm);
    const std::string signature = SignHex(params, pair.private_key, "01020304");
    EXPECT_EQ(algorithm.result_bytes * 2, signature.size());
    EXPECT_NE(signature, SignHex(params, pair.private_key, "01020304"));
    const auto verify = [&](const WebCryptoAlgorithm& with,
                            std::string_view bytes, std::string_view message) {
      return VerifyHex(with, pair.public_key, bytes, message);
    };
    EXPECT_EQ("true", verify(params, signature, "01020304"));
    EXPECT_EQ("false", verify(params, signature, "01020305"));
    for (const std::string& bad : {CorruptedHex(signature), signature.substr(2),
                                   signature + "00", std::string()}) {
      EXPECT_EQ("false", verify(params, bad, "01020304"));
    }

    // An empty context is none.
    EXPECT_EQ("true",
              verify(WithContext(algorithm.id, {}), signature, "01020304"));
    const WebCryptoAlgorithm longest =
        WithContext(algorithm.id, std::vector<uint8_t>(255, 7));
    const std::string in_context =
        SignHex(longest, pair.private_key, "01020304");
    EXPECT_EQ("true", verify(longest, in_context, "01020304"));
    EXPECT_EQ("false", verify(params, in_context, "01020304"));
    EXPECT_EQ("false",
              verify(WithContext(algorithm.id, {7}), in_context, "01020304"));
    const WebCryptoAlgorithm too_long =
        WithContext(algorithm.id, std::vector<uint8_t>(256, 7));
    EXPECT_EQ("OperationError",
              SignHex(too_long, pair.private_key, "01020304"));
    EXPECT_EQ("OperationError", verify(too_long, signature, "01020304"));
  }
}

TEST(WebCryptoPostQuantumTest, EncapsulatesAndDecapsulates) {
  const WebCryptoAlgorithm gcm = CreateAlgorithm(kWebCryptoAlgorithmIdAesGcm);
  for (const Algorithm& algorithm : kAlgorithms) {
    if (algorithm.Signs()) {
      continue;
    }
    SCOPED_TRACE(algorithm.name);
    const WebCryptoAlgorithm params = CreateAlgorithm(algorithm.id);
    const KeyPair pair = Generate(algorithm);

    EncapsulateBitsResult bits;
    ASSERT_EQ("Success",
              StatusToString(EncapsulateBits(params, pair.public_key, &bits)));
    EXPECT_EQ(32u, bits.shared_bits().size());
    EXPECT_EQ(algorithm.result_bytes, bits.ciphertext().size());
    EncapsulateBitsResult other_bits;
    ASSERT_EQ("Success", StatusToString(EncapsulateBits(params, pair.public_key,
                                                        &other_bits)));
    EXPECT_NE(bits.shared_bits(), other_bits.shared_bits());

    const auto decapsulate = [&](const std::vector<uint8_t>& ciphertext,
                                 std::vector<uint8_t>& shared_bits) {
      return StatusToString(
          DecapsulateBits(params, pair.private_key, ciphertext, &shared_bits));
    };
    std::vector<uint8_t> shared_bits;
    ASSERT_EQ("Success", decapsulate(bits.ciphertext(), shared_bits));
    EXPECT_EQ(bits.shared_bits(), shared_bits);
    // Other bytes give other bits, and no error.
    ASSERT_EQ("Success",
              decapsulate(Corrupted(bits.ciphertext()), shared_bits));
    EXPECT_EQ(32u, shared_bits.size());
    EXPECT_NE(bits.shared_bits(), shared_bits);
    std::vector<uint8_t> shorter = bits.ciphertext();
    shorter.pop_back();
    std::vector<uint8_t> longer = bits.ciphertext();
    longer.push_back(0);
    for (const std::vector<uint8_t>& bad :
         {std::vector<uint8_t>(), shorter, longer}) {
      EXPECT_EQ("DataError", decapsulate(bad, shared_bits));
    }

    EncapsulateKeyResult key;
    ASSERT_EQ("Success", StatusToString(EncapsulateKey(
                             params, pair.public_key, gcm, /*extractable=*/true,
                             kEncrypt, &key)));
    EXPECT_EQ(kWebCryptoAlgorithmIdAesGcm, key.shared_key().Algorithm().Id());
    EXPECT_EQ(kEncrypt, key.shared_key().Usages());
    WebCryptoKey shared_key;
    ASSERT_EQ("Success", StatusToString(DecapsulateKey(
                             params, pair.private_key, key.ciphertext(), gcm,
                             /*extractable=*/true, kDecrypt, &shared_key)));
    EXPECT_EQ(ExportRawKey(key.shared_key()), ExportRawKey(shared_key));
    EXPECT_EQ(64u, ExportRawKey(shared_key).size());

    // What the import of the shared key refuses.
    EncapsulateKeyResult unused;
    EXPECT_EQ(kBadUsages,
              StatusToString(EncapsulateKey(params, pair.public_key, gcm, true,
                                            kSign, &unused)));
    EXPECT_TRUE(unused.IsNull());
    EXPECT_EQ(kBadUsages, StatusToString(DecapsulateKey(
                              params, pair.private_key, key.ciphertext(), gcm,
                              true, kSign, &shared_key)));
    EXPECT_EQ("DataError",
              StatusToString(DecapsulateKey(params, pair.private_key, shorter,
                                            gcm, true, kDecrypt, &shared_key)));
  }
}

TEST(WebCryptoPostQuantumTest, GivesThePublicKeyOfAPrivateKey) {
  for (const Algorithm& algorithm : kAlgorithms) {
    SCOPED_TRACE(algorithm.name);
    const KeyPair pair = Generate(algorithm);
    WebCryptoKey public_key;
    ASSERT_EQ("Success",
              StatusToString(GetPublicKey(
                  pair.private_key, algorithm.PublicUsages(), &public_key)));
    EXPECT_EQ(kWebCryptoKeyTypePublic, public_key.GetType());
    EXPECT_TRUE(public_key.Extractable());
    EXPECT_EQ(algorithm.PublicUsages(), public_key.Usages());
    EXPECT_EQ(ExportKeyAs(kWebCryptoKeyFormatRawPublic, pair.public_key),
              ExportKeyAs(kWebCryptoKeyFormatRawPublic, public_key));
    EXPECT_EQ("Success",
              StatusToString(GetPublicKey(pair.private_key, 0, &public_key)));
    EXPECT_EQ(kBadUsages,
              StatusToString(GetPublicKey(
                  pair.private_key, algorithm.PrivateUsages(), &public_key)));
  }
}

TEST(WebCryptoPostQuantumTest, ClonesKeys) {
  for (const Algorithm& algorithm : kAlgorithms) {
    SCOPED_TRACE(algorithm.name);
    const KeyPair pair = Generate(algorithm);
    for (const WebCryptoKey& key : {pair.public_key, pair.private_key}) {
      std::vector<uint8_t> data;
      ASSERT_TRUE(SerializeKeyForClone(key, &data));
      const auto read = [&](WebCryptoKeyType type,
                            const std::vector<uint8_t>& bytes,
                            WebCryptoKey& clone) {
        return DeserializeKeyForClone(key.Algorithm(), type, key.Extractable(),
                                      key.Usages(), bytes, &clone);
      };
      WebCryptoKey clone;
      ASSERT_TRUE(read(key.GetType(), data, clone));
      EXPECT_EQ(key.GetType(), clone.GetType());
      EXPECT_EQ(key.Usages(), clone.Usages());
      EXPECT_EQ(algorithm.id, clone.Algorithm().Id());
      EXPECT_EQ(ExportKeyAs(kWebCryptoKeyFormatJwk, key),
                ExportKeyAs(kWebCryptoKeyFormatJwk, clone));

      const WebCryptoKeyType other_type =
          key.GetType() == kWebCryptoKeyTypePublic ? kWebCryptoKeyTypePrivate
                                                   : kWebCryptoKeyTypePublic;
      EXPECT_FALSE(read(other_type, data, clone));
      EXPECT_FALSE(read(kWebCryptoKeyTypeSecret, data, clone));
      EXPECT_FALSE(read(key.GetType(), {}, clone));
      data.push_back(0);
      EXPECT_FALSE(read(key.GetType(), data, clone));
      data.resize(data.size() - 2);
      EXPECT_FALSE(read(key.GetType(), data, clone));
    }
  }
}

}  // namespace mitto::webcrypto
