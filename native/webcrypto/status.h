// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// How an operation of the Web Cryptography API ended: with success, or with an
// error of the kind and with the message that Chrome's have. Each part of the
// algorithms brings the errors that it gives.
//
// Upstream: components/webcrypto/status.h

#ifndef MITTO_WEBCRYPTO_STATUS_H_
#define MITTO_WEBCRYPTO_STATUS_H_

#include <string>
#include <string_view>

#include "mitto/webcrypto/web_crypto_result.h"

namespace mitto::webcrypto {

// Status indicates whether an operation completed successfully, or with an
// error. The error is used for verification in unit-tests, as well as for
// display to the user.
//
// As such, it is important that errors DO NOT reveal any sensitive material
// (like key bytes).
class Status {
 public:
  Status();
  Status(const Status&);
  Status& operator=(const Status&);
  ~Status();

  // Returns true if the Status represents an error (any one of them).
  bool IsError() const;

  // Returns true if the Status represent success.
  bool IsSuccess() const;

  // Returns a UTF-8 error message (non-localized) describing the error.
  const std::string& error_details() const { return error_details_; }

  WebCryptoErrorType error_type() const { return error_type_; }

  // Constructs a status representing success.
  static Status Success();

  // Constructs a status representing a generic operation error. It contains no
  // extra details.
  static Status OperationError();

  // Something was unsupported or unimplemented. This can mean the algorithm in
  // question was unsupported, some parameter combination was unsupported, or
  // something has not yet been implemented.
  static Status ErrorUnsupported();

  // Something unexpected happened in the code, which implies there is a
  // source-level bug. These should not happen, but safer to fail than simply
  // DCHECK.
  static Status ErrorUnexpected();

 private:
  enum Type { TYPE_ERROR, TYPE_SUCCESS };

  // Constructs an error with the specified error type and message.
  Status(WebCryptoErrorType error_type, std::string_view error_details_utf8);

  // Constructs a success or error without any details.
  explicit Status(Type type);

  Type type_ = TYPE_ERROR;
  WebCryptoErrorType error_type_ = kWebCryptoErrorTypeOperation;
  std::string error_details_;
};

}  // namespace mitto::webcrypto

#endif  // MITTO_WEBCRYPTO_STATUS_H_
