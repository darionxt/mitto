#include "mitto/local_network_permissions.h"

#include "base/check.h"

namespace mitto {

LocalNetworkPermissions::LocalNetworkPermissions() = default;
LocalNetworkPermissions::~LocalNetworkPermissions() = default;

network::LocalNetworkRefusals LocalNetworkPermissions::RefusalsOf(
    const url::Origin& origin) {
  const auto found = refusals_.Get(origin);
  return found == refusals_.end() ? network::LocalNetworkRefusals()
                                  : found->second;
}

bool LocalNetworkPermissions::Refuse(const url::Origin& origin,
                                     const network::ClientSecurityState& asker,
                                     network::IPAddressSpace space) {
  CHECK(space == network::IPAddressSpace::kLocal ||
        space == network::IPAddressSpace::kLoopback);
  if (origin.opaque() || !asker.is_web_secure_context ||
      !network::IsLessPublicAddressSpace(space, asker.ip_address_space)) {
    return false;
  }
  const network::LocalNetworkRefusals before = RefusalsOf(origin);
  network::LocalNetworkRefusals after = before;
  if (space == network::IPAddressSpace::kLocal) {
    after.local_network = true;
  } else {
    after.loopback_network = true;
  }
  refusals_.Put(origin, after);
  return after != before;
}

}  // namespace mitto
