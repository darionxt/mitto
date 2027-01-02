// Copyright (C) 2008 Apple Inc. All Rights Reserved.
// Copyright (C) 2012 Google Inc. All Rights Reserved.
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
// THIS SOFTWARE IS PROVIDED BY APPLE COMPUTER, INC. ``AS IS'' AND ANY
// EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
// IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
// PURPOSE ARE DISCLAIMED.  IN NO EVENT SHALL APPLE COMPUTER, INC. OR
// CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL,
// EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO,
// PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR
// PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY
// OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
//
// Copyright (C) 2006, 2007, 2008, 2010 Apple Inc. All rights reserved.
// Copyright (C) 2010 Nokia Corporation and/or its subsidiary(-ies)
// Copyright (C) 2013 Samsung Electronics. All rights reserved.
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
// Copyright 2024 The Chromium Authors
// Copyright 2017 The Chromium Authors
// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// What a realm of a Page runs in, as Blink's ExecutionContext: the window of a
// document, and the global scope of a worker once a Page has workers. It holds
// what both have of WindowOrWorkerGlobalScope, the timers, queueMicrotask(),
// atob(), btoa() and reportError(), and what the Page program gives each
// context: its tasks, its timers, what its requests go through, where its
// console messages go, its ID, and what it reads of the browser and the
// machine.
//
// Upstream: third_party/blink/renderer/core/execution_context/execution_context.h
// Upstream: third_party/blink/renderer/core/frame/window_or_worker_global_scope.cc
// Upstream: third_party/blink/renderer/core/frame/universal_global_scope.cc
// Upstream: third_party/blink/renderer/core/loader/base_fetch_context.cc

#ifndef MITTO_DOM_EXECUTION_CONTEXT_H_
#define MITTO_DOM_EXECUTION_CONTEXT_H_

#include <stddef.h>
#include <stdint.h>

#include <map>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "base/functional/callback.h"
#include "base/functional/function_ref.h"
#include "base/memory/raw_ptr.h"
#include "base/memory/raw_ptr_exclusion.h"
#include "base/time/time.h"
#include "mitto/bindings/dictionaries.h"
#include "mitto/bindings/exception_state.h"
#include "mitto/bindings/trusted_string.h"
#include "mitto/dom/agent_cluster_key.h"
#include "mitto/dom/content_security_policy.h"
#include "mitto/dom/event_loop.h"
#include "mitto/ip_address_space.h"
#include "mitto/page_messages.h"
#include "url/gurl.h"
#include "url/origin.h"
#include "v8/include/cppgc/garbage-collected.h"
#include "v8/include/cppgc/macros.h"
#include "v8/include/cppgc/persistent.h"
#include "v8/include/cppgc/visitor.h"
#include "v8/include/v8-forward.h"
#include "v8/include/v8-local-handle.h"
#include "v8/include/v8-persistent-handle.h"
#include "v8/include/v8-value.h"

