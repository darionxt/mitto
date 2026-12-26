// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/workers/worklet_module_tree_client.h

#ifndef MITTO_DOM_WORKLET_MODULE_TREE_CLIENT_H_
#define MITTO_DOM_WORKLET_MODULE_TREE_CLIENT_H_

#include <optional>

#include "mitto/dom/modulator.h"
#include "url/gurl.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

class SerializedScriptValue;
class WorkletGlobalScope;
class WorkletPendingTasks;

// Hears that the module graph of an addModule() has come to one of the
// worklet's global scopes, runs it there, and tells the promise from a task of
// the window, as the second half of the "fetch and invoke a worklet script"
// algorithm does:
// https://drafts.css-houdini.org/worklets/#fetch-and-invoke-a-worklet-script
class WorkletModuleTreeClient final : public ModuleTreeClient {
 public:
  WorkletModuleTreeClient(WorkletGlobalScope& global_scope,
                          const GURL& module_url,
                          WorkletPendingTasks& pending_tasks);
  ~WorkletModuleTreeClient() override;

  void Trace(cppgc::Visitor* visitor) const override;

  // ModuleTreeClient:
  void NotifyModuleTreeLoadFinished(ModuleScript* module_script) override;

 private:
  // Aborts the pending tasks from a task of the window, with `error` to
  // rethrow there if it has one.
  void PostAbort(std::optional<SerializedScriptValue> error);

  const cppgc::Member<WorkletGlobalScope> global_scope_;
  const GURL module_url_;
  const cppgc::Member<WorkletPendingTasks> pending_tasks_;
};

}  // namespace mitto

#endif  // MITTO_DOM_WORKLET_MODULE_TREE_CLIENT_H_
