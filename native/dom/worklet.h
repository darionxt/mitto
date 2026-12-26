// Copyright 2016 The Chromium Authors
// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/workers/worklet.h
// Upstream: third_party/blink/renderer/core/workers/worklet_pending_tasks.h

#ifndef MITTO_DOM_WORKLET_H_
#define MITTO_DOM_WORKLET_H_

#include <stddef.h>

#include <optional>
#include <string>

#include "mitto/bindings/script_wrappable.h"
#include "mitto/dom/fetcher.h"
#include "mitto/dom/heap_vector.h"
#include "url/gurl.h"
#include "v8/include/cppgc/garbage-collected.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"
#include "v8/include/v8-local-handle.h"
#include "v8/include/v8-promise.h"

namespace mitto {

class PaintWorkletGlobalScope;
class SerializedScriptValue;
class Window;
class Worklet;
class WorkletGlobalScope;
class WorkletModuleResponsesMap;

namespace bindings {
class ExceptionState;
class ScriptPromiseResolver;
struct WorkletOptions;
}  // namespace bindings

// What makes the global scopes of a window's worklets, which the Page program
// gives the window.
class WorkletScopeFactory {
 public:
  virtual ~WorkletScopeFactory() = default;

  // A new global scope of the paint worklet of `window`, ready to run scripts,
  // whose modules `module_responses_map` keeps.
  virtual PaintWorkletGlobalScope* CreatePaintWorkletGlobalScope(
      Window& window,
      WorkletModuleResponsesMap& module_responses_map) = 0;
  // Ends the scopes that it made, as TerminateWorkletGlobalScope() does.
  virtual void TerminateGlobalScopes() = 0;
};

// The "pending tasks struct" of an addModule(), whose promise resolves once
// each global scope has run the module, and rejects with the first failure:
// https://drafts.css-houdini.org/worklets/#pending-tasks-struct
class WorkletPendingTasks final
    : public cppgc::GarbageCollected<WorkletPendingTasks> {
 public:
  WorkletPendingTasks(Worklet& worklet,
                      bindings::ScriptPromiseResolver& resolver);
  ~WorkletPendingTasks();

  void Trace(cppgc::Visitor* visitor) const;

  // Before the first scope starts its fetch.
  void InitializeCounter(int counter) { counter_ = counter; }
  // Rejects the promise, unless it has settled, with a copy of `error`, or an
  // AbortError where there is none.
  void Abort(const std::optional<SerializedScriptValue>& error);
  // One scope more has run the module.
  void DecrementCounter();

 private:
  static constexpr int kNotStarted = -2;
  static constexpr int kSettled = -1;

  // How many scopes have not run the module yet, or one of the two above.
  int counter_ = kNotStarted;
  const cppgc::Member<bindings::ScriptPromiseResolver> resolver_;
  const cppgc::Member<Worklet> worklet_;
};

class Worklet : public bindings::ScriptWrappable {
 public:
  // The one that a Known Gap gives, an AudioContext's AudioWorklet, whose
  // wrapper is of `info`. No global scope runs its modules, so addModule()
  // stays a Known Gap on it.
  static bindings::ScriptWrappable* CreateForKnownGap(
      const bindings::WrapperTypeInfo& info);

  ~Worklet() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
  void Trace(cppgc::Visitor* visitor) const override;

  // The member of the interface.
  virtual v8::Local<v8::Promise> AddModule(
      const std::u16string& module_url,
      const bindings::WorkletOptions& options,
      bindings::ExceptionState& exception_state);

  // `pending_tasks` have settled their promise.
  void FinishPendingTasks(WorkletPendingTasks& pending_tasks);

 protected:
  explicit Worklet(Window& window);

  WorkletModuleResponsesMap& ModuleResponsesMap() const {
    return *module_responses_map_;
  }

 private:
  // Whether another global scope has to be made while there are `count`.
  virtual bool NeedsToCreateGlobalScope(size_t count) const = 0;
  virtual WorkletGlobalScope* CreateGlobalScope(
      Window& window,
      WorkletScopeFactory& factory) = 0;

  void FetchAndInvokeScript(const GURL& module_url,
                            FetchCredentialsMode credentials_mode,
                            WorkletPendingTasks& pending_tasks);
  void ContextDestroyed();
  bool IsPending(const WorkletPendingTasks& pending_tasks) const;

  const cppgc::Member<Window> window_;
  const cppgc::Member<WorkletModuleResponsesMap> module_responses_map_;
  HeapVector<WorkletGlobalScope> global_scopes_;
  // Those of each addModule() that has not settled.
  HeapVector<WorkletPendingTasks> pending_tasks_set_;
};

}  // namespace mitto

#endif  // MITTO_DOM_WORKLET_H_