namespace mitto {

class CacheStorageHost;
class ContentSecurityPolicy;
class IndexedDbHost;
class LocalNetworkPermissionHost;
class Modulator;
class StorageBucketHost;
class TrustedTypePolicyFactory;
class DOMTimerCoordinator;
class Performance;
class Request;
class Resource;
class EventTarget;
class Fetcher;
class WindowTasks;
class WorkerStarter;
enum class FetchReferrerPolicy;
enum class FetchCredentialsMode;
enum class FetchMode;

// What of a request the policies of its context look at besides its URL, as
// Blink's ResourceLoaderOptions carry it: a script's nonce, integrity metadata
// and whether a parser inserted its element, and whether a refusal reports,
// which a speculative preload's does not. It lives on the stack of the check.
struct RequestCSPOptions {
  std::u16string_view nonce;
  RAW_PTR_EXCLUSION const IntegrityMetadataSet* integrity_metadata = nullptr;
  ParserDisposition parser_disposition = ParserDisposition::kParserInserted;
  ContentSecurityPolicy::ReportingDisposition reporting =
      ContentSecurityPolicy::ReportingDisposition::kReport;
  // For a redirect, as Blink's ResourceLoader::WillFollowRedirect() checks
  // one: the URL that the request started at, and kFollowedRedirect.
  RAW_PTR_EXCLUSION const GURL* url_before_redirects = nullptr;
  ContentSecurityPolicy::RedirectStatus redirect_status =
      ContentSecurityPolicy::RedirectStatus::kNoRedirect;
};

// The bits of Blink's mojom::InsecureRequestPolicy, which a context's
// policies set: upgrade-insecure-requests, and block-all-mixed-content,
// whose checks of mixed content are strict.
inline constexpr uint8_t kUpgradeInsecureRequests = 1;
inline constexpr uint8_t kBlockAllMixedContent = 2;

class ExecutionContext : public cppgc::GarbageCollectedMixin {
 public:
  // The execution context of the isolate's current context.
  static ExecutionContext& Current();
  // That of the relevant realm of the current call's receiver, whose
  // ScriptState Blink calls a member with that asks for one, and the current
  // one for a call of none.
  static ExecutionContext& OfReceiver();
  // The execution context of `context`, whose global object it is, or null
  // for a context of none: the one bound to it, or else its global proxy's.
  static ExecutionContext* From(v8::Isolate* isolate,
                                v8::Local<v8::Context> context);
  // IsCallbackFunctionRunnable(): whether a callback whose object `relevant`
  // made, its relevant realm, and which a script of `incumbent` gave, may run:
  // neither's execution context may have been destroyed, as a window's is
  // once its frame goes or navigates to another document. Without an
  // incumbent, as for a handler that markup gave, only the relevant one
  // counts. A frozen one, as the back/forward cache keeps, runs nothing of
  // its own anyway, so that Blink's pause is not checked.
  // Upstream: third_party/blink/renderer/bindings/core/v8/generated_code_helper.cc
  static bool IsCallbackRunnable(v8::Isolate* isolate,
                                 v8::Local<v8::Context> relevant,
                                 const ExecutionContext* incumbent);
  // What the call of a callback that is not runnable throws, as Blink's
  // generated callbacks throw it: an Error of its relevant realm.
  static void ThrowCallbackNotRunnable(v8::Isolate* isolate,
                                       v8::Local<v8::Context> relevant);
  // IsCallbackRunnable() of the incumbent realm's context, as the bindings
  // ask it (bindings::SetCallbackRunnableCheck()).
  static bool IsCallbackRunnableInContexts(v8::Isolate* isolate,
                                           v8::Local<v8::Context> relevant,
                                           v8::Local<v8::Context> incumbent);
  // The execution context of the incumbent realm, which a callback that a page
  // gives keeps, as Blink's CallbackFunctionBase takes it as it is made, or
  // null outside a context.
  static ExecutionContext* Incumbent(v8::Isolate* isolate);
  // The context of `execution_context`, as Blink's ScriptState of it: a
  // window's own, none once its frame's next window has it, a worklet's own,
  // and a worker's only one; none without an execution context. What
  // CallbackInvokeHelper backs up as the incumbent while a callback that a
  // script of one gave runs, and the realm that a stream's transformer runs in.
  static v8::MaybeLocal<v8::Context> V8ContextOf(
      v8::Isolate* isolate,
      ExecutionContext* execution_context);
  // Binds this to `context`, its global object's, so that From() finds it
  // there even once a frame's next window has taken the global proxy over,
  // as each of Blink's ScriptStates knows its own ExecutionContext.
  void BindToContext(v8::Isolate* isolate, v8::Local<v8::Context> context);

  ExecutionContext(const ExecutionContext&) = delete;
  ExecutionContext& operator=(const ExecutionContext&) = delete;

  virtual ~ExecutionContext();

  void Trace(cppgc::Visitor* visitor) const override {}

