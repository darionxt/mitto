// Copyright 2023 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/dom/view_transition.h"

#include <string>
#include <string_view>

#include "base/check_op.h"
#include "base/functional/bind.h"
#include "base/notreached.h"
#include "base/strings/strcat.h"
#include "mitto/bindings/script_function.h"
#include "mitto/bindings/script_promise.h"
#include "mitto/bindings/v8_view_transition.h"
#include "mitto/dom/element.h"
#include "mitto/dom/event_loop.h"
#include "mitto/dom/miscellaneous_operations.h"
#include "mitto/dom/scheduler_task_context.h"
#include "mitto/dom/view_transition_run.h"
#include "mitto/dom/view_transition_type_set.h"
#include "mitto/dom/window_task.h"
#include "v8/include/cppgc/persistent.h"
#include "v8/include/v8-context.h"
#include "v8/include/v8-exception.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-microtask-queue.h"
#include "v8/include/v8-primitive.h"

namespace mitto {

namespace {

v8::Local<v8::Value> ExceptionFor(v8::Isolate* isolate,
                                  ViewTransitionRejection rejection,
                                  ViewTransitionSkipReason reason) {
  std::string_view name;
  std::string_view message;
  switch (rejection) {
    case ViewTransitionRejection::kAbort:
      name = "AbortError";
      message = "Transition was skipped. ";
      break;
    case ViewTransitionRejection::kInvalidState:
      name = "InvalidStateError";
      message = "Transition was aborted because of invalid state. ";
      break;
    case ViewTransitionRejection::kTimeout:
      name = "TimeoutError";
      message = "Transition was aborted because of timeout in DOM update. ";
      break;
  }
  return CreateDOMException(
      isolate, name, base::StrCat({message, SkipReasonToString(reason)}));
}

}  // namespace

// ScriptPromiseProperty: a promise that a script may not have asked for yet.
class ViewTransition::PromiseProperty final
    : public cppgc::GarbageCollected<ViewTransition::PromiseProperty> {
 public:
  void Trace(cppgc::Visitor* visitor) const { visitor->Trace(resolver_); }

  bool IsPending() const {
    return !is_resolved_ && !(resolver_ && resolver_->IsSettled());
  }

  v8::Local<v8::Promise> Promise(v8::Isolate* isolate) {
    if (!resolver_) {
      resolver_ =
          bindings::MakeGarbageCollected<bindings::ScriptPromiseResolver>(
              isolate);
      if (is_resolved_) {
        resolver_->Resolve(isolate);
      }
    }
    return resolver_->Promise(isolate);
  }

  void Resolve(v8::Isolate* isolate) {
    is_resolved_ = true;
    if (resolver_) {
      resolver_->Resolve(isolate);
    }
  }

  // The promise is there afterwards, so that a rejection that no script handles
  // is reported.
  void Reject(v8::Isolate* isolate, v8::Local<v8::Value> reason) {
    Promise(isolate);
    resolver_->Reject(isolate, reason);
  }

 private:
  cppgc::Member<bindings::ScriptPromiseResolver> resolver_;
  bool is_resolved_ = false;
};

class ViewTransition::CallbackFinished final : public bindings::ScriptFunction {
 public:
  explicit CallbackFinished(ViewTransition& transition)
      : transition_(&transition) {}

  v8::Local<v8::Value> Call(v8::Isolate* isolate,
                            v8::Local<v8::Value> value) override {
    transition_->NotifyDomCallbackFinished();
    return v8::Undefined(isolate);
  }

  void Trace(cppgc::Visitor* visitor) const override {
    bindings::ScriptFunction::Trace(visitor);
    visitor->Trace(transition_);
  }

 private:
  const cppgc::Member<ViewTransition> transition_;
};

class ViewTransition::CallbackRejected final : public bindings::ScriptFunction {
 public:
  explicit CallbackRejected(ViewTransition& transition)
      : transition_(&transition) {}

  v8::Local<v8::Value> Call(v8::Isolate* isolate,
                            v8::Local<v8::Value> value) override {
    transition_->NotifyDomCallbackRejected(value);
    return v8::Undefined(isolate);
  }

  void Trace(cppgc::Visitor* visitor) const override {
    bindings::ScriptFunction::Trace(visitor);
    visitor->Trace(transition_);
  }

