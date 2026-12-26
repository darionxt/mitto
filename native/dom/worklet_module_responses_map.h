// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/workers/worklet_module_responses_map.h

#ifndef MITTO_DOM_WORKLET_MODULE_RESPONSES_MAP_H_
#define MITTO_DOM_WORKLET_MODULE_RESPONSES_MAP_H_

#include <map>
#include <optional>
#include <string>
#include <utility>

#include "base/functional/callback.h"
#include "mitto/dom/heap_vector.h"
#include "mitto/dom/module_script.h"
#include "url/gurl.h"
#include "v8/include/cppgc/garbage-collected.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

// Why the fetch of a worklet's module failed.
struct WorkletModuleError {
  enum class Type {
    kUnknown,
    kHttp,
    // CORS refused it, or a check of whether it may be asked for at all.
    kCors,
    kNetwork,
    kMime,
    kIntegrity,
    kDisposed,
  };

  Type type = Type::kUnknown;
  int http_status_code = 0;
  // Whether what failed is of another origin that did not let the document
  // read it, so that the page hears nothing more of it.
  bool is_cross_origin = false;
};
// What the messages end with that name a module whose fetch failed with
// `error`: " (HTTP status: 404)", or nothing where there is no more to say.
std::string WorkletModuleErrorSuffix(const WorkletModuleError& error);

// The "module responses map" of a worklet, which its global scopes share, so
// that each module is fetched once for all of them:
// https://drafts.css-houdini.org/worklets/#module-responses-map
class WorkletModuleResponsesMap final
    : public cppgc::GarbageCollected<WorkletModuleResponsesMap> {
 public:
  // What a global scope's module map asks for a module.
  class Client : public cppgc::GarbageCollectedMixin {
   public:
    // Runs `task` from a task of the client's global scope, unless the scope
    // has gone by then.
    virtual void PostTask(base::OnceClosure task) = 0;
    // From such a task, once the module has come, or cannot.
    virtual void OnFetched(const ModuleScriptCreationParams& params) = 0;
    virtual void OnFailed() = 0;
  };

  WorkletModuleResponsesMap();
  ~WorkletModuleResponsesMap();

  void Trace(cppgc::Visitor* visitor) const;

  // Whether the map answers `client` for the module of `url` and
  // `module_type`, once it is fetched if a scope is fetching it. Otherwise the
  // client is the first that asks: it fetches the module, and gives what comes
  // of it to SetEntryParams() or SetEntryError(), which answer it too.
  bool GetEntry(const GURL& url, ModuleType module_type, Client& client);
  // Why the fetch of the module failed, if it did.
  std::optional<WorkletModuleError> GetEntryError(const GURL& url,
                                                  ModuleType module_type) const;
  void SetEntryParams(const GURL& url,
                      ModuleType module_type,
                      const ModuleScriptCreationParams& params);
  void SetEntryError(const GURL& url,
                     ModuleType module_type,
                     const WorkletModuleError& error);

  // The document goes: no module comes any more.
  void Dispose();

 private:
  class Entry;
  using Key = std::pair<std::string, ModuleType>;

  Entry* Find(const GURL& url, ModuleType module_type) const;

  bool is_available_ = true;
  // The entries, and where each is by its key.
  HeapVector<Entry> entries_;
  std::map<Key, size_t> index_;
};

}  // namespace mitto

#endif  // MITTO_DOM_WORKLET_MODULE_RESPONSES_MAP_H_