  // Whether it is a window, as Blink's IsWindow().
  virtual bool IsWindow() const;
  // Whether it is a worklet's, as Blink's IsWorkletGlobalScope().
  virtual bool IsWorklet() const;
  // The context that its wrapper, its global proxy, was made in.
  virtual v8::MaybeLocal<v8::Context> V8Context(v8::Isolate* isolate);
  // The policy of a request whose own is the empty string, as Blink's
  // GetReferrerPolicy(): the document's, or that of the response of the
  // worker's script.
  virtual FetchReferrerPolicy GetReferrerPolicy() const = 0;
  // The context's URL as a page reads it: the document's, or the worker's
  // script's final URL.
  virtual std::u16string Url() const = 0;
  // Where errors that the context's scripts leave uncaught fire, as Blink's
  // ErrorEventTarget(): the window, or the worker's global scope. Null for a
  // worklet, whose global object is no EventTarget.
  virtual EventTarget* ErrorEventTarget() = 0;
  // The context's Content-Security-Policies, as Blink's
  // GetContentSecurityPolicy(): the document's, or the worker's, which its
  // script's response or, for a local URL's script, its creator gave it.
  virtual ContentSecurityPolicy* GetContentSecurityPolicy() = 0;
  // The context's policy factory of Trusted Types, as Blink's
  // GetTrustedTypes(): the window's or the worker's trustedTypes, made the
  // first time.
  virtual TrustedTypePolicyFactory* GetTrustedTypes() = 0;
  // The context's origin, as Blink's GetSecurityOrigin(): the document's, or
  // the worker's, its creator's.
  virtual url::Origin GetSecurityOrigin() const = 0;
  // The origin that keys the context's agent cluster, as Chrome keys each by
  // an origin: a window's own, and for a worker its creator's, whose cluster
  // it is in whatever its own origin.
  virtual url::Origin AgentClusterOrigin() const = 0;
  // Its agent cluster: of that origin, or of its site where the cluster is
  // site-keyed, and apart from the rest of it where Document-Isolation-Policy
  // isolates it.
  AgentClusterKey AgentCluster() const {
    return AgentClusterKeyFor(AgentClusterOrigin(), agent_cluster_origin_keyed_,
                              isolated_by_document_policy_);
  }
  // What its storage is keyed by (storage_key.h).
  virtual std::string StorageKey() const = 0;
  // `url` resolved against the context's base URL, as Blink's CompleteURL():
  // the document's, with its query in the document's encoding, or the
  // worker's URL, in UTF-8.
  virtual GURL CompleteUrl(std::u16string_view url) const = 0;
  // The base URL that an API resolves against in UTF-8, as KURL(base, input)
  // does: the document's, or the worker's URL.
  virtual GURL BaseUrl() const = 0;
  // Whether the context refuses a subresource of `url` for its user or its
  // password, as its FetchContext's ShouldBlockFetchAsCredentialedSubresource()
  // says.
  bool BlocksCredentialedSubresource(const GURL& url) const;
  // The last check of CanRequest(), after mixed content: whether `url` is an
  // HTTP one whose text held a line break or a tab, which parsing it
  // dropped, and a "<", as dangling markup makes one. Blink's KURL keeps
  // that as PotentiallyDanglingMarkup(), and so does the GURL that parsed
  // the text, though not one made again from its spec.
  static bool BlocksDanglingMarkup(const GURL& url);
  // BaseFetchContext's CheckCSPForRequest(): holds a request of
  // `request_context` to `url`, an HTTP URL's fragment aside, to the
  // context's report-only policies as it starts, before anything else holds
  // it, as Blink's PrepareResourceRequestForCacheAccess() does.
  void CheckCSPForRequest(ContentSecurityPolicy::RequestContext request_context,
                          const GURL& url,
                          const RequestCSPOptions& options = {});
  // The check of its enforced policies that CanRequest() makes: whether they
  // let the request go.
  bool AllowedByEnforcedCSP(
      ContentSecurityPolicy::RequestContext request_context,
      const GURL& url,
      const RequestCSPOptions& options = {});
  // The first two of `csp`, the policies of another fetch client settings
  // than the context's, as a worker's outside settings, or none.
  static void CheckCSPForRequest(
      ContentSecurityPolicy* csp,
      ContentSecurityPolicy::RequestContext request_context,
      const GURL& url,
      const RequestCSPOptions& options);
  static bool AllowedByEnforcedCSP(
      ContentSecurityPolicy* csp,
      ContentSecurityPolicy::RequestContext request_context,
      const GURL& url,
      const RequestCSPOptions& options);
  // Adds the entry of a request of `url` that the context refused before it
  // went, as ResourceFetcher::RequestResource() adds it.
  void AddBlockedResourceTiming(const GURL& url,
                                const std::u16string& initiator_type,
                                bool render_blocking);
  // WindowOrWorkerGlobalScope's origin, serialized.
  virtual std::u16string Origin() const = 0;
  // WindowOrWorkerGlobalScope's isSecureContext.
  virtual bool IsSecureContextForBindings() const = 0;
  // AllowedToCollectHighEntropyValues(): whether its permissions policy lets
  // getHighEntropyValues() give them, which a window's console is told of if
  // not.
  virtual bool AllowsHighEntropyValues() = 0;
  // Whether its permissions policy lets it use encrypted media, which a
  // window's console is told of if not.
  virtual bool AllowsEncryptedMedia() = 0;
  // Whether its permissions policy, for a worker that of the document that it
  // is under, lets it ask for the permission of Local Network Access for
  // `space`, local or loopback.
  virtual bool AllowsLocalNetwork(network::IPAddressSpace space) = 0;
  // WindowOrWorkerGlobalScope's performance, made the first time.
  virtual mitto::Performance* Performance() = 0;
  // Where the context's Cache API reaches the Session, or null for a context
  // whose origin may not reach caches.
  virtual CacheStorageHost* GetCacheStorageHost() const = 0;
  // Where the context's IndexedDB reaches the Session, or null for a context
  // whose origin may not reach databases.
  virtual IndexedDbHost* GetIndexedDbHost() const = 0;
  // Where the context's Storage Buckets API reaches the Session, or null for
  // a context whose origin may not reach buckets.
  virtual StorageBucketHost* GetStorageBucketHost() const = 0;
  // The context's module map and the rest of its module machinery, made the
  // first time, as Blink's Modulator::From() makes the context's.
  virtual Modulator* GetModulator() = 0;

