// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The Early Detection of Input Events specification's Scheduling,
// navigator.scheduling, whose isInputPending() says whether the user's input
// waits for the page's main thread.
//
// Upstream: third_party/blink/renderer/core/frame/scheduling.h
// Upstream: third_party/blink/renderer/core/frame/scheduling.cc
// Upstream: third_party/blink/renderer/core/frame/local_frame.cc

#ifndef MITTO_DOM_SCHEDULING_H_
#define MITTO_DOM_SCHEDULING_H_

#include "mitto/bindings/script_wrappable.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

namespace bindings {
struct IsInputPendingOptions;
}  // namespace bindings
class Window;

class Scheduling final : public bindings::ScriptWrappable {
 public:
  explicit Scheduling(Window* window);
  ~Scheduling() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
  void Trace(cppgc::Visitor* visitor) const override;

  // The member of the interface.
  bool IsInputPending(const bindings::IsInputPendingOptions& options) const;

 private:
  const cppgc::Member<Window> window_;
};

}  // namespace mitto

#endif  // MITTO_DOM_SCHEDULING_H_
