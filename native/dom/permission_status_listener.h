// Copyright 2021 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Permissions' PermissionStatusListener: the state of one kind of permission,
// which each PermissionStatus that a context made of the kind shares. A query
// gives it the state of its answer, with no change event, and the Session
// tells it of a change, which fires one at each of them. Only the permissions
// of Local Network Access change in a Page, so a PermissionStatus of any other
// kind has nothing to listen for.
//
// Upstream: third_party/blink/renderer/modules/permissions/permission_status_listener.h
// Upstream: third_party/blink/renderer/modules/permissions/permission_status_listener.cc

#ifndef MITTO_DOM_PERMISSION_STATUS_LISTENER_H_
#define MITTO_DOM_PERMISSION_STATUS_LISTENER_H_

#include <string>

#include "mitto/dom/heap_vector.h"
#include "v8/include/cppgc/garbage-collected.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

class PermissionStatus;

class PermissionStatusListener final
    : public cppgc::GarbageCollected<PermissionStatusListener> {
 public:
  // `kind` is the number that Permissions knows the kind of permission by, and
  // `name` the name of the first descriptor that asked about it.
  PermissionStatusListener(int kind, std::u16string name);
  PermissionStatusListener(const PermissionStatusListener&) = delete;
  PermissionStatusListener& operator=(const PermissionStatusListener&) = delete;
  ~PermissionStatusListener();

  void Trace(cppgc::Visitor* visitor) const;

  int kind() const { return kind_; }
  const std::u16string& name() const { return name_; }
  const std::u16string& state() const { return state_; }

  // What a query was answered.
  void SetStatus(std::u16string state) { state_ = std::move(state); }
  // The state changed, unless it is `state` already.
  void OnPermissionStatusChange(std::u16string state);

  // `observer` hears of each change, and stays until the context goes, as
  // Blink's PermissionStatus::HasPendingActivity() keeps it while it listens.
  void AddObserver(PermissionStatus& observer);
  // StartListening(), once, as the document or worker whose ID is `context`:
  // the browser's PermissionServiceContext goes with the document that made
  // it, so a window that keeps its listeners for another document hears no
  // change of theirs again. 0 until then.
  void StartListening(uint64_t context) { listens_as_ = context; }
  uint64_t listens_as() const { return listens_as_; }
  void ContextDestroyed();

 private:
  const int kind_;
  const std::u16string name_;
  std::u16string state_;
  uint64_t listens_as_ = 0;
  // In the order that they were made.
  HeapVector<PermissionStatus> observers_;
};

}  // namespace mitto

#endif  // MITTO_DOM_PERMISSION_STATUS_LISTENER_H_
