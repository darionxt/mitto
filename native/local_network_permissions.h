// What a Session remembers of Local Network Access: the origins that were
// refused the permission to reach the local network or loopback, as the
// content settings of a Chrome profile keep what its user, or headless Chrome
// itself, answered a prompt with. Chrome writes them to the profile. Here they
// stay in memory and go with the Session, one with stored data too.

#ifndef MITTO_LOCAL_NETWORK_PERMISSIONS_H_
#define MITTO_LOCAL_NETWORK_PERMISSIONS_H_

#include <stddef.h>

#include "base/containers/lru_cache.h"
#include "mitto/ip_address_space.h"
#include "url/origin.h"

namespace mitto {

class LocalNetworkPermissions {
 public:
  // How many origins are kept at most, so that a Session that visits without
  // end does not grow without end. The one that was asked about longest ago
  // goes first, and can ask again.
  static constexpr size_t kMaxOrigins = 10'000;

  LocalNetworkPermissions();
  LocalNetworkPermissions(const LocalNetworkPermissions&) = delete;
  LocalNetworkPermissions& operator=(const LocalNetworkPermissions&) = delete;
  ~LocalNetworkPermissions();

  // What `origin` has been refused.
  network::LocalNetworkRefusals RefusalsOf(const url::Origin& origin);
  // Refuses `origin` the permission for `space`, which is local or loopback,
  // and returns whether that is new. An opaque origin has no settings of its
  // own, and keeps none.
  bool Refuse(const url::Origin& origin, network::IPAddressSpace space);

 private:
  base::LRUCache<url::Origin, network::LocalNetworkRefusals> refusals_{
      kMaxOrigins};
};

}  // namespace mitto

#endif  // MITTO_LOCAL_NETWORK_PERMISSIONS_H_
