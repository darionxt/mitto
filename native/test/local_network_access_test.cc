// Copyright 2021 The Chromium Authors
// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Runs the cases of the network service's Local Network Access tests against
// the library's check of a Page's requests
// (native/local_network_access_checker.h) and the address spaces that it goes
// by (native/ip_address_space.h):
//
//   local_network_access_test
//
// It prints each check that fails and exits with an error if any does. The
// cases are the upstream tests', as the Engine Release has them, where the
// library has what they test: the library's checker answers with //net's error,
// as the interceptor around Chrome's does, and holds no request to a required
// address space. Those of what the library adds, the responses of a proxy and
// of the cache, those of the CORS error that each refusal comes with, and those
// of what a Session remembers of the refusals
// (native/local_network_permissions.h), follow them.
//
// Upstream: services/network/local_network_access_checker_unittest.cc
// Upstream: services/network/public/cpp/ip_address_space_util_unittest.cc

#include "mitto/local_network_access_checker.h"

#include <stdio.h>

#include <memory>
#include <optional>
#include <string>
#include <string_view>

#include "base/command_line.h"
#include "base/pickle.h"
#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "mitto/cors_error_status.h"
#include "mitto/ip_address_space.h"
#include "mitto/local_network_permissions.h"
#include "net/base/ip_address.h"
#include "net/base/ip_endpoint.h"
#include "net/base/net_errors.h"
#include "net/base/proxy_chain.h"
#include "net/base/proxy_server.h"
#include "net/base/transport_info.h"
#include "net/http/http_response_headers.h"
#include "net/http/http_response_info.h"
#include "net/socket/next_proto.h"
#include "url/gurl.h"
#include "url/origin.h"

namespace mitto {
namespace {

using network::CorsError;
using network::CorsErrorStatus;
using network::IPAddressSpace;
using network::LocalNetworkRefusals;

constexpr int kCachedRefusal =
    net::ERR_CACHED_IP_ADDRESS_SPACE_BLOCKED_BY_LOCAL_NETWORK_ACCESS_POLICY;
constexpr int kRefusal = net::ERR_BLOCKED_BY_LOCAL_NETWORK_ACCESS_CHECKS;

int g_checks = 0;
int g_failures = 0;

std::string ToString(int value) {
  return base::NumberToString(value);
}

std::string ToString(IPAddressSpace space) {
  switch (space) {
    case IPAddressSpace::kLoopback:
      return "loopback";
    case IPAddressSpace::kLocal:
      return "local";
    case IPAddressSpace::kPublic:
      return "public";
    case IPAddressSpace::kUnknown:
      return "unknown";
  }
}

// As the checks below name it: the error, the resource's address space and the
// one that the request expected.
std::string ToString(const std::optional<CorsErrorStatus>& status) {
  if (!status) {
    return "none";
  }
  std::string_view error;
  switch (status->cors_error) {
    case CorsError::kInsecureLocalNetwork:
      error = "insecure";
      break;
    case CorsError::kInvalidLocalNetworkAccess:
      error = "inconsistent";
      break;
    case CorsError::kLocalNetworkAccessPermissionDenied:
      error = "permission denied";
      break;
  }
  return base::StrCat({error, ", ", ToString(status->resource_address_space),
                       ", ", ToString(status->inconsistent_address_space)});
}

std::string ToString(const LocalNetworkRefusals& refusals) {
  return base::StrCat(
      {refusals.local_network ? "local refused" : "local asks", ", ",
       refusals.loopback_network ? "loopback refused" : "loopback asks"});
}

std::string ToString(std::string value) {
  return value;
}

template <typename T>
void Expect(std::string_view what, T actual, T expected) {
  ++g_checks;
  if (actual != expected) {
    ++g_failures;
    printf("FAIL %s: %s, not %s\n", std::string(what).c_str(),
           ToString(actual).c_str(), ToString(expected).c_str());
  }
}

net::IPEndPoint EndPoint(std::string_view literal, uint16_t port = 80) {
  return net::IPEndPoint(*net::IPAddress::FromIPLiteral(literal), port);
}

net::IPEndPoint LoopbackEndpoint() {
  return EndPoint("127.0.0.1");
}

net::IPEndPoint LocalEndpoint() {
  return EndPoint("10.0.0.1");
}

net::IPEndPoint PublicEndpoint() {
  return EndPoint("1.2.3.4");
}

net::TransportInfo Transport(net::TransportType type,
                             const net::IPEndPoint& endpoint) {
  return net::TransportInfo(type, endpoint, /*accept_ch_frame_arg=*/"",
                            /*cert_is_issued_by_known_root=*/false,
                            net::NextProto::kProtoUnknown);
}

net::TransportInfo Direct(const net::IPEndPoint& endpoint) {
  return Transport(net::TransportType::kDirect, endpoint);
}

// A request whose checks the cases make, of a client that is unheld unless they
// name its address space, and a secure context unless they say not, and to an
// http: URL of no client's origin unless they name both.
class Checked {
 public:
  explicit Checked(std::optional<IPAddressSpace> client,
                   std::string_view url = "http://service.test/",
                   std::string_view initiator = "https://page.test",
                   bool secure = true)
      : checker_(StateOf(client, secure), overrides_),
        url_(url),
        initiator_(url::Origin::Create(GURL(initiator))) {}

