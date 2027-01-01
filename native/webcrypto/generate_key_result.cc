// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: components/webcrypto/generate_key_result.cc

#include "mitto/webcrypto/generate_key_result.h"

#include "base/check_op.h"
#include "base/notreached.h"
#include "mitto/webcrypto/web_crypto_result.h"

namespace mitto::webcrypto {

GenerateKeyResult::GenerateKeyResult() : type_(TYPE_NULL) {}

GenerateKeyResult::Type GenerateKeyResult::type() const {
  return type_;
}

const WebCryptoKey& GenerateKeyResult::secret_key() const {
  DCHECK_EQ(TYPE_SECRET_KEY, type_);
  return secret_key_;
}

void GenerateKeyResult::AssignSecretKey(const WebCryptoKey& key) {
  type_ = TYPE_SECRET_KEY;
  secret_key_ = key;
}

void GenerateKeyResult::Complete(WebCryptoResult* out) const {
  switch (type_) {
    case TYPE_NULL:
      NOTREACHED();
    case TYPE_SECRET_KEY:
      out->CompleteWithKey(secret_key());
      break;
  }
}

}  // namespace mitto::webcrypto
