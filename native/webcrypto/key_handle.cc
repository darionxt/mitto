// Copyright 2014 The Chromium Authors
// Copyright 2015 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: components/webcrypto/blink_key_handle.cc

#include "mitto/webcrypto/key_handle.h"

#include <memory>
#include <utility>

#include "base/check_op.h"
#include "third_party/boringssl/src/include/openssl/evp.h"

namespace mitto::webcrypto {

namespace {

class SymKey;
class AsymKey;

// Base class for wrapping OpenSSL keys in a type that can be passed to the DOM
// (WebCryptoKeyHandle).
class Key : public WebCryptoKeyHandle {
 public:
  // Helpers to add some safety to casting.
  virtual SymKey* AsSymKey() { return nullptr; }
  virtual AsymKey* AsAsymKey() { return nullptr; }
};

class SymKey : public Key {
 public:
  explicit SymKey(base::span<const uint8_t> raw_key_data)
      : raw_key_data_(raw_key_data.begin(), raw_key_data.end()) {}

  SymKey(const SymKey&) = delete;
  SymKey& operator=(const SymKey&) = delete;

  SymKey* AsSymKey() override { return this; }

  const std::vector<uint8_t>& raw_key_data() const { return raw_key_data_; }

 private:
  std::vector<uint8_t> raw_key_data_;
};

class AsymKey : public Key {
 public:
  // After construction the |pkey| should NOT be mutated.
  explicit AsymKey(bssl::UniquePtr<EVP_PKEY> pkey) : pkey_(std::move(pkey)) {}

  AsymKey(const AsymKey&) = delete;
  AsymKey& operator=(const AsymKey&) = delete;

  AsymKey* AsAsymKey() override { return this; }

  // The caller should NOT mutate this EVP_PKEY.
  EVP_PKEY* pkey() { return pkey_.get(); }

 private:
  bssl::UniquePtr<EVP_PKEY> pkey_;
};

Key* GetKey(const WebCryptoKey& key) {
  return static_cast<Key*>(key.Handle());
}

}  // namespace

const std::vector<uint8_t>& GetSymmetricKeyData(const WebCryptoKey& key) {
  DCHECK_EQ(kWebCryptoKeyTypeSecret, key.GetType());
  return GetKey(key)->AsSymKey()->raw_key_data();
}

EVP_PKEY* GetEVP_PKEY(const WebCryptoKey& key) {
  DCHECK_NE(kWebCryptoKeyTypeSecret, key.GetType());
  return GetKey(key)->AsAsymKey()->pkey();
}

std::unique_ptr<WebCryptoKeyHandle> CreateSymmetricKeyHandle(
    base::span<const uint8_t> key_bytes) {
  return std::make_unique<SymKey>(key_bytes);
}

std::unique_ptr<WebCryptoKeyHandle> CreateAsymmetricKeyHandle(
    bssl::UniquePtr<EVP_PKEY> pkey) {
  return std::make_unique<AsymKey>(std::move(pkey));
}

}  // namespace mitto::webcrypto
