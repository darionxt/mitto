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
//
// How IndexedDB fires its events, as Blink's IDBEventDispatcher does: an
// event at a request goes on to its transaction and its connection, capturing
// from the connection down and bubbling back up, and one at a transaction to
// its connection. And how a task of IndexedDB's runs in a context.
//
// Upstream: third_party/blink/renderer/modules/indexeddb/idb_event_dispatcher.h
// Upstream: third_party/blink/renderer/modules/indexeddb/idb_event_dispatcher.cc

#ifndef MITTO_DOM_IDB_EVENT_DISPATCHER_H_
#define MITTO_DOM_IDB_EVENT_DISPATCHER_H_

#include <string>

#include "base/functional/callback.h"
#include "mitto/dom/event_target.h"
#include "mitto/dom/heap_value_vector.h"
#include "v8/include/cppgc/member.h"

namespace mitto {

class Event;
class ExecutionContext;

// Dispatches `event` along `targets`, the target first and each parent after
// it, which the list holds while listeners run.
DispatchEventResult DispatchIDBEvent(
    Event& event,
    const HeapValueVector<cppgc::Member<EventTarget>>& targets);

// A trusted event of `type`, as Blink's Event::Create(), CreateBubble() and
// CreateCancelableBubble() make the events that IndexedDB fires.
Event* MakeIDBEvent(const std::u16string& type, bool bubbles, bool cancelable);

// Runs `task` in `execution_context` from a later task of the database access
// queue, as Blink posts to the context's kDatabaseAccess task runner.
void PostIDBTask(ExecutionContext* execution_context, base::OnceClosure task);

}  // namespace mitto

#endif  // MITTO_DOM_IDB_EVENT_DISPATCHER_H_
