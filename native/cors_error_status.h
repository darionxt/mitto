// Copyright 2018 The Chromium Authors
// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Why Chrome's network service failed a request by its CORS checks, of the
// reasons that the library tells a Page of: those of Local Network Access,
// which the console of the document or worker that asked shows
// (page/cors_error_string.h).
//
// Upstream: services/network/public/cpp/cors/cors_error_status.h
// Upstream: services/network/public/mojom/cors.mojom

#ifndef MITTO_CORS_ERROR_STATUS_H_
#define MITTO_CORS_ERROR_STATUS_H_

#include "mitto/ip_address_space.h"

namespace mitto::network {

enum class CorsError {
  // Whoever asks is no secure context, and the resource is at an address less
  // public than it.
  kInsecureLocalNetwork,
  // The resource is not in the address space that the request expects, which
  // is that of its first connection for one that connects again.
  kInvalidLocalNetworkAccess,
  // The permission to reach the address was not given.
  kLocalNetworkAccessPermissionDenied,
};

struct CorsErrorStatus {
  CorsError cors_error = CorsError::kInsecureLocalNetwork;
  IPAddressSpace resource_address_space = IPAddressSpace::kUnknown;
  // The space that the request expected, for kInvalidLocalNetworkAccess alone.
  IPAddressSpace inconsistent_address_space = IPAddressSpace::kUnknown;
};

}  // namespace mitto::network

#endif  // MITTO_CORS_ERROR_STATUS_H_
