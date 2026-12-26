// Copyright 2016 The Chromium Authors
// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The global scopes of one window's worklets, which run on the Page's main
// thread, in the window's isolate, and say what goes wrong in them in the
// window's console.
//
// Upstream: third_party/blink/renderer/modules/csspaint/paint_worklet_global_scope_proxy.h

#ifndef MITTO_PAGE_PAGE_WORKLET_SCOPES_H_
#define MITTO_PAGE_PAGE_WORKLET_SCOPES_H_

#include <memory>
#include <vector>

#include "base/memory/raw_ptr.h"
#include "base/memory/raw_ref.h"
#include "mitto/dom/dom_timer.h"
#include "mitto/dom/execution_context.h"
#include "mitto/dom/window_tasks.h"
#include "mitto/dom/worklet.h"
#include "v8/include/cppgc/persistent.h"
#include "v8/include/v8-context.h"
#include "v8/include/v8-forward.h"
#include "v8/include/v8-persistent-handle.h"

namespace mitto {

class PageReporter;
class WorkletGlobalScope;

class PageWorkletScopes final : public WorkletScopeFactory {
 public:
  // Scopes of windows in `isolate`, whose uncaught errors and console calls
  // `reporter` reports, and whose other messages go to `console`.
  PageWorkletScopes(v8::Isolate* isolate,
                    PageReporter& reporter,
                    ExecutionContext::ConsoleSink console);

  PageWorkletScopes(const PageWorkletScopes&) = delete;
  PageWorkletScopes& operator=(const PageWorkletScopes&) = delete;

  ~PageWorkletScopes() override;

  // WorkletScopeFactory:
  PaintWorkletGlobalScope* CreatePaintWorkletGlobalScope(
      Window& window,
      WorkletModuleResponsesMap& module_responses_map) override;
  void TerminateGlobalScopes() override;

  // The back/forward cache keeps their window, or brings it back: what is
  // posted to a scope meanwhile waits.
  void Freeze();
  void Resume();

 private:
  struct Scope {
    Scope();
    Scope(Scope&&);
    Scope& operator=(Scope&&);
    ~Scope();

    cppgc::Persistent<WorkletGlobalScope> global_scope;
    v8::Global<v8::Context> context;
    // None of its scripts can set one: the scope runs while it has them.
    std::unique_ptr<DOMTimerCoordinator> timers;
    std::unique_ptr<WindowTasks> tasks;
  };

  const raw_ptr<v8::Isolate> isolate_;
  const raw_ref<PageReporter> reporter_;
  const ExecutionContext::ConsoleSink console_;
  // They stay until the window's next takes their place, as a script of one
  // may be what removed the window's frame.
  std::vector<Scope> scopes_;
};

}  // namespace mitto

#endif  // MITTO_PAGE_PAGE_WORKLET_SCOPES_H_
