// Copyright 2019 The Chromium Authors
// Copyright 2023 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/dom/scheduler.h"

#include <stdint.h>

#include <optional>
#include <tuple>
#include <utility>

#include "base/check.h"
#include "base/functional/bind.h"
#include "base/location.h"
#include "base/task/single_thread_task_runner.h"
#include "base/time/time.h"
#include "mitto/bindings/exception_state.h"
#include "mitto/bindings/v8_scheduler.h"
#include "mitto/bindings/v8_task_signal.h"
#include "mitto/dom/abort_signal.h"
#include "mitto/dom/event_loop.h"
#include "mitto/dom/execution_context.h"
#include "mitto/dom/scheduler_task_context.h"
#include "mitto/dom/task_signal.h"
#include "mitto/dom/window_task.h"
#include "v8/include/cppgc/garbage-collected.h"
#include "v8/include/cppgc/macros.h"
#include "v8/include/cppgc/persistent.h"
#include "v8/include/v8-context.h"
#include "v8/include/v8-exception.h"
#include "v8/include/v8-function.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-microtask-queue.h"
#include "v8/include/v8-primitive.h"
#include "v8/include/v8-traced-handle.h"

namespace mitto {
namespace {

using Priority = SchedulerTaskContext::Priority;

Priority PriorityOf(const std::u16string& priority) {
  if (priority == u"user-blocking") {
    return Priority::kUserBlocking;
  }
  if (priority == u"background") {
    return Priority::kBackground;
  }
  return Priority::kUserVisible;
}

scoped_refptr<base::SingleThreadTaskRunner> RunnerFor(Priority priority,
                                                      bool continuation) {
  // The Page program always makes one before it runs a script.
  EventLoop* const event_loop = EventLoop::Get();
  CHECK(event_loop);
  return event_loop->TaskRunner(
      SchedulerTaskContext::QueueFor(priority, continuation));
}

// The context of the promise that `resolver` settles, if it still runs, a
// window's or a worker's
// it: a resolver of a context that has gone settles nothing.
std::optional<v8::Local<v8::Context>> ResolverContext(
    v8::Isolate* isolate,
    v8::Local<v8::Promise::Resolver> resolver) {
  v8::Local<v8::Context> context;
  if (!resolver->GetPromise()->GetCreationContext(isolate).ToLocal(&context)) {
    return std::nullopt;
  }
  const ExecutionContext* const execution_context =
      ExecutionContext::From(isolate, context);
  if (!execution_context || !execution_context->HasContext()) {
    return std::nullopt;
  }
  return context;
}

// Whether the back/forward cache keeps the window of the promise that
// `resolver` settles frozen, and `run` waits for it, posted again to `runner`
// once the window comes back, as a task of Blink's frozen frame does, which was
// `delayed`.
bool HoldIfFrozen(v8::Isolate* isolate,
                  v8::Local<v8::Promise::Resolver> resolver,
                  scoped_refptr<base::SingleThreadTaskRunner> runner,
                  bool delayed,
                  base::OnceClosure run) {
  v8::Local<v8::Context> context;
  if (!resolver->GetPromise()->GetCreationContext(isolate).ToLocal(&context)) {
    return false;
  }
  ExecutionContext* const frozen = FrozenContext(isolate, context);
  if (!frozen) {
    return false;
  }
  frozen->HoldTaskOf(std::move(runner), std::move(run), delayed);
  return true;
}

// What the scheduler counts of a task or a continuation that waits: once it
// runs, or its signal aborts it, it no longer does, as Blink's cancelled task
// is no longer queued.
class PendingWork {
  CPPGC_DISALLOW_NEW();

 public:
  explicit PendingWork(Scheduler* scheduler) : scheduler_(scheduler) {}

  void Trace(cppgc::Visitor* visitor) const { visitor->Trace(scheduler_); }

  void End() {
    if (!waiting_) {
      return;
    }
    waiting_ = false;
    if (Scheduler* const scheduler = scheduler_.Get()) {
      scheduler->PendingTaskEnded();
    }
  }

 private:
  cppgc::WeakMember<Scheduler> scheduler_;
  bool waiting_ = true;
};

// A postTask() callback, from its post until it has run or its signal aborted
// it.
class DOMTask final : public cppgc::GarbageCollected<DOMTask> {
 public:
  DOMTask(Scheduler* scheduler,
          v8::Isolate* isolate,
          v8::Local<v8::Function> callback,
          v8::Local<v8::Promise::Resolver> resolver,
          SchedulerTaskContext* context,
          bool delayed)
      : pending_(scheduler),
        callback_(isolate, callback),
        resolver_(isolate, resolver),
        context_(context),
        delayed_(delayed) {
    const CallbackRealms realms(isolate, callback);
    callback_relevant_ = realms.relevant();
    callback_incumbent_ = ExecutionContext::Incumbent(isolate);
  }

