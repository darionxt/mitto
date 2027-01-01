// Copyright (C) 2010 Google, Inc. All Rights Reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions
// are met:
// 1. Redistributions of source code must retain the above copyright
//    notice, this list of conditions and the following disclaimer.
// 2. Redistributions in binary form must reproduce the above copyright
//    notice, this list of conditions and the following disclaimer in the
//    documentation and/or other materials provided with the distribution.
//
// THIS SOFTWARE IS PROVIDED BY APPLE INC. ``AS IS'' AND ANY
// EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
// IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
// PURPOSE ARE DISCLAIMED.  IN NO EVENT SHALL APPLE INC. OR
// CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL,
// EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO,
// PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR
// PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY
// OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.

#include "mitto/dom/document_script_runner.h"

#include <utility>

#include "base/check.h"
#include "base/functional/bind.h"
#include "base/memory/ref_counted.h"
#include "base/notreached.h"
#include "mitto/dom/document.h"
#include "mitto/dom/pending_script.h"
#include "mitto/dom/window.h"
#include "mitto/dom/window_tasks.h"
#include "v8/include/cppgc/persistent.h"

namespace mitto {
namespace {

// kTimeoutForLowPriorityAsyncScriptExecution's default.
constexpr base::TimeDelta kLowPriorityTimeout = base::Seconds(1);

using WeakRunner = cppgc::WeakPersistent<DocumentScriptRunner>;
using HeldScript = cppgc::Persistent<PendingScript>;

}  // namespace

DocumentScriptRunner::DocumentScriptRunner(Document& document)
    : document_(&document) {}

DocumentScriptRunner::~DocumentScriptRunner() = default;

void DocumentScriptRunner::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(document_);
  visitor->Trace(pending_in_order_scripts_);
  visitor->Trace(pending_async_scripts_);
}

void DocumentScriptRunner::QueueScriptForExecution(
    PendingScript* pending_script) {
  CHECK(pending_script);
  document_->IncrementLoadEventDelayCount();
  switch (pending_script->scheduling_type()) {
    case ScriptSchedulingType::kAsync:
      pending_async_scripts_.push_back(pending_script);
      break;
    case ScriptSchedulingType::kInOrder:
      pending_in_order_scripts_.push_back(pending_script);
      break;
    default:
      NOTREACHED();
  }
  // This can call PendingScriptFinished() at once.
  pending_script->WatchForLoad(base::BindOnce(
      [](const WeakRunner& runner,
         const cppgc::WeakPersistent<PendingScript>& pending_script) {
        if (runner && pending_script) {
          runner->PendingScriptFinished(pending_script.Get());
        }
      },
      WeakRunner(this), cppgc::WeakPersistent<PendingScript>(pending_script)));
}

void DocumentScriptRunner::PendingScriptFinished(
    PendingScript* pending_script) {
  switch (pending_script->scheduling_type()) {
    case ScriptSchedulingType::kAsync:
      pending_async_scripts_.EraseIf([pending_script](PendingScript* item) {
        return item == pending_script;
      });
      PostAsyncScript(pending_script);
      break;
    case ScriptSchedulingType::kInOrder:
      while (!pending_in_order_scripts_.empty() &&
             pending_in_order_scripts_[0]->IsReady()) {
        PendingScript* const first = pending_in_order_scripts_[0];
        pending_in_order_scripts_.EraseIf(
            [first](PendingScript* item) { return item == first; });
        Window* const window = document_->DefaultView();
        if (WindowTasks* const tasks = window ? window->GetTasks() : nullptr) {
          tasks->PostTask(TaskType::kNetworking,
                          base::BindOnce(&RunPendingScript, WeakRunner(this),
                                         HeldScript(first)));
        }
      }
      break;
    default:
      NOTREACHED();
  }
}

void DocumentScriptRunner::PostAsyncScript(PendingScript* pending_script) {
  Window* const window = document_->DefaultView();
  WindowTasks* const tasks = window ? window->GetTasks() : nullptr;
  if (!tasks) {
    return;
  }
  if (!pending_script->IsEligibleForLowPriorityAsyncScriptExecution()) {
    tasks->PostTask(TaskType::kNetworking,
                    base::BindOnce(&RunPendingScript, WeakRunner(this),
                                   HeldScript(pending_script)));
    return;
  }
  // The script runs from whichever task comes first: one of a low priority,
  // or one of the normal priority a second later.
  auto ran = base::MakeRefCounted<base::RefCountedData<bool>>(false);
  const auto run_once = [](scoped_refptr<base::RefCountedData<bool>> ran,
                           const WeakRunner& runner,
                           const HeldScript& pending_script) {
    if (ran->data) {
      return;
    }
    ran->data = true;
    RunPendingScript(runner, pending_script);
  };
  tasks->PostTask(TaskType::kLowPriorityScriptExecution,
                  base::BindOnce(run_once, ran, WeakRunner(this),
                                 HeldScript(pending_script)));
  tasks->PostDelayedTask(TaskType::kNetworking,
                         base::BindOnce(run_once, ran, WeakRunner(this),
                                        HeldScript(pending_script)),
                         kLowPriorityTimeout);
}

// static
void DocumentScriptRunner::RunPendingScript(const WeakRunner& runner,
                                            const HeldScript& pending_script) {
  if (runner) {
    runner->ExecutePendingScript(pending_script.Get());
  }
}

void DocumentScriptRunner::ExecutePendingScript(PendingScript* pending_script) {
  pending_script->ExecuteScriptBlock();
  document_->DecrementLoadEventDelayCount();
}

}  // namespace mitto
