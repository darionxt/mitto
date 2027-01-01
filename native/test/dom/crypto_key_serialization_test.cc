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
#include "mitto/webcrypto/key_handle.h"
#include "mitto/webcrypto/web_crypto_algorithm.h"
#include "mitto/webcrypto/web_crypto_key.h"
#include "mitto/webcrypto/web_crypto_key_algorithm.h"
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

// The params and usages of `head` with the 16 or 32 bytes of `data`.
std::string WithData(std::string_view head, std::string_view data) {
  return base::StrCat({head, data.size() == 32 ? "10" : "20", data});
}

// The keys above, each with data of its length.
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
  for (const std::string& hex : KeysOfEachKind()) {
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

// Whole keys of the algorithms that the Runtime does not have yet read as none,
// not as keys that nothing can use.
TEST(CryptoKeySerializationTest, RefusesKeysOfOtherAlgorithms) {
  const ScriptContext context;
  const std::string data = base::StrCat({"10", kData16});
  // RSASSA-PKCS1-v1_5, public, 2048 bits, 65537, SHA-256, verify.
  EXPECT_FALSE(Reads(
      base::StrCat({"04", "03", "01", "8010", "03010001", "06", "10", data})));
  // ECDSA, private, P-256, sign.
  EXPECT_FALSE(Reads(base::StrCat({"05", "0E", "02", "01", "08", data})));
  // Ed25519, private, sign.
  EXPECT_FALSE(Reads(base::StrCat({"07", "12", "02", "08", data})));
  // X25519, private, deriveBits.
  EXPECT_FALSE(Reads(base::StrCat({"08", "13", "02", "8002", data})));
  // ML-DSA-44, private, sign.
  EXPECT_FALSE(Reads(base::StrCat({"09", "15", "02", "08", data})));
  // ML-KEM-768, private, decapsulateBits.
  EXPECT_FALSE(Reads(base::StrCat({"09", "18", "02", "8020", data})));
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
