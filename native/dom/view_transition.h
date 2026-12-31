// Copyright 2023 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// CSS View Transitions' ViewTransition, which startViewTransition() gives:
// Blink's DOMViewTransition, with the three promises and the callback that
// changes the document. The transition itself is a ViewTransitionRun.
//
// Upstream: third_party/blink/renderer/core/view_transition/dom_view_transition.cc
// Upstream: third_party/blink/renderer/core/view_transition/dom_view_transition.h

#ifndef MITTO_DOM_VIEW_TRANSITION_H_
#define MITTO_DOM_VIEW_TRANSITION_H_

#include <optional>

#include "mitto/bindings/script_wrappable.h"
#include "mitto/dom/execution_context.h"
#include "mitto/dom/view_transition_skip_reason.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"
#include "v8/include/v8-function.h"
#include "v8/include/v8-local-handle.h"
#include "v8/include/v8-promise.h"
#include "v8/include/v8-traced-handle.h"

namespace mitto {

class Element;
class SchedulerTaskContext;
class ViewTransitionRun;
class ViewTransitionTypeSet;

class ViewTransition final : public bindings::ScriptWrappable {
 public:
  // `update` is empty for none. `context` is that of the document, or null.
  ViewTransition(ExecutionContext* context,
                 ViewTransitionRun& run,
                 v8::Local<v8::Function> update);
  ~ViewTransition() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
  void Trace(cppgc::Visitor* visitor) const override;

  // The members of the interface.
  void SkipTransition();
  v8::Local<v8::Promise> Finished() const;
  v8::Local<v8::Promise> Ready() const;
  v8::Local<v8::Promise> UpdateCallbackDone() const;
  ViewTransitionTypeSet* Types() const;
  Element* TransitionRoot() const;
  void WaitUntil(v8::Local<v8::Promise> promise);

  // The transition does not animate, or no longer. The callback runs anyway, if
  // it has yet to.
  void DidSkipTransition(ViewTransitionRejection rejection,
                         ViewTransitionSkipReason reason);
  void InvokeDomChangeCallback();
  void DidStartAnimating();
  void DidFinishAnimating();

 private:
  class PromiseProperty;
  class CallbackFinished;
  class CallbackRejected;
  class AwaitedPromiseSettled;

  enum class CallbackResult { kNotInvoked, kRunning, kSucceeded, kFailed };

  // What a promise settles as: nullopt has it fulfilled.
  struct Rejection {
    ViewTransitionRejection rejection;
    ViewTransitionSkipReason reason;
  };

  bool HasContext() const;
  // What the callback gives as a promise, which is rejected if it throws, or
  // empty if V8 ends it. It runs in the current context.
  v8::Local<v8::Promise> CallCallback(v8::Isolate* isolate);
  void NotifyDomCallbackFinished();
  void NotifyDomCallbackRejected(v8::Local<v8::Value> reason);
  void AtMicrotask(PromiseProperty& property,
                   std::optional<Rejection> rejection);
  // Settles `property`, unless something has.
  void HandlePromise(PromiseProperty& property,
                     std::optional<Rejection> rejection);

  const cppgc::Member<ExecutionContext> context_;
  const cppgc::Member<ViewTransitionRun> run_;
  v8::TracedReference<v8::Function> callback_;
  const CallbackRealms realms_;
  // Null without a context, as Blink's.
  const cppgc::Member<PromiseProperty> finished_;
  const cppgc::Member<PromiseProperty> ready_;
  const cppgc::Member<PromiseProperty> update_callback_done_;
  // The state of the task that gave the callback, which it runs with.
  cppgc::Member<SchedulerTaskContext> task_state_;
  CallbackResult callback_result_ = CallbackResult::kNotInvoked;
};

}  // namespace mitto

#endif  // MITTO_DOM_VIEW_TRANSITION_H_
