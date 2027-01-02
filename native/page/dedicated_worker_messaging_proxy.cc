// Copyright 2015 The Chromium Authors
// Copyright 2017 The Chromium Authors
// Copyright 2016 The Chromium Authors
// Copyright 2018 The Chromium Authors
// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Copyright (C) 2013 Google Inc. All rights reserved.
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

#include "mitto/page/dedicated_worker_messaging_proxy.h"

#include <utility>

#include "base/functional/bind.h"
#include "base/location.h"
#include "base/task/single_thread_task_runner.h"
#include "base/time/time.h"
#include "mitto/bindings/per_isolate_data.h"
#include "mitto/dom/blob_url_registry.h"
#include "mitto/dom/content_security_policy.h"
#include "mitto/dom/data_url.h"
#include "mitto/dom/document.h"
#include "mitto/dom/error_event.h"
#include "mitto/dom/event_loop.h"
#include "mitto/dom/event_target.h"
#include "mitto/dom/execution_context.h"
#include "mitto/dom/local_scheme_fetch.h"
#include "mitto/dom/message_port.h"
#include "mitto/dom/performance.h"
#include "mitto/dom/public_url_manager.h"
#include "mitto/dom/storage_key.h"
#include "mitto/dom/window.h"
#include "mitto/dom/window_task.h"
#include "mitto/dom/worker.h"
#include "mitto/dom/worker_global_scope.h"
#include "mitto/ip_address_space.h"
#include "mitto/page/page_fetcher.h"
#include "mitto/url_user_info.h"
#include "url/origin.h"
#include "url/url_constants.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-primitive.h"

namespace mitto {

namespace {

// Blink's kForcibleTerminationDelay: how long a worker's script may run once
// its Worker has terminated it.
constexpr base::TimeDelta kForcibleTerminationDelay = base::Seconds(2);

// net::ERR_FAILED, which the Page program, with no //net, cannot name.
constexpr int kFailed = -2;

// The worker's side of the proxy, DedicatedWorkerObjectProxy: what the worker
// tells its Worker, each posted to the creator's thread on the queue of its
// task type.
class ObjectProxy final : public DedicatedWorkerObjectProxy {
 public:
  explicit ObjectProxy(base::WeakPtr<DedicatedWorkerMessagingProxy> proxy)
      : proxy_(std::move(proxy)),
        posted_message_(EventLoop::Get()->TaskRunner(TaskType::kPostedMessage)),
        internal_default_(
            EventLoop::Get()->TaskRunner(TaskType::kInternalDefault)),
        internal_loading_(
            EventLoop::Get()->TaskRunner(TaskType::kInternalLoading)) {}

  ObjectProxy(const ObjectProxy&) = delete;
  ObjectProxy& operator=(const ObjectProxy&) = delete;

  ~ObjectProxy() override = default;

  // WorkerObjectProxy:
  void PostMessageToWorkerObject(
      SerializedScriptValue message,
      std::vector<MessagePortChannel> ports) override {
    posted_message_->PostTask(
        FROM_HERE,
        base::BindOnce(&DedicatedWorkerMessagingProxy::DispatchMessage, proxy_,
                       std::move(message), std::move(ports)));
  }
  void ReportException(std::u16string message,
                       std::u16string filename,
                       uint32_t line,
                       uint32_t column) override {
    ErrorMessageInfo error;
    error.message = std::move(message);
    error.filename = std::move(filename);
    error.line = line;
    error.column = column;
    internal_default_->PostTask(
        FROM_HERE,
        base::BindOnce(&DedicatedWorkerMessagingProxy::DispatchErrorEvent,
                       proxy_, std::move(error)));
  }
  void AddOutsideResourceTiming(ResourceTimingInfo info,
                                std::u16string initiator_type) override {
    internal_loading_->PostTask(
        FROM_HERE,
        base::BindOnce(&DedicatedWorkerMessagingProxy::AddResourceTiming,
                       proxy_, std::move(info), std::move(initiator_type)));
  }

