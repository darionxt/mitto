// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The events that say that a pointer or the mouse left some elements and
// entered others.
//
// Upstream: third_party/blink/renderer/core/input/boundary_event_dispatcher.h
// Upstream: third_party/blink/renderer/core/input/boundary_event_dispatcher.cc

#ifndef MITTO_DOM_BOUNDARY_EVENT_DISPATCHER_H_
#define MITTO_DOM_BOUNDARY_EVENT_DISPATCHER_H_

#include <string_view>

#include "v8/include/cppgc/macros.h"

namespace mitto {

class Node;

class BoundaryEventDispatcher {
  CPPGC_STACK_ALLOCATED();

 public:
  BoundaryEventDispatcher(std::u16string_view over_event,
                          std::u16string_view out_event,
                          std::u16string_view enter_event,
                          std::u16string_view leave_event);
  BoundaryEventDispatcher(const BoundaryEventDispatcher&) = delete;
  BoundaryEventDispatcher& operator=(const BoundaryEventDispatcher&) = delete;
  virtual ~BoundaryEventDispatcher();

  // Either target may be null. `original_exited_target_removed` says that
  // `exited_target` is what the document has left of the one that was under the
  // pointer.
  void SendBoundaryEvents(Node* exited_target,
                          bool original_exited_target_removed,
                          Node* entered_target);

 protected:
  virtual void Dispatch(Node& target,
                        Node* related_target,
                        std::u16string_view type,
                        bool check_for_listener) = 0;

 private:
  void SendBoundaryEventsSameOrigin(Node* exited_target,
                                    bool original_exited_target_removed,
                                    Node* entered_target);

  const std::u16string_view over_event_;
  const std::u16string_view out_event_;
  const std::u16string_view enter_event_;
  const std::u16string_view leave_event_;
};

}  // namespace mitto

#endif  // MITTO_DOM_BOUNDARY_EVENT_DISPATCHER_H_
