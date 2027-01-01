#include "mitto/page/session_local_network_permissions.h"

#include <utility>

#include "base/functional/bind.h"
#include "base/location.h"

namespace mitto {

SessionLocalNetworkPermissions::SessionLocalNetworkPermissions(
    scoped_refptr<SessionSender> sender,
    scoped_refptr<base::SingleThreadTaskRunner> runner)
    : sender_(std::move(sender)), runner_(std::move(runner)) {}

SessionLocalNetworkPermissions::~SessionLocalNetworkPermissions() {
  for (const auto& [context, listener] : listeners_) {
    sender_->RemoveLocalNetworkPermissionRoute(context);
  }
}

uint64_t SessionLocalNetworkPermissions::Ask(uint64_t context,
                                             Listener listener) {
  listeners_.insert_or_assign(context, std::move(listener));
  return sender_->SendGetLocalNetworkPermissions(
      context,
      base::BindRepeating(
          [](scoped_refptr<base::SingleThreadTaskRunner> runner,
             base::WeakPtr<SessionLocalNetworkPermissions> self,
             PageLocalNetworkPermissions permissions) {
            runner->PostTask(
                FROM_HERE,
                base::BindOnce(&SessionLocalNetworkPermissions::OnPermissions,
                               self, permissions));
          },
          runner_, weak_factory_.GetWeakPtr()));
}

void SessionLocalNetworkPermissions::Forget(uint64_t context) {
  if (listeners_.erase(context) != 0) {
    sender_->RemoveLocalNetworkPermissionRoute(context);
  }
}

void SessionLocalNetworkPermissions::OnPermissions(
    PageLocalNetworkPermissions permissions) {
  const auto found = listeners_.find(permissions.context);
  if (found == listeners_.end()) {
    // The context went while the task waited.
    return;
  }
  // A copy, as what it runs may ask again.
  const Listener listener = found->second;
  listener.Run(permissions.question, permissions.refusals);
}

}  // namespace mitto
