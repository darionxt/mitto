// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/workers/worklet_global_scope.h

#ifndef MITTO_DOM_WORKLET_GLOBAL_SCOPE_H_
#define MITTO_DOM_WORKLET_GLOBAL_SCOPE_H_

#include <string>
#include <string_view>
#include <vector>

#include "mitto/bindings/script_wrappable.h"
#include "mitto/content_security_policy.h"
#include "mitto/dom/execution_context.h"
#include "mitto/dom/fetcher.h"
#include "url/gurl.h"
#include "url/origin.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"
#include "v8/include/v8-forward.h"

namespace mitto {

class ContentSecurityPolicy;
class Modulator;
class Window;
class WorkletModuleResponsesMap;
class WorkletPendingTasks;
struct WorkletOutsideSettings;

// The global object of a worklet that runs on the main thread, in the isolate
// of the window that made it, as Blink's paint worklet does. Its origin is an
// opaque one of its own. It is no EventTarget, so that an error that its
// scripts leave uncaught goes to the console alone.
class WorkletGlobalScope : public bindings::ScriptWrappable,
                           public ExecutionContext {
 public:
  ~WorkletGlobalScope() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
  void Trace(cppgc::Visitor* visitor) const override;

  // ExecutionContext:
  FetchReferrerPolicy GetReferrerPolicy() const override;
  std::u16string Url() const override;
  EventTarget* ErrorEventTarget() override;
  ContentSecurityPolicy* GetContentSecurityPolicy() override;
  TrustedTypePolicyFactory* GetTrustedTypes() override;
  url::Origin GetSecurityOrigin() const override;
  url::Origin AgentClusterOrigin() const override;
  std::string StorageKey() const override;
  GURL CompleteUrl(std::u16string_view url) const override;
  GURL BaseUrl() const override;
  std::u16string Origin() const override;
  bool IsSecureContextForBindings() const override;
  bool AllowsHighEntropyValues() override;
  bool AllowsEncryptedMedia() override;
  bool AllowsLocalNetwork(network::IPAddressSpace space) override;
  mitto::Performance* Performance() override;
  CacheStorageHost* GetCacheStorageHost() const override;
  IndexedDbHost* GetIndexedDbHost() const override;
  StorageBucketHost* GetStorageBucketHost() const override;
  Modulator* GetModulator() override;
  bool IsWorklet() const override;
  v8::MaybeLocal<v8::Context> V8Context(v8::Isolate* isolate) override;

  // Makes the global proxy and the global object of `context`, which was made
  // from the template of this scope's interface, this scope's wrappers, as
  // Blink's WorkerOrWorkletScriptController::Initialize() does.
  void AssociateWithContext(v8::Isolate* isolate,
                            v8::Local<v8::Context> context);
  // Holds it to `policies`, its window's as they are now, as Blink's
  // InitContentSecurityPolicyFromVector() does. Once it is bound to its
  // context, whose eval() they may forbid.
  void InitContentSecurityPolicy(
      std::vector<network::ContentSecurityPolicy> policies);

  // The window of the frame that the worklet is of, whose settings fetch the
  // modules, as Blink's outside settings do.
  Window& GetWindow() const { return *window_; }
  // The worklet's module responses, which its scopes share.
  WorkletModuleResponsesMap* GetModuleResponsesMap() const {
    return module_responses_map_.Get();
  }
  // The "fetch and invoke a worklet script" algorithm, in this scope's
  // context:
  // https://drafts.css-houdini.org/worklets/#fetch-and-invoke-a-worklet-script
  void FetchAndInvokeScript(const GURL& module_url,
                            FetchCredentialsMode credentials_mode,
                            const WorkletOutsideSettings& outside_settings,
                            WorkletPendingTasks& pending_tasks);

 protected:
  // Takes of `window`, which made the worklet, what Blink's
  // GlobalScopeCreationParams carry: its URL and its referrer policy, as they
  // are now.
  WorkletGlobalScope(Window& window,
                     WorkletModuleResponsesMap& module_responses_map);

 private:
  const cppgc::Member<Window> window_;
  const cppgc::Member<WorkletModuleResponsesMap> module_responses_map_;
  cppgc::Member<ContentSecurityPolicy> content_security_policy_;
  cppgc::Member<Modulator> modulator_;
  const GURL url_;
  const FetchReferrerPolicy referrer_policy_;
  const url::Origin origin_;
};

}  // namespace mitto

#endif  // MITTO_DOM_WORKLET_GLOBAL_SCOPE_H_
