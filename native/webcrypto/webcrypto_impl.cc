// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: components/webcrypto/webcrypto_impl.cc

#include "mitto/webcrypto/webcrypto_impl.h"

#include <limits.h>

#include "base/check.h"
#include "mitto/webcrypto/algorithm_dispatch.h"
#include "mitto/webcrypto/status.h"
#include "mitto/webcrypto/web_crypto_algorithm.h"
#include "mitto/webcrypto/web_crypto_result.h"

namespace mitto::webcrypto {

namespace {

void CompleteWithError(const Status& status, WebCryptoResult* result) {
  DCHECK(status.IsError());

  result->CompleteWithError(status.error_type(), status.error_details());
}

void CompleteWithBufferOrError(const Status& status,
                               const std::vector<uint8_t>& buffer,
                               WebCryptoResult* result) {
  if (status.IsError()) {
    CompleteWithError(status, result);
  } else if (buffer.size() > UINT_MAX) {
    // An ArrayBuffer of Blink's has a smaller range than std::vector<>, so
    // theoretically this could overflow.
    CompleteWithError(Status::ErrorUnexpected(), result);
  } else {
    result->CompleteWithBuffer(buffer);
  }
}

}  // namespace

// static
void WebCryptoImpl::Digest(const WebCryptoAlgorithm& algorithm,
                           const std::vector<uint8_t>& data,
                           WebCryptoResult result) {
  DCHECK(!algorithm.IsNull());
  if (result.Cancelled()) {
    return;
  }

  std::vector<uint8_t> buffer;
  const Status status = webcrypto::Digest(algorithm, data, &buffer);
  CompleteWithBufferOrError(status, buffer, &result);
}

}  // namespace mitto::webcrypto
