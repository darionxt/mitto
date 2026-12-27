// Copyright (C) 2009 Google Inc. All rights reserved.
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
//
// Copyright (C) 1998 Lars Knoll (knoll@mpi-hd.mpg.de)
// Copyright (C) 2001 Dirk Mueller (mueller@kde.org)
// Copyright (C) 2002 Waldo Bastian (bastian@kde.org)
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009, 2010, 2011 Apple Inc. All
// rights reserved.
// Copyright (C) 2009 Torch Mobile Inc. http://www.torchmobile.com/
//
// This library is free software; you can redistribute it and/or
// modify it under the terms of the GNU Library General Public
// License as published by the Free Software Foundation; either
// version 2 of the License, or (at your option) any later version.
//
// This library is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
// Library General Public License for more details.
//
// You should have received a copy of the GNU Library General Public License
// along with this library; see the file COPYING.LIB.  If not, write to
// the Free Software Foundation, Inc., 51 Franklin Street, Fifth Floor,
// Boston, MA 02110-1301, USA.
//
// Copyright 2023 The Chromium Authors
// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/page/page_fetcher.h"

#include <utility>

#include "base/functional/bind.h"
#include "base/functional/callback_helpers.h"
#include "base/functional/function_ref.h"
#include "base/location.h"
#include "base/memory/raw_ptr.h"
#include "base/notreached.h"
#include "base/task/sequenced_task_runner.h"
#include "mitto/dom/document.h"
#include "mitto/dom/execution_context.h"
#include "mitto/dom/frame.h"
#include "mitto/dom/frame_loader.h"
#include "mitto/dom/remote_window.h"
#include "mitto/dom/window.h"
#include "mitto/dom/window_task.h"
#include "mitto/page_messages.h"
#include "url/gurl.h"
#include "url/scheme_host_port.h"
#include "v8/include/cppgc/persistent.h"

