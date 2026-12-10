// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/dom/lock_service.h"

#include <iterator>
#include <utility>

#include "base/check.h"
#include "base/check_op.h"
#include "base/functional/bind.h"
#include "base/location.h"
#include "base/no_destructor.h"
#include "base/task/single_thread_task_runner.h"
#include "mitto/dom/event_loop.h"

namespace mitto {
namespace {

// Posts `task` to the calling thread's queue of Web Locks, as a client's
// message reaches the browser.
void Post(base::OnceClosure task) {
  // The Page program always makes one before it runs a script.
  EventLoop* const event_loop = EventLoop::Get();
  CHECK(event_loop);
  event_loop->TaskRunner(TaskType::kWebLocks)
      ->PostTask(FROM_HERE, std::move(task));
}

}  // namespace

LockService::Client::Client(scoped_refptr<base::SequencedTaskRunner> runner)
    : base::RefCountedDeleteOnSequence<Client>(std::move(runner)) {}

LockService::Client::~Client() = default;

void LockService::Client::PostToClient(base::OnceClosure task) {
  owning_task_runner()->PostTask(FROM_HERE, std::move(task));
}

LockService::Lock::Lock(scoped_refptr<Client> client,
                        std::string client_id,
                        std::string name,
                        Mode mode,
                        int64_t lock_id)
    : client(std::move(client)),
      client_id(std::move(client_id)),
      name(std::move(name)),
      mode(mode),
      lock_id(lock_id) {}

LockService::Lock::Lock(Lock&&) = default;
LockService::Lock& LockService::Lock::operator=(Lock&&) = default;
LockService::Lock::~Lock() = default;

// LockManager::LockGroupState: the request queues of one lock group.
class LockService::LockGroupState {
 public:
  using Queue = std::list<Lock>;

  // Breaks the lock at `it`, which tells its client, and returns the next.
  Queue::iterator BreakLock(Queue& request_queue, Queue::iterator it) {
    lock_id_to_iterator_.erase(it->lock_id);
    it->client->PostToClient(
        base::BindOnce(&Client::Broken, it->client, it->lock_id));
    return request_queue.erase(it);
  }

  // Steals the lock: breaks the locks that hold it, and grants the request
  // first.
  void PreemptLock(Lock lock) {
    // Preempting shared locks is not supported.
    CHECK(lock.mode == Mode::kExclusive);
    Queue& request_queue = resource_names_to_requests_[lock.name];
    while (!request_queue.empty() && request_queue.front().granted) {
      BreakLock(request_queue, request_queue.begin());
    }
    request_queue.push_front(std::move(lock));
    const auto it = request_queue.begin();
    lock_id_to_iterator_.emplace(it->lock_id, it);
    Grant(*it);
  }

  void AddRequest(Lock lock,
                  WaitMode wait,
                  const InactiveClients& inactive_clients) {
    CHECK(wait != WaitMode::kPreempt);
    Queue& request_queue = resource_names_to_requests_[lock.name];
    const auto is_grantable = [&request_queue, &lock] {
      return request_queue.empty() ||
             (request_queue.back().granted &&
              request_queue.back().mode == Mode::kShared &&
              lock.mode == Mode::kShared);
    };
    bool can_grant = is_grantable();
    if (!can_grant && !inactive_clients.empty()) {
      // The holders in the back/forward cache go from it, and their locks go
      // at once.
      auto holder = request_queue.begin();
      while (holder != request_queue.end() && holder->granted) {
        const auto inactive = inactive_clients.find(holder->client_id);
        if (inactive == inactive_clients.end()) {
          ++holder;
          continue;
        }
        Evict(inactive->second);
        holder = BreakLock(request_queue, holder);
      }
      can_grant = is_grantable();
    }
    if (!can_grant && wait == WaitMode::kNoWait) {
      lock.client->PostToClient(
          base::BindOnce(&Client::Failed, lock.client, lock.lock_id));
      if (request_queue.empty()) {
        resource_names_to_requests_.erase(lock.name);
      }
      return;
    }
    request_queue.push_back(std::move(lock));
    const auto it = std::prev(request_queue.end());
    lock_id_to_iterator_.emplace(it->lock_id, it);
    if (can_grant) {
      Grant(*it);
    }
  }

