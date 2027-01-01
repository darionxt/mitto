// Copyright 2014 The Chromium Authors
// Copyright 2015 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: components/webcrypto/blink_key_handle.cc

#include "mitto/webcrypto/key_handle.h"

#include "base/check_op.h"

namespace mitto::webcrypto {

namespace {

class SymKey : public WebCryptoKeyHandle {
 public:
  explicit SymKey(base::span<const uint8_t> raw_key_data)
      : raw_key_data_(raw_key_data.begin(), raw_key_data.end()) {}

  SymKey(const SymKey&) = delete;
  SymKey& operator=(const SymKey&) = delete;

  const std::vector<uint8_t>& raw_key_data() const { return raw_key_data_; }

 private:
  std::vector<uint8_t> raw_key_data_;
};

}  // namespace

const std::vector<uint8_t>& GetSymmetricKeyData(const WebCryptoKey& key) {
  DCHECK_EQ(kWebCryptoKeyTypeSecret, key.GetType());
  return static_cast<const SymKey*>(key.Handle())->raw_key_data();
}

std::unique_ptr<WebCryptoKeyHandle> CreateSymmetricKeyHandle(
    base::span<const uint8_t> key_bytes) {
  return std::make_unique<SymKey>(key_bytes);
}

}  // namespace mitto::webcrypto