namespace mitto {
namespace {

// net::ERR_FAILED, which the Page program, with no //net, cannot name.
constexpr int kFailed = -2;

// net::ERR_ABORTED.
constexpr int kNetErrorAborted = -3;

PageRequestMode ToPageRequestMode(FetchMode mode) {
  switch (mode) {
    case FetchMode::kCors:
      return PageRequestMode::kCors;
    case FetchMode::kSameOrigin:
      return PageRequestMode::kSameOrigin;
    case FetchMode::kNoCors:
      return PageRequestMode::kNoCors;
  }
}

PageCacheMode ToPageCacheMode(FetchCacheMode cache_mode) {
  switch (cache_mode) {
    case FetchCacheMode::kDefault:
      return PageCacheMode::kDefault;
    case FetchCacheMode::kNoStore:
      return PageCacheMode::kNoStore;
    case FetchCacheMode::kReload:
      return PageCacheMode::kReload;
    case FetchCacheMode::kNoCache:
      return PageCacheMode::kNoCache;
    case FetchCacheMode::kForceCache:
      return PageCacheMode::kForceCache;
    case FetchCacheMode::kOnlyIfCached:
      return PageCacheMode::kOnlyIfCached;
  }
}

PageRedirectMode ToPageRedirectMode(FetchRedirectMode redirect_mode) {
  switch (redirect_mode) {
    case FetchRedirectMode::kFollow:
      return PageRedirectMode::kFollow;
    case FetchRedirectMode::kError:
      return PageRedirectMode::kError;
    case FetchRedirectMode::kManual:
      return PageRedirectMode::kManual;
  }
}

PageCredentialsMode ToPageCredentialsMode(FetchCredentialsMode credentials) {
  switch (credentials) {
    case FetchCredentialsMode::kOmit:
      return PageCredentialsMode::kOmit;
    case FetchCredentialsMode::kSameOrigin:
      return PageCredentialsMode::kSameOrigin;
    case FetchCredentialsMode::kInclude:
      return PageCredentialsMode::kInclude;
  }
}

// A request's priority byte: one more than the net::RequestPriority that
// Blink's WebURLRequest::ConvertToNetPriority() gives, which the Page program,
// with no //net, names by number: IDLE 1, LOWEST 2, LOW 3, MEDIUM 4 and
// HIGHEST 5.
// Upstream: third_party/blink/renderer/platform/exported/web_url_request.cc
uint8_t ToPagePriority(FetchPriority priority) {
  switch (priority) {
    case FetchPriority::kVeryLow:
      return 1 + 1;
    case FetchPriority::kLow:
      return 1 + 2;
    case FetchPriority::kMedium:
      return 1 + 3;
    case FetchPriority::kHigh:
      return 1 + 4;
    case FetchPriority::kVeryHigh:
      return 1 + 5;
  }
}

FetchResponseHead ToFetchResponseHead(const PageResponseStarted& response) {
  FetchResponseHead head;
  head.status = response.status;
  head.status_text = response.status_text;
  head.url = response.url;
  head.redirected = response.redirected;
  head.cors = response.cors;
  head.opaque = response.opaque;
  head.headers = response.headers;
  head.padding = response.padding;
  head.unencoded_digests = UnencodedDigestsOf(response);
  return head;
}

}  // namespace

std::vector<IntegrityMetadata> UnencodedDigestsOf(
    const PageResponseStarted& response) {
  std::vector<IntegrityMetadata> digests;
  for (const PageUnencodedDigest& digest : response.unencoded_digests) {
    digests.push_back(
        {.algorithm = digest.algorithm == PageDigestAlgorithm::kSha512
                          ? IntegrityAlgorithm::kSha512
                          : IntegrityAlgorithm::kSha256,
         .value =
             std::vector<uint8_t>(digest.digest.begin(), digest.digest.end())});
  }
  return digests;
}

PageReferrerPolicy ToPageReferrerPolicy(FetchReferrerPolicy policy) {
  switch (policy) {
    case FetchReferrerPolicy::kDefault:
      return PageReferrerPolicy::kDocument;
    case FetchReferrerPolicy::kNoReferrer:
      return PageReferrerPolicy::kNoReferrer;
    case FetchReferrerPolicy::kNoReferrerWhenDowngrade:
      return PageReferrerPolicy::kNoReferrerWhenDowngrade;
    case FetchReferrerPolicy::kOrigin:
      return PageReferrerPolicy::kOrigin;
    case FetchReferrerPolicy::kOriginWhenCrossOrigin:
      return PageReferrerPolicy::kOriginWhenCrossOrigin;
    case FetchReferrerPolicy::kSameOrigin:
      return PageReferrerPolicy::kSameOrigin;
    case FetchReferrerPolicy::kStrictOrigin:
      return PageReferrerPolicy::kStrictOrigin;
    case FetchReferrerPolicy::kStrictOriginWhenCrossOrigin:
      return PageReferrerPolicy::kStrictOriginWhenCrossOrigin;
    case FetchReferrerPolicy::kUnsafeUrl:
      return PageReferrerPolicy::kUnsafeUrl;
  }
}

// One fetch, between the Page's requests and the DOM's client.
class PageFetcher::Request final : public PageRequests::Client,
                                   public FetchController {
 public:
  Request(PageFetcher& fetcher,
          std::unique_ptr<FetchClient> client,
          bool keepalive,
          bool deferred)
      : fetcher_(fetcher),
        client_(std::move(client)),
        keepalive_(keepalive),
        deferred_(deferred) {}

  Request(const Request&) = delete;
  Request& operator=(const Request&) = delete;

  ~Request() override = default;

  FetchClient& client() { return *client_; }
  uint64_t number() const { return number_; }
  void set_number(uint64_t number) { number_ = number; }
  bool keepalive() const { return keepalive_; }
  bool deferred() const { return deferred_; }
  // The bytes of its body that count against the keepalive quota.
  size_t keepalive_bytes() const { return keepalive_bytes_; }
  void set_keepalive_bytes(size_t bytes) { keepalive_bytes_ = bytes; }
  // The fetcher has stopped it: the Session hears nothing more of it from its
  // client.
  void Stop() { stopped_ = true; }
  // What its redirects are held to, and the context whose fetcher started
  // it, whose policies hold them.
  void set_redirect_checks(FetchRedirectChecks checks,
                           ExecutionContext* context) {
    redirect_checks_ = std::move(checks);
    context_ = context;
  }
  // Whether it is of a worklet's module, whose fetcher is not the document's
  // in Blink.
  bool of_worklet() const { return !!redirect_checks_.csp_of_worklet; }
  // For a request that allows a stale response: the copy of it that its stale
  // revalidation sends, and whether Blink sees that finish.
  void set_stale_revalidation(PageRequest request, bool finishes) {
    stale_revalidation_ = std::move(request);
    revalidation_finishes_ = finishes;
  }

  // PageRequests::Client:
  void OnResponseStarted(const PageResponseStarted& response) override {
    response_url_ = response.url;
    async_revalidation_requested_ = response.async_revalidation_requested;
    std::optional<PageRequest> stale_revalidation =
        std::exchange(stale_revalidation_, std::nullopt);
    CallClient([&] {
      if (stale_revalidation) {
        client_->OnStaleRevalidator(fetcher_->StaleRevalidatorFor(
            *std::move(stale_revalidation), redirect_checks_,
            revalidation_finishes_));
      }
      client_->OnResponseStarted(ToFetchResponseHead(response));
    });
  }
  void OnResponseBody(std::string bytes) override {
    CallClient([&] { client_->OnResponseBody(std::move(bytes)); });
  }
  void OnResponseEnded(int net_error) override {
    if (net_error == 0 && response_url_) {
      fetcher_->finished_responses_.insert(*response_url_);
    }
    calling_client_ = true;
    if (net_error == 0 && async_revalidation_requested_) {
      client_->OnStaleRevalidationRequested();
    }
    client_->OnResponseEnded(net_error);
    // Destroys this.
    fetcher_->Finished(number_);
  }
  void OnRequestBodyCredit() override {
    CallClient([&] { client_->OnBodyRoom(); });
  }
  void OnUploadProgress(uint64_t position, uint64_t size) override {
    CallClient([&] { client_->OnUploadProgress(position, size); });
  }
  bool AllowsRedirect(const GURL& new_url,
                      bool insecure_scheme_was_upgraded) override {
    ExecutionContext* const context = context_.Get();
    if (context && !::mitto::AllowsRedirect(*context, redirect_checks_, new_url,
                                            insecure_scheme_was_upgraded,
                                            client_->IsUnusedPreload())) {
      return false;
    }
    CallClient([&] { client_->OnRedirect(new_url); });
    return true;
  }

  // FetchController:
  void TookBody(size_t bytes) override {
    if (!stopped_) {
      fetcher_->requests_->TookBody(number_, bytes);
    }
  }
  void Cancel() override {
    if (stopped_) {
      return;
    }
    if (deferred_) {
      fetcher_->requests_->CancelDeferred(number_);
    } else {
      fetcher_->requests_->Cancel(number_);
    }
    // Destroys this.
    LetGo();
  }
  void FailAndCancel() override {
    if (stopped_) {
      return;
    }
    if (deferred_) {
      Cancel();
      return;
    }
    fetcher_->requests_->FailAndCancel(number_);
    // Destroys this.
    LetGo();
  }
  void FinishAndCancel() override {
    if (stopped_) {
      return;
    }
    if (deferred_) {
      Cancel();
      return;
    }
    if (async_revalidation_requested_) {
      client_->OnStaleRevalidationRequested();
    }
    fetcher_->requests_->FinishAndCancel(number_);
    // Destroys this.
    LetGo();
  }
  void CountNoBodyInEntry() override {
    if (!stopped_) {
      fetcher_->requests_->CountNoBodyInEntry(number_);
    }
  }
  void SendDeferred() override {
    fetcher_->requests_->SendDeferred(number_);
    // Destroys this.
    fetcher_->Finished(number_);
  }
  void RaisePriority(FetchPriority priority) override {
    if (!stopped_) {
      fetcher_->requests_->RaisePriority(number_, ToPagePriority(priority));
    }
  }
  size_t BodyRoom() const override {
    return stopped_ ? 0 : fetcher_->requests_->BodyCredit(number_);
  }
  void SendBody(std::string_view bytes) override {
    if (!stopped_) {
      fetcher_->requests_->SendBodyPart(number_, bytes);
    }
  }
  void EndBody(bool errored) override {
    if (!stopped_) {
      fetcher_->requests_->EndBody(number_, errored);
    }
  }

 private:
  // The client hears nothing more of the request, which the Page's requests
  // have let go of: destroys this.
  void LetGo() {
    // A cancel under a call to the client, as when page code that resolving
    // the fetch's promise runs aborts it: the client goes once the call has
    // returned, not under it.
    if (calling_client_) {
      stopped_ = true;
      cancel_pending_ = true;
      // Its bytes are not in flight any more.
      fetcher_->keepalive_bytes_ -= keepalive_bytes_;
      keepalive_bytes_ = 0;
      return;
    }
    // Destroys this.
    fetcher_->Finished(number_);
  }
  // Runs a call to the client. Nothing may touch this afterwards.
  void CallClient(base::FunctionRef<void()> call) {
    calling_client_ = true;
    call();
    calling_client_ = false;
    if (cancel_pending_) {
      fetcher_->Finished(number_);
    }
  }

  const raw_ref<PageFetcher> fetcher_;
  const std::unique_ptr<FetchClient> client_;
  const bool keepalive_;
  const bool deferred_;
  size_t keepalive_bytes_ = 0;
  uint64_t number_ = 0;
  FetchRedirectChecks redirect_checks_;
  cppgc::WeakPersistent<ExecutionContext> context_;
  bool stopped_ = false;
  // Whether a call to the client runs, under which it may be cancelled, and
  // whether it was.
  bool calling_client_ = false;
  bool cancel_pending_ = false;
  // The response's URL, once it has started.
  std::optional<std::string> response_url_;
  // Until its response starts.
  std::optional<PageRequest> stale_revalidation_;
  bool revalidation_finishes_ = false;
  // Whether the response asked for its stale revalidation.
  bool async_revalidation_requested_ = false;
};

namespace {

// The Request Kind of a request: a module script, or what one imports, by
// its destination, where a text module, whose Request Kind comes once Chrome
// 155 leaves the Supported Window, sends a JavaScript module's lines, a Known
// Gap; a classic script; an image; a style sheet; a font; a favicon; a
// prefetch; an XMLHttpRequest; a style sheet of XSLT; a beacon; a hyperlink's
// ping; an EventSource's; an object's or an embed's image; a text track; or a
// fetch.
PageRequestKind KindOf(const FetchRequestData& data) {
  if (data.is_beacon) {
    return PageRequestKind::kBeacon;
  }
  if (data.is_ping) {
    return PageRequestKind::kPing;
  }
  // What a module worker's top-level graph imports is of destination worker,
  // which the Session sends from the worker's creator.
  if (data.is_module) {
    switch (data.destination) {
      case FetchDestination::kJson:
        return PageRequestKind::kModuleJson;
      case FetchDestination::kStyle:
        return PageRequestKind::kModuleCss;
      case FetchDestination::kWorker:
        return PageRequestKind::kWorker;
      case FetchDestination::kPaintWorklet:
        return PageRequestKind::kPaintWorklet;
      default:
        return PageRequestKind::kModule;
    }
  }
  switch (data.destination) {
    case FetchDestination::kEmpty:
      return PageRequestKind::kFetch;
    case FetchDestination::kScript:
      return PageRequestKind::kScript;
    case FetchDestination::kImage:
      return PageRequestKind::kImage;
    case FetchDestination::kStyle:
      return PageRequestKind::kStyle;
    case FetchDestination::kFont:
      return PageRequestKind::kFont;
    case FetchDestination::kFavicon:
      return PageRequestKind::kFavicon;
    case FetchDestination::kPrefetch:
      return PageRequestKind::kPrefetch;
    case FetchDestination::kXhr:
      return PageRequestKind::kXhr;
    case FetchDestination::kXslt:
      return PageRequestKind::kXslt;
    case FetchDestination::kEventSource:
      return PageRequestKind::kEventSource;
    case FetchDestination::kObject:
      return PageRequestKind::kObjectImage;
    case FetchDestination::kEmbed:
      return PageRequestKind::kEmbedImage;
    case FetchDestination::kTrack:
      return PageRequestKind::kTrack;
    case FetchDestination::kJson:
    case FetchDestination::kText:
    case FetchDestination::kWorker:
    case FetchDestination::kPaintWorklet:
      // Only a module's fetch has these destinations.
      NOTREACHED();
  }
}

// Blink's DetermineFrameCacheMode() for `window`'s frame, of what a page can
// reach: whether it is force-cache, which a traversal of the session history
// gives the document that it loads until its load event, and its frame
// passes to the documents of the frames under it in its process while they
// load. A frame of another process is a RemoteFrame there, which the walk
// passes over to its parent, and a detached window's requests keep theirs.
// Upstream: third_party/blink/renderer/core/loader/frame_fetch_context.cc
bool FrameLoadsFromCache(const Window& window) {
  const RendererProcess process = window.Process();
  for (const Frame* frame = window.GetFrame(); frame; frame = frame->Parent()) {
    const Window* const local = frame->DomWindow();
    if (!local || !local->HasDocument() ||
        !IsInSameProcess(local->Process(), process)) {
      continue;
    }
    const Document& document = local->GetDocument();
    if (document.LoadEventFinished()) {
      return false;
    }
    if (document.LoadType() == FrameLoadType::kBackForward) {
      return true;
    }
  }
  return false;
}

}  // namespace

PageFetcher::PageFetcher(PageRequests& requests,
                         Kind kind,
                         ExecutionContext& context)
    : requests_(requests), kind_(kind), context_(&context) {}

void PageFetcher::TakeFrameCacheMode(FetchRequestData& request) const {
  // PrepareResourceRequestForCacheAccess(): a request of the default mode
  // takes the one that FrameFetchContext::ResourceRequestCachePolicy() gives,
  // where a worker's FetchContext leaves the default, and so does the one that
  // fetches a worklet's modules with the window's settings. An EventSource's
  // has no-store of its own, and Chrome's browser fetches a favicon. A
  // document's fetcher is its window's.
  // Upstream: third_party/blink/renderer/platform/loader/fetch/resource_request_utils.cc
  ExecutionContext* const context = context_.Get();
  if (request.cache_mode != FetchCacheMode::kDefault ||
      kind_ != Kind::kDocument || !context || request.csp_of_worklet ||
      request.destination == FetchDestination::kEventSource ||
      request.destination == FetchDestination::kFavicon) {
    return;
  }
  if (FrameLoadsFromCache(static_cast<const Window&>(*context))) {
    request.cache_mode = FetchCacheMode::kForceCache;
  }
}

PageFetcher::~PageFetcher() {
  Stop();
}

void PageFetcher::Stop() {
  // A keepalive request goes on without its document, which lets it go
  // without a word: the Session lets it outlive the document once it hears
  // of the next one.
  for (auto& [number, request] : open_) {
    // A deferred request goes as the document does, as Blink's
    // FetchLaterManager sends each when its context is destroyed.
    if (request->deferred()) {
      requests_->ForgetDeferred(number);
      request->client().OnDocumentGone();
    } else if (request->keepalive() || kind_ == Kind::kWorker) {
      requests_->LetGo(number);
    } else {
      requests_->Cancel(number);
    }
    request->Stop();
    stopped_.push_back(std::move(request));
  }
  open_.clear();
  keepalive_bytes_ = 0;
}

std::vector<uint64_t> PageFetcher::OpenRequests() const {
  std::vector<uint64_t> numbers;
  numbers.reserve(open_.size());
  for (const auto& [number, request] : open_) {
    if (!request->of_worklet()) {
      numbers.push_back(number);
    }
  }
  return numbers;
}

void PageFetcher::StopForWindow(const std::vector<uint64_t>& numbers) {
  std::vector<std::unique_ptr<Request>> stopped;
  for (const uint64_t number : numbers) {
    const auto it = open_.find(number);
    if (it == open_.end() || it->second->deferred()) {
      continue;
    }
    Request& request = *it->second;
    // A keepalive request goes on in the Session, as Chrome's browser takes
    // it over, while its loader in the renderer, which
    // ShouldBeKeptAliveWhenDetached() does not keep, fails, and lets the
    // keepalive quota go.
    if (request.keepalive()) {
      keepalive_bytes_ -= request.keepalive_bytes();
      request.set_keepalive_bytes(0);
      requests_->Detach(number);
    } else {
      requests_->Cancel(number);
    }
    request.Stop();
    stopped.push_back(std::move(it->second));
    open_.erase(it);
  }
  // Each client hears it once none of them is open, as one may run a script,
  // and the requests go from a later task, once what their clients run has
  // returned, as the document goes on.
  for (const std::unique_ptr<Request>& request : stopped) {
    request->client().OnResponseEnded(kNetErrorAborted);
  }
  if (!stopped.empty()) {
    base::SequencedTaskRunner::GetCurrentDefault()->PostTask(
        FROM_HERE, base::DoNothingWithBoundArgs(std::move(stopped)));
  }
}

void PageFetcher::StopFetching() {
  std::vector<FetchClient*> clients;
  for (auto it = open_.begin(); it != open_.end();) {
    Request& request = *it->second;
    // The renderer's keepalive quota lets each keepalive request go, as
    // Chrome's does once the frame goes, a beacon's too, though the request
    // goes on.
    if (request.keepalive() && !request.deferred()) {
      keepalive_bytes_ -= request.keepalive_bytes();
      request.set_keepalive_bytes(0);
    }
    if (request.deferred() || !request.client().EndsAsFrameGoes()) {
      ++it;
      continue;
    }
    if (request.keepalive()) {
      requests_->LetGo(it->first);
    } else {
      requests_->Cancel(it->first);
    }
    request.Stop();
    clients.push_back(&request.client());
    stopped_.push_back(std::move(it->second));
    it = open_.erase(it);
  }
  // Each client hears it once none of them is open, as one may run a script.
  for (FetchClient* const client : clients) {
    client->OnResponseEnded(kNetErrorAborted);
  }
}

void PageFetcher::Abort() {
  std::vector<FetchClient*> clients;
  for (auto& [number, request] : open_) {
    clients.push_back(&request->client());
  }
  // The stopped requests keep their clients, and a keepalive one goes on in
  // the Session.
  Stop();
  for (FetchClient* const client : clients) {
    client->OnResponseEnded(kNetErrorAborted);
  }
}

namespace {

// The public keys that a request carries to the Session: those of 32 bytes,
// the first kMaxExpectedPublicKeys of them, and one empty entry for any of
// another size, which no signature names but which ask for one all the same,
// as the network service gets them. A fetch with more keys than that is a
// Known Gap.
std::vector<std::string> ToExpectedPublicKeys(const FetchRequestData& data) {
  std::vector<std::string> keys;
  bool other_size = false;
  for (const std::vector<uint8_t>& key : data.expected_public_keys) {
    if (key.size() != kEd25519PublicKeySize) {
      other_size = true;
    } else if (keys.size() < kMaxExpectedPublicKeys) {
      keys.emplace_back(key.begin(), key.end());
    }
  }
  if (other_size && keys.size() < kMaxExpectedPublicKeys) {
    keys.emplace_back();
  }
  return keys;
}

}  // namespace

// static
std::optional<PageRequest> PageFetcher::ToPageRequest(FetchRequestData& data) {
  // A request has to fit in one frame, so a body that leaves it no room, of
  // nearly 16 MiB, fails as a request that cannot be sent does: a Known Gap.
  std::vector<std::string> keys = ToExpectedPublicKeys(data);
  size_t keys_size = 0;
  for (const std::string& key : keys) {
    keys_size += 1 + key.size();
  }
  const size_t body_size = data.body ? data.body->size() : 0;
  const bool has_referrer =
      data.referrer != kClientReferrer && data.referrer != kNoReferrer;
  const size_t size = kRequestOverhead + data.url.size() + data.method.size() +
                      data.headers.size() +
                      (has_referrer ? data.referrer.size() : 0) + keys_size +
                      body_size;
  if (size > kMaxPayloadSize) {
    return std::nullopt;
  }
  PageRequest page_request;
  page_request.expected_public_keys = std::move(keys);
  page_request.kind = KindOf(data);
  page_request.url = std::move(data.url);
  page_request.method = std::move(data.method);
  page_request.headers = std::move(data.headers);
  page_request.reports_upload = data.report_upload_progress && data.body;
  page_request.body = std::move(data.body);
  page_request.streams_body = data.streams_body;
  page_request.force_preflight = data.force_preflight;
  if (data.mode) {
    page_request.mode = ToPageRequestMode(*data.mode);
  }
  if (data.credentials) {
    page_request.credentials = ToPageCredentialsMode(*data.credentials);
  }
  if (data.referrer == kNoReferrer) {
    page_request.no_referrer = true;
  } else if (has_referrer) {
    page_request.referrer = std::move(data.referrer);
  }
  page_request.referrer_policy = ToPageReferrerPolicy(data.referrer_policy);
  if (data.priority) {
    page_request.priority = ToPagePriority(*data.priority);
  }
  page_request.keepalive = data.keepalive;
  page_request.deferred = data.deferred;
  page_request.cache_mode = ToPageCacheMode(data.cache_mode);
  page_request.redirect_mode = ToPageRedirectMode(data.redirect_mode);
  page_request.upgrade_if_insecure = data.upgrade_if_insecure;
  page_request.ping_from = data.ping_from;
  page_request.link_preload = data.is_link_preload;
  // PrepareResourceRequestForCacheAccess(): any GET may take a stale response.
  page_request.allows_stale = page_request.method == "GET";
  return page_request;
}

void PageFetcher::Fetch(FetchRequestData data,
                        std::unique_ptr<FetchClient> client) {
  TakeFrameCacheMode(data);
  auto request = std::make_unique<Request>(*this, std::move(client),
                                           data.keepalive, data.deferred);
  Request& started = *request;
  started.client().OnStarted(started);
  const size_t body_size = data.body ? data.body->size() : 0;
  // ResourceFetcher::StartLoad() fails a keepalive request whose body would
  // take the document's keepalive bodies past their quota. fetchLater()'s
  // goes around it, with a quota of its own.
  const bool counts_as_keepalive = data.keepalive && !data.deferred;
  const bool over_quota =
      counts_as_keepalive && data.body &&
      kKeepaliveInflightBytesQuota - keepalive_bytes_ < body_size;
  // What its redirects are held to, before its URL goes to the request.
  started.set_redirect_checks(RedirectChecksOf(data), context_.Get());
  std::optional<PageRequest> page_request = ToPageRequest(data);
  // A request that the context's policies refused ends as Blink's
  // ResourceForBlockedRequest() makes it end, cancelled, before anything goes,
  // with an entry of its own.
  if (data.blocked) {
    if (page_request && !data.no_resource_timing) {
      requests_->AddBlockedResourceTiming(*page_request, data.render_blocking,
                                          std::move(data.initiator_type));
    }
    started.client().OnResponseEnded(kNetErrorAborted);
    return;
  }
  if (!page_request || over_quota) {
    started.client().OnResponseEnded(kFailed);
    return;
  }
  if (counts_as_keepalive && page_request->body) {
    started.set_keepalive_bytes(body_size);
    keepalive_bytes_ += body_size;
  }
  // fetchLater()'s response never reaches the document that asked.
  if (page_request->allows_stale && !data.deferred) {
    started.set_stale_revalidation(*page_request, !data.use_stream_on_response);
  }
  started.set_number(requests_->Start(*std::move(page_request), started,
                                      data.render_blocking,
                                      std::move(data.initiator_type)));
  if (data.no_resource_timing) {
    requests_->DropResourceTiming(started.number());
  }
  open_.emplace(started.number(), std::move(request));
}

namespace {

// What the Page's requests tell of a synchronous one, for the DOM's client.
class SynchronousClient final : public PageRequests::Client {
 public:
  // `stale_revalidation` is the copy of a request that allows a stale
  // response, which its stale revalidation sends through `fetcher`.
  SynchronousClient(FetchClient& client,
                    FetchRedirectChecks redirect_checks,
                    ExecutionContext* context,
                    PageFetcher& fetcher,
                    std::optional<PageRequest> stale_revalidation)
      : client_(client),
        redirect_checks_(std::move(redirect_checks)),
        context_(context),
        fetcher_(fetcher),
        stale_revalidation_(std::move(stale_revalidation)) {}

