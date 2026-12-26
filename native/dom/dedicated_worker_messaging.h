// Copyright 2015 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Copyright (C) 2009 Google Inc. All rights reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions are
// met:
//
//     * Redistributions of source code must retain the above copyright
// notice, this list of conditions and the following disclaimer.
//     * Redistributions in binary form must reproduce the above
// copyright notice, this list of conditions and the following disclaimer
// in the documentation and/or other materials provided with the
// distribution.
//     * Neither the name of Google Inc. nor the names of its
// contributors may be used to endorse or promote products derived from
// this software without specific prior written permission.
//
// THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS
// "AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT
// LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR
// A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT
// OWNER OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL,
// SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT
// LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE,
// DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
// THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
//
// What a dedicated worker and the context that made it say to each other, as
// Blink's DedicatedWorkerMessagingProxy and DedicatedWorkerObjectProxy carry
// it between the creator's thread and the worker's. The DOM's Worker and
// DedicatedWorkerGlobalScope speak through these, and the Page program, which
// runs each worker on a thread of its own, implements them.
//
// Upstream: third_party/blink/renderer/core/workers/dedicated_worker_messaging_proxy.h
// Upstream: third_party/blink/renderer/core/workers/dedicated_worker_object_proxy.h

#ifndef MITTO_DOM_DEDICATED_WORKER_MESSAGING_H_
#define MITTO_DOM_DEDICATED_WORKER_MESSAGING_H_

#include <stdint.h>

#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "mitto/dom/document_load_timing.h"
#include "mitto/dom/fetcher.h"
#include "mitto/dom/user_activation_state.h"
#include "url/gurl.h"

namespace mitto {

class MessagePortChannel;
class SerializedScriptValue;
class Worker;

// What a Worker object asks of its worker, on the creator's thread.
class WorkerMessagingProxy {
 public:
  virtual ~WorkerMessagingProxy() = default;

  // Hands `message`, with the ports it transfers and whether it carries a
  // snapshot of the creator's user activation, to the worker's global scope
  // once its top-level script has run, or drops it once the worker is ending.
  virtual void PostMessageToWorkerGlobalScope(
      SerializedScriptValue message,
      std::vector<MessagePortChannel> ports,
      std::optional<UserActivationSnapshot> user_activation) = 0;
  // Ends the worker, as Blink's TerminateGlobalScope() does: from now on its
  // Worker hears nothing more of it but the errors it reported before.
  virtual void Terminate() = 0;
};

// How a worker's script is to be run, from `new Worker()`'s options.
struct WorkerStartOptions {
  bool module = false;
  FetchCredentialsMode credentials = FetchCredentialsMode::kSameOrigin;
  std::u16string name;
};

// What starts a dedicated worker for a context, which the Page program gives
// each context that may start one.
class WorkerStarter {
 public:
  virtual ~WorkerStarter() = default;

  // Starts a worker of the script at `url`, which the current context may
  // read, for `worker`, which hears how it goes until Terminate().
  virtual std::unique_ptr<WorkerMessagingProxy> StartWorker(
      Worker& worker,
      const GURL& url,
      const WorkerStartOptions& options) = 0;
};

// A script that importScripts() fetched, as the Session gave it.
struct ImportedScript {
  ImportedScript();
  ImportedScript(ImportedScript&&);
  ImportedScript& operator=(ImportedScript&&);
  ~ImportedScript();

  // The URL that it ended at.
  GURL url;
  int32_t status = 0;
  std::string headers;
  std::string body;
  // Whether its tainting is opaque, as a script of another origin's is, which
  // mutes its errors.
  bool opaque = false;
};

// What fetches the scripts of a worker's importScripts(), synchronously, on
// the worker's thread, as WorkerClassicScriptLoader::LoadSynchronously()
// does. The Page program gives each worker one.
class ImportedScriptLoader {
 public:
  virtual ~ImportedScriptLoader() = default;

  // The script at `url`, or nullopt if its request failed, or the worker is
  // ending.
  virtual std::optional<ImportedScript> Load(const GURL& url) = 0;
};

// What a dedicated worker's global scope tells its Worker object, on the
// worker's thread: each reaches the Worker from a task of the creator's.
class WorkerObjectProxy {
 public:
  virtual ~WorkerObjectProxy() = default;

  virtual void PostMessageToWorkerObject(
      SerializedScriptValue message,
      std::vector<MessagePortChannel> ports) = 0;
  // An error that the worker's scripts left uncaught and its global scope's
  // listeners did not cancel, as its error event had it.
  virtual void ReportException(std::u16string message,
                               std::u16string filename,
                               uint32_t line,
                               uint32_t column) = 0;
  // A resource of the worker's top-level module graph, which Blink fetches
  // through the worker's outside settings, and so times in its creator's
  // Performance Timeline, as the outside ResourceTimingNotifier has it.
  virtual void AddOutsideResourceTiming(ResourceTimingInfo info,
                                        std::u16string initiator_type) = 0;
};

}  // namespace mitto

#endif  // MITTO_DOM_DEDICATED_WORKER_MESSAGING_H_
