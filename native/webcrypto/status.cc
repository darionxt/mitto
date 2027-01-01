// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: components/webcrypto/status.cc

#include "mitto/webcrypto/status.h"

#include "base/numerics/safe_conversions.h"
#include "base/strings/strcat.h"
#include "base/strings/stringprintf.h"

namespace mitto::webcrypto {

Status::Status() = default;

Status::Status(const Status&) = default;

Status& Status::operator=(const Status&) = default;

Status::~Status() = default;

bool Status::IsError() const {
  return type_ == TYPE_ERROR;
}

bool Status::IsSuccess() const {
  return type_ == TYPE_SUCCESS;
}

Status Status::Success() {
  return Status(TYPE_SUCCESS);
}

Status Status::OperationError() {
  return Status(kWebCryptoErrorTypeOperation, "");
}

Status Status::DataError() {
  return Status(kWebCryptoErrorTypeData, "");
}

Status Status::ErrorJwkNotDictionary() {
  return Status(kWebCryptoErrorTypeData,
                "JWK input could not be parsed to a JSON dictionary");
}

Status Status::ErrorJwkMemberMissing(std::string_view member_name) {
  return Status(kWebCryptoErrorTypeData,
                base::StrCat({"The required JWK member \"", member_name,
                              "\" was missing"}));
}

Status Status::ErrorJwkMemberWrongType(std::string_view member_name,
                                       std::string_view expected_type) {
  return Status(kWebCryptoErrorTypeData,
                base::StrCat({"The JWK member \"", member_name, "\" must be a ",
                              expected_type}));
}

Status Status::ErrorJwkBase64Decode(std::string_view member_name) {
  return Status(
      kWebCryptoErrorTypeData,
      base::StrCat({"The JWK member \"", member_name,
                    "\" could not be base64url decoded or contained padding"}));
}

Status Status::ErrorJwkExtInconsistent() {
  return Status(
      kWebCryptoErrorTypeData,
      "The \"ext\" member of the JWK dictionary is inconsistent what that "
      "specified by the Web Crypto call");
}

Status Status::ErrorJwkAlgorithmInconsistent() {
  return Status(kWebCryptoErrorTypeData,
                "The JWK \"alg\" member was inconsistent with that specified "
                "by the Web Crypto call");
}

Status Status::ErrorJwkUnrecognizedUse() {
  return Status(kWebCryptoErrorTypeData,
                "The JWK \"use\" member could not be parsed");
}

Status Status::ErrorJwkUseInconsistent() {
  return Status(kWebCryptoErrorTypeData,
                "The JWK \"use\" member was inconsistent with that specified "
                "by the Web Crypto call. The JWK usage must be a superset of "
                "those requested");
}

Status Status::ErrorJwkKeyopsInconsistent() {
  return Status(kWebCryptoErrorTypeData,
                "The JWK \"key_ops\" member was inconsistent with that "
                "specified by the Web Crypto call. The JWK usage must be a "
                "superset of those requested");
}

Status Status::ErrorJwkUseAndKeyopsInconsistent() {
  return Status(kWebCryptoErrorTypeData,
                "The JWK \"use\" and \"key_ops\" properties were both found "
                "but are inconsistent with each other.");
}

Status Status::ErrorJwkUnexpectedKty(std::string_view expected) {
  return Status(
      kWebCryptoErrorTypeData,
      base::StrCat({"The JWK \"kty\" member was not \"", expected, "\""}));
}

Status Status::ErrorJwkIncorrectKeyLength() {
  return Status(kWebCryptoErrorTypeData,
                "The JWK \"k\" member did not include the right length "
                "of key data for the given algorithm.");
}

Status Status::ErrorJwkEmptyBigInteger(std::string_view member_name) {
  return Status(
      kWebCryptoErrorTypeData,
      base::StrCat({"The JWK \"", member_name, "\" member was empty."}));
}

Status Status::ErrorJwkBigIntegerHasLeadingZero(std::string_view member_name) {
  return Status(kWebCryptoErrorTypeData,
                base::StrCat({"The JWK \"", member_name,
                              "\" member contained a leading zero."}));
}

Status Status::ErrorJwkDuplicateKeyOps() {
  return Status(kWebCryptoErrorTypeData,
                "The \"key_ops\" member of the JWK dictionary contains "
                "duplicate usages.");
}

Status Status::ErrorUnsupportedImportKeyFormat() {
  return Status(kWebCryptoErrorTypeNotSupported,
                "Unsupported import key format for algorithm");
}

Status Status::ErrorUnsupportedExportKeyFormat() {
  return Status(kWebCryptoErrorTypeNotSupported,
                "Unsupported export key format for algorithm");
}

Status Status::ErrorImportAesKeyLength() {
  return Status(kWebCryptoErrorTypeData,
                "AES key data must be 128 or 256 bits");
}

Status Status::ErrorGetAesKeyLength() {
  return Status(kWebCryptoErrorTypeOperation,
                "AES key length must be 128 or 256 bits");
}

Status Status::ErrorGenerateAesKeyLength() {
  return Status(kWebCryptoErrorTypeOperation,
                "AES key length must be 128 or 256 bits");
}

Status Status::ErrorAes192BitUnsupported() {
  return Status(kWebCryptoErrorTypeOperation,
                "192-bit AES keys are not supported");
}

Status Status::ErrorUnexpectedKeyType() {
  return Status(kWebCryptoErrorTypeInvalidAccess,
                "The key is not of the expected type");
}

Status Status::ErrorIncorrectSizeAesCbcIv() {
  return Status(kWebCryptoErrorTypeOperation,
                "The \"iv\" has an unexpected length -- must be 16 bytes");
}

Status Status::ErrorIncorrectSizeAesCtrCounter() {
  return Status(kWebCryptoErrorTypeOperation,
                "The \"counter\" has an unexpected length -- must be 16 bytes");
}

Status Status::ErrorInvalidAesCtrCounterLength() {
  return Status(kWebCryptoErrorTypeOperation,
                "The \"length\" member must be >= 1 and <= 128");
}

Status Status::ErrorAesCtrInputTooLongCounterRepeated() {
  return Status(kWebCryptoErrorTypeData,
                "The input is too large for the counter length.");
}

Status Status::ErrorImportEd25519KeyLength() {
  return Status(kWebCryptoErrorTypeData, "Ed25519 key data must be 256 bits");
}

Status Status::ErrorX25519WrongAlgorithm() {
  return Status(kWebCryptoErrorTypeInvalidAccess,
                "The algorithm for X25519 key derivation must be X25519");
}

Status Status::ErrorX25519PublicKeyWrongType() {
  return Status(
      kWebCryptoErrorTypeInvalidAccess,
      "The public parameter for X25519 key derivation is not a public key");
}

Status Status::ErrorX25519PublicKeyWrongAlgorithm() {
  return Status(
      kWebCryptoErrorTypeInvalidAccess,
      "The public parameter for X25519 key derivation must be for X25519");
}

Status Status::ErrorImportX25519KeyLength() {
  return Status(kWebCryptoErrorTypeData, "X25519 key data must be 256 bits");
}

Status Status::ErrorDataTooLarge() {
  return Status(kWebCryptoErrorTypeOperation, "The provided data is too large");
}

Status Status::ErrorDataTooSmall() {
  return Status(kWebCryptoErrorTypeOperation, "The provided data is too small");
}

Status Status::ErrorUnsupported() {
  return ErrorUnsupported("The requested operation is unsupported");
}

Status Status::ErrorUnsupported(std::string_view message) {
  return Status(kWebCryptoErrorTypeNotSupported, message);
}

Status Status::ErrorUnexpected() {
  return Status(kWebCryptoErrorTypeOperation,
                "Something unexpected happened...");
}

Status Status::ErrorInvalidAesGcmTagLength() {
  return Status(
      kWebCryptoErrorTypeOperation,
      "The tag length is invalid: Must be 32, 64, 96, 104, 112, 120, or 128 "
      "bits");
}

Status Status::ErrorInvalidAesKwDataLength() {
  return Status(kWebCryptoErrorTypeData,
                "The AES-KW input data length is invalid: not a multiple of 8 "
                "bytes");
}

Status Status::ErrorGenerateKeyPublicExponent() {
  return Status(kWebCryptoErrorTypeOperation,
                "The \"publicExponent\" must be either 3 or 65537");
}

Status Status::ErrorGenerateRsaUnsupportedModulus() {
  return Status(kWebCryptoErrorTypeOperation,
                "The modulus length must be a multiple of 8 bits and >= 256 "
                "and <= 8192");
}

Status Status::ErrorKeyNotExtractable() {
  return Status(kWebCryptoErrorTypeInvalidAccess,
                "They key is not extractable");
}

Status Status::ErrorGenerateHmacKeyLengthZero() {
  return Status(kWebCryptoErrorTypeOperation,
                "HMAC key length must not be zero");
}

Status Status::ErrorHmacImportEmptyKey() {
  return Status(kWebCryptoErrorTypeData, "HMAC key data must not be empty");
}

Status Status::ErrorGetHmacKeyLengthZero() {
  return Status(kWebCryptoErrorTypeType, "HMAC key length must not be zero");
}

Status Status::ErrorHmacImportBadLength() {
  return Status(
      kWebCryptoErrorTypeData,
      "The optional HMAC key length must be shorter than the key data, and by "
      "no more than 7 bits.");
}

Status Status::ErrorCreateKeyBadUsages() {
  return Status(kWebCryptoErrorTypeSyntax,
                "Cannot create a key using the specified key usages.");
}

Status Status::ErrorCreateKeyEmptyUsages() {
  return Status(kWebCryptoErrorTypeSyntax,
                "Usages cannot be empty when creating a key.");
}

Status Status::ErrorImportedEcKeyIncorrectCurve() {
  return Status(
      kWebCryptoErrorTypeData,
      "The imported EC key specifies a different curve than requested");
}

Status Status::ErrorJwkIncorrectCrv() {
  return Status(
      kWebCryptoErrorTypeData,
      "The JWK's \"crv\" member specifies a different curve than requested");
}

Status Status::ErrorEcKeyInvalid() {
  return Status(kWebCryptoErrorTypeData, "The imported EC key is invalid");
}

Status Status::JwkOctetStringWrongLength(std::string_view member_name,
                                         size_t expected_length,
                                         size_t actual_length) {
  return Status(
      kWebCryptoErrorTypeData,
      base::StringPrintf("The JWK's \"%.*s\" member defines an octet string of "
                         "length %zu bytes but should be %zu",
                         base::checked_cast<int>(member_name.size()),
                         member_name.data(), actual_length, expected_length));
}

Status Status::ErrorEcdhPublicKeyWrongType() {
  return Status(
      kWebCryptoErrorTypeInvalidAccess,
      "The public parameter for ECDH key derivation is not a public EC key");
}

Status Status::ErrorEcdhPublicKeyWrongAlgorithm() {
  return Status(
      kWebCryptoErrorTypeInvalidAccess,
      "The public parameter for ECDH key derivation must be for ECDH");
}

Status Status::ErrorEcdhCurveMismatch() {
  return Status(kWebCryptoErrorTypeInvalidAccess,
                "The public parameter for ECDH key derivation is for a "
                "different named curve");
}

Status Status::ErrorEcdhLengthTooBig(unsigned int max_length_bits) {
  return Status(kWebCryptoErrorTypeOperation,
                base::StringPrintf(
                    "Length specified for ECDH key derivation is too large. "
                    "Maximum allowed is %u bits",
                    max_length_bits));
}

Status Status::ErrorHkdfLengthTooLong() {
  return Status(kWebCryptoErrorTypeOperation,
                "The length provided for HKDF is too large.");
}

Status Status::ErrorHkdfLengthNotWholeByte() {
  return Status(kWebCryptoErrorTypeOperation,
                "The length provided for HKDF is not a multiple of 8 bits.");
}

Status Status::ErrorHkdfDeriveBitsLengthNotSpecified() {
  return Status(kWebCryptoErrorTypeOperation,
                "No length was specified for the HKDF Derive Bits operation.");
}

Status Status::ErrorPbkdf2InvalidLength() {
  return Status(
      kWebCryptoErrorTypeOperation,
      "Length for PBKDF2 key derivation must be a multiple of 8 bits.");
}

Status Status::ErrorPbkdf2DeriveBitsLengthNotSpecified() {
  return Status(
      kWebCryptoErrorTypeOperation,
      "No length was specified for the PBKDF2 Derive Bits operation.");
}

Status Status::ErrorPbkdf2Iterations0() {
  return Status(kWebCryptoErrorTypeOperation, "PBKDF2 requires iterations > 0");
}

Status Status::ErrorImportExtractableKdfKey() {
  return Status(kWebCryptoErrorTypeSyntax,
                "KDF keys must set extractable=false");
}

Status Status::ErrorX25519LengthTooLong() {
  return Status(kWebCryptoErrorTypeOperation,
                "The length provided for X25519 is too large.");
}

Status Status::ErrorIncorrectSizeChaCha20Poly1305Iv() {
  return Status(kWebCryptoErrorTypeOperation,
                "The \"iv\" has an unexpected length -- must be 16 bytes");
}

Status Status::ErrorInvalidChaCha20Poly1305TagLength() {
  return Status(kWebCryptoErrorTypeOperation,
                "The tag length is invalid: Must be 128 bits");
}

Status Status::ErrorImportChaCha20Poly1305KeyLength() {
  return Status(kWebCryptoErrorTypeData,
                "ChaCha20-Poly1305 key data must be 256 bits");
}

Status::Status(WebCryptoErrorType error_type,
               std::string_view error_details_utf8)
    : type_(TYPE_ERROR),
      error_type_(error_type),
      error_details_(error_details_utf8) {}

Status::Status(Type type) : type_(type) {}

}  // namespace mitto::webcrypto