  // The final URL of a response that came whole.
  const std::optional<std::string>& finished_url() const {
    return finished_url_;
  }

  void OnResponseStarted(const PageResponseStarted& response) override {
    response_url_ = response.url;
    async_revalidation_requested_ = response.async_revalidation_requested;
    if (stale_revalidation_) {
      client_->OnStaleRevalidator(fetcher_->StaleRevalidatorFor(
          *std::exchange(stale_revalidation_, std::nullopt), redirect_checks_,
          /*finishes=*/true));
    }
    client_->OnResponseStarted(ToFetchResponseHead(response));
  }
  void OnResponseBody(std::string bytes) override {
    client_->OnResponseBody(std::move(bytes));
  }
  void OnResponseEnded(int net_error) override {
    if (net_error == 0) {
      finished_url_ = response_url_;
      if (async_revalidation_requested_) {
        client_->OnStaleRevalidationRequested();
      }
    }
    client_->OnResponseEnded(net_error);
  }
  bool AllowsRedirect(const GURL& new_url,
                      bool insecure_scheme_was_upgraded) override {
    ExecutionContext* const context = context_.Get();
    return !context ||
           ::mitto::AllowsRedirect(*context, redirect_checks_, new_url,
                                   insecure_scheme_was_upgraded,
                                   client_->IsUnusedPreload());
  }

