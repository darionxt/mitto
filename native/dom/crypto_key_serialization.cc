// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/dom/crypto_key_serialization.h"

#include <stddef.h>
#include <stdint.h>

#include <limits>
#include <vector>

#include "base/check_op.h"
#include "base/compiler_specific.h"
#include "base/containers/span.h"
#include "base/notreached.h"
#include "mitto/webcrypto/web_crypto_algorithm.h"
#include "mitto/webcrypto/web_crypto_key_algorithm.h"
#include "mitto/webcrypto/web_crypto_key_algorithm_params.h"
#include "mitto/webcrypto/webcrypto_impl.h"

namespace mitto {

namespace {

// The values of all of these are stored, so none may change.

enum CryptoKeySubTag : uint8_t {
  kAesKeyTag = 1,
  kHmacKeyTag = 2,
  // ID 3 was used by RsaKeyTag, while still behind experimental flag.
  kRsaHashedKeyTag = 4,
  kEcKeyTag = 5,
  // New algorithms with no params should use NoParamsWithKeyTypeKeyTag.
  kNoParamsKeyTag = 6,
  // kEd25519KeyTag and kX25519KeyTag are separate for historical reasons.
  kEd25519KeyTag = 7,
  kX25519KeyTag = 8,
  kNoParamsWithKeyTypeKeyTag = 9,
  // Maximum allowed value is 255
};

// CryptoKeyAlgorithmTag.
struct AlgorithmMapping {
  webcrypto::WebCryptoAlgorithmId id;
  uint32_t tag;
};

constexpr AlgorithmMapping kAlgorithmMappings[] = {
    {webcrypto::kWebCryptoAlgorithmIdAesCbc, 1},
    {webcrypto::kWebCryptoAlgorithmIdHmac, 2},
    {webcrypto::kWebCryptoAlgorithmIdRsaSsaPkcs1v1_5, 3},
    // ID 4 was used by RsaEs, while still behind experimental flag.
    {webcrypto::kWebCryptoAlgorithmIdSha1, 5},
    {webcrypto::kWebCryptoAlgorithmIdSha256, 6},
    {webcrypto::kWebCryptoAlgorithmIdSha384, 7},
    {webcrypto::kWebCryptoAlgorithmIdSha512, 8},
    {webcrypto::kWebCryptoAlgorithmIdAesGcm, 9},
    {webcrypto::kWebCryptoAlgorithmIdRsaOaep, 10},
    {webcrypto::kWebCryptoAlgorithmIdAesCtr, 11},
    {webcrypto::kWebCryptoAlgorithmIdAesKw, 12},
    {webcrypto::kWebCryptoAlgorithmIdRsaPss, 13},
    {webcrypto::kWebCryptoAlgorithmIdEcdsa, 14},
    {webcrypto::kWebCryptoAlgorithmIdEcdh, 15},
    {webcrypto::kWebCryptoAlgorithmIdHkdf, 16},
    {webcrypto::kWebCryptoAlgorithmIdPbkdf2, 17},
    {webcrypto::kWebCryptoAlgorithmIdEd25519, 18},
    {webcrypto::kWebCryptoAlgorithmIdX25519, 19},
    {webcrypto::kWebCryptoAlgorithmIdChaCha20Poly1305, 20},
    {webcrypto::kWebCryptoAlgorithmIdMlDsa44, 21},
    {webcrypto::kWebCryptoAlgorithmIdMlDsa65, 22},
    {webcrypto::kWebCryptoAlgorithmIdMlDsa87, 23},
    {webcrypto::kWebCryptoAlgorithmIdMlKem768, 24},
    {webcrypto::kWebCryptoAlgorithmIdMlKem1024, 25},
    {webcrypto::kWebCryptoAlgorithmIdMlKem768X25519, 26},
};

// CryptoKeyType.
struct KeyTypeMapping {
  webcrypto::WebCryptoKeyType type;
  uint32_t tag;
};

constexpr KeyTypeMapping kKeyTypeMappings[] = {
    {webcrypto::kWebCryptoKeyTypePublic, 1},
    {webcrypto::kWebCryptoKeyTypePrivate, 2},
    {webcrypto::kWebCryptoKeyTypeSecret, 3},
};

// NamedCurveTag.
struct NamedCurveMapping {
  webcrypto::WebCryptoNamedCurve curve;
  uint32_t tag;
};

constexpr NamedCurveMapping kNamedCurveMappings[] = {
    {webcrypto::kWebCryptoNamedCurveP256, 1},
    {webcrypto::kWebCryptoNamedCurveP384, 2},
    {webcrypto::kWebCryptoNamedCurveP521, 3},
};

// CryptoKeyUsage. Extractability is not a "usage" in the WebCryptoKeyUsages
// sense, however it fits conveniently into this bitfield.
constexpr uint32_t kExtractableUsage = 1 << 0;

struct UsageMapping {
  webcrypto::WebCryptoKeyUsage usage;
  uint32_t bit;
};

constexpr UsageMapping kUsageMappings[] = {
    {webcrypto::kWebCryptoKeyUsageEncrypt, 1 << 1},
    {webcrypto::kWebCryptoKeyUsageDecrypt, 1 << 2},
    {webcrypto::kWebCryptoKeyUsageSign, 1 << 3},
    {webcrypto::kWebCryptoKeyUsageVerify, 1 << 4},
    {webcrypto::kWebCryptoKeyUsageDeriveKey, 1 << 5},
    {webcrypto::kWebCryptoKeyUsageWrapKey, 1 << 6},
    {webcrypto::kWebCryptoKeyUsageUnwrapKey, 1 << 7},
    {webcrypto::kWebCryptoKeyUsageDeriveBits, 1 << 8},
    {webcrypto::kWebCryptoKeyUsageEncapsulateKey, 1 << 9},
    {webcrypto::kWebCryptoKeyUsageEncapsulateBits, 1 << 10},
    {webcrypto::kWebCryptoKeyUsageDecapsulateKey, 1 << 11},
    {webcrypto::kWebCryptoKeyUsageDecapsulateBits, 1 << 12},
};

// Reminder to update this when adding new key usages.
static_assert(webcrypto::kEndOfWebCryptoKeyUsage == (1 << 11) + 1,
              "update required when adding new key usages");

uint32_t AlgorithmIdForWireFormat(webcrypto::WebCryptoAlgorithmId id) {
  // Blink writes an MLKEM768-X25519 key as an ML-KEM-1024 one.
  if (id == webcrypto::kWebCryptoAlgorithmIdMlKem768X25519) {
    id = webcrypto::kWebCryptoAlgorithmIdMlKem1024;
  }
  for (const AlgorithmMapping& mapping : kAlgorithmMappings) {
    if (mapping.id == id) {
      return mapping.tag;
    }
  }
  NOTREACHED() << "Unknown algorithm ID " << id;
}

uint32_t KeyTypeForWireFormat(webcrypto::WebCryptoKeyType key_type) {
  for (const KeyTypeMapping& mapping : kKeyTypeMappings) {
    if (mapping.type == key_type) {
      return mapping.tag;
    }
  }
  NOTREACHED() << "Unknown key type " << key_type;
}

uint32_t NamedCurveForWireFormat(webcrypto::WebCryptoNamedCurve named_curve) {
  for (const NamedCurveMapping& mapping : kNamedCurveMappings) {
    if (mapping.curve == named_curve) {
      return mapping.tag;
    }
  }
  NOTREACHED() << "Unknown named curve " << named_curve;
}

uint32_t KeyUsagesForWireFormat(webcrypto::WebCryptoKeyUsageMask usages,
                                bool extractable) {
  uint32_t value = extractable ? kExtractableUsage : 0;
  for (const UsageMapping& mapping : kUsageMappings) {
    if (usages & mapping.usage) {
      value |= mapping.bit;
    }
  }
  return value;
}

bool ReadOneByte(v8::ValueDeserializer& deserializer, uint8_t* value) {
  const void* byte = nullptr;
  if (!deserializer.ReadRawBytes(1, &byte)) {
    return false;
  }
  *value = *static_cast<const uint8_t*>(byte);
  return true;
}

// A number of bytes and then the bytes, which V8 gives only if it has them.
bool ReadSizedBytes(v8::ValueDeserializer& deserializer,
                    base::span<const uint8_t>* bytes) {
  uint32_t size = 0;
  const void* data = nullptr;
  if (!deserializer.ReadUint32(&size) ||
      !deserializer.ReadRawBytes(size, &data)) {
    return false;
  }
  // SAFETY: ReadRawBytes() checked that the value has `size` bytes at `data`.
  *bytes = UNSAFE_BUFFERS(
      base::span(static_cast<const uint8_t*>(data), size_t{size}));
  return true;
}

bool ReadAlgorithmId(v8::ValueDeserializer& deserializer,
                     webcrypto::WebCryptoAlgorithmId* id) {
  uint32_t tag = 0;
  if (!deserializer.ReadUint32(&tag)) {
    return false;
  }
  for (const AlgorithmMapping& mapping : kAlgorithmMappings) {
    if (mapping.tag == tag) {
      *id = mapping.id;
      return true;
    }
  }
  return false;
}

bool ReadKeyType(v8::ValueDeserializer& deserializer,
                 webcrypto::WebCryptoKeyType* key_type) {
  uint32_t tag = 0;
  if (!deserializer.ReadUint32(&tag)) {
    return false;
  }
  for (const KeyTypeMapping& mapping : kKeyTypeMappings) {
    if (mapping.tag == tag) {
      *key_type = mapping.type;
      return true;
    }
  }
  return false;
}

bool ReadNamedCurve(v8::ValueDeserializer& deserializer,
                    webcrypto::WebCryptoNamedCurve* named_curve) {
  uint32_t tag = 0;
  if (!deserializer.ReadUint32(&tag)) {
    return false;
  }
  for (const NamedCurveMapping& mapping : kNamedCurveMappings) {
    if (mapping.tag == tag) {
      *named_curve = mapping.curve;
      return true;
    }
  }
  return false;
}

bool ReadKeyUsages(v8::ValueDeserializer& deserializer,
                   webcrypto::WebCryptoKeyUsageMask* usages,
                   bool* extractable) {
  uint32_t bits = 0;
  if (!deserializer.ReadUint32(&bits)) {
    return false;
  }
  *extractable = bits & kExtractableUsage;
  bits &= ~kExtractableUsage;
  *usages = 0;
  for (const UsageMapping& mapping : kUsageMappings) {
    if (bits & mapping.bit) {
      *usages |= mapping.usage;
      bits &= ~mapping.bit;
    }
  }
  // A bit that is left is no usage.
  return bits == 0;
}

// Reads the sub tag and the params, into a null algorithm for a tag or an
// algorithm that does not fit.
bool ReadKeyAlgorithm(v8::ValueDeserializer& deserializer,
                      webcrypto::WebCryptoKeyAlgorithm* algorithm,
                      webcrypto::WebCryptoKeyType* key_type) {
  uint8_t sub_tag = 0;
  if (!ReadOneByte(deserializer, &sub_tag)) {
    return false;
  }
  *key_type = webcrypto::kWebCryptoKeyTypeSecret;
  webcrypto::WebCryptoAlgorithmId id;
  switch (sub_tag) {
    case kAesKeyTag: {
      uint32_t length_bytes = 0;
      if (!ReadAlgorithmId(deserializer, &id) ||
          !deserializer.ReadUint32(&length_bytes) ||
          length_bytes > std::numeric_limits<uint16_t>::max() / 8u) {
        return false;
      }
      *algorithm =
          webcrypto::WebCryptoKeyAlgorithm::CreateAes(id, length_bytes * 8);
      break;
    }
    case kHmacKeyTag: {
      uint32_t length_bytes = 0;
      webcrypto::WebCryptoAlgorithmId hash;
      if (!deserializer.ReadUint32(&length_bytes) ||
          length_bytes > std::numeric_limits<unsigned>::max() / 8 ||
          !ReadAlgorithmId(deserializer, &hash)) {
        return false;
      }
      *algorithm =
          webcrypto::WebCryptoKeyAlgorithm::CreateHmac(hash, length_bytes * 8);
      break;
    }
    case kRsaHashedKeyTag: {
      uint32_t modulus_length_bits = 0;
      base::span<const uint8_t> public_exponent;
      webcrypto::WebCryptoAlgorithmId hash;
      if (!ReadAlgorithmId(deserializer, &id) ||
          !ReadKeyType(deserializer, key_type) ||
          !deserializer.ReadUint32(&modulus_length_bits) ||
          !ReadSizedBytes(deserializer, &public_exponent) ||
          !ReadAlgorithmId(deserializer, &hash)) {
        return false;
      }
      *algorithm = webcrypto::WebCryptoKeyAlgorithm::CreateRsaHashed(
          id, modulus_length_bits, public_exponent, hash);
      break;
    }
    case kEcKeyTag: {
      webcrypto::WebCryptoNamedCurve named_curve;
      if (!ReadAlgorithmId(deserializer, &id) ||
          !ReadKeyType(deserializer, key_type) ||
          !ReadNamedCurve(deserializer, &named_curve)) {
        return false;
      }
      *algorithm = webcrypto::WebCryptoKeyAlgorithm::CreateEc(id, named_curve);
      break;
    }
    case kEd25519KeyTag:
    case kX25519KeyTag:
      if (!ReadAlgorithmId(deserializer, &id) ||
          !ReadKeyType(deserializer, key_type)) {
        return false;
      }
      *algorithm = sub_tag == kEd25519KeyTag
                       ? webcrypto::WebCryptoKeyAlgorithm::CreateEd25519(id)
                       : webcrypto::WebCryptoKeyAlgorithm::CreateX25519(id);
      break;
    case kNoParamsKeyTag:
      if (!ReadAlgorithmId(deserializer, &id)) {
        return false;
      }
      *algorithm = webcrypto::WebCryptoKeyAlgorithm::CreateWithoutParams(id);
      break;
    case kNoParamsWithKeyTypeKeyTag:
      if (!ReadAlgorithmId(deserializer, &id) ||
          !ReadKeyType(deserializer, key_type)) {
        return false;
      }
      *algorithm = webcrypto::WebCryptoKeyAlgorithm::CreateWithoutParams(id);
      break;
  }
  return !algorithm->IsNull();
}

}  // namespace

bool WriteCryptoKey(v8::ValueSerializer& serializer,
                    const webcrypto::WebCryptoKey& key) {
  const auto write_sub_tag = [&serializer](uint8_t sub_tag) {
    serializer.WriteRawBytes(&sub_tag, 1);
  };

  // Write params.
  const webcrypto::WebCryptoKeyAlgorithm& algorithm = key.Algorithm();
  switch (algorithm.ParamsType()) {
    case webcrypto::kWebCryptoKeyAlgorithmParamsTypeAes: {
      const auto& params = *algorithm.AesParams();
      write_sub_tag(kAesKeyTag);
      serializer.WriteUint32(AlgorithmIdForWireFormat(algorithm.Id()));
      DCHECK_EQ(0, params.LengthBits() % 8);
      serializer.WriteUint32(params.LengthBits() / 8);
      break;
    }
    case webcrypto::kWebCryptoKeyAlgorithmParamsTypeHmac: {
      const auto& params = *algorithm.HmacParams();
      write_sub_tag(kHmacKeyTag);
      // Blink has a DCHECK here that the length is of whole bytes, but a
      // script can make a key whose length is not. Its last bits are lost, as
      // in Chrome, and its bytes read as no key.
      serializer.WriteUint32(params.LengthBits() / 8);
      serializer.WriteUint32(AlgorithmIdForWireFormat(params.GetHash().Id()));
      break;
    }
    case webcrypto::kWebCryptoKeyAlgorithmParamsTypeRsaHashed: {
      const auto& params = *algorithm.RsaHashedParams();
      write_sub_tag(kRsaHashedKeyTag);
      serializer.WriteUint32(AlgorithmIdForWireFormat(algorithm.Id()));
      serializer.WriteUint32(KeyTypeForWireFormat(key.GetType()));
      serializer.WriteUint32(params.ModulusLengthBits());

      if (params.PublicExponent().size() >
          std::numeric_limits<uint32_t>::max()) {
        return false;
      }
      serializer.WriteUint32(
          static_cast<uint32_t>(params.PublicExponent().size()));
      serializer.WriteRawBytes(params.PublicExponent().data(),
                               params.PublicExponent().size());
      serializer.WriteUint32(AlgorithmIdForWireFormat(params.GetHash().Id()));
      break;
    }
    case webcrypto::kWebCryptoKeyAlgorithmParamsTypeEc: {
      const auto& params = *algorithm.EcParams();
      write_sub_tag(kEcKeyTag);
      serializer.WriteUint32(AlgorithmIdForWireFormat(algorithm.Id()));
      serializer.WriteUint32(KeyTypeForWireFormat(key.GetType()));
      serializer.WriteUint32(NamedCurveForWireFormat(params.NamedCurve()));
      break;
    }
    case webcrypto::kWebCryptoKeyAlgorithmParamsTypeNone:
      // Ed25519, X25519, HKDF, and PBKDF2 are special-cased because they
      // pre-dated the kNoParamsWithKeyTypeKeyTag. New algorithms that have no
      // params for the key should use the default case.
      switch (algorithm.Id()) {
        case webcrypto::kWebCryptoAlgorithmIdEd25519:
        case webcrypto::kWebCryptoAlgorithmIdX25519:
          write_sub_tag(algorithm.Id() ==
                                webcrypto::kWebCryptoAlgorithmIdEd25519
                            ? kEd25519KeyTag
                            : kX25519KeyTag);
          serializer.WriteUint32(AlgorithmIdForWireFormat(algorithm.Id()));
          serializer.WriteUint32(KeyTypeForWireFormat(key.GetType()));
          break;
        case webcrypto::kWebCryptoAlgorithmIdHkdf:
        case webcrypto::kWebCryptoAlgorithmIdPbkdf2:
          write_sub_tag(kNoParamsKeyTag);
          serializer.WriteUint32(AlgorithmIdForWireFormat(algorithm.Id()));
          break;
        default:
          write_sub_tag(kNoParamsWithKeyTypeKeyTag);
          serializer.WriteUint32(AlgorithmIdForWireFormat(algorithm.Id()));
          serializer.WriteUint32(KeyTypeForWireFormat(key.GetType()));
          break;
      }
      break;
  }

  // Write key usages.
  serializer.WriteUint32(
      KeyUsagesForWireFormat(key.Usages(), key.Extractable()));

  // Write key data.
  std::vector<uint8_t> key_data;
  if (!webcrypto::WebCryptoImpl::SerializeKeyForClone(key, key_data) ||
      key_data.size() > std::numeric_limits<uint32_t>::max()) {
    return false;
  }
  serializer.WriteUint32(static_cast<uint32_t>(key_data.size()));
  serializer.WriteRawBytes(key_data.data(), key_data.size());
  return true;
}

std::optional<webcrypto::WebCryptoKey> ReadCryptoKey(
    v8::ValueDeserializer& deserializer) {
  webcrypto::WebCryptoKeyAlgorithm algorithm;
  webcrypto::WebCryptoKeyType key_type = webcrypto::kWebCryptoKeyTypeSecret;
  webcrypto::WebCryptoKeyUsageMask usages = 0;
  bool extractable = false;
  base::span<const uint8_t> key_data;
  webcrypto::WebCryptoKey key;
  if (!ReadKeyAlgorithm(deserializer, &algorithm, &key_type) ||
      !ReadKeyUsages(deserializer, &usages, &extractable) ||
      !ReadSizedBytes(deserializer, &key_data) ||
      !webcrypto::WebCryptoImpl::DeserializeKeyForClone(
          algorithm, key_type, extractable, usages, key_data, key)) {
    return std::nullopt;
  }
  return key;
}

}  // namespace mitto
