// What the Permissions API of a context asks of the Session: which of the
// permissions of Local Network Access its origin has been refused, as Blink
// asks Chrome's browser over blink.mojom.PermissionService, and hears of a
// change as a blink.mojom.PermissionObserver. The Page program gives each
// context of a thread the same one, and the DOM knows nothing of how it
// reaches the Session, as with the CookieJar.

#ifndef MITTO_DOM_LOCAL_NETWORK_PERMISSION_HOST_H_
#define MITTO_DOM_LOCAL_NETWORK_PERMISSION_HOST_H_

#include <stdint.h>

#include "base/functional/callback.h"
#include "mitto/ip_address_space.h"

namespace mitto {

class LocalNetworkPermissionHost {
 public:
  // What the Session says: the answer to question `question`, or for 0 a
  // change that comes unasked.
  using Listener =
      base::RepeatingCallback<void(uint64_t question,
                                   network::LocalNetworkRefusals refusals)>;

  // Asks for context `context`, and returns the question's number. The answer
  // and each later change come to `listener`, from a task of its own, in the
  // order that the Session sent them, until Forget(). A later question's
  // listener takes the place of the one before.
  virtual uint64_t Ask(uint64_t context, Listener listener) = 0;
  // Nothing comes for `context` any more.
  virtual void Forget(uint64_t context) = 0;

 protected:
  virtual ~LocalNetworkPermissionHost() = default;
};

}  // namespace mitto

#endif  // MITTO_DOM_LOCAL_NETWORK_PERMISSION_HOST_H_