 private:
  const raw_ref<FetchClient> client_;
  const FetchRedirectChecks redirect_checks_;
  const cppgc::WeakPersistent<ExecutionContext> context_;
  const raw_ref<PageFetcher> fetcher_;
  std::optional<PageRequest> stale_revalidation_;
  bool async_revalidation_requested_ = false;
  std::optional<std::string> response_url_;
  std::optional<std::string> finished_url_;
};

// What hears a stale revalidation, as StaleRevalidationResourceClient: it
// takes the body, which the HTTP cache keeps, and runs `ended` as the
// revalidation finishes or fails. One whose request copies one that streamed
// its body to the page, as fetch()'s does, streams it to no one: Chrome 157
// still has the HTTP cache take all of it, but Blink never sees it finish, only
// fail.
// Upstream: third_party/blink/renderer/platform/loader/fetch/resource_fetcher.cc
// Upstream: third_party/blink/renderer/platform/loader/fetch/resource_request_utils.cc
// Upstream: third_party/blink/renderer/platform/loader/fetch/stale_revalidation_resource_client.cc
class StaleRevalidationClient final : public FetchClient {
 public:
  StaleRevalidationClient(base::OnceClosure ended, bool finishes)
      : ended_(std::move(ended)), finishes_(finishes) {}

  // FetchClient:
  void OnStarted(FetchController& controller) override {
    controller_ = &controller;
  }
  void OnResponseStarted(const FetchResponseHead& head) override {}
  void OnResponseBody(std::string bytes) override {
    controller_->TookBody(bytes.size());
  }
  void OnResponseEnded(int net_error) override {
    if ((finishes_ || net_error != 0) && ended_) {
      std::move(ended_).Run();
    }
  }

