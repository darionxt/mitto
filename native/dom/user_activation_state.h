// Copyright 2017 The Chromium Authors
// Copyright 2022 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The user activation of a frame: whether it has ever had one, the sticky
// bit, and whether it has one now that has neither expired nor been consumed,
// the transient bit. Frame spreads both over its frame tree, as Blink's does:
// input in a frame activates its ancestors and the frames of its origin, and
// what consumes an activation consumes that of the whole tree.
//
// Upstream: third_party/blink/public/common/frame/user_activation_state.h
// Upstream: third_party/blink/common/frame/user_activation_state.cc
// Upstream: third_party/blink/public/common/frame/history_user_activation_state.h

#ifndef MITTO_DOM_USER_ACTIVATION_STATE_H_
#define MITTO_DOM_USER_ACTIVATION_STATE_H_

#include "base/time/time.h"

namespace mitto {

// The expiry time should be long enough to allow network round trips even in a
// very slow connection (to support xhr-like calls with user activation), yet
// not too long to make an "unattended" page feel activated.
inline constexpr base::TimeDelta kActivationLifespan = base::Seconds(5);

class UserActivationState {
 public:
  // Marks the user activation state as active, which sets the sticky state to
  // true and updates the transient state timestamp to "now".
  void Activate() {
    has_been_active_ = true;
    transient_state_expiry_time_ = base::TimeTicks::Now() + kActivationLifespan;
  }
  // Used when propagating user activation state across navigations.
  void SetHasBeenActive() { has_been_active_ = true; }
  void Clear() { *this = UserActivationState(); }

  // Returns the sticky activation state, which is |true| if the frame has ever
  // seen an activation.
  bool HasBeenActive() const { return has_been_active_; }
  // Returns the transient activation state, which is |true| if the frame has
  // recently been activated and the transient state hasn't been consumed yet.
  bool IsActive() const {
    return base::TimeTicks::Now() <= transient_state_expiry_time_;
  }
  // Consumes the transient activation state if available, and returns |true| if
  // successfully consumed.
  bool ConsumeIfActive() {
    const bool active = IsActive();
    transient_state_expiry_time_ = base::TimeTicks();
    return active;
  }

 private:
  bool has_been_active_ = false;
  base::TimeTicks transient_state_expiry_time_;
};

// The history user activation of a frame, which lasts until something consumes
// it: a close watcher whose cancel event a page canceled.
class HistoryUserActivationState {
 public:
  void Activate() { user_activation_time_ = base::TimeTicks::Now(); }
  void Consume() { last_used_user_activation_time_ = user_activation_time_; }
  bool IsActive() const {
    return last_used_user_activation_time_ != user_activation_time_;
  }

 private:
  base::TimeTicks user_activation_time_;
  base::TimeTicks last_used_user_activation_time_;
};

// What a message carries of its sender's activation, as Blink's
// mojom::UserActivationSnapshot.
struct UserActivationSnapshot {
  bool has_been_active = false;
  bool is_active = false;
};

}  // namespace mitto

#endif  // MITTO_DOM_USER_ACTIVATION_STATE_H_