  int Connect(const net::TransportInfo& info) {
    return checker_.OnConnected(url_, initiator_, info);
  }
  int ConnectFromBrowser(const net::TransportInfo& info) {
    return checker_.OnConnected(url_, std::nullopt, info);
  }
  void Redirect(std::string_view url) {
    url_ = GURL(url);
    checker_.Reset();
  }
  std::string Error() const { return ToString(checker_.cors_error_status()); }

 private:
  static std::optional<network::ClientSecurityState> StateOf(
      std::optional<IPAddressSpace> client,
      bool secure) {
    if (!client) {
      return std::nullopt;
    }
    return network::ClientSecurityState{.ip_address_space = *client,
                                        .is_web_secure_context = secure};
  }

  const AddressSpaceOverrides overrides_;
  LocalNetworkAccessChecker checker_;
  GURL url_;
  const url::Origin initiator_;
};

struct AddressCase {
  std::string_view address;
  IPAddressSpace space;
};

void AddressSpaces() {
  constexpr AddressCase kCases[] = {
      // IPEndPointToIPAddressSpaceV4Public
      {"1.2.3.4", IPAddressSpace::kPublic},
      // IPEndPointToIPAddressSpaceV4PrivateUse
      {"9.255.255.255", IPAddressSpace::kPublic},
      {"10.0.0.0", IPAddressSpace::kLocal},
      {"10.255.255.255", IPAddressSpace::kLocal},
      {"11.0.0.0", IPAddressSpace::kPublic},
      {"172.15.255.255", IPAddressSpace::kPublic},
      {"172.16.0.0", IPAddressSpace::kLocal},
      {"172.31.255.255", IPAddressSpace::kLocal},
      {"172.32.0.0", IPAddressSpace::kPublic},
      {"192.167.255.255", IPAddressSpace::kPublic},
      {"192.168.0.0", IPAddressSpace::kLocal},
      {"192.168.255.255", IPAddressSpace::kLocal},
      {"192.169.0.0", IPAddressSpace::kPublic},
      // IPEndPointToIPAddressSpaceV4LinkLocal
      {"169.253.255.255", IPAddressSpace::kPublic},
      {"169.254.0.0", IPAddressSpace::kLocal},
      {"169.254.255.255", IPAddressSpace::kLocal},
      {"169.255.0.0", IPAddressSpace::kPublic},
      // IPEndPointToIPAddressSpaceV4Localhost
      {"126.255.255.255", IPAddressSpace::kPublic},
      {"127.0.0.0", IPAddressSpace::kLoopback},
      {"127.0.0.1", IPAddressSpace::kLoopback},
      {"127.255.255.255", IPAddressSpace::kLoopback},
      {"128.0.0.0", IPAddressSpace::kPublic},
      // IPEndPointToIPAddressSpaceV6Public
      {"42::", IPAddressSpace::kPublic},
      // IPEndPointToIPAddressSpaceV6UniqueLocal
      {"fbff:ffff:ffff:ffff:ffff:ffff:ffff:ffff", IPAddressSpace::kPublic},
      {"fc00::", IPAddressSpace::kLocal},
      {"fdff:ffff:ffff:ffff:ffff:ffff:ffff:ffff", IPAddressSpace::kLocal},
      {"fe00::", IPAddressSpace::kPublic},
      // IPEndPointToIPAddressSpaceV6LinkLocalUnicast
      {"fe7f:ffff:ffff:ffff:ffff:ffff:ffff:ffff", IPAddressSpace::kPublic},
      {"fe80::", IPAddressSpace::kLocal},
      {"febf:ffff:ffff:ffff:ffff:ffff:ffff:ffff", IPAddressSpace::kLocal},
      // IPEndPointToIPAddressSpaceV6Localhost
      {"::1", IPAddressSpace::kLoopback},
      {"::2", IPAddressSpace::kPublic},
      // IPEndPointToIPAddressSpaceV6Null
      {"::", IPAddressSpace::kLoopback},
      // IPEndPointToIPAddressSpaceV4CarrierGradeNat
      {"100.63.255.255", IPAddressSpace::kPublic},
      {"100.64.0.0", IPAddressSpace::kLocal},
      {"100.127.255.255", IPAddressSpace::kLocal},
      {"100.128.0.0", IPAddressSpace::kPublic},
      // IPEndPointToIPAddressSpaceV6Documentation
      {"2001:db7:ffff:ffff:ffff:ffff:ffff:ffff", IPAddressSpace::kPublic},
      {"2001:db8::", IPAddressSpace::kLocal},
      {"2001:db8:ffff:ffff:ffff:ffff:ffff:ffff", IPAddressSpace::kLocal},
      {"2001:db9::", IPAddressSpace::kPublic},
      {"3ffe:ffff:ffff:ffff:ffff:ffff:ffff:ffff", IPAddressSpace::kPublic},
      {"3fff::", IPAddressSpace::kLocal},
      {"3fff:fff:ffff:ffff:ffff:ffff:ffff:ffff", IPAddressSpace::kLocal},
      {"3fff:1000::", IPAddressSpace::kPublic},
      // IPEndPointToIPAddressSpaceV6SiteLocalUnicast
      {"fec0::", IPAddressSpace::kLocal},
      {"feff:ffff:ffff:ffff:ffff:ffff:ffff:ffff", IPAddressSpace::kLocal},
      {"ff00::", IPAddressSpace::kPublic},
      // IPEndPointToAddressSpaceIPv4MappedIPv6
      {"::ffff:1.2.3.4", IPAddressSpace::kPublic},
      {"::ffff:10.0.0.1", IPAddressSpace::kLocal},
      {"::ffff:127.0.0.1", IPAddressSpace::kLoopback},
      // IPEndPointToAddressSpaceNullIP
      {"0.0.0.0", IPAddressSpace::kLoopback},
      {"0.0.0.1", IPAddressSpace::kLocal},
      {"0.255.255.255", IPAddressSpace::kLocal},
  };
  for (const auto& [address, space] : kCases) {
    Expect(address, IPEndPointToIPAddressSpace(EndPoint(address), {}), space);
  }
  // IPEndPointToIPAddressSpaceInvalid
  Expect("no address", IPEndPointToIPAddressSpace(net::IPEndPoint(), {}),
         IPAddressSpace::kUnknown);
}

void Overrides() {
  // IPEndPointToAddressSpaceOverrideSingle, ...Multiple and ...V6
  const AddressSpaceOverrides overrides = {
      {EndPoint("127.0.0.1", 8000), IPAddressSpace::kPublic},
      {EndPoint("1.2.3.4", 80), IPAddressSpace::kLocal},
      {EndPoint("2020::1", 1234), IPAddressSpace::kLoopback},
  };
  const auto space_of = [&overrides](std::string_view address, uint16_t port) {
    return IPEndPointToIPAddressSpace(EndPoint(address, port), overrides);
  };
  Expect("its endpoint", space_of("127.0.0.1", 8000), IPAddressSpace::kPublic);
  Expect("another port", space_of("127.0.0.1", 80), IPAddressSpace::kLoopback);
  Expect("another address", space_of("127.0.0.2", 8000),
         IPAddressSpace::kLoopback);
  Expect("a public one", space_of("1.2.3.4", 80), IPAddressSpace::kLocal);
  Expect("IPv6", space_of("2020::1", 1234), IPAddressSpace::kLoopback);
  Expect("IPv6, another port", space_of("2020::1", 1235),
         IPAddressSpace::kPublic);
}

void LessPublic() {
  // IsLessPublicAddressSpaceThanLoopback, ...Local, ...Public and ...Unknown,
  // as IsLessPublicAddressSpaceLNA() has them.
  constexpr IPAddressSpace kSpaces[] = {
      IPAddressSpace::kLoopback, IPAddressSpace::kLocal,
      IPAddressSpace::kPublic, IPAddressSpace::kUnknown};
  for (const IPAddressSpace lhs : kSpaces) {
    for (const IPAddressSpace rhs : kSpaces) {
      const bool lhs_inside =
          lhs == IPAddressSpace::kLoopback || lhs == IPAddressSpace::kLocal;
      const bool rhs_outside =
          rhs == IPAddressSpace::kPublic || rhs == IPAddressSpace::kUnknown;
      Expect(base::StrCat({ToString(lhs), " than ", ToString(rhs)}),
             int{network::IsLessPublicAddressSpace(lhs, rhs)},
             int{lhs_inside && rhs_outside});
    }
  }
}

void Requests() {
  // CheckAllowedMissingClientSecurityState, and ...InconsistentIpAddressSpace
  Checked unheld(std::nullopt);
  Expect("unheld", unheld.Connect(Direct(LoopbackEndpoint())), int{net::OK});
  Expect("unheld, elsewhere", unheld.Connect(Direct(PublicEndpoint())),
         int{net::OK});

  // CheckAllowedNoLessPublic, and ...CollapseLocalLoopback
  for (const IPAddressSpace client :
       {IPAddressSpace::kLoopback, IPAddressSpace::kLocal}) {
    for (const net::IPEndPoint& endpoint :
         {LoopbackEndpoint(), LocalEndpoint(), PublicEndpoint()}) {
      Expect(base::StrCat({ToString(client), " to ", endpoint.ToString()}),
             Checked(client).Connect(Direct(endpoint)), int{net::OK});
    }
  }

  // CheckBlockedByPolicyBlock, and a client of an unknown address space, which
  // is no less held.
  for (const IPAddressSpace client :
       {IPAddressSpace::kPublic, IPAddressSpace::kUnknown}) {
    Expect(base::StrCat({ToString(client), " to loopback"}),
           Checked(client).Connect(Direct(LoopbackEndpoint())), kRefusal);
    Expect(base::StrCat({ToString(client), " to local"}),
           Checked(client).Connect(Direct(LocalEndpoint())), kRefusal);
    Expect(base::StrCat({ToString(client), " to public"}),
           Checked(client).Connect(Direct(PublicEndpoint())), int{net::OK});
  }

  // CheckAllowedPotentiallyTrustworthySameOrigin,
  // CheckDisallowedPotentiallyTrustworthyCrossOrigin and
  // CheckDisallowedUntrustworthySameOrigin
  Expect("its own secure origin",
         Checked(IPAddressSpace::kPublic, "https://a.com/subresource",
                 "https://a.com")
             .Connect(Direct(LoopbackEndpoint())),
         int{net::OK});
  Expect("another secure origin",
         Checked(IPAddressSpace::kPublic, "https://example.com/subresource",
                 "https://subdomain.example.com")
             .Connect(Direct(LoopbackEndpoint())),
         kRefusal);
  Expect("its own http: origin",
         Checked(IPAddressSpace::kPublic, "http://example.com/subresource",
                 "http://example.com")
             .Connect(Direct(LoopbackEndpoint())),
         kRefusal);
  Expect("no initiator",
         Checked(IPAddressSpace::kPublic, "https://a.com/", "https://a.com")
             .ConnectFromBrowser(Direct(LoopbackEndpoint())),
         kRefusal);

  // The same two after ResetForRedirect().
  Checked away(IPAddressSpace::kPublic, "https://example.com/subresource",
               "https://example.com");
  away.Redirect("https://subdomain.example.com/subresource");
  Expect("a redirect to another origin",
         away.Connect(Direct(LoopbackEndpoint())), kRefusal);
  Checked back(IPAddressSpace::kPublic, "https://example.com/subresource",
               "https://subdomain.example.com");
  back.Redirect("https://subdomain.example.com/subresource");
  Expect("a redirect to its own origin",
         back.Connect(Direct(LoopbackEndpoint())), int{net::OK});

  // CheckBlockedByInconsistentIpAddressSpace
  Checked moves(IPAddressSpace::kLocal);
  Expect("public first", moves.Connect(Direct(PublicEndpoint())), int{net::OK});
  Expect("then local", moves.Connect(Direct(LocalEndpoint())),
         int{net::ERR_INCONSISTENT_IP_ADDRESS_SPACE});

  // ResetResponseAddressSpace
  Checked redirected(IPAddressSpace::kLocal);
  Expect("local first", redirected.Connect(Direct(LocalEndpoint())),
         int{net::OK});
  redirected.Redirect("http://foo.com");
  Expect("then loopback after a redirect",
         redirected.Connect(Direct(LoopbackEndpoint())), int{net::OK});
}

void Errors() {
  // What ResourceError::IsAccessCheck() is true for, and a failed connection
  // that it is not, which an EventSource tries again.
  Expect("a refusal", int{network::IsLocalNetworkAccessError(kRefusal)}, 1);
  Expect("an inconsistent address space",
         int{network::IsLocalNetworkAccessError(
             net::ERR_INCONSISTENT_IP_ADDRESS_SPACE)},
         1);
  Expect("a refused connection",
         int{network::IsLocalNetworkAccessError(net::ERR_CONNECTION_REFUSED)},
         0);
}

void ProxiesAndTheCache() {
  // ProxiedTransportAddressSpaceIsUnknown, and ...CachedFromProxy...: where a
  // request goes that a proxy takes, nobody here knows.
  for (const net::TransportType type :
       {net::TransportType::kProxied, net::TransportType::kCachedFromProxy}) {
    Expect("through a proxy on loopback",
           Checked(IPAddressSpace::kPublic)
               .Connect(Transport(type, LoopbackEndpoint())),
           int{net::OK});
  }

  // CachedTransportAddressSpace, with what the interceptor makes of it: //net
  // drops the entry and asks the network, whose connection is checked as if it
  // were the first.
  Checked cached(IPAddressSpace::kPublic);
  Expect("a cached loopback answer",
         cached.Connect(
             Transport(net::TransportType::kCached, LoopbackEndpoint())),
         kCachedRefusal);
  Expect("the network in its place, on loopback still",
         cached.Connect(Direct(LoopbackEndpoint())), kRefusal);
  Checked moved(IPAddressSpace::kPublic);
  Expect("a cached local answer",
         moved.Connect(Transport(net::TransportType::kCached, LocalEndpoint())),
         kCachedRefusal);
  Expect("the network in its place, now public",
         moved.Connect(Direct(PublicEndpoint())), int{net::OK});
  Expect("a cached public answer",
         Checked(IPAddressSpace::kPublic)
             .Connect(Transport(net::TransportType::kCached, PublicEndpoint())),
         int{net::OK});
  Expect(
      "a cached loopback answer for a page of loopback",
      Checked(IPAddressSpace::kLoopback)
          .Connect(Transport(net::TransportType::kCached, LoopbackEndpoint())),
      int{net::OK});
}

// What URLLoader makes of each refusal for the client to read: kBlock's and
// kPermissionBlock's, by whether the client is a secure context, and the one of
// a second connection elsewhere, whatever the client is.
void CorsErrors() {
  const auto insecure = [](IPAddressSpace client) {
    return Checked(client, "http://service.test/", "http://page.test",
                   /*secure=*/false);
  };
  for (const IPAddressSpace client :
       {IPAddressSpace::kPublic, IPAddressSpace::kUnknown}) {
    Checked to_loopback(client);
    Expect("before a connection", to_loopback.Error(), std::string("none"));
    to_loopback.Connect(Direct(LoopbackEndpoint()));
    Expect("a secure client's to loopback", to_loopback.Error(),
           std::string("permission denied, loopback, unknown"));
    Checked to_local(client);
    to_local.Connect(Direct(LocalEndpoint()));
    Expect("a secure client's to local", to_local.Error(),
           std::string("permission denied, local, unknown"));
    Checked from_http = insecure(client);
    from_http.Connect(Direct(LoopbackEndpoint()));
    Expect("an insecure client's to loopback", from_http.Error(),
           std::string("insecure, loopback, unknown"));
    Checked from_http_to_local = insecure(client);
    from_http_to_local.Connect(Direct(LocalEndpoint()));
    Expect("an insecure client's to local", from_http_to_local.Error(),
           std::string("insecure, local, unknown"));
  }

  // One that goes through has none, and one that a redirect took on leaves
  // what the hop before it had.
  Checked through(IPAddressSpace::kPublic);
  through.Connect(Direct(PublicEndpoint()));
  Expect("one that goes through", through.Error(), std::string("none"));
  Checked redirected(IPAddressSpace::kPublic);
  redirected.Connect(Direct(LocalEndpoint()));
  redirected.Redirect("http://elsewhere.test/");
  Expect("after a redirect", redirected.Error(), std::string("none"));

  Checked moves(IPAddressSpace::kLocal);
  moves.Connect(Direct(PublicEndpoint()));
  moves.Connect(Direct(LoopbackEndpoint()));
  Expect("a second connection elsewhere", moves.Error(),
         std::string("inconsistent, loopback, public"));

  // The client hears nothing of a cached answer that //net asks the network in
  // place of, and only of the connection that follows.
  Checked cached(IPAddressSpace::kPublic);
  cached.Connect(Transport(net::TransportType::kCached, LoopbackEndpoint()));
  Expect("a cached loopback answer's", cached.Error(), std::string("none"));
  cached.Connect(Direct(LoopbackEndpoint()));
  Expect("the network's in its place", cached.Error(),
         std::string("permission denied, loopback, unknown"));
}

// `response` as the HTTP cache keeps it on disk and reads it back.
net::HttpResponseInfo FromCache(net::HttpResponseInfo response) {
  response.headers = net::HttpResponseHeaders::TryToCreate("HTTP/1.1 200 OK");
  const std::unique_ptr<base::Pickle> pickle =
      response.MakePickle(/*skip_transient_headers=*/false,
                          /*response_truncated=*/false);
  net::HttpResponseInfo read;
  bool truncated = false;
  Expect("a cache entry that reads back",
         int{read.InitFromPickle(base::PickleIterator(*pickle), &truncated)},
         int{true});
  return read;
}

void Responses() {
  // CalculateClientAddressSpaceIPAddress and ...Override, of a response.
  net::HttpResponseInfo response;
  response.proxy_chain = net::ProxyChain::Direct();
  response.remote_endpoint = LoopbackEndpoint();
  Expect("a loopback response", ResponseAddressSpace(response, {}),
         IPAddressSpace::kLoopback);
  Expect("a cached loopback response",
         ResponseAddressSpace(FromCache(response), {}),
         IPAddressSpace::kLoopback);
  Expect("an overridden one",
         ResponseAddressSpace(response,
                              {{LoopbackEndpoint(), IPAddressSpace::kPublic}}),
         IPAddressSpace::kPublic);

  // One that came through a proxy is no document of the proxy's network, which
  // is stricter than Chrome.
  for (const net::IPEndPoint& proxy :
       {LoopbackEndpoint(), LocalEndpoint(), PublicEndpoint()}) {
    net::HttpResponseInfo proxied;
    proxied.proxy_chain =
        net::ProxyChain(net::ProxyServer::FromSchemeHostAndPort(
            net::ProxyServer::SCHEME_HTTP, "proxy.test", 3128));
    proxied.remote_endpoint = proxy;
    Expect("a proxied response", ResponseAddressSpace(proxied, {}),
           IPAddressSpace::kUnknown);
    Expect("a cached proxied response",
           ResponseAddressSpace(FromCache(proxied), {}),
           IPAddressSpace::kUnknown);
  }

  // An entry that holds no address says nothing of where it came from, so a
  // document of it counts as public, and the request for it goes on.
  net::HttpResponseInfo nowhere;
  nowhere.proxy_chain = net::ProxyChain::Direct();
  const net::HttpResponseInfo read = FromCache(nowhere);
  Expect("a cache entry with no address", ResponseAddressSpace(read, {}),
         IPAddressSpace::kUnknown);
  Expect("what its document asks of loopback",
         Checked(ResponseAddressSpace(read, {}))
             .Connect(Direct(LoopbackEndpoint())),
         kRefusal);
  Expect("a request that it answers",
         Checked(IPAddressSpace::kPublic)
             .Connect(
                 Transport(net::TransportType::kCached, read.remote_endpoint)),
         int{net::OK});
}

// What a Session remembers of the permissions that it refused.
void Permissions() {
  LocalNetworkPermissions permissions;
  const url::Origin one = url::Origin::Create(GURL("https://one.test/a"));
  const url::Origin other = url::Origin::Create(GURL("https://one.test:444/"));
  const auto refusals = [&permissions](const url::Origin& origin) {
    return ToString(permissions.RefusalsOf(origin));
  };
  // What asks: a secure document of the internet.
  const network::ClientSecurityState asker = {
      .ip_address_space = IPAddressSpace::kPublic,
      .is_web_secure_context = true};
  Expect("before any refusal", refusals(one),
         std::string("local asks, loopback asks"));
  // Who has no permission to ask for leaves nothing.
  for (const IPAddressSpace space :
       {IPAddressSpace::kLocal, IPAddressSpace::kLoopback}) {
    Expect("a local document",
           permissions.Refuse(one,
                              {.ip_address_space = IPAddressSpace::kLocal,
                               .is_web_secure_context = true},
                              space),
           false);
    Expect("a loopback document",
           permissions.Refuse(one,
                              {.ip_address_space = IPAddressSpace::kLoopback,
                               .is_web_secure_context = true},
                              space),
           false);
    Expect("a document that is no secure context",
           permissions.Refuse(one,
                              {.ip_address_space = IPAddressSpace::kPublic,
                               .is_web_secure_context = false},
                              space),
           false);
  }
  Expect("after them", refusals(one), std::string("local asks, loopback asks"));
  Expect("a document whose address is unknown",
         LocalNetworkPermissions().Refuse(
             one,
             {.ip_address_space = IPAddressSpace::kUnknown,
              .is_web_secure_context = true},
             IPAddressSpace::kLocal),
         true);
  Expect("a refusal of loopback",
         permissions.Refuse(one, asker, IPAddressSpace::kLoopback), true);
  Expect("after it", refusals(one),
         std::string("local asks, loopback refused"));
  Expect("the same once more",
         permissions.Refuse(one, asker, IPAddressSpace::kLoopback), false);
  Expect("another origin's", refusals(other),
         std::string("local asks, loopback asks"));
  Expect("a refusal of the local network",
         permissions.Refuse(one, asker, IPAddressSpace::kLocal), true);
  Expect("after both", refusals(one),
         std::string("local refused, loopback refused"));
  const url::Origin opaque;
  Expect("an opaque origin",
         permissions.Refuse(opaque, asker, IPAddressSpace::kLocal), false);
  Expect("which keeps none", refusals(opaque),
         std::string("local asks, loopback asks"));
  // It keeps the origins that were asked about last.
  for (size_t i = 1; i < LocalNetworkPermissions::kMaxOrigins; ++i) {
    permissions.Refuse(
        url::Origin::Create(GURL(base::StrCat(
            {"https://", base::NumberToString(i), ".example.test/"}))),
        asker, IPAddressSpace::kLocal);
  }
  Expect("the oldest of as many as it keeps", refusals(one),
         std::string("local refused, loopback refused"));
  permissions.Refuse(other, asker, IPAddressSpace::kLocal);
  Expect("the one asked about longest ago, after one more",
         refusals(url::Origin::Create(GURL("https://1.example.test/"))),
         std::string("local asks, loopback asks"));
  Expect("the one asked about since", refusals(one),
         std::string("local refused, loopback refused"));
}

int RunAll() {
  AddressSpaces();
  Overrides();
  LessPublic();
  Requests();
  Errors();
  ProxiesAndTheCache();
  CorsErrors();
  Responses();
  Permissions();
  if (g_failures) {
    printf("%d of %d checks failed\n", g_failures, g_checks);
    return 1;
  }
  printf("all %d checks passed\n", g_checks);
  return 0;
}

}  // namespace
}  // namespace mitto

int main(int argc, char* argv[]) {
  // IsUrlPotentiallyTrustworthy() looks for a list of origins there.
  base::CommandLine::Init(argc, argv);
  return mitto::RunAll();
}