  // ExecutionContext's state of its error events (error_reporting.h).
  // An error that the error listeners threw, with the text of V8's message
  // of it.
  struct PendingException {
    PendingException(v8::Global<v8::Value> exception, std::u16string text);
    PendingException(PendingException&&);
    PendingException& operator=(PendingException&&);
    ~PendingException();

    v8::Global<v8::Value> exception;
    std::u16string text;
  };
  struct ErrorEventState {
    ErrorEventState();
    ~ErrorEventState();

    // Whether the error listeners run, which queues an error that they throw
    // for the console alone.
    bool in_dispatch_error_event = false;
    // Whether those queued errors go to the console, which drops any error
    // thrown meanwhile.
    bool draining_pending_exceptions = false;
    std::vector<PendingException> pending_exceptions;
  };
  ErrorEventState& GetErrorEventState() { return error_event_state_; }

  // WindowOrWorkerGlobalScope's timers. Without timers, as once the context
  // is gone, a timer set is never run, and its ID is 0, as Chrome gives in a
  // destroyed context.
  int32_t SetTimeout(v8::Local<v8::Function> handler,
                     int32_t timeout,
                     const std::vector<v8::Local<v8::Value>>& arguments);
  int32_t SetTimeout(const bindings::TrustedString& handler,
                     int32_t timeout,
                     const std::vector<v8::Local<v8::Value>>& arguments,
                     bindings::ExceptionState& exception_state);
  void ClearTimeout(int32_t handle);
  int32_t SetInterval(v8::Local<v8::Function> handler,
                      int32_t timeout,
                      const std::vector<v8::Local<v8::Value>>& arguments);
  int32_t SetInterval(const bindings::TrustedString& handler,
                      int32_t timeout,
                      const std::vector<v8::Local<v8::Value>>& arguments,
                      bindings::ExceptionState& exception_state);
  void ClearInterval(int32_t handle);
  void QueueMicrotask(v8::Local<v8::Function> callback);
  std::u16string Btoa(const std::u16string& data,
                      bindings::ExceptionState& exception_state);
  std::u16string Atob(const std::u16string& data,
                      bindings::ExceptionState& exception_state);
  v8::Local<v8::Promise> Fetch(const bindings::RequestOrUSVString& input,
                               const bindings::RequestInit& init,
                               bindings::ExceptionState& exception_state);
  // Reports `e` as an error that a script left uncaught: the error event of
  // the context's global object, then the console, as Blink's
  // WindowOrWorkerGlobalScope does.
  void ReportError(v8::Local<v8::Value> e);

