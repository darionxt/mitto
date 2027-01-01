// Copyright 2016 The Chromium Authors
// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/workers/worklet.cc
// Upstream: third_party/blink/renderer/core/workers/worklet_pending_tasks.cc

#include "mitto/dom/worklet.h"

#include <utility>

#include "base/functional/bind.h"
#include "base/notreached.h"
#include "base/strings/strcat.h"
#include "mitto/bindings/dictionaries.h"
#include "mitto/bindings/exception_state.h"
#include "mitto/bindings/per_context_data.h"
#include "mitto/bindings/per_isolate_data.h"
#include "mitto/bindings/script_promise.h"
#include "mitto/bindings/v8_worklet.h"
#include "mitto/dom/dom_exception.h"
#include "mitto/dom/modulator.h"
#include "mitto/dom/serialized_script_value.h"
#include "mitto/dom/window.h"
#include "mitto/dom/window_task.h"
#include "mitto/dom/worklet_global_scope.h"
#include "mitto/dom/worklet_module_responses_map.h"
#include "v8/include/cppgc/persistent.h"
#include "v8/include/v8-context.h"
#include "v8/include/v8-isolate.h"

namespace mitto {
namespace {

// Request::V8RequestCredentialsToCredentialsMode().
FetchCredentialsMode ToCredentialsMode(const std::u16string& credentials) {
  if (credentials == u"omit") {
    return FetchCredentialsMode::kOmit;
  }
  if (credentials == u"include") {
    return FetchCredentialsMode::kInclude;
  }
  return FetchCredentialsMode::kSameOrigin;
}

// A worklet that a Known Gap gives.
class WorkletWithoutScopes : public Worklet {
 public:
  WorkletWithoutScopes() : Worklet(Window::Current()) {}
  ~WorkletWithoutScopes() override = default;

  v8::Local<v8::Promise> AddModule(
      const std::u16string& module_url,
      const bindings::WorkletOptions& options,
      bindings::ExceptionState& exception_state) override {
    v8::Isolate* const isolate = exception_state.GetIsolate();
    bindings::PerIsolateData::From(isolate)->ReportKnownGapOfBehaviour(
        "Worklet.prototype.addModule");
    return bindings::ResolvedUndefinedPromise(isolate);
  }

 private:
  bool NeedsToCreateGlobalScope(size_t count) const override { return false; }
  WorkletGlobalScope* CreateGlobalScope(Window& window,
                                        WorkletScopeFactory& factory) override {
    NOTREACHED();
  }
};

}  // namespace

WorkletPendingTasks::WorkletPendingTasks(
    Worklet& worklet,
    bindings::ScriptPromiseResolver& resolver)
    : resolver_(&resolver), worklet_(&worklet) {}

WorkletPendingTasks::~WorkletPendingTasks() = default;

void WorkletPendingTasks::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(resolver_);
  visitor->Trace(worklet_);
}

void WorkletPendingTasks::Abort(
    const std::optional<SerializedScriptValue>& error) {
  if (counter_ <= 0 && counter_ != kNotStarted) {
    return;
  }
  counter_ = kSettled;
  worklet_->FinishPendingTasks(*this);
  v8::Isolate* const isolate = v8::Isolate::GetCurrent();
  const v8::HandleScope handle_scope(isolate);
  v8::Local<v8::Context> context;
  if (!resolver_->Promise(isolate)->GetCreationContext(isolate).ToLocal(
          &context) ||
      bindings::IsContextGone(isolate, context)) {
    return;
  }
  const v8::Context::Scope context_scope(context);
  resolver_->Reject(
      isolate, error ? error->Deserialize(isolate)
                     : DOMException::Create(
                           u"Unable to load a worklet's module.", u"AbortError")
                           ->ToV8(isolate));
}

void WorkletPendingTasks::DecrementCounter() {
  if (counter_ <= 0 || --counter_ > 0) {
    return;
  }
  worklet_->FinishPendingTasks(*this);
  resolver_->Resolve(v8::Isolate::GetCurrent());
}

// static
bindings::ScriptWrappable* Worklet::CreateForKnownGap(
    const bindings::WrapperTypeInfo& info) {
  return bindings::MakeForKnownGap<WorkletWithoutScopes>(
      info, bindings::V8Worklet::kWrapperTypeInfo);
}

Worklet::Worklet(Window& window)
    : window_(&window),
      module_responses_map_(
          bindings::MakeGarbageCollected<WorkletModuleResponsesMap>()) {
  window.AddContextDestroyedCallback(base::BindOnce(
      [](cppgc::WeakPersistent<Worklet> worklet) {
        if (worklet) {
          worklet->ContextDestroyed();
        }
      },
      cppgc::WeakPersistent<Worklet>(this)));
}

Worklet::~Worklet() = default;

const bindings::WrapperTypeInfo* Worklet::GetWrapperTypeInfo() const {
  return &bindings::V8Worklet::kWrapperTypeInfo;
}

void Worklet::Trace(cppgc::Visitor* visitor) const {
  ScriptWrappable::Trace(visitor);
  visitor->Trace(window_);
  visitor->Trace(module_responses_map_);
  visitor->Trace(global_scopes_);
  visitor->Trace(pending_tasks_set_);
}

