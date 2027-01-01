// Copyright 2021 The Chromium Authors
// Copyright 2025 The Chromium Authors
// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/local_network_access_checker.h"

#include <utility>

#include "net/base/ip_address.h"
#include "net/base/is_potentially_trustworthy.h"
#include "net/base/net_errors.h"
#include "net/base/transport_info.h"
#include "net/http/http_response_info.h"
#include "url/gurl.h"
#include "url/origin.h"

namespace mitto {
namespace {

using network::CorsError;
using network::IPAddressSpace;

// TransportInfoToIPAddressSpace(): what comes through a proxy has the proxy's
// endpoint, which says nothing of the server's.
IPAddressSpace TransportInfoToIPAddressSpace(
    const net::TransportInfo& info,
    const AddressSpaceOverrides& overrides) {
  switch (info.type) {
    case net::TransportType::kDirect:
    case net::TransportType::kCached:
      return IPEndPointToIPAddressSpace(info.endpoint, overrides);
    case net::TransportType::kProxied:
    case net::TransportType::kCachedFromProxy:
      return IPAddressSpace::kUnknown;
  }
}

bool IsCached(net::TransportType type) {
  return type == net::TransportType::kCached ||
         type == net::TransportType::kCachedFromProxy;
}

}  // namespace

IPAddressSpace IPEndPointToIPAddressSpace(
    const net::IPEndPoint& endpoint,
    const AddressSpaceOverrides& overrides) {
  if (const auto found = overrides.find(endpoint); found != overrides.end()) {
    return found->second;
  }
  return network::IPAddressToIPAddressSpace(endpoint.address().bytes());
}

IPAddressSpace ResponseAddressSpace(const net::HttpResponseInfo& response,
                                    const AddressSpaceOverrides& overrides) {
  return response.WasFetchedViaProxy()
             ? IPAddressSpace::kUnknown
             : IPEndPointToIPAddressSpace(response.remote_endpoint, overrides);
}

LocalNetworkAccessChecker::LocalNetworkAccessChecker(
    std::optional<network::ClientSecurityState> client_security_state,
    const AddressSpaceOverrides& overrides)
    : client_security_state_(client_security_state), overrides_(overrides) {}

LocalNetworkAccessChecker::~LocalNetworkAccessChecker() = default;

int LocalNetworkAccessChecker::OnConnected(
    const GURL& url,
    const std::optional<url::Origin>& initiator,
    const net::TransportInfo& info) {
  const IPAddressSpace address_space =
      TransportInfoToIPAddressSpace(info, *overrides_);
  const std::optional<IPAddressSpace> last_address_space =
      std::exchange(response_address_space_, address_space);
  // CheckAddressSpace().
  if (net::IsUrlPotentiallyTrustworthy(url) && initiator &&
      initiator->IsSameOriginWith(url)) {
    return net::OK;
  }
  if (!client_security_state_) {
    return net::OK;
  }
  // One request may connect twice with no redirect in between, as for a range
  // that the cache holds a part of, or once a proxy has its credentials.
  if (last_address_space && *last_address_space != address_space) {
    cors_error_status_ = {
        .cors_error = CorsError::kInvalidLocalNetworkAccess,
        .resource_address_space = address_space,
        .inconsistent_address_space = *last_address_space,
    };
    return net::ERR_INCONSISTENT_IP_ADDRESS_SPACE;
  }
  if (!network::IsLessPublicAddressSpace(
          address_space, client_security_state_->ip_address_space)) {
    return net::OK;
  }
  if (IsCached(info.type)) {
    Reset();
    return net::
        ERR_CACHED_IP_ADDRESS_SPACE_BLOCKED_BY_LOCAL_NETWORK_ACCESS_POLICY;
  }
  // The client's policy is kBlock where it is no secure context, and otherwise
  // kPermissionBlock, whose permission headless Chrome denies, so that both end
  // the request.
  cors_error_status_ = {
      .cors_error = client_security_state_->is_web_secure_context
                        ? CorsError::kLocalNetworkAccessPermissionDenied
                        : CorsError::kInsecureLocalNetwork,
      .resource_address_space = address_space,
  };
  return net::ERR_BLOCKED_BY_LOCAL_NETWORK_ACCESS_CHECKS;
}

void LocalNetworkAccessChecker::Reset() {
  response_address_space_.reset();
  cors_error_status_.reset();
}

}  // namespace mitto