  // The timers of the context, which the Page program keeps, and which go
  // with it. Setting none stops the timers of AbortSignal.timeout() too, and
  // runs what goes with the context.
  void SetTimers(DOMTimerCoordinator* timers);
  // How many timers are set, those of AbortSignal.timeout() among them.
  virtual size_t TimerCount() const;
  // Whether the Page still runs the context: it gives the context its timers
  // until the context goes.
  bool HasContext() const { return timers_ != nullptr; }
  // Whether the back/forward cache keeps the context's window frozen, as
  // Blink's LocalDOMWindow::IsInBackForwardCache() says: what the Session
  // sends of its requests waits until it thaws.
  bool IsInBackForwardCache() const { return in_back_forward_cache_; }
  void SetIsInBackForwardCache(bool in) { in_back_forward_cache_ = in; }
  // Whether the context used a feature that keeps its document out of the
  // back/forward cache for good, as Blink's schedulers and the browser's
  // services register WebOTP and the password store.
  bool UsedBackForwardCacheBlocker() const {
    return used_back_forward_cache_blocker_;
  }
  void DidUseBackForwardCacheBlocker() {
    used_back_forward_cache_blocker_ = true;
  }
  // Whether a script asked the context's XRSystem something, which keeps the
  // document out of the back/forward cache too, but is not sticky: the browser
  // finds it only once the page has frozen, as Blink's
  // XRSystem::DisableBackForwardCache() registers kWebXR.
  bool AskedXrSystem() const { return asked_xr_system_; }
  void DidAskXrSystem() { asked_xr_system_ = true; }
  // A task posted to the context waits while the back/forward cache keeps its
  // window frozen, as a task queue of Blink's frozen frame does, and is held
  // here. TakeHeldTasks() empties it for the window that comes back, which
  // posts them again in the order they were held, the delayed ones after what
  // its resume and pageshow listeners post, as Blink's queues take the delayed
  // tasks that came due only once they run again.
  struct HeldTask {
    HeldTask();
    HeldTask(HeldTask&&);
    HeldTask& operator=(HeldTask&&);
    ~HeldTask();

    TaskType type = TaskType::kInternalDefault;
    // The queue it goes back to as it is, or null for the one of `type`, where
    // it runs in the context.
    scoped_refptr<base::SingleThreadTaskRunner> runner;
    base::OnceClosure task;
    bool delayed = false;
  };
  void HoldTask(TaskType type, base::OnceClosure task, bool delayed = false);
  void HoldTaskOf(scoped_refptr<base::SingleThreadTaskRunner> runner,
                  base::OnceClosure task,
                  bool delayed);
  std::vector<HeldTask> TakeHeldTasks() {
    return std::exchange(held_tasks_, {});
  }
  // Whether a script's request of the context, by fetch(), XMLHttpRequest or
  // the favicon fetch of its document, got a response with Cache-Control:
  // no-store, as Blink's sticky
  // kJsNetworkRequestReceivedCacheControlNoStoreResource says.
  bool ReceivedNoStoreForScriptRequest() const {
    return received_no_store_for_script_request_;
  }
  void DidReceiveNoStoreForScriptRequest() {
    received_no_store_for_script_request_ = true;
  }
  // The window that a new document takes leaves the old one's features
  // behind, as Blink's FrameSchedulerImpl::ResetForNavigation() resets them as
  // another document commits in the frame.
  void ResetBackForwardCacheBlockers() {
    used_back_forward_cache_blocker_ = false;
    asked_xr_system_ = false;
    received_no_store_for_script_request_ = false;
  }
  // The timer of an AbortSignal.timeout(), which counts among the context's
  // timers until RemoveSignalTimer() takes it back with the ID that this
  // returns. Its `cancel` runs once the Page lets the context go, as Blink's
  // ContextDestroyed() cancels the signal's task.
  uint64_t AddSignalTimer(base::OnceClosure cancel);
  void RemoveSignalTimer(uint64_t id);
  // What else goes with the context, such as the locks of a LockManager:
  // `callback` runs once the Page lets the context go, as Blink's
  // ExecutionContextLifecycleObserver::ContextDestroyed() does. It counts
  // among no timers. What it returns lets RemoveContextDestroyedCallback()
  // drop it, for an observer that goes first.
  uint64_t AddContextDestroyedCallback(base::OnceClosure callback);
  void RemoveContextDestroyedCallback(uint64_t id);
  // What a fetch that the Page answers itself does once the context's frame
  // goes and stops its loading, while the context still runs: StopLoading()
  // runs each `callback`, as Frame::Detach() stops the document's loading.
  // What it returns lets RemoveStopLoadingCallback() drop it.
  uint64_t AddStopLoadingCallback(base::OnceClosure callback);
  void RemoveStopLoadingCallback(uint64_t id);
  void StopLoading();
  // StopLoading() as window.stop() runs it, while the document goes on: the
  // callbacks as of now, which a fetch that starts later is not among, as
  // Blink's ResourceFetcher::StopFetching() takes its loaders before it
  // cancels any, and then each runs with StoppingForWindow() true, which ends
  // every fetch that the Page answers itself.
  std::map<uint64_t, base::OnceClosure> TakeStopLoadingCallbacks();
  void RunStopLoadingForWindow(std::map<uint64_t, base::OnceClosure> callbacks);
  bool StoppingForWindow() const { return stopping_for_window_; }