  void Trace(cppgc::Visitor* visitor) const {
    visitor->Trace(pending_);
    visitor->Trace(callback_);
    visitor->Trace(resolver_);
    visitor->Trace(context_);
    visitor->Trace(callback_relevant_);
    visitor->Trace(callback_incumbent_);
  }

  // The posted task, which no longer waits once it runs.
  void Run() {
    // One that an abort cancelled has let its resolver go, and waits no more.
    if (cancelled_) {
      return;
    }
    v8::Isolate* const isolate = v8::Isolate::GetCurrent();
    const v8::HandleScope handle_scope(isolate);
    if (HoldIfFrozen(
            isolate, resolver_.Get(isolate),
            RunnerFor(context_->priority(), /*continuation=*/false), delayed_,
            base::BindOnce([](cppgc::Persistent<DOMTask> task) { task->Run(); },
                           cppgc::Persistent<DOMTask>(this)))) {
      return;
    }
    pending_.End();
    Invoke();
  }
  void OnAbort();

 private:
  void Invoke();

  PendingWork pending_;
  v8::TracedReference<v8::Function> callback_;
  v8::TracedReference<v8::Promise::Resolver> resolver_;
  const cppgc::Member<SchedulerTaskContext> context_;
  // The realms that the callback came from, which it runs only while both
  // have their contexts.
  cppgc::Member<ExecutionContext> callback_relevant_;
  cppgc::Member<ExecutionContext> callback_incumbent_;
  const bool delayed_;
  bool started_ = false;
  bool cancelled_ = false;
  bool running_async_ = false;
  bool finished_ = false;
};

// DOMTask::Invoke() and InvokeInternal(): the callback runs with no arguments
// and undefined for `this`, with its state current, and the promise settles as
// it returns or throws.
void DOMTask::Invoke() {
  if (cancelled_) {
    return;
  }
  started_ = true;
  v8::Isolate* const isolate = v8::Isolate::GetCurrent();
  const v8::HandleScope handle_scope(isolate);
  const v8::Local<v8::Promise::Resolver> resolver = resolver_.Get(isolate);
  const std::optional<v8::Local<v8::Context>> context =
      ResolverContext(isolate, resolver);
  if (!context) {
    finished_ = true;
    return;
  }
  // A callback of a realm whose context has gone runs nothing, and its
  // promise never settles, as DOMTask::Invoke() returns for it.
  if (callback_relevant_ && !callback_relevant_->HasContext()) {
    finished_ = true;
    callback_.Reset();
    return;
  }
  const v8::Context::Scope context_scope(*context);
  const SchedulerTaskScope task_scope(isolate, context_.Get());
  const v8::MicrotasksScope microtasks_scope(
      *context, v8::MicrotasksScope::kRunMicrotasks);
  bool pending = false;
  {
    const v8::TryCatch try_catch(isolate);
    v8::Local<v8::Value> result;
    // One that a realm whose context has gone gave throws, as InvokeInternal()
    // calls it, an Error of its own realm, which the promise rejects with.
    const v8::Local<v8::Function> callback = callback_.Get(isolate);
    if (callback_incumbent_ && !callback_incumbent_->HasContext()) {
      v8::Local<v8::Context> relevant;
      if (!callback->GetCreationContext(isolate).ToLocal(&relevant)) {
        relevant = *context;
      }
      ExecutionContext::ThrowCallbackNotRunnable(isolate, relevant);
      std::ignore = resolver->Reject(*context, try_catch.Exception());
    } else if (callback->Call(*context, v8::Undefined(isolate), 0, nullptr)
                   .ToLocal(&result)) {
      pending = result->IsPromise() &&
                result.As<v8::Promise>()->State() == v8::Promise::kPending;
      std::ignore = resolver->Resolve(*context, result);
    } else if (try_catch.HasCaught() && try_catch.CanContinue()) {
      std::ignore = resolver->Reject(*context, try_catch.Exception());
    }
  }
  // Until a pending result settles, an abort does nothing to the promise, as
  // it does nothing once the task has finished.
  running_async_ = pending;
  finished_ = !pending;
  callback_.Reset();
}

// DOMTask::OnAbort(): before the callback has run, or while it runs, the
// promise rejects with the signal's reason.
// A task that had not started no longer waits, and lets its callback go, as
// Blink cancels its queued task.
void DOMTask::OnAbort() {
  if (finished_) {
    return;
  }
  cancelled_ = true;
  if (running_async_) {
    return;
  }
  pending_.End();
  v8::Isolate* const isolate = v8::Isolate::GetCurrent();
  const v8::HandleScope handle_scope(isolate);
  const v8::Local<v8::Promise::Resolver> resolver = resolver_.Get(isolate);
  const std::optional<v8::Local<v8::Context>> context =
      ResolverContext(isolate, resolver);
  if (context) {
    const v8::Context::Scope context_scope(*context);
    std::ignore =
        resolver->Reject(*context, context_->abort_source()->Reason());
  }
  if (!started_) {
    callback_.Reset();
    resolver_.Reset();
  }
}

// A continuation of yield(), from its post until it has run or its signal
// aborted it.
class DOMTaskContinuation final
    : public cppgc::GarbageCollected<DOMTaskContinuation> {
 public:
  DOMTaskContinuation(Scheduler* scheduler,
                      v8::Isolate* isolate,
                      v8::Local<v8::Promise::Resolver> resolver,
                      AbortSignal* signal,
                      Priority priority)
      : pending_(scheduler),
        resolver_(isolate, resolver),
        signal_(signal),
        priority_(priority) {}

  void Trace(cppgc::Visitor* visitor) const {
    visitor->Trace(pending_);
    visitor->Trace(resolver_);
    visitor->Trace(signal_);
  }

  // DOMTaskContinuation::Invoke(): the promise resolves.
  void Invoke() {
    v8::Isolate* const held_isolate = v8::Isolate::GetCurrent();
    const v8::HandleScope held_scope(held_isolate);
    if (!finished_ &&
        HoldIfFrozen(held_isolate, resolver_.Get(held_isolate),
                     RunnerFor(priority_, /*continuation=*/true),
                     /*delayed=*/false,
                     base::BindOnce(
                         [](cppgc::Persistent<DOMTaskContinuation> task) {
                           task->Invoke();
                         },
                         cppgc::Persistent<DOMTaskContinuation>(this)))) {
      return;
    }
    pending_.End();
    if (finished_) {
      return;
    }
    finished_ = true;
    v8::Isolate* const isolate = v8::Isolate::GetCurrent();
    const v8::HandleScope handle_scope(isolate);
    const v8::Local<v8::Promise::Resolver> resolver = resolver_.Get(isolate);
    const std::optional<v8::Local<v8::Context>> context =
        ResolverContext(isolate, resolver);
    if (!context) {
      return;
    }
    const v8::Context::Scope context_scope(*context);
    const v8::MicrotasksScope microtasks_scope(
        *context, v8::MicrotasksScope::kRunMicrotasks);
    std::ignore = resolver->Resolve(*context, v8::Undefined(isolate));
  }

  // DOMTaskContinuation::OnAbort(): the promise rejects with the signal's
  // reason, and the continuation does not run.
  void OnAbort() {
    if (finished_) {
      return;
    }
    finished_ = true;
    pending_.End();
    v8::Isolate* const isolate = v8::Isolate::GetCurrent();
    const v8::HandleScope handle_scope(isolate);
    const v8::Local<v8::Promise::Resolver> resolver = resolver_.Get(isolate);
    const std::optional<v8::Local<v8::Context>> context =
        ResolverContext(isolate, resolver);
    if (!context) {
      return;
    }
    const v8::Context::Scope context_scope(*context);
    std::ignore = resolver->Reject(*context, signal_->Reason());
  }

 private:
  PendingWork pending_;
  v8::TracedReference<v8::Promise::Resolver> resolver_;
  const cppgc::Member<AbortSignal> signal_;
  const Priority priority_;
  bool finished_ = false;
};

// The abort algorithm of a task or a continuation, held weakly, as Blink binds
// it.
template <typename T>
class AbortAlgorithm final : public AbortSignal::Algorithm {
 public:
  explicit AbortAlgorithm(T* target) : target_(target) {}

