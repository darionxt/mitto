// Copyright 2017 The Chromium Authors
// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Fetching one module script, as Blink's ModuleScriptLoader and
// DocumentModuleScriptFetcher do: a window's as a script resource of its
// document's ResourceFetcher, a worker's through its Fetcher, which the Session
// sends as a module, and a worklet's once for all of its scopes; the checks of
// its response, which fail it with the console errors that Blink gives; and the
// module script made of it.
//
// Upstream: third_party/blink/renderer/core/loader/modulescript/module_script_loader.cc
// Upstream: third_party/blink/renderer/core/loader/modulescript/module_script_fetcher.cc
// Upstream: third_party/blink/renderer/core/loader/modulescript/document_module_script_fetcher.cc
// Upstream: third_party/blink/renderer/core/loader/modulescript/worklet_module_script_fetcher.cc

#ifndef MITTO_DOM_MODULE_SCRIPT_LOADER_H_
#define MITTO_DOM_MODULE_SCRIPT_LOADER_H_

#include <optional>
#include <string>
#include <vector>

#include "base/functional/callback.h"
#include "mitto/dom/modulator.h"
#include "mitto/dom/module_script.h"
#include "mitto/dom/resource.h"
#include "mitto/dom/script_fetch_options.h"
#include "mitto/dom/subresource_integrity.h"
#include "mitto/dom/worklet_module_responses_map.h"
#include "url/gurl.h"
#include "v8/include/cppgc/garbage-collected.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

class ExecutionContext;
class Fetcher;
class Window;
class WorkletGlobalScope;

// What the module map's entry hears of its loader.
class ModuleScriptLoaderClient : public cppgc::GarbageCollectedMixin {
 public:
  virtual void NotifyNewSingleModuleFinished(ModuleScript* module_script) = 0;
};

// The checks of a fetched module's response, ModuleScriptFetcher::
// WasModuleLoadSuccessful() after the status: what the module turned out to
// be, or nullopt, with the console error of a MIME type that `expected` does
// not take in `message`.
std::optional<ResolvedModuleType> ResolveFetchedModuleType(
    const std::string& headers,
    ModuleType expected,
    std::string* message);

class ModuleScriptLoader final
    : public cppgc::GarbageCollected<ModuleScriptLoader>,
      public ResourceClient,
      public WorkletModuleResponsesMap::Client {
 public:
  // Fetches `request` for `modulator`'s module map, and tells `client` of
  // the module script, or null, once it ends: at once if the request cannot
  // start, or takes a resource that has ended. Returns the loader while it
  // runs, which the caller keeps until then, as Blink's
  // ModuleScriptLoaderRegistry does, since a resource holds its clients
  // weakly, and null once it has finished.
  static ModuleScriptLoader* Fetch(const ModuleScriptFetchRequest& request,
                                   ModuleGraphLevel level,
                                   Modulator& modulator,
                                   ModuleScriptLoaderClient& client);

  ModuleScriptLoader(Modulator& modulator,
                     const ScriptFetchOptions& options,
                     ModuleScriptLoaderClient& client);
  ~ModuleScriptLoader();

  void Trace(cppgc::Visitor* visitor) const override;

  // ResourceClient: DocumentModuleScriptFetcher::NotifyFinished().
  void NotifyFinished(Resource& resource) override;

  // WorkletModuleResponsesMap::Client: what came of the module, which one of
  // the worklet's scopes fetched for all of them.
  void PostTask(base::OnceClosure task) override;
  void OnFetched(const ModuleScriptCreationParams& params) override;
  void OnFailed() override;

 private:
  class FetchClient;
  friend class FetchClient;

  void FetchInternal(const ModuleScriptFetchRequest& request,
                     ModuleGraphLevel level);
  // A window's fetch, a script resource of its document's that a request of
  // the same URL, its fragment aside, takes while the document loads or the
  // fetch runs, its response URL with it.
  void FetchThroughDocument(const ModuleScriptFetchRequest& request,
                            Window& window);
  // WorkletModuleScriptFetcher::Fetch(): a worklet's, from the module
  // responses that its scopes share, or for the first scope that asks, by a
  // fetch through the settings of the worklet's window.
  void FetchThroughResponsesMap(const ModuleScriptFetchRequest& request,
                                WorkletGlobalScope& global_scope);
  // The referrer that the request goes with: kNoReferrer, the client's, or
  // the base URL of the script that imports it where the Session can take
  // it.
  std::string ReferrerOf(const ModuleScriptFetchRequest& request,
                         const ExecutionContext& context,
                         const Fetcher& fetcher) const;
  // DocumentModuleScriptFetcher::NotifyFinished(), then the loader's, with
  // whether the body matched the digests that the response's Unencoded-Digest
  // line asserts, and the URL that was asked for, without a user or a
  // password, which the console names if it did not.
  // What a fetch's integrity check came to,
  // Resource::CheckResourceIntegrity()'s result and report, which a module
  // honours whatever its own metadata, as WasModuleLoadSuccessful() does.
  struct IntegrityResult {
    IntegrityResult();
    IntegrityResult(IntegrityResult&&);
    IntegrityResult& operator=(IntegrityResult&&);
    ~IntegrityResult();

    bool passed = true;
    std::vector<std::string> report;
  };
  // The check of a fetch that no Resource holds, as its Resource would make it:
  // the digests that its response asserts, then the options' metadata, with
  // errors that name `requested_url`.
  IntegrityResult CheckIntegrity(const std::vector<IntegrityMetadata>& digests,
                                 const std::string& body,
                                 const GURL& requested_url,
                                 bool opaque,
                                 const std::string& headers) const;
  void NotifyFetchFinished(int net_error,
                           int status,
                           const GURL& response_url,
                           const std::string& headers,
                           bool opaque,
                           std::string body,
                           IntegrityResult integrity);
  // ModuleScriptFetcher::WasModuleLoadSuccessful(): what to make the module
  // script of, or nullopt for a fetch that failed, whose console errors, if it
  // has any, are added to `messages`.
  std::optional<ModuleScriptCreationParams> CreationParamsOf(
      int net_error,
      int status,
      const GURL& response_url,
      const std::string& headers,
      const std::string& body,
      const IntegrityResult& integrity,
      std::vector<std::string>& messages) const;
  // WorkletModuleScriptFetcher::NotifyFinished(): gives the module responses
  // what the fetch of a worklet's module gave.
  void NotifyWorkletFetchFinished(
      WorkletGlobalScope& global_scope,
      int net_error,
      int status,
      bool passed_integrity,
      std::optional<ModuleScriptCreationParams> params,
      std::vector<std::string> messages);
  // The rest of the algorithm, with a module that has come.
  void NotifyFetchSucceeded(const ModuleScriptCreationParams& params);
  // The script of `params`' text, or null if the settings object's realm has
  // gone.
  ModuleScript* CreateModuleScript(const ModuleScriptCreationParams& params);
  void Finish(ModuleScript* module_script);

  cppgc::Member<Modulator> modulator_;
  ScriptFetchOptions options_;
  cppgc::Member<ModuleScriptLoaderClient> client_;
  ModuleType expected_module_type_ = ModuleType::kJavaScriptOrWasm;
  GURL url_;
  // Of the fetch of a worklet's module: whether the window's settings refused
  // it before it went, and whether its response is a CORS one.
  bool refused_access_ = false;
  bool has_cors_response_ = false;
  bool finished_ = false;
};

}  // namespace mitto

#endif  // MITTO_DOM_MODULE_SCRIPT_LOADER_H_
