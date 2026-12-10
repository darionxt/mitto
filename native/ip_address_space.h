// Copyright 2026 The Chromium Authors
// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The address space that a URL's host names by itself, as Chrome's network
// service tells a Local Network Access request from what it knows of the URL
// alone, which the library and the Page share without linking the rest of
// //net. Chrome's overrides of the spaces, which only a flag or an enterprise
// policy sets, are empty.
//
// Upstream: services/network/public/cpp/ip_address_space_util.h

#ifndef MITTO_IP_ADDRESS_SPACE_H_
#define MITTO_IP_ADDRESS_SPACE_H_

#include <optional>

#include "url/gurl.h"

namespace mitto::network {

// network::mojom::IPAddressSpace, of the spaces that a URL gives.
enum class IPAddressSpace {
  kLoopback,
  kLocal,
  kPublic,
};

// GetAddressSpaceFromUrl(): local for a host under local, the space of
// 127.0.0.1 for one under localhost, and that of the address for an IP
// literal. None for any other host, whose space only its addresses give.
std::optional<IPAddressSpace> GetAddressSpaceFromUrl(const GURL& url);

// Blink's IsUrlLNARequest(): whether the URL's own space is local or loopback.
bool IsUrlLocalNetworkRequest(const GURL& url);

}  // namespace mitto::network

#endif  // MITTO_IP_ADDRESS_SPACE_H_
