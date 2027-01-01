// The bytes of a CryptoKey in a structured clone, which a Page may read from
// the disk or from another process, so that they may be any.

#include "mitto/dom/crypto_key_serialization.h"

#include <stddef.h>
#include <stdint.h>

#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "base/compiler_specific.h"
#include "base/containers/span.h"
#include "base/containers/to_vector.h"
#include "base/memory/free_deleter.h"
#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "mitto/test/dom/script_context.h"
#include "mitto/test/unit_test.h"
#include "mitto/test/webcrypto/key_pair_test_data.h"
#include "mitto/test/webcrypto/test_helpers.h"
#include "mitto/webcrypto/key_handle.h"
#include "mitto/webcrypto/web_crypto_algorithm.h"
#include "mitto/webcrypto/web_crypto_key.h"
#include "mitto/webcrypto/web_crypto_key_algorithm.h"
#include "mitto/webcrypto/web_crypto_key_algorithm_params.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-value-serializer.h"

namespace mitto {

namespace {

// 16 and 32 bytes of key data.
constexpr std::string_view kData16 = "000102030405060708090A0B0C0D0E0F";
constexpr std::string_view kData32 =
    "000102030405060708090A0B0C0D0E0F101112131415161718191A1B1C1D1E1F";

// The bytes of a key of each kind that reads, all as Blink writes them.
//
// The sub tag of AES, AES-GCM, 16 bytes, extractable with encrypt and decrypt.
constexpr std::string_view kAesGcm = "01091007";
// The sub tag of HMAC, 32 bytes, SHA-256, sign and verify.
constexpr std::string_view kHmac = "02200618";
// The sub tag without params, HKDF, deriveKey and deriveBits.
constexpr std::string_view kHkdf = "0610A002";
// The same of PBKDF2.
constexpr std::string_view kPbkdf2 = "0611A002";
// The sub tag with a type, ChaCha20-Poly1305, secret, extractable with
// encrypt, decrypt, wrapKey and unwrapKey.
constexpr std::string_view kChaCha20 = "091403C701";

std::vector<uint8_t> Bytes(std::string_view hex) {
  std::vector<uint8_t> bytes;
  EXPECT_TRUE(hex.empty() || base::HexStringToBytes(hex, &bytes));
  return bytes;
}

// `value` as a varint.
std::string Varint(size_t value) {
  std::vector<uint8_t> bytes;
  for (; value > 0x7F; value >>= 7) {
    bytes.push_back(static_cast<uint8_t>(0x80 | (value & 0x7F)));
  }
  bytes.push_back(static_cast<uint8_t>(value));
  return base::HexEncode(bytes);
}

// The params and usages of `head` with `data`, of which its size says how much
// there is.
std::string WithData(std::string_view head, std::string_view data) {
  return base::StrCat(
      {head, Varint(data.size() / 2), base::HexEncode(Bytes(data))});
}

// The heads of a public and of a private key of a pair, whose data is SPKI or
// PKCS8, all extractable.
//
// The sub tag of RSA, RSASSA-PKCS1-v1_5, the type, 1,024 bits, the exponent
// 65537, SHA-256, verify or sign.
constexpr std::string_view kRsaPublic = "0403018008030100010611";
constexpr std::string_view kRsaPrivate = "0403028008030100010609";
// The sub tag of EC, ECDSA, the type, P-256, verify or sign.
constexpr std::string_view kEcPublic = "050E010111";
constexpr std::string_view kEcPrivate = "050E020109";
// The sub tag of Ed25519, its algorithm, the type, verify or sign.
constexpr std::string_view kEd25519Public = "07120111";
constexpr std::string_view kEd25519Private = "07120209";
// The sub tag of X25519, its algorithm, the type, no usage, or deriveKey and
// deriveBits.
constexpr std::string_view kX25519Public = "08130101";
constexpr std::string_view kX25519Private = "081302A102";

// A key of P-256, in both forms.
constexpr std::string_view kEcSpki =
    "3059301306072A8648CE3D020106082A8648CE3D0301070342000460FED4BA255A9D31C961"
    "EB74C6356D68C049B8923B61FA6CE669622E60F29FB67903FE1008B8BC99A41AE9E95628BC"
    "64F2F1B20C2D7E9F5177A3C294D4462299";
constexpr std::string_view kEcPkcs8 =
    "308187020100301306072A8648CE3D020106082A8648CE3D030107046D306B0201010420C9"
    "AFA9D845BA75166B5C215767B1D6934E50C3DB36E89B127B8A622B120F6721A14403420004"
    "60FED4BA255A9D31C961EB74C6356D68C049B8923B61FA6CE669622E60F29FB67903FE1008"
    "B8BC99A41AE9E95628BC64F2F1B20C2D7E9F5177A3C294D4462299";
// The keys of the first test of RFC 8032 and of Alice in RFC 7748.
constexpr std::string_view kEd25519Spki =
    "302A300506032B6570032100D75A980182B10AB7D54BFED3C964073A0EE172F3DAA62325AF"
    "021A68F707511A";
constexpr std::string_view kEd25519Pkcs8 =
    "302E020100300506032B6570042204209D61B19DEFFD5A60BA844AF492EC2CC44449C5697B"
    "326919703BAC031CAE7F60";
constexpr std::string_view kX25519Spki =
    "302A300506032B656E0321008520F0098930A754748B7DDCB43EF75A0DBF3A0D26381AF4EB"
    "A4A98EAA9B4E6A";
constexpr std::string_view kX25519Pkcs8 =
    "302E020100300506032B656E0422042077076D0A7318A57D3C16C17251B26645DF4C2F87EB"
    "C0992AB177FBA51DB92C2A";

// What makes each of them, and its bytes.
struct PairKey {
  std::string_view head;
  std::string_view data;
  webcrypto::WebCryptoAlgorithmId id;
  webcrypto::WebCryptoKeyType type;
  webcrypto::WebCryptoKeyUsageMask usages;
};

constexpr PairKey kPairKeys[] = {
    {kRsaPublic, webcrypto::kPublicKeySpki,
     webcrypto::kWebCryptoAlgorithmIdRsaSsaPkcs1v1_5,
     webcrypto::kWebCryptoKeyTypePublic, webcrypto::kWebCryptoKeyUsageVerify},
    {kRsaPrivate, webcrypto::kPrivateKeyPkcs8,
     webcrypto::kWebCryptoAlgorithmIdRsaSsaPkcs1v1_5,
     webcrypto::kWebCryptoKeyTypePrivate, webcrypto::kWebCryptoKeyUsageSign},
    {kEcPublic, kEcSpki, webcrypto::kWebCryptoAlgorithmIdEcdsa,
     webcrypto::kWebCryptoKeyTypePublic, webcrypto::kWebCryptoKeyUsageVerify},
    {kEcPrivate, kEcPkcs8, webcrypto::kWebCryptoAlgorithmIdEcdsa,
     webcrypto::kWebCryptoKeyTypePrivate, webcrypto::kWebCryptoKeyUsageSign},
    {kEd25519Public, kEd25519Spki, webcrypto::kWebCryptoAlgorithmIdEd25519,
     webcrypto::kWebCryptoKeyTypePublic, webcrypto::kWebCryptoKeyUsageVerify},
    {kEd25519Private, kEd25519Pkcs8, webcrypto::kWebCryptoAlgorithmIdEd25519,
     webcrypto::kWebCryptoKeyTypePrivate, webcrypto::kWebCryptoKeyUsageSign},
    {kX25519Public, kX25519Spki, webcrypto::kWebCryptoAlgorithmIdX25519,
     webcrypto::kWebCryptoKeyTypePublic, 0},
    {kX25519Private, kX25519Pkcs8, webcrypto::kWebCryptoAlgorithmIdX25519,
     webcrypto::kWebCryptoKeyTypePrivate,
     webcrypto::kWebCryptoKeyUsageDeriveKey |
         webcrypto::kWebCryptoKeyUsageDeriveBits},
};

// The algorithm that imports `key`.
webcrypto::WebCryptoAlgorithm ImportAlgorithmOf(const PairKey& key) {
  switch (key.id) {
    case webcrypto::kWebCryptoAlgorithmIdRsaSsaPkcs1v1_5:
      return webcrypto::CreateRsaHashedImportAlgorithm(
          key.id, webcrypto::kWebCryptoAlgorithmIdSha256);
    case webcrypto::kWebCryptoAlgorithmIdEcdsa:
      return webcrypto::CreateEcImportAlgorithm(
          key.id, webcrypto::kWebCryptoNamedCurveP256);
    default:
      return webcrypto::CreateAlgorithm(key.id);
  }
}

// The heads of a public and of a private key of a post-quantum algorithm, whose
// data is SPKI or PKCS8, all extractable with each usage that the key can have.
struct PostQuantumHeads {
  webcrypto::WebCryptoAlgorithmId id;
  std::string_view public_head;
  std::string_view private_head;
};

// The sub tag with a type, the algorithm, the type, verify or sign, or the two
// usages to encapsulate or the two to decapsulate.
constexpr PostQuantumHeads kPostQuantumHeads[] = {
    {webcrypto::kWebCryptoAlgorithmIdMlDsa44, "09150111", "09150209"},
    {webcrypto::kWebCryptoAlgorithmIdMlDsa65, "09160111", "09160209"},
    {webcrypto::kWebCryptoAlgorithmIdMlDsa87, "09170111", "09170209"},
    {webcrypto::kWebCryptoAlgorithmIdMlKem768, "091801810C", "0918028130"},
    {webcrypto::kWebCryptoAlgorithmIdMlKem1024, "091901810C", "0919028130"},
};

struct KeyPair {
  webcrypto::WebCryptoKey public_key;
  webcrypto::WebCryptoKey private_key;
};

// A new pair of `id` with each usage.
KeyPair GeneratePostQuantumKeys(webcrypto::WebCryptoAlgorithmId id) {
  KeyPair pair;
  EXPECT_EQ("Success",
            webcrypto::GenerateKeyPairStatus(
                webcrypto::CreateAlgorithm(id), /*extractable=*/true,
                webcrypto::WebCryptoAlgorithm::IsMlDsa(id)
                    ? webcrypto::kWebCryptoKeyUsageSign |
                          webcrypto::kWebCryptoKeyUsageVerify
                    : webcrypto::kWebCryptoKeyUsageEncapsulateKey |
                          webcrypto::kWebCryptoKeyUsageEncapsulateBits |
                          webcrypto::kWebCryptoKeyUsageDecapsulateKey |
                          webcrypto::kWebCryptoKeyUsageDecapsulateBits,
                &pair.public_key, &pair.private_key));
  return pair;
}

// The secret keys above, each with data of its length.
std::vector<std::string> KeysOfEachKind() {
  return {WithData(kAesGcm, kData16), WithData(kHmac, kData32),
          WithData(kHkdf, kData16), WithData(kPbkdf2, kData16),
          WithData(kChaCha20, kData32)};
}

webcrypto::WebCryptoKey MakeKey(
    const webcrypto::WebCryptoKeyAlgorithm& algorithm,
    bool extractable,
    webcrypto::WebCryptoKeyUsageMask usages,
    std::string_view data) {
  return webcrypto::WebCryptoKey::Create(
      webcrypto::CreateSymmetricKeyHandle(Bytes(data)),
      webcrypto::kWebCryptoKeyTypeSecret, extractable, algorithm, usages);
}

// What WriteCryptoKey() writes for `key`, in hexadecimal.
std::string Write(const webcrypto::WebCryptoKey& key) {
  v8::ValueSerializer serializer(v8::Isolate::GetCurrent());
  EXPECT_TRUE(WriteCryptoKey(serializer, key));
  const std::pair<uint8_t*, size_t> buffer = serializer.Release();
  // V8 allocated the buffer with realloc().
  const std::unique_ptr<uint8_t, base::FreeDeleter> owned(buffer.first);
  // SAFETY: Release() gives the buffer with its size.
  return base::HexEncode(
      UNSAFE_BUFFERS(base::span(buffer.first, buffer.second)));
}

std::optional<webcrypto::WebCryptoKey> Read(base::span<const uint8_t> bytes) {
  v8::ValueDeserializer deserializer(v8::Isolate::GetCurrent(), bytes.data(),
                                     bytes.size());
  return ReadCryptoKey(deserializer);
}

bool Reads(std::string_view hex) {
  return Read(Bytes(hex)).has_value();
}

}  // namespace

TEST(CryptoKeySerializationTest, WritesBlinksBytes) {
  const ScriptContext context;

  EXPECT_EQ(WithData(kAesGcm, kData16),
            Write(MakeKey(webcrypto::WebCryptoKeyAlgorithm::CreateAes(
                              webcrypto::kWebCryptoAlgorithmIdAesGcm, 128),
                          /*extractable=*/true,
                          webcrypto::kWebCryptoKeyUsageEncrypt |
                              webcrypto::kWebCryptoKeyUsageDecrypt,
                          kData16)));
  EXPECT_EQ(WithData(kHmac, kData32),
            Write(MakeKey(webcrypto::WebCryptoKeyAlgorithm::CreateHmac(
                              webcrypto::kWebCryptoAlgorithmIdSha256, 256),
                          /*extractable=*/false,
                          webcrypto::kWebCryptoKeyUsageSign |
                              webcrypto::kWebCryptoKeyUsageVerify,
                          kData32)));
  EXPECT_EQ(WithData(kHkdf, kData16),
            Write(MakeKey(webcrypto::WebCryptoKeyAlgorithm::CreateWithoutParams(
                              webcrypto::kWebCryptoAlgorithmIdHkdf),
                          /*extractable=*/false,
                          webcrypto::kWebCryptoKeyUsageDeriveKey |
                              webcrypto::kWebCryptoKeyUsageDeriveBits,
                          kData16)));
  EXPECT_EQ(WithData(kPbkdf2, kData16),
            Write(MakeKey(webcrypto::WebCryptoKeyAlgorithm::CreateWithoutParams(
                              webcrypto::kWebCryptoAlgorithmIdPbkdf2),
                          /*extractable=*/false,
                          webcrypto::kWebCryptoKeyUsageDeriveKey |
                              webcrypto::kWebCryptoKeyUsageDeriveBits,
                          kData16)));
  EXPECT_EQ(WithData(kChaCha20, kData32),
            Write(MakeKey(webcrypto::WebCryptoKeyAlgorithm::CreateWithoutParams(
                              webcrypto::kWebCryptoAlgorithmIdChaCha20Poly1305),
                          /*extractable=*/true,
                          webcrypto::kWebCryptoKeyUsageEncrypt |
                              webcrypto::kWebCryptoKeyUsageDecrypt |
                              webcrypto::kWebCryptoKeyUsageWrapKey |
                              webcrypto::kWebCryptoKeyUsageUnwrapKey,
                          kData32)));
}

TEST(CryptoKeySerializationTest, WritesAndReadsTheKeysOfPairs) {
  const ScriptContext context;
  for (const PairKey& pair_key : kPairKeys) {
    SCOPED_TRACE(pair_key.head);
    const std::string hex = WithData(pair_key.head, pair_key.data);
    EXPECT_EQ(
        hex, Write(webcrypto::ImportKeyOf(
                 pair_key.type == webcrypto::kWebCryptoKeyTypePublic
                     ? webcrypto::kWebCryptoKeyFormatSpki
                     : webcrypto::kWebCryptoKeyFormatPkcs8,
                 pair_key.data, ImportAlgorithmOf(pair_key), pair_key.usages)));

    const std::optional<webcrypto::WebCryptoKey> key = Read(Bytes(hex));
    ASSERT_TRUE(key.has_value());
    EXPECT_EQ(hex, Write(*key));
    EXPECT_EQ(pair_key.id, key->Algorithm().Id());
    EXPECT_EQ(pair_key.type, key->GetType());
    EXPECT_EQ(pair_key.usages, key->Usages());
    EXPECT_TRUE(key->Extractable());
  }
}

TEST(CryptoKeySerializationTest, ReadsWhatItWrites) {
  const ScriptContext context;
  for (const std::string& hex : KeysOfEachKind()) {
    SCOPED_TRACE(hex);
    const std::optional<webcrypto::WebCryptoKey> key = Read(Bytes(hex));
    ASSERT_TRUE(key.has_value());
    EXPECT_EQ(hex, Write(*key));
  }

  // The fields of one of them.
  const std::optional<webcrypto::WebCryptoKey> key =
      Read(Bytes(WithData(kHmac, kData32)));
  ASSERT_TRUE(key.has_value());
  EXPECT_TRUE(key->GetType() == webcrypto::kWebCryptoKeyTypeSecret);
  EXPECT_FALSE(key->Extractable());
  EXPECT_TRUE(key->Usages() == (webcrypto::kWebCryptoKeyUsageSign |
                                webcrypto::kWebCryptoKeyUsageVerify));
  EXPECT_TRUE(key->Algorithm().Id() == webcrypto::kWebCryptoAlgorithmIdHmac);
  EXPECT_EQ(256u, key->Algorithm().HmacParams()->LengthBits());
  EXPECT_TRUE(key->Algorithm().HmacParams()->GetHash().Id() ==
              webcrypto::kWebCryptoAlgorithmIdSha256);
  EXPECT_TRUE(webcrypto::GetSymmetricKeyData(*key) == Bytes(kData32));
}

// A key of HKDF or PBKDF2 may have no data, and Blink reads an extractable one,
// which older releases could make.
TEST(CryptoKeySerializationTest, ReadsWhatOnlyAKeyDerivationHas) {
  const ScriptContext context;
  EXPECT_TRUE(Reads("0610A00200"));
  EXPECT_TRUE(Reads("0611A00200"));
  EXPECT_TRUE(Reads("0610A10200"));
}

// No script can make a secret key without usages, but only an import looks at
// that, so the bytes of one read, as in Blink.
TEST(CryptoKeySerializationTest, ReadsAKeyWithoutUsages) {
  const ScriptContext context;
  const std::optional<webcrypto::WebCryptoKey> key =
      Read(Bytes(base::StrCat({"0109100110", kData16})));
  ASSERT_TRUE(key.has_value());
  EXPECT_TRUE(key->Extractable());
  EXPECT_TRUE(key->Usages() == 0);
}

TEST(CryptoKeySerializationTest, RefusesTruncatedBytes) {
  const ScriptContext context;
  std::vector<std::string> keys = KeysOfEachKind();
  for (const PairKey& pair_key : kPairKeys) {
    keys.push_back(WithData(pair_key.head, pair_key.data));
  }
  for (const std::string& hex : keys) {
    const std::vector<uint8_t> bytes = Bytes(hex);
    for (size_t size = 0; size < bytes.size(); ++size) {
      SCOPED_TRACE(base::StrCat({hex, " cut to ", base::NumberToString(size)}));
      // In memory of its own, so that a read behind the end is one behind an
      // allocation.
      const std::vector<uint8_t> cut =
          base::ToVector(base::span(bytes).first(size));
      EXPECT_FALSE(Read(cut).has_value());
    }
  }
}

TEST(CryptoKeySerializationTest, RefusesAlteredBytes) {
  const ScriptContext context;
  const std::string data16 = base::StrCat({"10", kData16});
  const std::string data32 = base::StrCat({"20", kData32});

  struct Case {
    std::string_view what;
    std::string_view head;
    std::string_view data;
  };
  const Case cases[] = {
      {"no sub tag", "00091007", data16},
      {"a sub tag that was of an experiment", "03091007", data16},
      {"a sub tag after the last", "0A091007", data16},
      {"the algorithm 0", "01001007", data16},
      {"an algorithm that was of an experiment", "01041007", data16},
      {"an algorithm after the last", "011B1007", data16},
      {"HMAC under AES's sub tag", "01021018", data16},
      {"a hash under AES's sub tag", "01061007", data16},
      {"an AES key of 8 bytes", "01090807", data16},
      {"an AES key of 24 bytes", "01091807",
       "18000102030405060708090A0B0C0D0E0F1011121314151617"},
      {"an AES key whose length wraps to 128 bits", "0109904007", data16},
      {"AES data of 8 bytes", "01091007", "080001020304050607"},
      {"AES data of no byte", "01091007", "00"},
      {"an AES key that signs", "01091009", data16},
      {"an HMAC key of a length that is not its data's", "02100618", data32},
      {"an HMAC key of no length", "02000618", data32},
      {"an HMAC key of no data", "02000618", "00"},
      {"an HMAC key whose length in bits wraps to its data's",
       "02A0808080020618", data32},
      {"an HMAC key with AES-GCM for its hash", "02200918", data32},
      {"an HMAC key that encrypts", "0220061A", data32},
      {"a key without params of AES-GCM", "0609A002", data16},
      {"a key without params of Ed25519", "0612A002", data16},
      {"the type 0", "091400C701", data32},
      {"a public ChaCha20-Poly1305 key", "091401C701", data32},
      {"a type after the last", "091404C701", data32},
      {"ChaCha20-Poly1305 data of 16 bytes", "091403C701", data16},
      {"a usage after the last", "0109108740", data16},
      {"only a usage after the last", "0109108080808008", data16},
      {"data of more bytes than follow", "01091007", "11000102030405060708"},
      {"data of 4 GiB less a byte", "01091007", "FFFFFFFF0F00010203"},
  };
  for (const Case& test_case : cases) {
    SCOPED_TRACE(std::string(test_case.what));
    EXPECT_FALSE(Reads(base::StrCat({test_case.head, test_case.data})));
  }
}

// The params say once more what the data of a key of a pair says, and both have
// to agree.
TEST(CryptoKeySerializationTest, RefusesAlteredKeysOfPairs) {
  const ScriptContext context;
  const std::string_view rsa_spki = webcrypto::kPublicKeySpki;
  const std::string_view rsa_pkcs8 = webcrypto::kPrivateKeyPkcs8;
  struct Case {
    std::string_view what;
    std::string_view head;
    std::string_view data;
  };
  const Case cases[] = {
      {"an RSA key of 2,048 bits", "0403018010030100010611", rsa_spki},
      {"an RSA key with the exponent 3", "040301800801030611", rsa_spki},
      {"an RSA key without an exponent", "0403018008000611", rsa_spki},
      {"an exponent of more bytes than follow", "0403018008FFFFFFFF0F01",
       rsa_spki},
      {"an RSA key with AES-GCM for its hash", "0403018008030100010911",
       rsa_spki},
      {"ECDSA under RSA's sub tag", "040E018008030100010611", rsa_spki},
      {"a secret RSA key", "0403038008030100010611", rsa_spki},
      {"a public RSA key of a private one's data", "0403018008030100010611",
       rsa_pkcs8},
      {"a private RSA key of a public one's data", "0403028008030100010609",
       rsa_spki},
      {"a public RSA key that signs", "0403018008030100010609", rsa_spki},
      {"a private RSA key that verifies", "0403028008030100010611", rsa_pkcs8},
      {"an RSA key with the data of an EC one", kRsaPublic, kEcSpki},
      {"an RSA key with 16 bytes of data", kRsaPublic, kData16},

      {"an EC key of P-384", "050E010211", kEcSpki},
      {"the curve 0", "050E010011", kEcSpki},
      {"a curve after the last", "050E010411", kEcSpki},
      {"RSA under EC's sub tag", "0503010111", kEcSpki},
      {"a secret EC key", "050E030111", kEcSpki},
      {"a public EC key of a private one's data", kEcPublic, kEcPkcs8},
      {"a private EC key of a public one's data", kEcPrivate, kEcSpki},
      {"a public EC key that signs", "050E010109", kEcSpki},
      {"a private EC key that verifies", "050E020111", kEcPkcs8},
      {"a public ECDH key that derives", "050F010121", kEcSpki},
      {"an EC key with the data of an RSA one", kEcPublic, rsa_spki},
      {"an EC key with 16 bytes of data", kEcPrivate, kData16},

      {"a secret Ed25519 key", "07120311", kEd25519Spki},
      {"a public Ed25519 key of a private one's data", kEd25519Public,
       kEd25519Pkcs8},
      {"a private Ed25519 key of a public one's data", kEd25519Private,
       kEd25519Spki},
      {"a public Ed25519 key that signs", "07120109", kEd25519Spki},
      {"an Ed25519 key with the data of an X25519 one", kEd25519Public,
       kX25519Spki},
      {"an Ed25519 key with 32 bytes of data", kEd25519Public, kData32},

      {"a secret X25519 key", "08130301", kX25519Spki},
      {"a public X25519 key of a private one's data", kX25519Public,
       kX25519Pkcs8},
      {"a private X25519 key of a public one's data", kX25519Private,
       kX25519Spki},
      {"a public X25519 key that derives", "08130121", kX25519Spki},
      {"an X25519 key with the data of an Ed25519 one", kX25519Public,
       kEd25519Spki},
      {"an X25519 key with 32 bytes of data", kX25519Private, kData32},
  };
  for (const Case& test_case : cases) {
    SCOPED_TRACE(test_case.what);
    EXPECT_FALSE(Reads(WithData(test_case.head, test_case.data)));
  }
}

// Each byte of each key of a pair with a bit turned, and as 0 and 255. Their
// data is too long for each value, as the numbers of each are checked.
TEST(CryptoKeySerializationTest, ReadsAWholeKeyOfAPairOrNoneFromAnyByte) {
  const ScriptContext context;
  for (const PairKey& pair_key : kPairKeys) {
    const std::vector<uint8_t> bytes =
        Bytes(WithData(pair_key.head, pair_key.data));
    for (size_t position = 0; position < bytes.size(); ++position) {
      const auto turned =
          static_cast<uint8_t>(bytes[position] ^ (1 << (position % 8)));
      for (const uint8_t value : {turned, uint8_t{0}, uint8_t{0xFF}}) {
        std::vector<uint8_t> altered = bytes;
        altered[position] = value;
        const std::optional<webcrypto::WebCryptoKey> key = Read(altered);
        if (!key) {
          continue;
        }
        const std::string written = Write(*key);
        const std::optional<webcrypto::WebCryptoKey> again =
            Read(Bytes(written));
        SCOPED_TRACE(base::HexEncode(altered));
        ASSERT_TRUE(again.has_value());
        EXPECT_EQ(written, Write(*again));
      }
    }
  }
}

TEST(CryptoKeySerializationTest, WritesAndReadsPostQuantumKeys) {
  const ScriptContext context;
  for (const PostQuantumHeads& heads : kPostQuantumHeads) {
    SCOPED_TRACE(heads.public_head);
    const KeyPair pair = GeneratePostQuantumKeys(heads.id);
    const std::string spki = webcrypto::ExportKeyAs(
        webcrypto::kWebCryptoKeyFormatSpki, pair.public_key);
    const std::string pkcs8 = webcrypto::ExportKeyAs(
        webcrypto::kWebCryptoKeyFormatPkcs8, pair.private_key);
    EXPECT_EQ(WithData(heads.public_head, spki), Write(pair.public_key));
    EXPECT_EQ(WithData(heads.private_head, pkcs8), Write(pair.private_key));
    for (const webcrypto::WebCryptoKey& key :
         {pair.public_key, pair.private_key}) {
      const std::string hex = Write(key);
      const std::vector<uint8_t> bytes = Bytes(hex);
      const std::optional<webcrypto::WebCryptoKey> read = Read(bytes);
      ASSERT_TRUE(read.has_value());
      EXPECT_EQ(hex, Write(*read));
      EXPECT_EQ(heads.id, read->Algorithm().Id());
      EXPECT_EQ(key.GetType(), read->GetType());
      EXPECT_EQ(key.Usages(), read->Usages());
      EXPECT_TRUE(read->Extractable());

      for (size_t size = 0; size < bytes.size(); ++size) {
        const std::vector<uint8_t> cut =
            base::ToVector(base::span(bytes).first(size));
        EXPECT_FALSE(Read(cut).has_value());
      }
      // The head and the size of the data with each value.
      for (size_t position = 0; position < 8; ++position) {
        for (int value = 0; value < 256; ++value) {
          std::vector<uint8_t> altered = bytes;
          altered[position] = static_cast<uint8_t>(value);
          const std::optional<webcrypto::WebCryptoKey> other = Read(altered);
          if (!other) {
            continue;
          }
          const std::string written = Write(*other);
          const std::optional<webcrypto::WebCryptoKey> again =
              Read(Bytes(written));
          SCOPED_TRACE(base::HexEncode(base::span(altered).first(8u)));
          ASSERT_TRUE(again.has_value());
          EXPECT_EQ(written, Write(*again));
        }
      }
    }
  }
}

TEST(CryptoKeySerializationTest, RefusesAlteredPostQuantumKeys) {
  const ScriptContext context;
  const KeyPair ml_dsa =
      GeneratePostQuantumKeys(webcrypto::kWebCryptoAlgorithmIdMlDsa44);
  const KeyPair ml_kem =
      GeneratePostQuantumKeys(webcrypto::kWebCryptoAlgorithmIdMlKem768);
  const std::string dsa_spki = webcrypto::ExportKeyAs(
      webcrypto::kWebCryptoKeyFormatSpki, ml_dsa.public_key);
  const std::string dsa_pkcs8 = webcrypto::ExportKeyAs(
      webcrypto::kWebCryptoKeyFormatPkcs8, ml_dsa.private_key);
  const std::string kem_spki = webcrypto::ExportKeyAs(
      webcrypto::kWebCryptoKeyFormatSpki, ml_kem.public_key);
  const std::string kem_pkcs8 = webcrypto::ExportKeyAs(
      webcrypto::kWebCryptoKeyFormatPkcs8, ml_kem.private_key);
  const std::string kem_raw = webcrypto::ExportKeyAs(
      webcrypto::kWebCryptoKeyFormatRawPublic, ml_kem.public_key);
  struct Case {
    std::string_view what;
    std::string_view head;
    std::string_view data;
  };
  const Case cases[] = {
      {"an ML-DSA-44 key under the sub tag without a type", "061511", dsa_spki},
      {"a secret ML-DSA-44 key", "09150311", dsa_spki},
      {"a public ML-DSA-44 key of a private one's data", "09150111", dsa_pkcs8},
      {"a private ML-DSA-44 key of a public one's data", "09150209", dsa_spki},
      {"a public ML-DSA-44 key that signs", "09150109", dsa_spki},
      {"a private ML-DSA-44 key that verifies", "09150211", dsa_pkcs8},
      {"an ML-DSA-65 key with the data of an ML-DSA-44 one", "09160111",
       dsa_spki},
      {"a private ML-DSA-65 key with the data of an ML-DSA-44 one", "09160209",
       dsa_pkcs8},
      {"an ML-DSA-44 key with the data of an EC one", "09150111", kEcSpki},
      {"an ML-DSA-44 key with 32 bytes of data", "09150209", kData32},

      {"a secret ML-KEM-768 key", "091803810C", kem_spki},
      {"a public ML-KEM-768 key of a private one's data", "091801810C",
       kem_pkcs8},
      {"a private ML-KEM-768 key of a public one's data", "0918028130",
       kem_spki},
      {"a public ML-KEM-768 key that decapsulates", "0918018130", kem_spki},
      {"a private ML-KEM-768 key that encapsulates", "091802810C", kem_pkcs8},
      {"an ML-KEM-1024 key with the data of an ML-KEM-768 one", "091901810C",
       kem_spki},
      {"an ML-KEM-768 key with the data of an ML-DSA-44 one", "091801810C",
       dsa_spki},
      {"an ML-KEM-768 key with its raw bytes", "091801810C", kem_raw},
      {"an MLKEM768-X25519 key with the data of an ML-KEM-768 one",
       "091A01810C", kem_spki},
  };
  for (const Case& test_case : cases) {
    SCOPED_TRACE(test_case.what);
    EXPECT_FALSE(Reads(WithData(test_case.head, test_case.data)));
  }
}

// Blink writes an MLKEM768-X25519 key with the number of ML-KEM-1024, whose
// data it is not, so its own bytes read as no key. Those with its number, which
// nothing writes, do read.
TEST(CryptoKeySerializationTest, LosesAnMlKem768X25519Key) {
  const ScriptContext context;
  const KeyPair pair =
      GeneratePostQuantumKeys(webcrypto::kWebCryptoAlgorithmIdMlKem768X25519);
  const std::string raw = webcrypto::ExportKeyAs(
      webcrypto::kWebCryptoKeyFormatRawPublic, pair.public_key);
  const std::string seed = webcrypto::ExportKeyAs(
      webcrypto::kWebCryptoKeyFormatRawSeed, pair.private_key);
  EXPECT_EQ(WithData("091901810C", raw), Write(pair.public_key));
  EXPECT_EQ(WithData("0919028130", seed), Write(pair.private_key));
  EXPECT_FALSE(Reads(Write(pair.public_key)));
  EXPECT_FALSE(Reads(Write(pair.private_key)));

  const std::optional<webcrypto::WebCryptoKey> public_key =
      Read(Bytes(WithData("091A01810C", raw)));
  ASSERT_TRUE(public_key.has_value());
  EXPECT_EQ(webcrypto::kWebCryptoAlgorithmIdMlKem768X25519,
            public_key->Algorithm().Id());
  EXPECT_EQ(raw, webcrypto::ExportKeyAs(webcrypto::kWebCryptoKeyFormatRawPublic,
                                        *public_key));
  const std::optional<webcrypto::WebCryptoKey> private_key =
      Read(Bytes(WithData("091A028130", seed)));
  ASSERT_TRUE(private_key.has_value());
  EXPECT_EQ(seed, webcrypto::ExportKeyAs(webcrypto::kWebCryptoKeyFormatRawSeed,
                                         *private_key));
}

// Each byte of each key in turn with each value: what reads is a whole key,
// whose own bytes read again.
TEST(CryptoKeySerializationTest, ReadsAWholeKeyOrNoneFromAnyByte) {
  const ScriptContext context;
  for (const std::string& hex : KeysOfEachKind()) {
    const std::vector<uint8_t> bytes = Bytes(hex);
    for (size_t position = 0; position < bytes.size(); ++position) {
      for (int value = 0; value < 256; ++value) {
        std::vector<uint8_t> altered = bytes;
        altered[position] = static_cast<uint8_t>(value);
        const std::optional<webcrypto::WebCryptoKey> key = Read(altered);
        if (!key) {
          continue;
        }
        const std::string written = Write(*key);
        const std::optional<webcrypto::WebCryptoKey> again =
            Read(Bytes(written));
        SCOPED_TRACE(base::HexEncode(altered));
        ASSERT_TRUE(again.has_value());
        EXPECT_EQ(written, Write(*again));
      }
    }
  }
}

// A script can make an HMAC key of a length that is not of whole bytes. Chrome
// writes the length without the last bits, which then is not the data's.
TEST(CryptoKeySerializationTest, LosesAnHmacKeyOfBrokenBytes) {
  const ScriptContext context;
  const std::string written = Write(
      MakeKey(webcrypto::WebCryptoKeyAlgorithm::CreateHmac(
                  webcrypto::kWebCryptoAlgorithmIdSha256, 12),
              /*extractable=*/true, webcrypto::kWebCryptoKeyUsageSign, "AAB0"));
  EXPECT_EQ("0201060902AAB0", written);
  EXPECT_FALSE(Reads(written));
}

}  // namespace mitto
