// Copyright 2026 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: components/webcrypto/encapsulate_result.h

#ifndef MITTO_WEBCRYPTO_ENCAPSULATE_RESULT_H_
#define MITTO_WEBCRYPTO_ENCAPSULATE_RESULT_H_

#include <stdint.h>

#include <vector>

#include "mitto/webcrypto/web_crypto_key.h"

namespace mitto::webcrypto {

class WebCryptoResult;

// This is the result object when performing key encapsulation.
class EncapsulateKeyResult {
 public:
  EncapsulateKeyResult();
  ~EncapsulateKeyResult();

  bool IsNull() const;

  const WebCryptoKey& shared_key() const;
  const std::vector<uint8_t>& ciphertext() const;

  void Assign(const WebCryptoKey& shared_key, std::vector<uint8_t> ciphertext);

  // Sends the results to the DOM's result. Should not be called for "null"
  // results.
  void Complete(WebCryptoResult* out) const;

 private:
  bool is_null_ = true;

  WebCryptoKey shared_key_;
  std::vector<uint8_t> ciphertext_;
};

// This is the result object when performing bits encapsulation.
class EncapsulateBitsResult {
 public:
  EncapsulateBitsResult();
  ~EncapsulateBitsResult();

  bool IsNull() const;

  const std::vector<uint8_t>& shared_bits() const;
  const std::vector<uint8_t>& ciphertext() const;

  void Assign(std::vector<uint8_t> shared_bits,
              std::vector<uint8_t> ciphertext);

  // Sends the results to the DOM's result. Should not be called for "null"
  // results.
  void Complete(WebCryptoResult* out) const;

 private:
  bool is_null_ = true;

  std::vector<uint8_t> shared_bits_;
  std::vector<uint8_t> ciphertext_;
};

}  // namespace mitto::webcrypto

#endif  // MITTO_WEBCRYPTO_ENCAPSULATE_RESULT_H_
