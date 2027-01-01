// Copyright 2021 The Chromium Authors
// Copyright 2025 The Chromium Authors
// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Local Network Access: whether a request of a Page's document or worker may
// go to the address that it has a connection to, as Chrome's network service
// decides it on each connection, before the request's first byte. A document
// of the internet reaches neither the device that it runs on nor its network,
// as headless Chrome, which nobody can ask for the permission, refuses both at
// once. The source export leaves services/network out, so this is ported with
// the upstream names kept.
//
// Upstream: services/network/local_network_access_checker.cc
// Upstream: services/network/local_network_access_url_loader_interceptor.cc
// Upstream: services/network/public/cpp/ip_address_space_util.cc

#ifndef MITTO_LOCAL_NETWORK_ACCESS_CHECKER_H_
#define MITTO_LOCAL_NETWORK_ACCESS_CHECKER_H_

#include <map>
#include <optional>

#include "base/memory/raw_ref.h"
#include "mitto/cors_error_status.h"
#include "mitto/ip_address_space.h"
#include "net/base/ip_endpoint.h"

class GURL;

namespace net {
class HttpResponseInfo;
struct TransportInfo;
}  // namespace net

namespace url {
class Origin;
}  // namespace url

namespace mitto {

// The address spaces that endpoints count as in place of their own, for tests,
// as Chrome's --ip-address-space-overrides gives them.
using AddressSpaceOverrides =
    std::map<net::IPEndPoint, network::IPAddressSpace>;

// IPEndPointToIPAddressSpace(). Unknown for an endpoint with no address.
network::IPAddressSpace IPEndPointToIPAddressSpace(
    const net::IPEndPoint& endpoint,
    const AddressSpaceOverrides& overrides);

// The address space that a document or worker of this response has, before its
// policies: that of the address that the response came from, which one from the
// cache keeps. One that came through a proxy is unknown, which counts as
// public, whatever the proxy's address, where Chrome takes the proxy's: a
// proxy on the caller's machine makes no page one of that machine's.
network::IPAddressSpace ResponseAddressSpace(
    const net::HttpResponseInfo& response,
    const AddressSpaceOverrides& overrides);

// LocalNetworkAccessChecker, with what LocalNetworkAccessUrlLoaderInterceptor
// makes of its results. One request has one, which hears of each connection.
class LocalNetworkAccessChecker {
 public:
  // `client_security_state` is that of the document or worker that asks, and
  // nullopt for a request that nothing holds.
  LocalNetworkAccessChecker(
      std::optional<network::ClientSecurityState> client_security_state,
      const AddressSpaceOverrides& overrides);

  LocalNetworkAccessChecker(const LocalNetworkAccessChecker&) = delete;
  LocalNetworkAccessChecker& operator=(const LocalNetworkAccessChecker&) =
      delete;

  ~LocalNetworkAccessChecker();

  // What net::URLRequest::Delegate::OnConnected() answers for a request of
  // `initiator` to `url`: net::OK lets it go on. For a cached response that it
  // refuses, //net drops the entry and asks the network, whose connection
  // comes here next.
  int OnConnected(const GURL& url,
                  const std::optional<url::Origin>& initiator,
                  const net::TransportInfo& info);

  // Why the last connection ended its request, if it did, as the interceptor
  // tells URLLoader for its URLLoaderCompletionStatus.
  const std::optional<network::CorsErrorStatus>& cors_error_status() const {
    return cors_error_status_;
  }

  // ResetForRedirect() and ResetForRetry(): the next connection is another
  // hop's, or another request's in this one's place.
  void Reset();

 private:
  const std::optional<network::ClientSecurityState> client_security_state_;
  const raw_ref<const AddressSpaceOverrides> overrides_;
  // That of the hop's last connection.
  std::optional<network::IPAddressSpace> response_address_space_;
  std::optional<network::CorsErrorStatus> cors_error_status_;
};

}  // namespace mitto

#endif  // MITTO_LOCAL_NETWORK_ACCESS_CHECKER_H_
