// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: components/webcrypto/status.cc

#include "mitto/webcrypto/status.h"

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

Status Status::ErrorUnsupported() {
  return Status(kWebCryptoErrorTypeNotSupported,
                "The requested operation is unsupported");
}

Status Status::ErrorUnexpected() {
  return Status(kWebCryptoErrorTypeOperation,
                "Something unexpected happened...");
}

Status::Status(WebCryptoErrorType error_type,
               std::string_view error_details_utf8)
    : error_type_(error_type), error_details_(error_details_utf8) {}

Status::Status(Type type) : type_(type) {}

}  // namespace mitto::webcrypto
