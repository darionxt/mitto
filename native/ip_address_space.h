// Copyright 2026 The Chromium Authors
// Copyright 2020 The Chromium Authors
// Copyright 2025 The Chromium Authors
// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The address space of an address, and the one that a URL's host names by
// itself, as Chrome's network service tells a Local Network Access request
// from what it knows of the URL alone, which the library and the Page share
// without linking the rest of //net. Chrome's overrides of the spaces, which
// only a flag or an enterprise policy sets, are the library's alone
// (local_network_access_checker.h), and a URL is not held to them.
//
// Upstream: services/network/public/cpp/ip_address_space_util.h
// Upstream: services/network/public/mojom/client_security_state.mojom
// Upstream: services/network/public/mojom/ip_address_space.mojom

#ifndef MITTO_IP_ADDRESS_SPACE_H_
#define MITTO_IP_ADDRESS_SPACE_H_

#include <stdint.h>

#include <optional>

#include "base/containers/span.h"
#include "url/gurl.h"

namespace mitto::network {

// network::mojom::IPAddressSpace: the device's own addresses, those that mean
// something within its network alone, and all others. Unknown counts as
// public, the least that a document may have.
enum class IPAddressSpace {
  kLoopback,
  kLocal,
  kPublic,
  kUnknown,
};

// What of network::mojom::ClientSecurityState decides what a document or worker
// may reach: its address space, and whether it is a secure context, as Chrome's
// browser works it out for its requests, which goes by the origin that its
// response had before any sandbox took it, where Blink's isSecureContext goes
// by what is left.
struct ClientSecurityState {
  IPAddressSpace ip_address_space = IPAddressSpace::kUnknown;
  bool is_web_secure_context = false;
};

// Which of the two permissions of Local Network Access, blink::PermissionType's
// LOCAL_NETWORK and LOOPBACK_NETWORK, an origin has been refused.
struct LocalNetworkRefusals {
  bool local_network = false;
  bool loopback_network = false;

  friend bool operator==(const LocalNetworkRefusals&,
                         const LocalNetworkRefusals&) = default;
};

// IPAddressToIPAddressSpace() of an address of 4 or 16 bytes in network order.
// Unknown for any other length.
IPAddressSpace IPAddressToIPAddressSpace(base::span<const uint8_t> address);

// IsLessPublicAddressSpaceLNA(): whether `lhs` is local or loopback, which
// count alike, and `rhs` neither.
bool IsLessPublicAddressSpace(IPAddressSpace lhs, IPAddressSpace rhs);

// Whether `net_error` is one that Local Network Access ends a request with.
// LocalNetworkAccessUrlLoaderInterceptor gives such a request a CORS error too,
// so Blink's ResourceError::IsAccessCheck() is true for it.
// Upstream: services/network/local_network_access_url_loader_interceptor.cc
bool IsLocalNetworkAccessError(int net_error);

// GetAddressSpaceFromUrl(): local for a host under local, the space of
// 127.0.0.1 for one under localhost, and that of the address for an IP
// literal. None for any other host, whose space only its addresses give.
std::optional<IPAddressSpace> GetAddressSpaceFromUrl(const GURL& url);

// Blink's IsUrlLNARequest(): whether the URL's own space is local or loopback.
bool IsUrlLocalNetworkRequest(const GURL& url);

}  // namespace mitto::network

#endif  // MITTO_IP_ADDRESS_SPACE_H_