  // What starts the context's dedicated workers. Without one, as in the Page
  // program given a script, a worker's script never comes.
  void SetWorkerStarter(WorkerStarter* starter) { worker_starter_ = starter; }
  WorkerStarter* GetWorkerStarter() const { return worker_starter_; }

  // What fetch() asks the Session through. Without one, it fails.
  void SetFetcher(Fetcher* fetcher) { fetcher_ = fetcher; }
  Fetcher* GetFetcher() const { return fetcher_; }
  // The tasks of the context, which the Page program keeps, and which go with
  // it: without them, a task posted to the context never runs.
  void SetTasks(WindowTasks* tasks) { tasks_ = tasks; }
  // Where the context's Permissions API reaches the Session, or null for a
  // context without one, as the Page program's command line makes, and for one
  // that has gone.
  LocalNetworkPermissionHost* GetLocalNetworkPermissionHost() const {
    return local_network_permission_host_;
  }
  void SetLocalNetworkPermissionHost(LocalNetworkPermissionHost* host) {
    local_network_permission_host_ = host;
  }
  WindowTasks* GetTasks() const { return tasks_; }

  // What the context reads of the browser and the machine, from the Page's
  // start, and what navigator.connection gives it. Without them, as in the
  // Page program given a script, it reads what a default PageStart holds.
  void SetStart(const PageStart& start, const PageConnection& connection);
  const PageStart& Start() const { return start_; }
  const PageConnection& Connection() const { return connection_; }

  // What the context's DOMHighResTimeStamps count from: the start of the
  // navigation that loaded a window's document, or when a context was made
  // for about:blank or a worker. Each context of a Page has its own, as Blink
  // keeps one for each window's and worker's performance timeline.
  void SetTimeOrigin(base::TimeTicks time_origin) {
    time_origin_ = time_origin;
  }
  base::TimeTicks TimeOrigin() const { return time_origin_; }

  // Whether the context is a secure context, which its document's origin
  // decides, or a worker's creator, as Blink's
  // ExecutionContext::IsSecureContext() says. The Page sets it on the context
  // too, before the context installs what it decides
  // (bindings::SetSecureContext()).
  void SetSecureContext(bool secure) { secure_context_ = secure; }
  bool IsSecureContext() const { return secure_context_; }

  // The ID by which the Page names the context to its Session, which each
  // message of the context carries (page_messages.h). kNoDocument for a
  // context that no Session loaded, as in the Page program given a script.
  void SetContextId(uint64_t id) { context_id_ = id; }
  uint64_t ContextId() const { return context_id_; }

