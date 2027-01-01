// Copyright (C) 2014 Google Inc. All rights reserved.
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
// Upstream: third_party/blink/renderer/platform/exported/web_crypto_key_algorithm.cc

#include "mitto/webcrypto/web_crypto_key_algorithm.h"

#include <memory>
#include <utility>

#include "base/check.h"
#include "base/memory/ref_counted.h"
#include "mitto/webcrypto/web_crypto_algorithm_params.h"

namespace mitto::webcrypto {

namespace {

WebCryptoAlgorithm CreateHash(WebCryptoAlgorithmId hash) {
  return WebCryptoAlgorithm(hash, nullptr);
}

}  // namespace

class WebCryptoKeyAlgorithmPrivate
    : public base::RefCountedThreadSafe<WebCryptoKeyAlgorithmPrivate> {
 public:
  WebCryptoKeyAlgorithmPrivate(
      WebCryptoAlgorithmId id,
      std::unique_ptr<WebCryptoKeyAlgorithmParams> params)
      : id(id), params(std::move(params)) {}

  const WebCryptoAlgorithmId id;
  const std::unique_ptr<const WebCryptoKeyAlgorithmParams> params;

 private:
  friend class base::RefCountedThreadSafe<WebCryptoKeyAlgorithmPrivate>;
  ~WebCryptoKeyAlgorithmPrivate() = default;
};

WebCryptoKeyAlgorithm::WebCryptoKeyAlgorithm() = default;

WebCryptoKeyAlgorithm::WebCryptoKeyAlgorithm(
    WebCryptoAlgorithmId id,
    std::unique_ptr<WebCryptoKeyAlgorithmParams> params)
    : private_(base::MakeRefCounted<WebCryptoKeyAlgorithmPrivate>(
          id,
          std::move(params))) {}

WebCryptoKeyAlgorithm::WebCryptoKeyAlgorithm(const WebCryptoKeyAlgorithm&) =
    default;

WebCryptoKeyAlgorithm& WebCryptoKeyAlgorithm::operator=(
    const WebCryptoKeyAlgorithm&) = default;

WebCryptoKeyAlgorithm::~WebCryptoKeyAlgorithm() = default;

WebCryptoKeyAlgorithm WebCryptoKeyAlgorithm::CreateAes(
    WebCryptoAlgorithmId id,
    uint16_t key_length_bits) {
  if (key_length_bits != 128 && key_length_bits != 192 &&
      key_length_bits != 256) {
    return WebCryptoKeyAlgorithm();
  }
  return WebCryptoKeyAlgorithm(
      id, std::make_unique<WebCryptoAesKeyAlgorithmParams>(key_length_bits));
}

WebCryptoKeyAlgorithm WebCryptoKeyAlgorithm::CreateHmac(
    WebCryptoAlgorithmId hash,
    unsigned key_length_bits) {
  if (!WebCryptoAlgorithm::IsHash(hash)) {
    return WebCryptoKeyAlgorithm();
  }
  return WebCryptoKeyAlgorithm(
      kWebCryptoAlgorithmIdHmac,
      std::make_unique<WebCryptoHmacKeyAlgorithmParams>(CreateHash(hash),
                                                        key_length_bits));
}

WebCryptoKeyAlgorithm WebCryptoKeyAlgorithm::CreateRsaHashed(
    WebCryptoAlgorithmId id,
    unsigned modulus_length_bits,
    base::span<const uint8_t> public_exponent,
    WebCryptoAlgorithmId hash) {
  if (!WebCryptoAlgorithm::IsHash(hash)) {
    return WebCryptoKeyAlgorithm();
  }
  return WebCryptoKeyAlgorithm(
      id, std::make_unique<WebCryptoRsaHashedKeyAlgorithmParams>(
              modulus_length_bits, public_exponent, CreateHash(hash)));
}

WebCryptoKeyAlgorithm WebCryptoKeyAlgorithm::CreateEc(
    WebCryptoAlgorithmId id,
    WebCryptoNamedCurve named_curve) {
  return WebCryptoKeyAlgorithm(
      id, std::make_unique<WebCryptoEcKeyAlgorithmParams>(named_curve));
}

WebCryptoKeyAlgorithm WebCryptoKeyAlgorithm::CreateEd25519(
    WebCryptoAlgorithmId id) {
  return WebCryptoKeyAlgorithm(id, nullptr);
}

WebCryptoKeyAlgorithm WebCryptoKeyAlgorithm::CreateX25519(
    WebCryptoAlgorithmId id) {
  return WebCryptoKeyAlgorithm(id, nullptr);
}

WebCryptoKeyAlgorithm WebCryptoKeyAlgorithm::CreateWithoutParams(
    WebCryptoAlgorithmId id) {
  if (!WebCryptoAlgorithm::IsKdf(id) && !WebCryptoAlgorithm::IsMlDsa(id) &&
      !WebCryptoAlgorithm::IsMlKem(id) &&
      id != kWebCryptoAlgorithmIdChaCha20Poly1305 &&
      id != kWebCryptoAlgorithmIdMlKem768X25519) {
    return WebCryptoKeyAlgorithm();
  }
  return WebCryptoKeyAlgorithm(id, nullptr);
}

bool WebCryptoKeyAlgorithm::IsNull() const {
  return !private_;
}

WebCryptoAlgorithmId WebCryptoKeyAlgorithm::Id() const {
  DCHECK(!IsNull());
  return private_->id;
}

WebCryptoKeyAlgorithmParamsType WebCryptoKeyAlgorithm::ParamsType() const {
  DCHECK(!IsNull());
  if (!private_->params) {
    return kWebCryptoKeyAlgorithmParamsTypeNone;
  }
  return private_->params->GetType();
}

const WebCryptoAesKeyAlgorithmParams* WebCryptoKeyAlgorithm::AesParams() const {
  DCHECK(!IsNull());
  if (ParamsType() == kWebCryptoKeyAlgorithmParamsTypeAes) {
    return static_cast<const WebCryptoAesKeyAlgorithmParams*>(
        private_->params.get());
  }
  return nullptr;
}

const WebCryptoHmacKeyAlgorithmParams* WebCryptoKeyAlgorithm::HmacParams()
    const {
  DCHECK(!IsNull());
  if (ParamsType() == kWebCryptoKeyAlgorithmParamsTypeHmac) {
    return static_cast<const WebCryptoHmacKeyAlgorithmParams*>(
        private_->params.get());
  }
  return nullptr;
}

const WebCryptoRsaHashedKeyAlgorithmParams*
WebCryptoKeyAlgorithm::RsaHashedParams() const {
  DCHECK(!IsNull());
  if (ParamsType() == kWebCryptoKeyAlgorithmParamsTypeRsaHashed) {
    return static_cast<const WebCryptoRsaHashedKeyAlgorithmParams*>(
        private_->params.get());
  }
  return nullptr;
}

const WebCryptoEcKeyAlgorithmParams* WebCryptoKeyAlgorithm::EcParams() const {
  DCHECK(!IsNull());
  if (ParamsType() == kWebCryptoKeyAlgorithmParamsTypeEc) {
    return static_cast<const WebCryptoEcKeyAlgorithmParams*>(
        private_->params.get());
  }
  return nullptr;
}

void WebCryptoKeyAlgorithm::WriteToDictionary(
    WebCryptoKeyAlgorithmDictionary* dict) const {
  DCHECK(!IsNull());
  dict->SetString("name", WebCryptoAlgorithm::LookupAlgorithmInfo(Id())->name);
  if (private_->params) {
    private_->params->WriteToDictionary(dict);
  }
}

}  // namespace mitto::webcrypto
