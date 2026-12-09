// Copyright (C) 2010 Google Inc. All rights reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions
// are met:
//
// 1.  Redistributions of source code must retain the above copyright
//     notice, this list of conditions and the following disclaimer.
// 2.  Redistributions in binary form must reproduce the above copyright
//     notice, this list of conditions and the following disclaimer in the
//     documentation and/or other materials provided with the distribution.
// 3.  Neither the name of Apple Computer, Inc. ("Apple") nor the names of
//     its contributors may be used to endorse or promote products derived
//     from this software without specific prior written permission.
//
// THIS SOFTWARE IS PROVIDED BY APPLE AND ITS CONTRIBUTORS "AS IS" AND ANY
// EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED
// WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE
// DISCLAIMED. IN NO EVENT SHALL APPLE OR ITS CONTRIBUTORS BE LIABLE FOR ANY
// DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES
// (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES;
// LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND
// ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF
// THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.

#include "mitto/dom/idb_event_dispatcher.h"

#include <utility>

#include "base/check.h"
#include "base/functional/bind.h"
#include "base/location.h"
#include "base/task/single_thread_task_runner.h"
#include "mitto/bindings/dictionaries.h"
#include "mitto/dom/event.h"
#include "mitto/dom/event_loop.h"
#include "mitto/dom/execution_context.h"
#include "mitto/dom/window_task.h"
#include "v8/include/cppgc/persistent.h"

namespace mitto {

DispatchEventResult DispatchIDBEvent(Event& event,
                                     const std::vector<EventTarget*>& targets) {
  CHECK(!targets.empty());
  // Held while listeners run, which the collector runs beside.
  std::vector<cppgc::Persistent<EventTarget>> path(targets.begin(),
                                                   targets.end());
  const cppgc::Persistent<Event> held(&event);

  // IDBEventDispatcher::Dispatch().
  event.SetPhase(Event::Phase::kCapturing);
  bool done = false;
  for (size_t i = path.size() - 1; i > 0; --i) {
    event.SetCurrentTarget(path[i].Get());
    path[i]->FireEventListeners(&event);
    if (event.PropagationStopped()) {
      done = true;
      break;
    }
  }

  if (!done) {
    event.SetPhase(Event::Phase::kAtTarget);
    event.SetCurrentTarget(path[0].Get());
    path[0]->FireEventListeners(&event);
    done =
        event.PropagationStopped() || !event.Bubbles() || event.CancelBubble();
  }

  if (!done) {
    event.SetPhase(Event::Phase::kBubbling);
    for (size_t i = 1; i < path.size(); ++i) {
      event.SetCurrentTarget(path[i].Get());
      path[i]->FireEventListeners(&event);
      if (event.PropagationStopped() || event.CancelBubble()) {
        break;
      }
    }
  }

  event.SetCurrentTarget(nullptr);
  event.SetPhase(Event::Phase::kNone);
  return EventTarget::GetDispatchEventResult(event);
}

Event* MakeIDBEvent(const std::u16string& type, bool bubbles, bool cancelable) {
  bindings::EventInit init;
  init.bubbles = bubbles;
  init.cancelable = cancelable;
  Event* const event = Event::Create(type, init);
  event->SetTrusted(true);
  return event;
}

void PostIDBTask(ExecutionContext* execution_context, base::OnceClosure task) {
  // The Page program always makes one before it runs a script.
  EventLoop* const event_loop = EventLoop::Get();
  CHECK(event_loop);
  event_loop->TaskRunner(TaskType::kDatabaseAccess)
      ->PostTask(
          FROM_HERE,
          base::BindOnce(
              [](cppgc::WeakPersistent<ExecutionContext> execution_context,
                 base::OnceClosure task) {
                RunInContext(execution_context.Get(),
                             [&] { std::move(task).Run(); });
              },
              cppgc::WeakPersistent<ExecutionContext>(execution_context),
              std::move(task)));
}

}  // namespace mitto