  // Blink's CrossOriginIsolatedCapability(): whether the context is
  // cross-origin isolated, which WindowOrWorkerGlobalScope's
  // crossOriginIsolated gives. A window's is its agent's, which the Session
  // decides for each document as Chrome's browser decides its agent cluster;
  // a dedicated worker's its creator's, but for a worker of a data: URL,
  // which never is. The Page sets it once its global object has a context,
  // before what the context decides is installed.
  bool CrossOriginIsolatedCapability() const {
    return cross_origin_isolated_capability_;
  }
  void SetCrossOriginIsolatedCapability(bool capability) {
    cross_origin_isolated_capability_ = capability;
  }
  // Whether Document-Isolation-Policy gave the context's agent cluster one of
  // its own: a document's whose policy container's policy isolates, as
  // Chrome's browser gives it a CrossOriginIsolationKey of its origin, and a
  // dedicated worker's creator's. One of the same origin without it is in
  // another agent cluster, and in another process.
  void SetIsolatedByDocumentPolicy(bool isolated) {
    isolated_by_document_policy_ = isolated;
  }
  bool IsolatedByDocumentPolicy() const { return isolated_by_document_policy_; }
  // Whether the context's agent cluster is keyed by its origin rather than by
  // its site, as the AgentClusterKey that Chrome's browser commits a document
  // with says, and a dedicated worker's creator's.
  void SetAgentClusterOriginKeyed(bool origin_keyed) {
    agent_cluster_origin_keyed_ = origin_keyed;
  }
  bool AgentClusterOriginKeyed() const { return agent_cluster_origin_keyed_; }
  // Blink's SecurityContext's insecure request policy, of the bits above, and
  // its upgrade insecure navigations set: the hosts of the documents under
  // upgrade-insecure-requests, whose navigations of the top-level frame to
  // one of them the context upgrades. Its own policies add to them, and a
  // frame's document starts with its parent's (InheritInsecureRequestPolicy()).
  uint8_t InsecureRequestPolicy() const { return insecure_request_policy_; }
  const std::set<std::string>& InsecureNavigationsToUpgrade() const {
    return insecure_navigations_to_upgrade_;
  }
  // ExecutionContextCSPDelegate::ApplyInsecureRequestPolicy(): adds the bits
  // of `policy`, and for a window's document under upgrade-insecure-requests
  // its URL's host to the set.
  void ApplyInsecureRequestPolicy(uint8_t policy);
  // DocumentLoader::InitializeWindow(): a frame's window takes its parent's
  // policy and set as its new document commits.
  void InheritInsecureRequestPolicy(const ExecutionContext& from);
  // HttpsState::kModern: a window's whose origin is HTTPS's, or a worker's
  // whose origin is or else whose creator's state is.
  virtual bool HttpsStateModern() const;
  // ExecutionContext::SharedArrayBufferTransferAllowed(): whether the context
  // has SharedArrayBuffer and may post one. Chrome allows it beside
  // cross-origin isolation only through the reverse origin trial and the
  // enterprise policy, which a Page has neither of.
  bool SharedArrayBufferTransferAllowed() const {
    return CrossOriginIsolatedCapability();
  }

  // Where the console messages of the DOM go, such as a warning of Blink's.
  // Without one, nowhere.
  using ConsoleSink =
      base::RepeatingCallback<void(ConsoleLevel level, std::string text)>;
  void SetConsoleSink(ConsoleSink sink) { console_sink_ = std::move(sink); }
  bool HasConsoleSink() const { return !console_sink_.is_null(); }
  // ExecutionContext::AddConsoleMessage().
  void AddConsoleMessage(ConsoleLevel level, std::string text);

  // Whether the context compiles code from strings without asking, and the
  // message of the EvalError that a refusal throws, as Blink's
  // LocalWindowProxy::Initialize() and DisableEval() set them from the
  // policies (ContentSecurityPolicy::ShouldCheckEval()): only a context whose
  // policies check eval asks the code generation callback about a string.
  // Each context has its own, which a context that this is bound to later
  // takes too, as does the message of the CompileError that a refusal to
  // compile WebAssembly throws, which the isolate's callback decides on.
  void SetCodeGenerationFromStrings(bool allowed,
                                    const std::u16string& error_message,
                                    const std::u16string& wasm_error_message);

  // The resource that a link preloaded as fetch which a request of `method`
  // for `url` takes, if any, as Blink's MatchPreload() gives it. `has_header`
  // says whether the request has a header of a name.
  Resource* MatchFetchPreload(
      std::string_view method,
      const GURL& url,
      FetchMode mode,
      FetchCredentialsMode credentials,
      base::FunctionRef<bool(std::string_view)> has_header);

 protected:
  ExecutionContext();

