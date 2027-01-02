// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/workers/worklet_global_scope.cc

#include "mitto/dom/worklet_global_scope.h"

#include <utility>

#include "base/strings/utf_string_conversions.h"
#include "mitto/bindings/v8_worklet_global_scope.h"
#include "mitto/dom/content_security_policy.h"
#include "mitto/dom/modulator.h"
#include "mitto/dom/script_fetch_options.h"
#include "mitto/dom/storage_key.h"
#include "mitto/dom/window.h"
#include "mitto/dom/worklet.h"
#include "mitto/dom/worklet_module_responses_map.h"
#include "mitto/dom/worklet_module_tree_client.h"
#include "v8/include/v8-context.h"
#include "v8/include/v8-object.h"

namespace mitto {

WorkletGlobalScope::WorkletGlobalScope(
    Window& window,
    WorkletModuleResponsesMap& module_responses_map)
    : window_(&window),
      module_responses_map_(&module_responses_map),
      url_(base::UTF16ToUTF8(window.Url())),
      referrer_policy_(window.GetReferrerPolicy()) {}

WorkletGlobalScope::~WorkletGlobalScope() = default;

const bindings::WrapperTypeInfo* WorkletGlobalScope::GetWrapperTypeInfo()
    const {
  return &bindings::V8WorkletGlobalScope::kWrapperTypeInfo;
}

void WorkletGlobalScope::Trace(cppgc::Visitor* visitor) const {
  ScriptWrappable::Trace(visitor);
  ExecutionContext::Trace(visitor);
  visitor->Trace(window_);
  visitor->Trace(module_responses_map_);
  visitor->Trace(content_security_policy_);
  visitor->Trace(modulator_);
}

FetchReferrerPolicy WorkletGlobalScope::GetReferrerPolicy() const {
  return referrer_policy_;
}

std::u16string WorkletGlobalScope::Url() const {
  return base::UTF8ToUTF16(url_.possibly_invalid_spec());
}

EventTarget* WorkletGlobalScope::ErrorEventTarget() {
  return nullptr;
}

ContentSecurityPolicy* WorkletGlobalScope::GetContentSecurityPolicy() {
  if (!content_security_policy_) {
    content_security_policy_ =
        bindings::MakeGarbageCollected<ContentSecurityPolicy>();
    content_security_policy_->BindToDelegate(*this);
  }
  return content_security_policy_.Get();
}

TrustedTypePolicyFactory* WorkletGlobalScope::GetTrustedTypes() {
  return nullptr;
}

url::Origin WorkletGlobalScope::GetSecurityOrigin() const {
  return origin_;
}

url::Origin WorkletGlobalScope::AgentClusterOrigin() const {
  return window_->AgentClusterOrigin();
}

std::string WorkletGlobalScope::StorageKey() const {
  return SerializeStorageKey(origin_, {});
}

GURL WorkletGlobalScope::CompleteUrl(std::u16string_view url) const {
  // A worklet's URLs are UTF-8, whatever its window's document has.
  return url_.Resolve(url);
}

GURL WorkletGlobalScope::BaseUrl() const {
  return url_;
}

std::u16string WorkletGlobalScope::Origin() const {
  return base::UTF8ToUTF16(origin_.Serialize());
}

bool WorkletGlobalScope::IsSecureContextForBindings() const {
  return IsSecureContext();
}

bool WorkletGlobalScope::AllowsHighEntropyValues() {
  return false;
}

bool WorkletGlobalScope::AllowsEncryptedMedia() {
  return false;
}

bool WorkletGlobalScope::AllowsLocalNetwork(network::IPAddressSpace space) {
  return false;
}

mitto::Performance* WorkletGlobalScope::Performance() {
  return nullptr;
}

CacheStorageHost* WorkletGlobalScope::GetCacheStorageHost() const {
  return nullptr;
}

IndexedDbHost* WorkletGlobalScope::GetIndexedDbHost() const {
  return nullptr;
}

StorageBucketHost* WorkletGlobalScope::GetStorageBucketHost() const {
  return nullptr;
}

Modulator* WorkletGlobalScope::GetModulator() {
  if (!modulator_) {
    modulator_ = bindings::MakeGarbageCollected<Modulator>(*this);
  }
  return modulator_.Get();
}

bool WorkletGlobalScope::IsWorklet() const {
  return true;
}

v8::MaybeLocal<v8::Context> WorkletGlobalScope::V8Context(
    v8::Isolate* isolate) {
  return ToV8(isolate)->GetCreationContext(isolate);
}

void WorkletGlobalScope::AssociateWithContext(v8::Isolate* isolate,
                                              v8::Local<v8::Context> context) {
  AssociateWithGlobalProxy(isolate, context->Global());
}

void WorkletGlobalScope::InitContentSecurityPolicy(
    std::vector<network::ContentSecurityPolicy> policies) {
  GetContentSecurityPolicy()->AddPolicies(std::move(policies));
}

void WorkletGlobalScope::FetchAndInvokeScript(
    const GURL& module_url,
    FetchCredentialsMode credentials_mode,
    const WorkletOutsideSettings& outside_settings,
    WorkletPendingTasks& pending_tasks) {
  // Step 2: "Let script by the result of fetch a worklet script".
  // WorkerOrWorkletGlobalScope::FetchModuleScript(): options that name nothing
  // but the credentials mode.
  ScriptFetchOptions options;
  options.credentials_mode = credentials_mode;
  GetModulator()->FetchWorkletScriptTree(
      module_url, options, outside_settings,
      bindings::MakeGarbageCollected<WorkletModuleTreeClient>(*this, module_url,
                                                              pending_tasks));
}

}  // namespace mitto