  void Run() override {
    if (T* const target = target_.Get()) {
      target->OnAbort();
    }
  }

  void Trace(cppgc::Visitor* visitor) const override {
    AbortSignal::Algorithm::Trace(visitor);
    visitor->Trace(target_);
  }

 private:
  const cppgc::WeakMember<T> target_;
};

}  // namespace

Scheduler::Scheduler(ExecutionContext* context) : context_(context) {}

Scheduler::~Scheduler() = default;

const bindings::WrapperTypeInfo* Scheduler::GetWrapperTypeInfo() const {
  return &bindings::V8Scheduler::kWrapperTypeInfo;
}

void Scheduler::Trace(cppgc::Visitor* visitor) const {
  bindings::ScriptWrappable::Trace(visitor);
  visitor->Trace(context_);
}

bool Scheduler::CheckAttached(bindings::ExceptionState& exception_state) const {
  const ExecutionContext* const context = context_.Get();
  if (!context || !context->HasContext()) {
    exception_state.ThrowDOMException("NotSupportedError",
                                      "Current window is detached");
    return false;
  }
  return true;
}

// DOMScheduler::postTask().
v8::Local<v8::Promise> Scheduler::PostTask(
    v8::Local<v8::Function> callback,
    const bindings::SchedulerPostTaskOptions& options,
    bindings::ExceptionState& exception_state) {
  if (!CheckAttached(exception_state)) {
    return {};
  }
  v8::Isolate* const isolate = v8::Isolate::GetCurrent();
  const v8::Local<v8::Context> context = isolate->GetCurrentContext();
  v8::Local<v8::Promise::Resolver> resolver;
  if (!v8::Promise::Resolver::New(context).ToLocal(&resolver)) {
    return {};
  }
  AbortSignal* const signal = options.signal ? *options.signal : nullptr;
  if (signal && signal->Aborted()) {
    std::ignore = resolver->Reject(context, signal->Reason());
    return resolver->GetPromise();
  }
  // The priority option overrides the signal's; with neither, user-visible.
  Priority priority = Priority::kUserVisible;
  if (options.priority) {
    priority = PriorityOf(*options.priority);
  } else if (signal && signal->GetWrapperTypeInfo() ==
                           &bindings::V8TaskSignal::kWrapperTypeInfo) {
    priority = PriorityOf(static_cast<TaskSignal*>(signal)->Priority());
  }
  auto* const task_context =
      bindings::MakeGarbageCollected<SchedulerTaskContext>(context_.Get(),
                                                           signal, priority);
  DOMTask* const task = bindings::MakeGarbageCollected<DOMTask>(
      this, isolate, callback, resolver, task_context, options.delay > 0);
  if (signal) {
    signal->AddAlgorithm(
        bindings::MakeGarbageCollected<AbortAlgorithm<DOMTask>>(task));
  }
  ++pending_tasks_;
  RunnerFor(priority, /*continuation=*/false)
      ->PostDelayedTask(
          FROM_HERE,
          base::BindOnce([](cppgc::Persistent<DOMTask> task) { task->Run(); },
                         cppgc::Persistent<DOMTask>(task)),
          base::Milliseconds(options.delay));
  return resolver->GetPromise();
}

// DOMScheduler::yield().
v8::Local<v8::Promise> Scheduler::Yield(
    bindings::ExceptionState& exception_state) {
  if (!CheckAttached(exception_state)) {
    return {};
  }
  v8::Isolate* const isolate = v8::Isolate::GetCurrent();
  const v8::Local<v8::Context> context = isolate->GetCurrentContext();
  v8::Local<v8::Promise::Resolver> resolver;
  if (!v8::Promise::Resolver::New(context).ToLocal(&resolver)) {
    return {};
  }
  SchedulerTaskContext* task_context = SchedulerTaskContext::Current(isolate);
  if (task_context && !task_context->CanPropagateTo(context_.Get())) {
    task_context = nullptr;
  }
  AbortSignal* const abort_source =
      task_context ? task_context->abort_source() : nullptr;
  if (abort_source && abort_source->Aborted()) {
    std::ignore = resolver->Reject(context, abort_source->Reason());
    return resolver->GetPromise();
  }
  const Priority priority =
      task_context ? task_context->priority() : Priority::kUserVisible;
  DOMTaskContinuation* const continuation =
      bindings::MakeGarbageCollected<DOMTaskContinuation>(
          this, isolate, resolver, abort_source, priority);
  if (abort_source) {
    abort_source->AddAlgorithm(
        bindings::MakeGarbageCollected<AbortAlgorithm<DOMTaskContinuation>>(
            continuation));
  }
  ++pending_tasks_;
  RunnerFor(priority, /*continuation=*/true)
      ->PostTask(FROM_HERE,
                 base::BindOnce(
                     [](cppgc::Persistent<DOMTaskContinuation> continuation) {
                       continuation->Invoke();
                     },
                     cppgc::Persistent<DOMTaskContinuation>(continuation)));
  return resolver->GetPromise();
}

}  // namespace mitto
