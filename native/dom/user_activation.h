// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The HTML Standard's UserActivation: whether a window has had a user's
// activation, and whether it has one now. navigator.userActivation reads its
// window's frame each time, and the snapshot that postMessage() takes with
// includeUserActivation says how it was then.
//
// Upstream: third_party/blink/renderer/core/frame/user_activation.h
// Upstream: third_party/blink/renderer/core/frame/user_activation.cc

#ifndef MITTO_DOM_USER_ACTIVATION_H_
#define MITTO_DOM_USER_ACTIVATION_H_

#include "mitto/bindings/script_wrappable.h"
#include "mitto/dom/user_activation_state.h"
#include "v8/include/cppgc/member.h"

namespace mitto {

class Window;

class UserActivation final : public bindings::ScriptWrappable {
 public:
  // UserActivation::CreateSnapshot(): the state of `window`'s frame as it is
  // now, in an object, and as another thread's message carries it.
  static UserActivation* CreateSnapshot(const Window& window);
  static UserActivationSnapshot SnapshotOf(const Window& window);

  explicit UserActivation(const UserActivationSnapshot& snapshot);
  explicit UserActivation(Window* window);
  ~UserActivation() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
  void Trace(cppgc::Visitor* visitor) const override;

  // The members of the interface.
  bool HasBeenActive() const;
  bool IsActive() const;

 private:
  const UserActivationSnapshot snapshot_;
  const cppgc::Member<Window> window_;
};

}  // namespace mitto

#endif  // MITTO_DOM_USER_ACTIVATION_H_
