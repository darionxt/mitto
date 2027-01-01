// Copyright 2026 The Chromium Authors
// Copyright 2020 The Chromium Authors
// Copyright 2015 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: services/network/public/cpp/ip_address_space_util.cc
// Upstream: net/base/ip_address.cc

#include "mitto/ip_address_space.h"

#include <stddef.h>
#include <stdint.h>

#include <algorithm>
#include <array>
#include <string>
#include <string_view>

#include "base/strings/strcat.h"
#include "url/url_canon.h"
#include "url/url_canon_ip.h"

namespace mitto::network {

namespace {

// //net's errors, which the Page has no other use of //net for.
constexpr int kInconsistentIPAddressSpace = -383;
constexpr int kBlockedByLocalNetworkAccessChecks = -385;

// An address, IPv4 as an IPv4-mapped IPv6 one, which IPAddressMatchesPrefix()
// compares an IPv4 address and an IPv6 prefix as, or the other way round.
using Address = std::array<uint8_t, 16>;

constexpr Address IPv4(uint8_t a, uint8_t b, uint8_t c, uint8_t d) {
  return {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0xff, 0xff, a, b, c, d};
}

constexpr Address IPv6(uint8_t a, uint8_t b) {
  return {a, b, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0};
}

struct Entry {
  Address prefix;
  // In bits of the IPv6 form: 96 more than an IPv4 prefix's.
  size_t length;
  IPAddressSpace space;
};

// NonPublicAddressSpaceMap(), in its order: the first entry that holds an
// address gives its space.
constexpr Entry kNonPublicAddressSpaces[] = {
    // ::1/128
    {{0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1},
     128,
     IPAddressSpace::kLoopback},
    // fc00::/7
    {IPv6(0xfc, 0), 7, IPAddressSpace::kLocal},
    // fe80::/10
    {IPv6(0xfe, 0x80), 10, IPAddressSpace::kLocal},
    // 127.0.0.0/8
    {IPv4(127, 0, 0, 0), 96 + 8, IPAddressSpace::kLoopback},
    // 10.0.0.0/8, 172.16.0.0/12, 192.168.0.0/16
    {IPv4(10, 0, 0, 0), 96 + 8, IPAddressSpace::kLocal},
    {IPv4(172, 16, 0, 0), 96 + 12, IPAddressSpace::kLocal},
    {IPv4(192, 168, 0, 0), 96 + 16, IPAddressSpace::kLocal},
    // 169.254.0.0/16
    {IPv4(169, 254, 0, 0), 96 + 16, IPAddressSpace::kLocal},
    // 0.0.0.0/32, and the rest of 0.0.0.0/8
    {IPv4(0, 0, 0, 0), 96 + 32, IPAddressSpace::kLoopback},
    {IPv4(0, 0, 0, 0), 96 + 8, IPAddressSpace::kLocal},
    // ::/128
    {IPv6(0, 0), 128, IPAddressSpace::kLoopback},
    // 100.64.0.0/10
    {IPv4(100, 64, 0, 0), 96 + 10, IPAddressSpace::kLocal},
    // 2001:db8::/32 and 3fff::/20
    {{0x20, 0x01, 0x0d, 0xb8, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
     32,
     IPAddressSpace::kLocal},
    {IPv6(0x3f, 0xff), 20, IPAddressSpace::kLocal},
    // fec0::/10
    {IPv6(0xfe, 0xc0), 10, IPAddressSpace::kLocal},
};

// IPAddressPrefixCheck().
bool MatchesPrefix(const Address& address, const Entry& entry) {
  for (size_t bit = 0; bit < entry.length; ++bit) {
    const uint8_t mask = static_cast<uint8_t>(0x80 >> (bit % 8));
    if ((address[bit / 8] & mask) != (entry.prefix[bit / 8] & mask)) {
      return false;
    }
  }
  return true;
}

// IPAddress::AssignFromIPLiteral() of a host without its brackets: an IPv6
// literal if it holds a colon, else an IPv4 one.
std::optional<Address> ParseIPLiteral(std::string_view literal) {
  if (literal.empty()) {
    return std::nullopt;
  }
  Address address{};
  if (literal.find(':') != std::string_view::npos) {
    const std::string with_brackets = base::StrCat({"[", literal, "]"});
    if (!url::IPv6AddressToNumber(with_brackets, address)) {
      return std::nullopt;
    }
    return address;
  }
  std::array<uint8_t, 4> ipv4{};
  int components = 0;
  if (url::IPv4AddressToNumber(literal, ipv4, &components) !=
      url::CanonHostInfo::IPV4) {
    return std::nullopt;
  }
  return IPv4(ipv4[0], ipv4[1], ipv4[2], ipv4[3]);
}

// NonPublicAddressSpaceMap().Apply().
IPAddressSpace SpaceOf(const Address& address) {
  for (const Entry& entry : kNonPublicAddressSpaces) {
    if (MatchesPrefix(address, entry)) {
      return entry.space;
    }
  }
  return IPAddressSpace::kPublic;
}

// What only local and loopback addresses are, whose two spaces count alike.
bool IsNonPublic(IPAddressSpace space) {
  return space == IPAddressSpace::kLocal || space == IPAddressSpace::kLoopback;
}

}  // namespace

IPAddressSpace IPAddressToIPAddressSpace(base::span<const uint8_t> address) {
  if (address.size() == 4) {
    return SpaceOf(IPv4(address[0], address[1], address[2], address[3]));
  }
  Address ipv6{};
  if (address.size() != ipv6.size()) {
    return IPAddressSpace::kUnknown;
  }
  std::ranges::copy(address, ipv6.begin());
  return SpaceOf(ipv6);
}

bool IsLessPublicAddressSpace(IPAddressSpace lhs, IPAddressSpace rhs) {
  return IsNonPublic(lhs) && !IsNonPublic(rhs);
}

bool IsLocalNetworkAccessError(int net_error) {
  return net_error == kInconsistentIPAddressSpace ||
         net_error == kBlockedByLocalNetworkAccessChecks;
}

std::optional<IPAddressSpace> GetAddressSpaceFromUrl(const GURL& url) {
  if (url.DomainIs("local")) {
    return IPAddressSpace::kLocal;
  }
  if (url.DomainIs("localhost")) {
    return SpaceOf(IPv4(127, 0, 0, 1));
  }
  const std::optional<Address> address =
      ParseIPLiteral(url.HostNoBracketsPiece());
  if (!address) {
    return std::nullopt;
  }
  return SpaceOf(*address);
}

bool IsUrlLocalNetworkRequest(const GURL& url) {
  const std::optional<IPAddressSpace> space = GetAddressSpaceFromUrl(url);
  return space && IsNonPublic(*space);
}

}  // namespace mitto::network
