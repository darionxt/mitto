// Copyright 2016 The Chromium Authors
// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/modules/csspaint/paint_worklet_global_scope_proxy.cc

#include "mitto/page/page_worklet_scopes.h"

#include <utility>

#include "base/location.h"
#include "base/task/single_thread_task_runner.h"
#include "mitto/bindings/v8_paint_worklet_global_scope.h"
#include "mitto/dom/page_interfaces.h"
#include "mitto/dom/paint_worklet_global_scope.h"
#include "mitto/dom/window.h"
#include "mitto/dom/window_task.h"
#include "mitto/page/page_isolate.h"
#include "mitto/page/page_reporter.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-local-handle.h"

namespace mitto {

PageWorkletScopes::Scope::Scope() = default;
PageWorkletScopes::Scope::Scope(Scope&&) = default;
PageWorkletScopes::Scope& PageWorkletScopes::Scope::operator=(Scope&&) =
    default;
PageWorkletScopes::Scope::~Scope() = default;

PageWorkletScopes::PageWorkletScopes(v8::Isolate* isolate,
                                     PageReporter& reporter,
                                     ExecutionContext::ConsoleSink console)
    : isolate_(isolate), reporter_(reporter), console_(std::move(console)) {}

PageWorkletScopes::~PageWorkletScopes() = default;

PaintWorkletGlobalScope* PageWorkletScopes::CreatePaintWorkletGlobalScope(
    Window& window,
    WorkletModuleResponsesMap& module_responses_map) {
  const v8::HandleScope handle_scope(isolate_);
  const v8::Local<v8::Context> context = NewPaintWorkletContext(
      isolate_, window, module_responses_map,
      [this](v8::Local<v8::Context> context) {
        InitializePageContext(context);
        reporter_->ContextCreated(context);
        ExecutionContext::From(isolate_, context)->SetConsoleSink(console_);
      });
  auto* const global_scope = bindings::V8PaintWorkletGlobalScope::ToWrappable(
      isolate_, context->Global());
  Scope scope;
  scope.global_scope = global_scope;
  scope.context.Reset(isolate_, context);
  scope.timers = std::make_unique<DOMTimerCoordinator>(isolate_, context);
  scope.tasks = std::make_unique<WindowTasks>(isolate_, context);
  global_scope->SetTimers(scope.timers.get());
  global_scope->SetTasks(scope.tasks.get());
  scopes_.push_back(std::move(scope));
  return global_scope;
}

void PageWorkletScopes::TerminateGlobalScopes() {
  const v8::HandleScope handle_scope(isolate_);
  for (Scope& scope : scopes_) {
    if (!scope.global_scope->HasContext()) {
      continue;
    }
    const v8::Local<v8::Context> context = scope.context.Get(isolate_);
    const v8::Context::Scope context_scope(context);
    scope.global_scope->SetIsInBackForwardCache(false);
    scope.global_scope->TakeHeldTasks();
    scope.global_scope->SetTimers(nullptr);
    scope.global_scope->SetTasks(nullptr);
    scope.timers->Stop();
    scope.tasks->Stop();
    reporter_->ContextDestroyed(context);
  }
}

void PageWorkletScopes::Freeze() {
  for (Scope& scope : scopes_) {
    scope.global_scope->SetIsInBackForwardCache(true);
    scope.tasks->Freeze(*scope.global_scope);
  }
}

void PageWorkletScopes::Resume() {
  for (Scope& scope : scopes_) {
    scope.global_scope->SetIsInBackForwardCache(false);
    for (ExecutionContext::HeldTask& task :
         scope.global_scope->TakeHeldTasks()) {
      if (task.runner) {
        task.runner->PostTask(FROM_HERE, std::move(task.task));
      } else {
        PostTaskInContext(scope.global_scope.Get(), task.type,
                          std::move(task.task));
      }
    }
    scope.tasks->Resume();
  }
}

}  // namespace mitto