  // DedicatedWorkerObjectProxy:
  void DidEvaluateTopLevelScript() override {
    internal_loading_->PostTask(
        FROM_HERE,
        base::BindOnce(&DedicatedWorkerMessagingProxy::DidEvaluateScript,
                       proxy_));
  }
  void DidFailToFetchScript() override {
    internal_loading_->PostTask(
        FROM_HERE,
        base::BindOnce(&DedicatedWorkerMessagingProxy::DidFailToFetchScript,
                       proxy_));
  }
  void DidCloseWorkerGlobalScope() override {
    internal_default_->PostTask(
        FROM_HERE,
        base::BindOnce(&DedicatedWorkerMessagingProxy::TerminateFromWorker,
                       proxy_));
  }
  void DidTerminateWorkerThread() override {
    internal_default_->PostTask(
        FROM_HERE,
        base::BindOnce(&DedicatedWorkerMessagingProxy::WorkerThreadTerminated,
                       proxy_));
  }

 private:
  const base::WeakPtr<DedicatedWorkerMessagingProxy> proxy_;
  const scoped_refptr<base::SingleThreadTaskRunner> posted_message_;
  const scoped_refptr<base::SingleThreadTaskRunner> internal_default_;
  const scoped_refptr<base::SingleThreadTaskRunner> internal_loading_;
};

}  // namespace

DedicatedWorkerMessagingProxy::Creator::Creator(PageRequests& requests)
    : requests(requests) {}
DedicatedWorkerMessagingProxy::Creator::Creator(const Creator&) = default;
DedicatedWorkerMessagingProxy::Creator&
DedicatedWorkerMessagingProxy::Creator::operator=(const Creator&) = default;
DedicatedWorkerMessagingProxy::Creator::~Creator() = default;

DedicatedWorkerMessagingProxy::QueuedMessage::QueuedMessage(
    SerializedScriptValue message,
    std::vector<MessagePortChannel> ports,
    std::optional<UserActivationSnapshot> user_activation)
    : message(std::move(message)),
      ports(std::move(ports)),
      user_activation(user_activation) {}
DedicatedWorkerMessagingProxy::QueuedMessage::QueuedMessage(QueuedMessage&&) =
    default;
DedicatedWorkerMessagingProxy::QueuedMessage&
DedicatedWorkerMessagingProxy::QueuedMessage::operator=(QueuedMessage&&) =
    default;
DedicatedWorkerMessagingProxy::QueuedMessage::~QueuedMessage() = default;

DedicatedWorkerMessagingProxy::DedicatedWorkerMessagingProxy(
    Worker& worker,
    Creator creator,
    const GURL& url,
    const WorkerStartOptions& options)
    : worker_(&worker),
      context_(&ExecutionContext::Current()),
      creator_(std::move(creator)),
      options_(options) {
  ExecutionContext& context = *context_;
  bindings::PerIsolateData* const data =
      bindings::PerIsolateData::From(v8::Isolate::GetCurrent());
  // GlobalScopeCreationParams: what the worker takes of its creator.
  params_.origin = context.GetSecurityOrigin();
  params_.outside_origin = context.GetSecurityOrigin();
  params_.outside_https_state_modern = context.HttpsStateModern();
  params_.outside_insecure_request_policy = context.InsecureRequestPolicy();
  params_.outside_url = GURL(context.Url());
  params_.agent_cluster_origin = context.AgentClusterOrigin();
  params_.agent_cluster_origin_keyed = context.AgentClusterOriginKeyed();
  params_.isolated_by_document_policy = context.IsolatedByDocumentPolicy();
  params_.process =
      context.IsWindow()
          ? static_cast<const Window&>(context).Process()
          : static_cast<const WorkerGlobalScope&>(context).Process();
  params_.storage_key = context.StorageKey();
  params_.name = options.name;
  params_.script_url = url;
  params_.module = options.module;
  params_.credentials = options.credentials;
  params_.referrer_policy = context.GetReferrerPolicy();
  params_.strict_mime_type = !context.IsWindow();
  params_.secure_context = context.IsSecureContext();
  // DedicatedWorkerGlobalScope: the creator's capability, which a worker of a
  // data: URL never has.
  params_.cross_origin_isolated = context.CrossOriginIsolatedCapability() &&
                                  !url.SchemeIs(url::kDataScheme);
  // Blink's GlobalScopeCreationParams::worker_permissions_policy, which
  // inherits for the creator's origin, even in a worker of an opaque one: a
  // feature of default * as the creator has it.
  params_.allows_high_entropy_values =
      context.IsWindow()
          ? static_cast<Window&>(context).GetDocument().IsFeatureEnabled(
                "ch-ua-high-entropy-values")
          : context.AllowsHighEntropyValues();
  // One of default self as well, but for a worker whose creator, itself a
  // worker, is of another origin than the policy, as one of a data: URL is.
  params_.allows_encrypted_media =
      context.IsWindow()
          ? static_cast<Window&>(context).GetDocument().IsFeatureEnabled(
                "encrypted-media")
          : context.AllowsEncryptedMedia() &&
                context.GetSecurityOrigin().IsSameOriginWith(
                    static_cast<const WorkerGlobalScope&>(context)
                        .OutsideOrigin());
  params_.allows_local_network =
      context.AllowsLocalNetwork(network::IPAddressSpace::kLocal);
  params_.allows_loopback_network =
      context.AllowsLocalNetwork(network::IPAddressSpace::kLoopback);
  params_.begin_frames = context.IsWindow();
  params_.start = context.Start();
  params_.connection = context.Connection();
  params_.features = data->features();
  params_.sender = creator_.sender;
  params_.refuse = creator_.refuse;
  // A data: URL's script never reaches the network, and its worker has an
  // opaque origin.
  if (url.SchemeIs(url::kDataScheme)) {
    params_.origin = url::Origin();
    params_.storage_key = SerializeStorageKey(params_.origin, /*ancestors=*/{});
    std::optional<DataUrlResponse> data_url = ParseDataUrl(url);
    if (!data_url) {
      EventLoop::Get()
          ->TaskRunner(TaskType::kInternalLoading)
          ->PostTask(FROM_HERE,
                     base::BindOnce(
                         &DedicatedWorkerMessagingProxy::DidFailToFetchScript,
                         weak_factory_.GetWeakPtr()));
      return;
    }
    response_started_ = true;
    response_.url = url;
    response_.status = 200;
    response_.headers = "Content-Type: " + data_url->content_type + "\n";
    response_.body = std::move(data_url->body);
    PageWorkerStarted started;
    started.creator = context.ContextId();
    started.source = PageWorkerSource::kData;
    started.module = options_.module;
    StartThread(std::move(started));
    // As the browser's loader hands it over, from a task of its own.
    EventLoop::Get()
        ->TaskRunner(TaskType::kInternalLoading)
        ->PostTask(
            FROM_HERE,
            base::BindOnce(&DedicatedWorkerMessagingProxy::OnResponseEnded,
                           weak_factory_.GetWeakPtr(), /*net_error=*/0));
    return;
  }
  // A blob: URL's script comes from the blob that it names now, as Blink
  // resolves the URL to a token when the Worker is made, which the browser's
  // BlobURLLoader then reads, so revoking the URL after does not stop it. The
  // worker has its creator's origin and storage key, as Blink's takes the
  // starter's url::Origin, nonce and all, so that a blob:null URL, which only
  // a context of an opaque origin may read, gives a worker of that origin.
  if (url.SchemeIsBlob()) {
    std::optional<BlobUrlRegistry::Entry> entry =
        PublicUrlManager::Resolve(context, url);
    if (!entry || !entry->blob ||
        (url::Origin::Create(url).opaque() &&
         !context.GetSecurityOrigin().opaque())) {
      EventLoop::Get()
          ->TaskRunner(TaskType::kInternalLoading)
          ->PostTask(FROM_HERE,
                     base::BindOnce(
                         &DedicatedWorkerMessagingProxy::DidFailToFetchScript,
                         weak_factory_.GetWeakPtr()));
      return;
    }
    LocalSchemeFetch::Answer answer = LocalSchemeFetch::AnswerBlobUrl(
        url, std::move(entry->blob), "GET", std::nullopt);
    response_started_ = true;
    response_.url = url;
    response_.status = answer.head.status;
    response_.headers = std::move(answer.head.headers);
    response_.body = answer.TakeBody();
    PageWorkerStarted started;
    started.creator = context.ContextId();
    started.source = PageWorkerSource::kBlob;
    started.module = options_.module;
    started.url = url.spec();
    StartThread(std::move(started));
    // As the browser's loader hands it over, from a task of its own.
    EventLoop::Get()
        ->TaskRunner(TaskType::kInternalLoading)
        ->PostTask(
            FROM_HERE,
            base::BindOnce(&DedicatedWorkerMessagingProxy::OnResponseEnded,
                           weak_factory_.GetWeakPtr(), /*net_error=*/0));
    return;
  }
  if (!url.SchemeIsHTTPOrHTTPS()) {
    EventLoop::Get()
        ->TaskRunner(TaskType::kInternalLoading)
        ->PostTask(
            FROM_HERE,
            base::BindOnce(&DedicatedWorkerMessagingProxy::DidFailToFetchScript,
                           weak_factory_.GetWeakPtr()));
    return;
  }
  // The browser's WorkerScriptFetcher: destination worker, mode same-origin,
  // the credentials of `new Worker()`'s options, the creator's referrer policy,
  // redirects upgraded under the creator's upgrade-insecure-requests, and the
  // entry that WorkerMainScriptLoader adds to the creator's Performance
  // Timeline.
  PageRequest request;
  request.kind = PageRequestKind::kWorker;
  request.url = url.spec();
  request.referrer_policy = ToPageReferrerPolicy(params_.referrer_policy);
  request.upgrade_if_insecure =
      (params_.outside_insecure_request_policy & kUpgradeInsecureRequests) != 0;
  switch (options.credentials) {
    case FetchCredentialsMode::kOmit:
      request.credentials = PageCredentialsMode::kOmit;
      break;
    case FetchCredentialsMode::kSameOrigin:
      break;
    case FetchCredentialsMode::kInclude:
      request.credentials = PageCredentialsMode::kInclude;
      break;
  }
  // WorkerMainScriptLoader starts with the URL of a module's request for a
  // module worker, which has no user nor password, and times the script by
  // it.
  script_request_ = creator_.requests->StartWorkerScript(
      std::move(request), *this,
      (options.module ? WithoutUserInfo(url) : url).spec());
  script_requested_ = true;
}

DedicatedWorkerMessagingProxy::~DedicatedWorkerMessagingProxy() {
  if (script_requested_) {
    creator_.requests->Cancel(script_request_);
  }
  // The thread ends before this returns, stopping a script that still runs.
  thread_.reset();
}

void DedicatedWorkerMessagingProxy::PostMessageToWorkerGlobalScope(
    SerializedScriptValue message,
    std::vector<MessagePortChannel> ports,
    std::optional<UserActivationSnapshot> user_activation) {
  if (terminated_) {
    return;
  }
  if (!evaluated_ || !thread_) {
    queued_messages_.emplace_back(std::move(message), std::move(ports),
                                  user_activation);
    return;
  }
  thread_->PostMessageToWorkerGlobalScope(std::move(message), std::move(ports),
                                          user_activation);
}

void DedicatedWorkerMessagingProxy::Terminate() {
  if (terminated_) {
    return;
  }
  terminated_ = true;
  queued_messages_.clear();
  if (script_requested_) {
    // The worker never starts, and its Worker hears nothing more.
    script_requested_ = false;
    creator_.requests->Cancel(script_request_);
  }
  if (!thread_) {
    return;
  }
  thread_->Terminate();
  // WorkerThread::ScheduleToTerminateScriptExecution().
  EventLoop::Get()
      ->TaskRunner(TaskType::kInternalDefault)
      ->PostDelayedTask(
          FROM_HERE,
          base::BindOnce(
              [](base::WeakPtr<DedicatedWorkerMessagingProxy> proxy) {
                if (proxy && proxy->thread_) {
                  proxy->thread_->TerminateExecution();
                }
              },
              weak_factory_.GetWeakPtr()),
          kForcibleTerminationDelay);
}

void DedicatedWorkerMessagingProxy::OnResponseStarted(
    const PageResponseStarted& response) {
  if (terminated_) {
    return;
  }
  response_started_ = true;
  response_.url = GURL(response.url);
  if (options_.module && !response.redirected) {
    response_.url = WithoutUserInfo(response_.url);
  }
  response_.status = response.status;
  response_.headers = response.headers;
  // DedicatedWorkerHost::DidStartScriptLoad(): the worker starts, and the
  // Session hears of it before anything that it sends.
  PageWorkerStarted started;
  started.creator = context_ ? context_->ContextId() : kNoDocument;
  started.source = PageWorkerSource::kScriptResponse;
  started.module = options_.module;
  started.request = script_request_;
  StartThread(std::move(started));
  GiveOutsideContentSecurityPolicies();
  // WorkerMainScriptLoader::Start(): a status that is not 2xx, 0 among them,
  // fails the script on the worker's thread, once it has started, before any
  // of its body, with ERR_FAILED, and the loader lets the request go there.
  // Its MIME type waits for the body's end, as WorkerClassicScriptLoader
  // checks it only then.
  if (response.status < 200 || response.status > 299) {
    failed_at_head_ = true;
    response_.net_error = kFailed;
    response_.request = script_request_;
    thread_->RunClassicScript(std::move(response_));
  }
}

void DedicatedWorkerMessagingProxy::GiveOutsideContentSecurityPolicies() {
  thread_->SetOutsideContentSecurityPolicies(
      context_ ? context_->GetContentSecurityPolicy()->GetParsedPolicies()
               : std::vector<network::ContentSecurityPolicy>());
}

void DedicatedWorkerMessagingProxy::StartThread(PageWorkerStarted started) {
  params_.id =
      creator_.sender->SendContext(started.creator, [&started](uint64_t id) {
        started.worker = id;
        return EncodeWorkerStarted(started);
      });
  params_.object_proxy =
      std::make_unique<ObjectProxy>(weak_factory_.GetWeakPtr());
  thread_ = std::make_unique<DedicatedWorkerThread>(std::move(params_));
}

void DedicatedWorkerMessagingProxy::OnResponseBody(std::string bytes) {
  // A body that no loader reads, which waits in its pipe until the worker's
  // thread lets the request go.
  if (failed_at_head_) {
    return;
  }
  const size_t size = bytes.size();
  response_.body += bytes;
  creator_.requests->TookBody(script_request_, size);
}

void DedicatedWorkerMessagingProxy::OnResponseEnded(int net_error) {
  script_requested_ = false;
  if (terminated_ || failed_at_head_) {
    return;
  }
  if (!response_started_) {
    // DedicatedWorker::OnScriptLoadStartFailed(): no thread ever started, and
    // the Worker hears nothing more.
    terminated_ = true;
    RunWithWorker(
        base::BindOnce([](Worker& worker) { worker.DidFailToFetchScript(); }));
    if (Worker* const worker = worker_.Get()) {
      worker->DidEnd();
    }
    return;
  }
  response_.net_error = net_error;
  // A local URL's script, whose load starts as the browser hands its response
  // over, from this later task.
  if (response_.url.SchemeIsBlob() ||
      response_.url.SchemeIs(url::kDataScheme)) {
    GiveOutsideContentSecurityPolicies();
  }
  thread_->RunClassicScript(std::move(response_));
}

void DedicatedWorkerMessagingProxy::DispatchMessage(
    SerializedScriptValue message,
    std::vector<MessagePortChannel> ports) {
  if (terminated_) {
    return;
  }
  RunWithWorker(base::BindOnce(
      [](SerializedScriptValue message, std::vector<MessagePortChannel> ports,
         Worker& worker) {
        worker.DispatchMessage(std::move(message), std::move(ports));
      },
      std::move(message), std::move(ports)));
}

void DedicatedWorkerMessagingProxy::DispatchErrorEvent(ErrorMessageInfo error) {
  // Errors that the worker reported still reach the Worker after
  // terminate(), as the HTML Standard has it.
  RunWithWorker(base::BindOnce(
      [](DedicatedWorkerMessagingProxy* proxy, ErrorMessageInfo error,
         Worker& worker) {
        v8::Isolate* const isolate = v8::Isolate::GetCurrent();
        // A new ErrorEvent of the worker's, whose error is null.
        ErrorEvent* const event = ErrorEvent::CreateForScriptError(
            error.message, error.filename, error.line, error.column,
            v8::Null(isolate));
        event->SetTrusted(true);
        if (!worker.DispatchErrorEvent(event)) {
          return;
        }
        // Not canceled: the same event, at the creator's global object, and
        // then its console, which repeats this one level up for a worker.
        ExecutionContext* const context = proxy->context_.Get();
        if (context && !context->ErrorEventTarget()->DispatchEvent(event)) {
          return;
        }
        if (proxy->creator_.report_uncaught) {
          proxy->creator_.report_uncaught.Run(error);
        }
      },
      base::Unretained(this), std::move(error)));
}

void DedicatedWorkerMessagingProxy::AddResourceTiming(
    ResourceTimingInfo info,
    std::u16string initiator_type) {
  ExecutionContext* const context = context_.Get();
  RunInContext(context, [&] {
    context->Performance()->AddResourceTiming(std::move(info), initiator_type);
  });
}

void DedicatedWorkerMessagingProxy::DidEvaluateScript() {
  evaluated_ = true;
  // The messages that waited go to the worker, in order, even if its script
  // threw.
  while (!queued_messages_.empty() && thread_ && !terminated_) {
    QueuedMessage queued = std::move(queued_messages_.front());
    queued_messages_.pop_front();
    thread_->PostMessageToWorkerGlobalScope(std::move(queued.message),
                                            std::move(queued.ports),
                                            queued.user_activation);
  }
}

void DedicatedWorkerMessagingProxy::DidFailToFetchScript() {
  // The worker's thread has told the Session to cancel a request whose status
  // failed the script, so that no more of its body comes: the creator lets it
  // go too, with no entry, as WorkerMainScriptLoader adds none.
  if (script_requested_) {
    script_requested_ = false;
    creator_.requests->LetGo(script_request_);
  }
  if (terminated_) {
    return;
  }
  RunWithWorker(
      base::BindOnce([](Worker& worker) { worker.DidFailToFetchScript(); }));
}

void DedicatedWorkerMessagingProxy::TerminateFromWorker() {
  // TerminateGlobalScope(), as close() asks: the Worker hears nothing more.
  Terminate();
}

void DedicatedWorkerMessagingProxy::WorkerThreadTerminated() {
  terminated_ = true;
  thread_.reset();
  // After everything that the worker's thread posted on this queue, its
  // errors among it.
  if (Worker* const worker = worker_.Get()) {
    worker->DidEnd();
  }
}

void DedicatedWorkerMessagingProxy::RunWithWorker(
    base::OnceCallback<void(Worker&)> run) {
  Worker* const worker = worker_.Get();
  if (!worker) {
    return;
  }
  RunInContext(context_.Get(), [&] { std::move(run).Run(*worker); });
}

PageWorkerStarter::PageWorkerStarter(
    DedicatedWorkerMessagingProxy::Creator creator)
    : creator_(std::move(creator)) {}

PageWorkerStarter::~PageWorkerStarter() = default;

std::unique_ptr<WorkerMessagingProxy> PageWorkerStarter::StartWorker(
    Worker& worker,
    const GURL& url,
    const WorkerStartOptions& options) {
  started_ = true;
  std::erase_if(workers_, [](const cppgc::WeakPersistent<Worker>& started) {
    return !started;
  });
  workers_.emplace_back(&worker);
  return std::make_unique<DedicatedWorkerMessagingProxy>(worker, creator_, url,
                                                         options);
}

void PageWorkerStarter::TerminateWorkers() {
  // Terminate() runs no script, but the list goes first all the same.
  const std::vector<cppgc::WeakPersistent<Worker>> workers =
      std::move(workers_);
  workers_.clear();
  for (const cppgc::WeakPersistent<Worker>& worker : workers) {
    if (worker) {
      worker->Terminate();
    }
  }
}

}  // namespace mitto