 private:
  // DOMTimer's IsAllowed() for a string `handler`: whether the context's
  // policies let it run, which report it if they refuse it.
  bool AllowStringTimer(std::u16string_view handler);
  // The same for `request`, which goes to `url`, the one that
  // upgrade-insecure-requests made of its own.
  Resource* MatchFetchPreload(const Request& request, const GURL& url);
  // Says in the console that a fetch() of `url` of mode no-cors would not
  // follow a redirect, which a cross-origin one may not ask for.
  void AddRedirectModeError(const GURL& url);

  // Runs a callback that queueMicrotask() queued, from its microtask.
  static void RunQueuedMicrotask(void* data);
  // Gives `context` what SetCodeGenerationFromStrings() last said.
  void ApplyCodeGenerationFromStrings(v8::Isolate* isolate,
                                      v8::Local<v8::Context> context) const;

  ErrorEventState error_event_state_;
  ConsoleSink console_sink_;
  bool code_generation_from_strings_allowed_ = true;
  std::u16string code_generation_error_message_;
  std::u16string wasm_code_generation_error_message_;
  PageStart start_;
  PageConnection connection_;
  uint64_t context_id_ = kNoDocument;
  base::TimeTicks time_origin_ = base::TimeTicks::Now();
  // A context that nothing says otherwise of is one, as the Page program's
  // command line makes, as a file: page is.
  bool secure_context_ = true;
  bool cross_origin_isolated_capability_ = false;
  bool isolated_by_document_policy_ = false;
  bool agent_cluster_origin_keyed_ = true;
  uint8_t insecure_request_policy_ = 0;
  std::set<std::string> insecure_navigations_to_upgrade_;
  bool in_back_forward_cache_ = false;
  bool received_no_store_for_script_request_ = false;
  std::vector<HeldTask> held_tasks_;
  bool used_back_forward_cache_blocker_ = false;
  // Whether AskedXrSystem().
  bool asked_xr_system_ = false;
  raw_ptr<DOMTimerCoordinator> timers_ = nullptr;
  raw_ptr<Fetcher> fetcher_ = nullptr;
  raw_ptr<WindowTasks> tasks_ = nullptr;
  raw_ptr<LocalNetworkPermissionHost> local_network_permission_host_ = nullptr;
  raw_ptr<WorkerStarter> worker_starter_ = nullptr;
  std::map<uint64_t, base::OnceClosure> signal_timers_;
  // In the order they were added.
  std::map<uint64_t, base::OnceClosure> context_destroyed_callbacks_;
  std::map<uint64_t, base::OnceClosure> stop_loading_callbacks_;
  bool stopping_for_window_ = false;
  uint64_t next_signal_timer_ = 0;
  uint64_t next_context_destroyed_callback_ = 0;
  uint64_t next_stop_loading_callback_ = 0;
};

// What a callback that a page gave keeps of the realms it came from, for a
// holder that the collector does not trace, as Blink's CallbackFunctionBase
// keeps its ScriptStates: the execution contexts of its relevant realm, the
// creation context of its object, and of the incumbent realm of the call that
// gave it.
class CallbackRealms {
 public:
  CallbackRealms();
  // Those of `callback`, which the current call gives.
  CallbackRealms(v8::Isolate* isolate, v8::Local<v8::Object> callback);
  CallbackRealms(const CallbackRealms&);
  CallbackRealms& operator=(const CallbackRealms&);
  ~CallbackRealms();

  // IsCallbackFunctionRunnable(): neither has been destroyed or collected
  // since, of those that it knew.
  bool IsRunnable() const;
  ExecutionContext* relevant() const { return relevant_.Get(); }
  // The incumbent realm's, which Blink's CallbackInvokeHelper backs up as the
  // incumbent of what the callback calls.
  ExecutionContext* incumbent() const { return incumbent_.Get(); }

 private:
  // Weak, so that a timer that a removed frame's script gave keeps no window
  // of it alive; one that has gone counts as destroyed.
  CPPGC_PLUGIN_IGNORE("It is weak, so it holds no context.")
  cppgc::WeakPersistent<ExecutionContext> relevant_;
  CPPGC_PLUGIN_IGNORE("It is weak, so it holds no context.")
  cppgc::WeakPersistent<ExecutionContext> incumbent_;
  bool had_relevant_ = false;
  bool had_incumbent_ = false;
};

}  // namespace mitto

#endif  // MITTO_DOM_EXECUTION_CONTEXT_H_