  void EraseLock(int64_t lock_id) {
    const auto iterator_it = lock_id_to_iterator_.find(lock_id);
    if (iterator_it == lock_id_to_iterator_.end()) {
      return;
    }
    const auto lock_it = iterator_it->second;
    lock_id_to_iterator_.erase(iterator_it);
    const auto request_it = resource_names_to_requests_.find(lock_it->name);
    if (request_it == resource_names_to_requests_.end()) {
      return;
    }
    Queue& request_queue = request_it->second;
    request_queue.erase(lock_it);
    if (request_queue.empty()) {
      resource_names_to_requests_.erase(request_it);
      return;
    }
    // If the front is not granted, the only granted lock has just gone: grant
    // the next exclusive request, or the shared ones at the front.
    if (request_queue.front().granted) {
      return;
    }
    if (request_queue.front().mode == Mode::kExclusive) {
      Grant(request_queue.front());
      return;
    }
    for (auto grantee = request_queue.begin();
         grantee != request_queue.end() && grantee->mode == Mode::kShared;
         ++grantee) {
      CHECK(!grantee->granted);
      Grant(*grantee);
    }
  }

  bool IsEmpty() const { return lock_id_to_iterator_.empty(); }

  std::pair<std::vector<Info>, std::vector<Info>> Snapshot() const {
    std::vector<Info> requests;
    std::vector<Info> held;
    for (const auto& [name, request_queue] : resource_names_to_requests_) {
      for (const Lock& lock : request_queue) {
        (lock.granted ? held : requests)
            .push_back(Info{lock.name, lock.mode, lock.client_id});
      }
    }
    return {std::move(requests), std::move(held)};
  }

 private:
  static void Grant(Lock& lock) {
    CHECK(!lock.granted);
    lock.granted = true;
    lock.client->PostToClient(
        base::BindOnce(&Client::Granted, lock.client, lock.lock_id));
  }

