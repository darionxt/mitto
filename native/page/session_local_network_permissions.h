// The permissions of Local Network Access of the contexts of one thread, which
// the Page's Session keeps: of all the Page's documents on the main thread, or
// of a dedicated worker on its own. Each question goes over the channel with a
// number that the SessionSender takes for the whole Page, and what the Session
// says comes back as a task of its own on the thread's queue of permissions,
// which Blink binds its PermissionService to.

#ifndef MITTO_PAGE_SESSION_LOCAL_NETWORK_PERMISSIONS_H_
#define MITTO_PAGE_SESSION_LOCAL_NETWORK_PERMISSIONS_H_

#include <stdint.h>

#include <map>

#include "base/memory/scoped_refptr.h"
#include "base/memory/weak_ptr.h"
#include "base/task/single_thread_task_runner.h"
#include "mitto/dom/local_network_permission_host.h"
#include "mitto/page/session_sender.h"
#include "mitto/page_messages.h"

namespace mitto {

class SessionLocalNetworkPermissions final : public LocalNetworkPermissionHost {
 public:
  // `runner` is the thread's queue of permissions.
  SessionLocalNetworkPermissions(
      scoped_refptr<SessionSender> sender,
      scoped_refptr<base::SingleThreadTaskRunner> runner);
  SessionLocalNetworkPermissions(const SessionLocalNetworkPermissions&) =
      delete;
  SessionLocalNetworkPermissions& operator=(
      const SessionLocalNetworkPermissions&) = delete;
  ~SessionLocalNetworkPermissions() override;

  // LocalNetworkPermissionHost, on the thread:
  uint64_t Ask(uint64_t context, Listener listener) override;
  void Forget(uint64_t context) override;

 private:
  // From a task of its own.
  void OnPermissions(PageLocalNetworkPermissions permissions);

  const scoped_refptr<SessionSender> sender_;
  const scoped_refptr<base::SingleThreadTaskRunner> runner_;
  // That of each context that has asked.
  std::map<uint64_t, Listener> listeners_;
  base::WeakPtrFactory<SessionLocalNetworkPermissions> weak_factory_{this};
};

}  // namespace mitto

#endif  // MITTO_PAGE_SESSION_LOCAL_NETWORK_PERMISSIONS_H_