 private:
  base::OnceClosure ended_;
  const bool finishes_;
  raw_ptr<FetchController> controller_ = nullptr;
};

// The initiator type of a stale revalidation's entry, whose
// ResourceLoaderOptions name no initiator.
constexpr char16_t kStaleRevalidationInitiatorType[] = u"other";
// A response that is used as it arrives, as the messages say it.
constexpr uint8_t kIncrementalResponse = 2;

}  // namespace

void PageFetcher::FetchSynchronously(FetchRequestData data,
                                     base::TimeDelta timeout,
                                     FetchClient& client) {
  TakeFrameCacheMode(data);
  std::u16string initiator_type = std::move(data.initiator_type);
  // What its redirects are held to, before its URL goes to the request.
  FetchRedirectChecks redirect_checks = RedirectChecksOf(data);
  std::optional<PageRequest> page_request = ToPageRequest(data);
  if (data.blocked) {
    if (page_request && !data.no_resource_timing) {
      requests_->AddBlockedResourceTiming(*page_request, data.render_blocking,
                                          std::move(initiator_type));
    }
    client.OnResponseEnded(kNetErrorAborted);
    return;
  }
  if (!page_request) {
    client.OnResponseEnded(kFailed);
    return;
  }
  std::optional<PageRequest> stale_revalidation;
  if (page_request->allows_stale) {
    stale_revalidation = *page_request;
  }
  page_request->synchronous = true;
  SynchronousClient page_client(client, std::move(redirect_checks),
                                context_.Get(), *this,
                                std::move(stale_revalidation));
  requests_->StartSynchronous(*std::move(page_request), page_client, timeout,
                              std::move(initiator_type));
  if (page_client.finished_url()) {
    finished_responses_.insert(*page_client.finished_url());
  }
}

bool PageFetcher::HasFinishedResponse(std::string_view url) const {
  return finished_responses_.contains(url);
}

bool PageFetcher::MayShowPriority(const GURL& url) const {
  return !requests_->AnswersOverHttp1(url);
}

void PageFetcher::PrefetchDns(const GURL& url) {
  PageNetworkHint hint;
  hint.type = PageNetworkHintType::kPrefetchDns;
  hint.url = url::SchemeHostPort(url).GetURL().spec();
  requests_->Hint(hint);
}

void PageFetcher::Preconnect(const GURL& url, bool allow_credentials) {
  PageNetworkHint hint;
  hint.type = PageNetworkHintType::kPreconnect;
  hint.allow_credentials = allow_credentials;
  hint.url = url::SchemeHostPort(url).GetURL().spec();
  requests_->Hint(hint);
}

StaleRevalidator PageFetcher::StaleRevalidatorFor(
    PageRequest request,
    const FetchRedirectChecks& checks,
    bool finishes) {
  // RevalidateStaleResource(): ResourceLoaderOptions of its own, which hold
  // no nonce, no integrity metadata and the default parser disposition.
  FetchRedirectChecks revalidation_checks;
  revalidation_checks.request_context = checks.request_context;
  revalidation_checks.url_before_redirects = GURL(request.url);
  revalidation_checks.outside_settings = checks.outside_settings;
  revalidation_checks.csp_of_worklet = checks.csp_of_worklet;
  return base::BindOnce(&PageFetcher::ScheduleStaleRevalidation,
                        weak_factory_.GetWeakPtr(), std::move(request),
                        std::move(revalidation_checks), finishes);
}

void PageFetcher::ScheduleStaleRevalidation(PageRequest request,
                                            FetchRedirectChecks checks,
                                            bool finishes,
                                            base::OnceClosure ended) {
  PostTaskInContext(
      context_.Get(), TaskType::kNetworking,
      base::BindOnce(&PageFetcher::RevalidateStale, weak_factory_.GetWeakPtr(),
                     std::move(request), std::move(checks), finishes,
                     std::move(ended)));
}

void PageFetcher::RevalidateStale(PageRequest request,
                                  FetchRedirectChecks checks,
                                  bool finishes,
                                  base::OnceClosure ended) {
  ExecutionContext* const context = context_.Get();
  if (!context) {
    return;
  }
  // CanRequest() holds it to the enforced policies again, which may have
  // changed since, as a meta element can, but reports nothing
  // (CalculateReportingDisposition()). One that they block ends before it
  // goes, with an entry of its own, as any blocked request.
  ContentSecurityPolicy* const csp = PoliciesOf(*context, checks);
  const RequestCSPOptions options{
      .reporting =
          ContentSecurityPolicy::ReportingDisposition::kSuppressReporting};
  if (!ExecutionContext::AllowedByEnforcedCSP(
          csp, checks.request_context,
          checks.url_before_redirects.GetWithoutRef(), options)) {
    requests_->AddBlockedResourceTiming(request, /*render_blocking=*/false,
                                        kStaleRevalidationInitiatorType);
    std::move(ended).Run();
    return;
  }
  // The copy of its request's head, at the lowest priority, which takes no
  // stale response, and goes as any request that the fetcher has open.
  // RawResource::Fetch() makes it a raw resource's, which
  // ShouldLoadIncremental() loads incrementally.
  request.allows_stale = false;
  request.synchronous = false;
  request.priority = ToPagePriority(FetchPriority::kVeryLow);
  request.incremental = kIncrementalResponse;
  auto revalidation = std::make_unique<Request>(
      *this,
      std::make_unique<StaleRevalidationClient>(std::move(ended), finishes),
      request.keepalive, /*deferred=*/false);
  Request& started = *revalidation;
  started.client().OnStarted(started);
  started.set_redirect_checks(std::move(checks), context);
  started.set_number(requests_->Start(std::move(request), started,
                                      /*render_blocking=*/false,
                                      kStaleRevalidationInitiatorType));
  if (!finishes) {
    requests_->DropResourceTimingUnlessFailed(started.number());
  }
  open_.emplace(started.number(), std::move(revalidation));
}

void PageFetcher::Finished(uint64_t number) {
  const auto found = open_.find(number);
  if (found == open_.end()) {
    return;
  }
  keepalive_bytes_ -= found->second->keepalive_bytes();
  open_.erase(found);
}

}  // namespace mitto