  // By name, in the order of their bytes, as base::flat_map keeps them.
  std::map<std::string, Queue> resource_names_to_requests_;
  std::map<int64_t, Queue::iterator> lock_id_to_iterator_;
};

// static
LockService& LockService::Get() {
  static base::NoDestructor<LockService> service;
  return *service;
}

LockService::LockService() = default;
LockService::~LockService() = default;

int64_t LockService::RequestLock(scoped_refptr<Client> client,
                                 std::string group,
                                 std::string client_id,
                                 std::string name,
                                 Mode mode,
                                 WaitMode wait) {
  int64_t lock_id;
  {
    const base::AutoLock locked(lock_);
    lock_id = ++next_lock_id_;
  }
  Post(base::BindOnce(&LockService::DoRequestLock, base::Unretained(this),
                      std::move(group),
                      Lock(std::move(client), std::move(client_id),
                           std::move(name), mode, lock_id),
                      wait));
  return lock_id;
}

void LockService::QueryState(
    std::string group,
    base::OnceCallback<void(std::vector<Info>, std::vector<Info>)> answer) {
  Post(base::BindOnce(
      [](LockService* service, const std::string& group,
         base::OnceCallback<void(std::vector<Info>, std::vector<Info>)>
             answer) {
        auto [pending, held] = service->SnapshotAndEvict(group);
        Post(base::BindOnce(std::move(answer), std::move(pending),
                            std::move(held)));
      },
      base::Unretained(this), std::move(group), std::move(answer)));
}

LockService::InactiveClient::InactiveClient(scoped_refptr<LockStay> stay,
                                            base::RepeatingClosure evict)
    : stay(std::move(stay)), evict(std::move(evict)) {}
LockService::InactiveClient::InactiveClient(InactiveClient&&) = default;
LockService::InactiveClient& LockService::InactiveClient::operator=(
    InactiveClient&&) = default;
LockService::InactiveClient::~InactiveClient() = default;

// static
void LockService::Evict(const InactiveClient& client) {
  if (client.stay->data != LockStayState::kInactive) {
    return;
  }
  client.stay->data = LockStayState::kEvicted;
  client.evict.Run();
}

void LockService::SetInactive(std::string client_id,
                              scoped_refptr<LockStay> stay,
                              base::RepeatingClosure evict) {
  Post(base::BindOnce(&LockService::DoSetInactive, base::Unretained(this),
                      std::move(client_id), std::move(stay), std::move(evict)));
}

void LockService::SetActive(std::string client_id,
                            scoped_refptr<LockStay> stay) {
  Post(base::BindOnce(&LockService::DoSetActive, base::Unretained(this),
                      std::move(client_id), std::move(stay)));
}

bool LockService::Reactivate(const std::string& client_id, LockStay& stay) {
  const base::AutoLock locked(lock_);
  if (stay.data == LockStayState::kEvicted) {
    return false;
  }
  stay.data = LockStayState::kActive;
  if (const auto found = inactive_clients_.find(client_id);
      found != inactive_clients_.end() && found->second.stay == &stay) {
    inactive_clients_.erase(found);
  }
  return true;
}

void LockService::DoSetInactive(std::string client_id,
                                scoped_refptr<LockStay> stay,
                                base::RepeatingClosure evict) {
  const base::AutoLock locked(lock_);
  // None once a traversal has taken the client back.
  if (stay->data == LockStayState::kActive) {
    return;
  }
  inactive_clients_.insert_or_assign(
      std::move(client_id), InactiveClient(std::move(stay), std::move(evict)));
}

void LockService::DoSetActive(const std::string& client_id,
                              const scoped_refptr<LockStay>& stay) {
  const base::AutoLock locked(lock_);
  if (const auto found = inactive_clients_.find(client_id);
      found != inactive_clients_.end() && found->second.stay == stay) {
    inactive_clients_.erase(found);
  }
}

void LockService::ReleaseLockNow(const std::string& group, int64_t lock_id) {
  DoReleaseLock(group, lock_id);
}

// LockManager::RequestLock(), once the request has reached the browser.
void LockService::DoRequestLock(std::string group, Lock lock, WaitMode wait) {
  if (wait == WaitMode::kPreempt) {
    CHECK_EQ(lock.mode, Mode::kExclusive);
  }
  const base::AutoLock locked(lock_);
  std::unique_ptr<LockGroupState>& state = lock_groups_[group];
  if (!state) {
    state = std::make_unique<LockGroupState>();
  }
  if (wait == WaitMode::kPreempt) {
    state->PreemptLock(std::move(lock));
  } else {
    state->AddRequest(std::move(lock), wait, inactive_clients_);
  }
  if (state->IsEmpty()) {
    lock_groups_.erase(group);
  }
}

void LockService::DoReleaseLock(std::string group, int64_t lock_id) {
  const base::AutoLock locked(lock_);
  const auto it = lock_groups_.find(group);
  if (it == lock_groups_.end()) {
    return;
  }
  it->second->EraseLock(lock_id);
  if (it->second->IsEmpty()) {
    lock_groups_.erase(it);
  }
}

std::pair<std::vector<LockService::Info>, std::vector<LockService::Info>>
LockService::SnapshotAndEvict(const std::string& group) {
  const base::AutoLock locked(lock_);
  const auto it = lock_groups_.find(group);
  if (it == lock_groups_.end()) {
    return {};
  }
  auto snapshot = it->second->Snapshot();
  for (const Info& info : snapshot.second) {
    if (const auto inactive = inactive_clients_.find(info.client_id);
        inactive != inactive_clients_.end()) {
      Evict(inactive->second);
    }
  }
  return snapshot;
}

}  // namespace mitto