 private:
  const cppgc::Member<ViewTransition> transition_;
};

class ViewTransition::AwaitedPromiseSettled final
    : public bindings::ScriptFunction {
 public:
  explicit AwaitedPromiseSettled(ViewTransitionRun& run) : run_(&run) {}

  v8::Local<v8::Value> Call(v8::Isolate* isolate,
                            v8::Local<v8::Value> value) override {
    run_->DecrementWaitUntilPromises();
    return v8::Undefined(isolate);
  }

  void Trace(cppgc::Visitor* visitor) const override {
    bindings::ScriptFunction::Trace(visitor);
    visitor->Trace(run_);
  }

 private:
  const cppgc::Member<ViewTransitionRun> run_;
};

ViewTransition::ViewTransition(ExecutionContext* context,
                               ViewTransitionRun& run,
                               v8::Local<v8::Function> update)
    : context_(context),
      run_(&run),
      realms_(update.IsEmpty()
                  ? CallbackRealms()
                  : CallbackRealms(v8::Isolate::GetCurrent(), update)),
      finished_(context ? bindings::MakeGarbageCollected<PromiseProperty>()
                        : nullptr),
      ready_(context ? bindings::MakeGarbageCollected<PromiseProperty>()
                     : nullptr),
      update_callback_done_(
          context ? bindings::MakeGarbageCollected<PromiseProperty>()
                  : nullptr) {
  if (!update.IsEmpty()) {
    v8::Isolate* const isolate = v8::Isolate::GetCurrent();
    callback_.Reset(isolate, update);
    if (context) {
      task_state_ = SchedulerTaskContext::Current(isolate);
    }
  }
}

ViewTransition::~ViewTransition() = default;

const bindings::WrapperTypeInfo* ViewTransition::GetWrapperTypeInfo() const {
  return &bindings::V8ViewTransition::kWrapperTypeInfo;
}

void ViewTransition::Trace(cppgc::Visitor* visitor) const {
  bindings::ScriptWrappable::Trace(visitor);
  visitor->Trace(context_);
  visitor->Trace(run_);
  visitor->Trace(callback_);
  visitor->Trace(finished_);
  visitor->Trace(ready_);
  visitor->Trace(update_callback_done_);
  visitor->Trace(task_state_);
}

void ViewTransition::SkipTransition() {
  run_->SkipTransition(ViewTransitionRejection::kAbort,
                       ViewTransitionSkipReason::kUserSkipped);
}

v8::Local<v8::Promise> ViewTransition::Finished() const {
  v8::Isolate* const isolate = v8::Isolate::GetCurrent();
  return finished_ ? finished_->Promise(isolate)
                   : bindings::ResolvedUndefinedPromise(isolate);
}

v8::Local<v8::Promise> ViewTransition::Ready() const {
  v8::Isolate* const isolate = v8::Isolate::GetCurrent();
  return ready_ ? ready_->Promise(isolate)
                : bindings::RejectedPromise(
                      isolate, CreateDOMException(isolate, "AbortError",
                                                  "Transition was skipped"));
}

v8::Local<v8::Promise> ViewTransition::UpdateCallbackDone() const {
  v8::Isolate* const isolate = v8::Isolate::GetCurrent();
  return update_callback_done_
             ? update_callback_done_->Promise(isolate)
             : bindings::RejectedPromise(
                   isolate, CreateDOMException(isolate, "AbortError",
                                               "Transition was skipped"));
}

ViewTransitionTypeSet* ViewTransition::Types() const {
  return &run_->Types();
}

Element* ViewTransition::TransitionRoot() const {
  return run_->Scope();
}

void ViewTransition::WaitUntil(v8::Local<v8::Promise> promise) {
  if (promise.IsEmpty()) {
    return;
  }
  run_->IncrementWaitUntilPromises();
  auto* const settled =
      bindings::MakeGarbageCollected<AwaitedPromiseSettled>(*run_);
  bindings::PromiseThen(v8::Isolate::GetCurrent(), promise, settled, settled);
}

void ViewTransition::DidSkipTransition(ViewTransitionRejection rejection,
                                       ViewTransitionSkipReason reason) {
  if (!HasContext()) {
    return;
  }
  if (ready_->IsPending()) {
    AtMicrotask(*ready_, Rejection{rejection, reason});
  }
  switch (callback_result_) {
    case CallbackResult::kNotInvoked:
      // It runs from a task of its own, even if this is called where script may
      // run.
      run_->DidScheduleDomCallbackOfSkipped();
      PostTaskInContext(
          context_, TaskType::kMiscPlatformAPI,
          base::BindOnce(&ViewTransition::InvokeDomChangeCallback,
                         cppgc::Persistent<ViewTransition>(this)));
      break;
    case CallbackResult::kRunning:
    case CallbackResult::kFailed:
      // `finished` follows the callback, or has.
      break;
    case CallbackResult::kSucceeded:
      AtMicrotask(*finished_, std::nullopt);
      break;
  }
}

void ViewTransition::InvokeDomChangeCallback() {
  CHECK(callback_result_ == CallbackResult::kNotInvoked);
  if (!HasContext()) {
    run_->DidInvokeDomCallback();
    return;
  }
  callback_result_ = CallbackResult::kRunning;
  ExecutionContext* const relevant =
      callback_.IsEmpty() ? context_.Get() : realms_.relevant();
  const bool did_run = RunInContext(relevant, [this] {
    v8::Isolate* const isolate = v8::Isolate::GetCurrent();
    const v8::Local<v8::Promise> result =
        callback_.IsEmpty() ? bindings::ResolvedUndefinedPromise(isolate)
                            : CallCallback(isolate);
    if (result.IsEmpty()) {
      return;
    }
    bindings::PromiseThen(
        isolate, result,
        bindings::MakeGarbageCollected<CallbackFinished>(*this),
        bindings::MakeGarbageCollected<CallbackRejected>(*this));
  });
  if (!did_run) {
    // The frame that the callback came from has gone.
    const Rejection rejection{ViewTransitionRejection::kAbort,
                              ViewTransitionSkipReason::kContextDestroyed};
    HandlePromise(*update_callback_done_, rejection);
    HandlePromise(*finished_, rejection);
  }
  run_->DidInvokeDomCallback();
}

v8::Local<v8::Promise> ViewTransition::CallCallback(v8::Isolate* isolate) {
  if (!realms_.IsRunnable()) {
    return bindings::RejectedPromise(
        isolate,
        CreateDOMException(isolate, "AbortError", "Transition was skipped"));
  }
  const v8::Local<v8::Context> context = isolate->GetCurrentContext();
  const SchedulerTaskScope task_scope(isolate, task_state_);
  // CallbackInvokeHelper backs up the incumbent realm that gave the callback,
  // around the microtasks that it runs once it returns.
  std::optional<v8::Context::BackupIncumbentScope> incumbent_scope;
  if (v8::Local<v8::Context> incumbent_context;
      ExecutionContext::V8ContextOf(isolate, realms_.incumbent())
          .ToLocal(&incumbent_context)) {
    incumbent_scope.emplace(incumbent_context);
  }
  const v8::TryCatch try_catch(isolate);
  const v8::MicrotasksScope microtasks_scope(
      context, v8::MicrotasksScope::kRunMicrotasks);
  v8::Local<v8::Value> value;
  if (callback_.Get(isolate)
          ->Call(context, v8::Undefined(isolate), 0, nullptr)
          .ToLocal(&value)) {
    return bindings::PromiseResolve(isolate, value);
  }
  return try_catch.HasTerminated()
             ? v8::Local<v8::Promise>()
             : bindings::RejectedPromise(isolate, try_catch.Exception());
}

void ViewTransition::DidStartAnimating() {
  if (HasContext()) {
    AtMicrotask(*ready_, std::nullopt);
  }
}

void ViewTransition::DidFinishAnimating() {
  if (HasContext()) {
    AtMicrotask(*finished_, std::nullopt);
  }
}

bool ViewTransition::HasContext() const {
  return context_ && context_->HasContext();
}

void ViewTransition::NotifyDomCallbackFinished() {
  CHECK(callback_result_ == CallbackResult::kRunning);
  v8::Isolate* const isolate = v8::Isolate::GetCurrent();
  update_callback_done_->Resolve(isolate);
  if (run_->IsDone()) {
    finished_->Resolve(isolate);
  }
  callback_result_ = CallbackResult::kSucceeded;
  run_->NotifyDomCallbackFinished(/*success=*/true);
}

void ViewTransition::NotifyDomCallbackRejected(v8::Local<v8::Value> reason) {
  CHECK(callback_result_ == CallbackResult::kRunning);
  // The callback may be of another realm. A promise that no script has asked
  // for yet is one of the document's all the same.
  RunInContext(context_, [this, reason] {
    v8::Isolate* const isolate = v8::Isolate::GetCurrent();
    update_callback_done_->Reject(isolate, reason);
    if (!run_->IsDone()) {
      ready_->Reject(isolate, reason);
    }
    finished_->Reject(isolate, reason);
  });
  callback_result_ = CallbackResult::kFailed;
  run_->NotifyDomCallbackFinished(/*success=*/false);
}

void ViewTransition::AtMicrotask(PromiseProperty& property,
                                 std::optional<Rejection> rejection) {
  RunInContext(context_, [this, &property, rejection] {
    EnqueueMicrotask(
        v8::Isolate::GetCurrent(),
        base::BindOnce(
            [](const cppgc::Persistent<ViewTransition>& transition,
               const cppgc::Persistent<PromiseProperty>& property,
               std::optional<Rejection> rejection) {
              transition->HandlePromise(*property, rejection);
            },
            cppgc::Persistent<ViewTransition>(this),
            cppgc::Persistent<PromiseProperty>(&property), rejection));
  });
}

void ViewTransition::HandlePromise(PromiseProperty& property,
                                   std::optional<Rejection> rejection) {
  if (!property.IsPending()) {
    return;
  }
  RunInContext(context_, [&property, &rejection] {
    v8::Isolate* const isolate = v8::Isolate::GetCurrent();
    if (rejection) {
      property.Reject(isolate, ExceptionFor(isolate, rejection->rejection,
                                            rejection->reason));
    } else {
      property.Resolve(isolate);
    }
  });
}

}  // namespace mitto