// The first half of the "addModule(moduleURL, options)" algorithm:
// https://drafts.css-houdini.org/worklets/#dom-worklet-addmodule
v8::Local<v8::Promise> Worklet::AddModule(
    const std::u16string& module_url,
    const bindings::WorkletOptions& options,
    bindings::ExceptionState& exception_state) {
  if (!window_->HasContext()) {
    exception_state.ThrowDOMException("InvalidStateError",
                                      "This frame is already detached");
    return {};
  }
  // Step 1: "Let promise be a new promise."
  v8::Isolate* const isolate = exception_state.GetIsolate();
  auto* const resolver =
      bindings::MakeGarbageCollected<bindings::ScriptPromiseResolver>(isolate);
  const v8::Local<v8::Promise> promise = resolver->Promise(isolate);
  // Step 3: "Let moduleURLRecord be the result of parsing the moduleURL
  // argument relative to the relevant settings object of this."
  const GURL module_url_record = window_->CompleteUrl(module_url);
  // Step 4: "If moduleURLRecord is failure, then reject promise with a
  // "SyntaxError" DOMException and return promise."
  if (!module_url_record.is_valid()) {
    resolver->Reject(
        isolate, DOMException::Create(
                     base::StrCat({u"'", module_url, u"' is not a valid URL."}),
                     u"SyntaxError")
                     ->ToV8(isolate));
    return promise;
  }
  auto* const pending_tasks =
      bindings::MakeGarbageCollected<WorkletPendingTasks>(*this, *resolver);
  pending_tasks_set_.push_back(pending_tasks);
  // Step 5: "Return promise, and then continue running this algorithm in
  // parallel."
  PostWindowTask(
      window_.Get(), TaskType::kInternalLoading,
      base::BindOnce(
          [](const cppgc::Persistent<Worklet>& worklet, const GURL& module_url,
             FetchCredentialsMode credentials_mode,
             const cppgc::Persistent<WorkletPendingTasks>& pending_tasks) {
            worklet->FetchAndInvokeScript(module_url, credentials_mode,
                                          *pending_tasks);
          },
          cppgc::Persistent<Worklet>(this), module_url_record,
          ToCredentialsMode(options.credentials),
          cppgc::Persistent<WorkletPendingTasks>(pending_tasks)));
  return promise;
}

// The second half of the "addModule(moduleURL, options)" algorithm:
// https://drafts.css-houdini.org/worklets/#dom-worklet-addmodule
void Worklet::FetchAndInvokeScript(const GURL& module_url,
                                   FetchCredentialsMode credentials_mode,
                                   WorkletPendingTasks& pending_tasks) {
  // The Page program's command line has none, and there the promise waits.
  WorkletScopeFactory* const factory = window_->GetWorkletScopeFactory();
  if (!factory || !IsPending(pending_tasks)) {
    return;
  }
  // Step 7: "Let outsideSettings be the relevant settings object of this."
  const WorkletOutsideSettings outside_settings{
      .referrer_policy = window_->GetReferrerPolicy(),
      .insecure_request_policy = window_->InsecureRequestPolicy()};
  // Step 10: "If the worklet's WorkletGlobalScopes is empty, run the following
  // steps:"
  while (NeedsToCreateGlobalScope(global_scopes_.size())) {
    global_scopes_.push_back(CreateGlobalScope(*window_, *factory));
  }
  // Step 11: "Let pendingTaskStruct be a new pending tasks struct with counter
  // initialized to the length of worklet's WorkletGlobalScopes."
  pending_tasks.InitializeCounter(static_cast<int>(global_scopes_.size()));
  // Step 12: "For each workletGlobalScope in the worklet's
  // WorkletGlobalScopes, queue a task on the workletGlobalScope to fetch and
  // invoke a worklet script", which Blink runs here at once.
  for (WorkletGlobalScope* const scope : global_scopes_.ToVector()) {
    RunInContext(scope, [&] {
      scope->FetchAndInvokeScript(module_url, credentials_mode,
                                  outside_settings, pending_tasks);
    });
  }
}

void Worklet::ContextDestroyed() {
  module_responses_map_->Dispose();
  // Their promises stay pending, as the resolvers of a context that has gone
  // settle nothing.
  for (WorkletPendingTasks* const pending_tasks :
       pending_tasks_set_.ToVector()) {
    pending_tasks->Abort(std::nullopt);
  }
  if (WorkletScopeFactory* const factory = window_->GetWorkletScopeFactory()) {
    factory->TerminateGlobalScopes();
  }
  // A script of another window can keep this object, but not the scopes.
  global_scopes_.clear();
}

bool Worklet::IsPending(const WorkletPendingTasks& pending_tasks) const {
  for (size_t i = 0; i < pending_tasks_set_.size(); ++i) {
    if (pending_tasks_set_[i] == &pending_tasks) {
      return true;
    }
  }
  return false;
}

void Worklet::FinishPendingTasks(WorkletPendingTasks& pending_tasks) {
  pending_tasks_set_.EraseIf([&pending_tasks](const WorkletPendingTasks* each) {
    return each == &pending_tasks;
  });
}

}  // namespace mitto
