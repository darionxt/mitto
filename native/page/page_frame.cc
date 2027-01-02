// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
// Copyright (C) 2000 Dirk Mueller (mueller@kde.org)
// Copyright (C) 2004, 2006, 2007 Apple Inc. All rights reserved.
// Copyright (C) Research In Motion Limited 2011-2012. All rights reserved.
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
// Copyright 2021 The Chromium Authors
// Copyright 2014 The Chromium Authors
// Copyright 2013 The Chromium Authors
// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Copyright (C) 2006, 2007, 2008, 2009, 2010, 2011 Apple Inc. All rights
// reserved.
// Copyright (C) 2008 Nokia Corporation and/or its subsidiary(-ies)
// Copyright (C) 2008, 2009 Torch Mobile Inc. All rights reserved.
// (http://www.torchmobile.com/)
// Copyright (C) 2008 Alp Toker <alp@atoker.com>
// Copyright (C) Research In Motion Limited 2009. All rights reserved.
// Copyright (C) 2011 Kris Jordan <krisjordan@gmail.com>
// Copyright (C) 2011 Google Inc. All rights reserved.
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

#include "mitto/page/page_frame.h"

#include <algorithm>
#include <string_view>
#include <utility>
#include <vector>

#include "base/auto_reset.h"
#include "base/check.h"
#include "base/containers/span.h"
#include "base/functional/bind.h"
#include "base/functional/callback.h"
#include "base/location.h"
#include "base/memory/raw_ref.h"
#include "base/memory/ref_counted_memory.h"
#include "base/memory/scoped_refptr.h"
#include "base/notreached.h"
#include "base/numerics/safe_conversions.h"
#include "base/strings/strcat.h"
#include "base/strings/string_split.h"
#include "base/strings/string_util.h"
#include "base/strings/utf_string_conversions.h"
#include "base/task/sequenced_task_runner.h"
#include "base/timer/timer.h"
#include "mitto/bindings/per_context_data.h"
#include "mitto/bindings/per_isolate_data.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/bindings/v8_window.h"
#include "mitto/dom/abort_signal.h"
#include "mitto/dom/animation_frame_controller.h"
#include "mitto/dom/blob_url_registry.h"
#include "mitto/dom/content_security_policy.h"
#include "mitto/dom/cookie_store.h"
#include "mitto/dom/create_window.h"
#include "mitto/dom/data_url.h"
#include "mitto/dom/document.h"
#include "mitto/dom/document_load_timing.h"
#include "mitto/dom/document_view_transitions.h"
#include "mitto/dom/dom_timer.h"
#include "mitto/dom/error_reporting.h"
#include "mitto/dom/event_loop.h"
#include "mitto/dom/fetch_later.h"
#include "mitto/dom/focus_controller.h"
#include "mitto/dom/frame_loader.h"
#include "mitto/dom/history_item.h"
#include "mitto/dom/html_frame_owner_element.h"
#include "mitto/dom/idle_task_controller.h"
#include "mitto/dom/lock_manager.h"
#include "mitto/dom/memory_info.h"
#include "mitto/dom/mixed_content_checker.h"
#include "mitto/dom/mutation_observer.h"
#include "mitto/dom/navigate_event.h"
#include "mitto/dom/navigation.h"
#include "mitto/dom/navigation_scroll.h"
#include "mitto/dom/page_interfaces.h"
#include "mitto/dom/page_reveal_event.h"
#include "mitto/dom/permissions_policy_parser.h"
#include "mitto/dom/remote_window.h"
#include "mitto/dom/resource_fetcher.h"
#include "mitto/dom/window.h"
#include "mitto/dom/window_task.h"
#include "mitto/dom/window_tasks.h"
#include "mitto/dom/xml_document.h"
#include "mitto/encoding/text_encoding_registry.h"
#include "mitto/header_rules.h"
#include "mitto/ip_address_space.h"
#include "mitto/mime_types.h"
#include "mitto/navigation_csp.h"
#include "mitto/page/chrome_object.h"
#include "mitto/page/dedicated_worker_messaging_proxy.h"
#include "mitto/page/document_loader.h"
#include "mitto/page/favicon_loader.h"
#include "mitto/page/origin_agent_cluster.h"
#include "mitto/page/page_fetcher.h"
#include "mitto/page/page_isolate.h"
#include "mitto/page/page_requests.h"
#include "mitto/page/page_storage_hosts.h"
#include "mitto/page/page_window.h"
#include "mitto/page/page_worklet_scopes.h"
#include "mitto/page/script_runner.h"
#include "mitto/page/session_cookie_jar.h"
#include "mitto/page/session_history.h"
#include "mitto/page/session_local_network_permissions.h"
#include "mitto/page/session_sender.h"
#include "url/gurl.h"
#include "url/origin.h"
#include "url/url_constants.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-microtask-queue.h"
#include "v8/include/v8-primitive.h"

namespace mitto {
namespace {

// The request of a frame's navigation to about:blank or to a data: or blob:
// URL as its entry keeps it, for a traversal to start again: what it took of
// its initiator, with no Blob and no body, as Chrome's FrameNavigationEntry
// keeps the initiator's origin and policies and not the Blob, which a
// traversal resolves again.
NavigationRequest RequestToKeep(const NavigationRequest& request) {
  NavigationRequest kept = request;
  kept.user_activation = false;
  kept.user_gesture = false;
  kept.reload = false;
  kept.replace = false;
  kept.post_body.reset();
  kept.post_content_type.clear();
  kept.blob_url_resolved = false;
  kept.blob_url_entry.reset();
  kept.form_submission = false;
  kept.hyperlink = false;
  kept.client_redirect_url.reset();
  return kept;
}

// What a frame's entry keeps of the document at `url` that the Page made
// without the network, which a traversal gives a document again: an
// about:blank's or a srcdoc's base URL, the document's base URL as Blink's
// commit sends it as the initiator_base_url that Chrome's controller keeps in
// the FrameNavigationEntry, and an about:blank's, a data: URL's or a blob:
// URL's `request`, with the policy that the parent required of it and whether
// it took its initiator's sandbox. None for any other document.
scoped_refptr<const LocalDocumentState> EntryLocalState(
    const Document& document,
    const GURL& url,
    std::optional<NavigationRequest> request,
    std::optional<network::ContentSecurityPolicy> required_csp,
    bool response_sandboxed) {
  GURL about_base_url;
  if (url.IsAboutBlank() || url.IsAboutSrcdoc()) {
    const GURL& base_url = document.BaseUrl();
    if (base_url.is_valid()) {
      about_base_url = base_url;
    }
  }
  if (!about_base_url.is_valid() && !request) {
    return nullptr;
  }
  return base::MakeRefCounted<LocalDocumentState>(
      std::move(about_base_url), std::move(request), std::move(required_csp),
      response_sandboxed);
}

// What FrameLoader::StartNavigation() gives a navigation of a frame to `url`
// that its parent starts, as HTMLFrameOwnerElement::LoadOrRedirectSubframe()
// does, from `parent_window` as it is now.
NavigationRequest ParentStartedRequest(Window& parent_window, const GURL& url) {
  Document& parent_document = parent_window.GetDocument();
  NavigationRequest request;
  request.url = url;
  request.initiator_referrer_policy = parent_document.GetReferrerPolicy();
  request.referrer_policy =
      request.initiator_referrer_policy == FetchReferrerPolicy::kDefault
          ? FetchReferrerPolicy::kDefault
          : FetchReferrerPolicy::kStrictOriginWhenCrossOrigin;
  request.initiator = parent_window.DocumentId();
  request.initiator_origin = parent_window.GetSecurityOrigin();
  request.initiator_url = GURL(parent_document.UrlForBinding());
  request.initiator_base_url = parent_document.BaseUrl();
  request.initiator_cookie_url = parent_document.CookieUrl();
  request.initiator_referrer = OutgoingReferrer(parent_window);
  request.initiator_in_sandboxed_process =
      parent_document.IsInSandboxedProcess();
  request.initiator_content_security_policies =
      parent_document.GetContentSecurityPolicy()->GetParsedPolicies();
  request.initiator_embedder_policy_isolates =
      parent_document.EmbedderPolicyIsolates();
  request.initiator_isolated_by_document_policy =
      parent_window.IsolatedByDocumentPolicy();
  return request;
}

// The same for a document of the same navigation as the one of `kept`, which
// takes its request.
scoped_refptr<const LocalDocumentState> EntryLocalState(
    const Document& document,
    const GURL& url,
    const LocalDocumentState* kept) {
  return kept
             ? EntryLocalState(document, url, kept->request(),
                               kept->required_csp(), kept->response_sandboxed())
             : EntryLocalState(document, url, std::nullopt, std::nullopt,
                               /*response_sandboxed=*/false);
}

// RenderFrameImpl's window for a navigation the same as the one that waits,
// which it drops: kNavigationDuplicateDetectionTimeWindow.
constexpr base::TimeDelta kDuplicateWindow = base::Milliseconds(3000);

// What a traversal request's payload holds beside its URL: the document's ID,
// the number, the record and the stored document, each a 64-bit number, a byte
// of flags and one of the referrer policy.
constexpr size_t kTraversalOverhead = 4 * 8 + 2;
// What a type 72 of kind 7 holds beside its URL: the document's ID, the
// record, the kind, the count of policies and the number.
constexpr size_t kLocalTraversalOverhead = 8 + 8 + 1 + 4 + 8;

// What a replacement's message (70, source 7) holds beside its URL: the
// document, its parent and the document that it replaces, each a 64-bit
// number, and a byte each for its source, its flags and its reason.
constexpr size_t kReplacementOverhead = 3 * 8 + 3;

// How many pages BackForwardCacheImpl keeps, its "cache_size", and how long,
// kDefaultTimeToLiveInBackForwardCacheInSeconds, or for a page of a no-store
// response the "ttl" of CacheControlNoStoreEnterBackForwardCache.
constexpr size_t kBackForwardCacheSize = 6;
constexpr base::TimeDelta kTimeToLive = base::Seconds(600);
constexpr base::TimeDelta kNoStoreTimeToLive = base::Minutes(3);
// MojoURLLoaderClient's kGracePeriodToFinishLoadingWhileInBackForwardCache.
constexpr base::TimeDelta kLoadingGracePeriod = base::Seconds(60);

// net::OK and net::ERR_ABORTED, the net errors of a navigation that ended
// with no document and no failure.
constexpr int kNetOk = 0;
constexpr int kNetErrorAborted = -3;

// The navigate event of a frame's traversal to `target`, another document's
// entry, of `target_origin`, as Chrome's
// NavigationRequest::MaybeDispatchNavigateEventForCrossDocumentTraversal()
// dispatches it: only for an entry of the document's origin, and one that the
// page can neither cancel nor intercept.
void MaybeDispatchNavigateEventForCrossDocumentTraversal(
    Window& window,
    const HistoryItem& target,
    const url::Origin& target_origin) {
  if (!window.HasContext() ||
      !window.GetDocument().GetOrigin().IsSameOriginWith(target_origin)) {
    return;
  }
  Navigation::NavigateParams params;
  params.url = target.url;
  params.load_type = FrameLoadType::kBackForward;
  params.destination_item = &target;
  params.cross_document = true;
  window.Navigation()->DispatchNavigateEvent(params);
}

// Whether `url` is one that the document of a navigation to `navigated`,
// which the Page answers itself, may take within itself once a traversal makes
// it again, as the library holds it to what CanChangeToUrlForHistoryApi()
// lets it take: any about:blank URL for about:blank's, any about:srcdoc one
// for a srcdoc's, and its own URL with any query and fragment for a data:
// URL's, whose origin is opaque, and with any fragment for a blob: URL's,
// whose origin the frame's sandbox may leave its own.
bool MayLocalDocumentTakeUrl(const GURL& navigated, const GURL& url) {
  if (navigated.IsAboutBlank()) {
    return url.IsAboutBlank();
  }
  if (navigated.IsAboutSrcdoc()) {
    return url.IsAboutSrcdoc();
  }
  if (navigated.SchemeIs(url::kDataScheme)) {
    GURL::Replacements without_query_and_ref;
    without_query_and_ref.ClearQuery();
    without_query_and_ref.ClearRef();
    return url.ReplaceComponents(without_query_and_ref) ==
           navigated.ReplaceComponents(without_query_and_ref);
  }
  return navigated.SchemeIsBlob() &&
         url.GetWithoutRef() == navigated.GetWithoutRef();
}

// Whether a traversal to `entry` may make its document again in the Page: an
// about:blank's, a data: URL's or a blob: URL's that the Page made, whose
// record the Session keeps, at a URL that the document made again may be at.
bool MayMakeAgainLocally(const FrameNavigationEntry& entry) {
  const LocalDocumentState* const local_state = entry.local_state().get();
  return entry.record() != kNoDocument && local_state &&
         local_state->request() &&
         MayLocalDocumentTakeUrl(local_state->request()->url, entry.item().url);
}

// Whether the document of `target`, an entry of frame `frame_id` in
// `history`, which a traversal to it makes again at `navigated`, may take the
// URL of each of the frame's entries of that document, `target` among them,
// as a traversal from one to another stays within the document.
bool MayLocalDocumentTakeEntries(const SessionHistory& history,
                                 uint64_t frame_id,
                                 const HistoryItem& target,
                                 const GURL& navigated) {
  if (!MayLocalDocumentTakeUrl(navigated, target.url)) {
    return false;
  }
  const size_t length = static_cast<size_t>(history.Counts().length);
  for (size_t index = 0; index < length; ++index) {
    const FrameNavigationEntry* const entry =
        history.FrameEntryAt(index, frame_id);
    if (entry &&
        entry->item().document_sequence_number ==
            target.document_sequence_number &&
        !MayLocalDocumentTakeUrl(navigated, entry->item().url)) {
      return false;
    }
  }
  return true;
}

bool IsOriginSandboxed(SandboxFlags sandbox) {
  return (sandbox & SandboxFlags::kOrigin) != SandboxFlags::kNone;
}

bool WithholdsDownloads(SandboxFlags sandbox) {
  return (sandbox & SandboxFlags::kDownloads) != SandboxFlags::kNone;
}

// `origin`, or an opaque one made for it without allow-same-origin.
url::Origin SandboxedOrigin(const url::Origin& origin, SandboxFlags sandbox) {
  return IsOriginSandboxed(sandbox) ? origin.DeriveNewOpaqueOrigin() : origin;
}

// The frame's sandbox, which a document restricts further with the sandbox
// directive of each of its Content-Security-Policies, the one that its parent
// requires of it among them, as the browser's policy container has it. The
// parser leaves a report-only policy and a meta element's without one.
// Upstream: content/browser/renderer_host/navigation_policy_container_builder.cc
SandboxFlags SandboxToCommit(
    SandboxFlags frame_sandbox,
    const std::vector<network::ContentSecurityPolicy>& policies) {
  SandboxFlags sandbox = frame_sandbox;
  for (const network::ContentSecurityPolicy& policy : policies) {
    sandbox = sandbox | policy.sandbox;
  }
  return sandbox;
}

// Whether the domains of the window's initial empty document, `old_document`,
// let a document of its origin that shares the origin of `owner`, if any,
// reuse the window, as ShouldReuseDOMWindow() asks SecurityOrigin::CanAccess():
// one that shares the old document's origin, or where neither has a domain
// that document.domain set.
bool DomainsLetReuse(const Document& old_document, const Document* owner) {
  if (owner && old_document.SharesOriginWith(*owner)) {
    return true;
  }
  return !old_document.DomainSetInDom() && !(owner && owner->DomainSetInDom());
}

// A parser's client that gives it no body, for a document that has none, as
// an about:blank that a frame commits synchronously has.
class EmptyBody final : public DocumentParser::Client {
 public:
  explicit EmptyBody(Document& document) : document_(&document) {}

  // DocumentParser::Client:
  bool FeedParser() override {
    if (fed_ || !document_ || !document_->Parser()) {
      return false;
    }
    fed_ = true;
    document_->Parser()->FinishData();
    return true;
  }
  void ParserDetached() override {}

 private:
  cppgc::WeakPersistent<Document> document_;
  bool fed_ = false;
};

// A parser's client that gives it `text`, then its end, as a srcdoc document's
// parser reads the attribute's value that the navigation took.
class TextBody final : public DocumentParser::Client {
 public:
  TextBody(Document& document, std::u16string text)
      : document_(&document), text_(std::move(text)) {}

  // DocumentParser::Client:
  bool FeedParser() override {
    DocumentParser* const parser = document_ ? document_->Parser() : nullptr;
    if (!parser || ended_) {
      return false;
    }
    if (!fed_) {
      fed_ = true;
      parser->AppendData(text_);
      return true;
    }
    ended_ = true;
    parser->FinishData();
    return true;
  }
  void ParserDetached() override {}

 private:
  cppgc::WeakPersistent<Document> document_;
  const std::u16string text_;
  bool fed_ = false;
  bool ended_ = false;
};

// DocumentLoader::CommitNavigation() for a document of no response, a
// srcdoc's or an about:blank's: its entry of the Performance Timeline names
// its URL, fetched nothing, came from the cache with the bytes of its body,
// and ended as it committed, as Chrome 157 gives it, and its type is a
// traversal's for one that a traversal committed.
void TimeLocalCommit(DocumentLoadTiming& timing,
                     const GURL& url,
                     size_t body_size,
                     bool reload,
                     bool back_forward = false) {
  const base::TimeTicks now = base::TimeTicks::Now();
  timing.has_response = true;
  timing.is_reload = reload;
  timing.is_back_forward = back_forward;
  timing.fetch_start = base::TimeTicks();
  timing.response_end = now;
  ResourceTimingInfo navigation;
  navigation.name = base::UTF8ToUTF16(url.spec());
  navigation.allow_timing_details = true;
  navigation.cache_state = CacheState::kLocal;
  navigation.response_end = now;
  navigation.encoded_body_size = body_size;
  navigation.decoded_body_size = body_size;
  timing.navigation = std::move(navigation);
}

// Runs a closure once its signal aborts.
class ClosureAbortAlgorithm final : public AbortSignal::Algorithm {
 public:
  explicit ClosureAbortAlgorithm(base::OnceClosure closure)
      : closure_(std::move(closure)) {}

  void Run() override {
    if (closure_) {
      std::move(closure_).Run();
    }
  }

 private:
  base::OnceClosure closure_;
};

// IsolatedOriginUtil::IsValidOriginForOriginAgentClusterOptIn(): an origin
// that may ask for an agent cluster of either kind, one of http: or https:
// that is potentially trustworthy, so not an opaque one, nor one of an
// insecure host, whose documents are always keyed by their site.
bool MayAskForOriginAgentCluster(const url::Origin& origin) {
  return origin.GetURL().SchemeIsHTTPOrHTTPS() &&
         IsOriginPotentiallyTrustworthy(origin);
}

}  // namespace

PageFrame::LocalUrlAnswer::LocalUrlAnswer() = default;
PageFrame::DeferredFrameTraversals::DeferredFrameTraversals() = default;
PageFrame::DeferredFrameTraversals::DeferredFrameTraversals(
    DeferredFrameTraversals&&) = default;
PageFrame::DeferredFrameTraversals&
PageFrame::DeferredFrameTraversals::operator=(DeferredFrameTraversals&&) =
    default;
PageFrame::DeferredFrameTraversals::~DeferredFrameTraversals() = default;
PageFrame::LocalUrlAnswer::~LocalUrlAnswer() = default;

PageFrame::LocalNavigation::LocalNavigation() = default;
PageFrame::LocalNavigation::LocalNavigation(LocalNavigation&&) = default;
PageFrame::LocalNavigation& PageFrame::LocalNavigation::operator=(
    LocalNavigation&&) = default;
PageFrame::LocalNavigation::~LocalNavigation() = default;

FrameLoadType PageFrame::LocalNavigation::LoadType() const {
  return traversal_item ? FrameLoadType::kBackForward
         : reload       ? FrameLoadType::kReload
         : replace      ? FrameLoadType::kReplaceCurrentItem
                        : FrameLoadType::kStandard;
}

struct PageFrame::StoredDocument {
  StoredDocument() = default;
  StoredDocument(const StoredDocument&) = delete;
  StoredDocument& operator=(const StoredDocument&) = delete;
  ~StoredDocument() = default;

  // The window's context, with its own global proxy, and what runs in it.
  v8::Global<v8::Context> context;
  cppgc::Persistent<Window> window;
  std::unique_ptr<DOMTimerCoordinator> timers;
  std::unique_ptr<IdleTaskController> idle_tasks;
  std::unique_ptr<AnimationFrameController> animation_frames;
  std::unique_ptr<PageFetcher> fetcher;
  std::unique_ptr<WindowTasks> window_tasks;
  std::unique_ptr<PageWorkerStarter> worker_starter;
  std::unique_ptr<PageWorkletScopes> worklet_scopes;
  std::unique_ptr<PageStorageHosts> storage;
  raw_ptr<ChromeObjectData> chrome_object_data = nullptr;
  std::unique_ptr<DocumentLoader> loader;
  // Its ID, and the entry it was stored at, the only one that restores it.
  uint64_t document = kNoDocument;
  int64_t item_sequence_number = 0;
  scoped_refptr<FrameNavigationEntry> entry;
  uint64_t browsing_instance = 0;
  // The browsing context group of the window as the page was stored, which a
  // Cross-Origin-Opener-Policy swap may move the window out of meanwhile.
  uint64_t group = 0;
  // The frame's name, which Chrome's frame of the page keeps with it.
  std::u16string name;
  // Whether the page's own frame opened it, as its renderer keeps the opener
  // that it had: a stored page has no frames, so nothing else of its browsing
  // instance has.
  bool opened_itself = false;
  // Whether a sandbox made its origin opaque, which the frames that it makes
  // once restored take.
  bool origin_sandboxed = false;
  // Whether the top-level frame had the focus as the page was left. If not, no
  // frame had it, as a stored page has no others.
  bool had_focus = true;
  // The top-level frame's activation, which its renderer keeps as it was.
  UserActivationState user_activation;
  // The microtasks of the context, which wait in a queue of their own once the
  // task that stored it has ended, as kBackForwardCachePauseMicrotasks pauses
  // those of a frozen page's agent.
  cppgc::Persistent<v8::MicrotaskQueue> microtasks;
  // Its stay as the lock service has it, which a request for one of its locks
  // may end, from any thread.
  scoped_refptr<LockStay> lock_stay;
  base::OneShotTimer time_to_live;
  // How long its requests may go on before it goes.
  base::OneShotTimer loading_grace_period;
};

// The client of a local traversal's number, which the Session answers with
// an end alone, as PageRequests holds it to.
class PageFrame::LocalTraversalAnswer final : public PageRequests::Client {
 public:
  LocalTraversalAnswer(PageFrame& frame, base::OnceClosure commit)
      : frame_(frame), commit_(std::move(commit)) {}

  uint64_t number() const { return number_; }
  void set_number(uint64_t number) { number_ = number; }
  base::OnceClosure TakeCommit() { return std::move(commit_); }

  // PageRequests::Client:
  void OnResponseStarted(const PageResponseStarted& response) override {
    NOTREACHED();
  }
  void OnResponseBody(std::string bytes) override { NOTREACHED(); }
  void OnResponseEnded(int net_error) override {
    frame_->OnLocalTraversalAnswered(net_error);
  }

 private:
  const raw_ref<PageFrame> frame_;
  base::OnceClosure commit_;
  uint64_t number_ = 0;
};

PageFrame::PageFrame(ScriptRunner& runner,
                     uint64_t id,
                     PageFrame* parent,
                     HTMLFrameOwnerElement* owner,
                     std::u16string name)
    : runner_(runner),
      id_(id),
      parent_(parent),
      owner_(owner),
      name_(std::move(name)) {}

PageFrame::~PageFrame() = default;

void PageFrame::Start(const PageConnection& connection) {
  StartFrom(connection, parent_);
}

void PageFrame::StartWindow(const PageConnection& connection,
                            PageFrame& opener,
                            const NewWindowParams& params) {
  DCHECK(!parent_);
  // ChromeClient::CreateWindow(): the new page is a popup or a tab, its main
  // frame has the name that open() gave, and its documents take what
  // CreateNewWindow() kept of the opener's sandbox.
  SetNewWindowPolicy(params.popup, params.sandbox_flags);
  name_ = params.name;
  // Of its opener's browsing instance, as Chrome's browser makes a new
  // window's main frame in its opener's SiteInstance, or of a new one for no
  // opener, which Chrome's browser opens itself.
  browsing_instance_ = params.opener_suppressed
                           ? runner_->groups().NewBrowsingInstance()
                           : opener.Top().browsing_instance_;
  traversal_browsing_instance_ = browsing_instance_;
  if (!params.opener_suppressed) {
    SetOpener(&opener);
  }
  // The library tells for itself which windows of a credentialless document,
  // or of a document that its top-level document's COOP cuts from them, have
  // no opener, as Chrome's browser does, and holds the navigations of a window
  // with sandbox flags to Cross-Origin-Opener-Policy, as SanitizeResponse()
  // reads the main frame's.
  window_opened_ = PageWindowOpened{
      .opener = opener.window_->DocumentId(),
      .flags = static_cast<uint8_t>((params.noopener ? kWindowNoOpener : 0) |
                                    (params.sandbox_flags != SandboxFlags::kNone
                                         ? kWindowSandboxed
                                         : 0))};
  StartFrom(connection, params.opener_suppressed ? nullptr : &opener);
  // WebViewImpl::DidAttachLocalMainFrame(): it has no frames until its document
  // has a body that the parser made, as the about:blank of an open() without a
  // URL has at once. A Page that opens at about:blank has its first document
  // for the one that Chrome's browser commits, so it has frames.
  window_->DeferLifecycleUpdates();
  browsing_instances_[window_->DocumentId()] = browsing_instance_;
}

void PageFrame::StartFrom(const PageConnection& connection,
                          PageFrame* creator) {
  // The records of the frames that this task removed go before the library
  // makes this frame's, so that they take no place in its bound. The frame
  // has no window yet, so that it holds no record of its own here.
  if (parent_) {
    Top().ReleaseRecordsOfRemovedFrames();
  }
  v8::Isolate* const isolate = runner_->isolate();
  const v8::HandleScope handle_scope(isolate);
  // A tab's first document is about:blank of an opaque origin, so its context
  // is no secure context, as in Chrome. A frame's has its parent's document's
  // origin, as Blink's RenderFrameHostImpl::SetOriginDependentStateOfNewFrame()
  // gives it, and a new window's its opener's, unless it has none. Its time
  // origin is when its context was made.
  const SandboxFlags sandbox = PendingSandboxFlags();
  Window* const creator_window = creator ? creator->window_.Get() : nullptr;
  const url::Origin creator_origin =
      creator ? creator_window->GetDocument().GetOrigin() : url::Origin();
  const url::Origin origin = SandboxedOrigin(creator_origin, sandbox);
  origin_sandboxed_ = IsOriginSandboxed(sandbox);
  // It is in its creator's agent cluster.
  const bool agent_isolated =
      creator && creator_window->AgentCrossOriginIsolated();
  // WebLocalFrameImpl::CreateChildFrame(): credentialless where its element is
  // as the frame is made, or its parent's document is, though the browser
  // keys its storage and requests as its parent's.
  const bool credentialless =
      parent_ && (OwnerCredentialless() ||
                  parent_->window_->GetDocument().IsCredentialless());
  const bool in_partition =
      parent_ && parent_->window_->GetDocument().InCredentiallessPartition();
  // It takes its creator's policy container, and with it its creator's agent
  // cluster where Document-Isolation-Policy isolates that, in which it is
  // cross-origin isolated whatever its permissions policy says.
  const bool isolated_by_dip =
      creator && creator_window->IsolatedByDocumentPolicy();
  // A frame's is as trustworthy as its parent's, whose context is a secure
  // one only if that is, and a new window's is a secure context where its
  // opener's is.
  const bool trustworthy =
      parent_ != nullptr ||
      (creator && bindings::IsSecureContext(creator->context()));
  context_.Reset(
      isolate,
      NewContext(
          base::TimeTicks::Now(), origin, trustworthy,
          creator && (isolated_by_dip ||
                      IsolatesDocument(agent_isolated, origin,
                                       PendingContainerPolicy(), ParsedPolicy(),
                                       /*headerless=*/true,
                                       /*response_sandboxed=*/false)),
          isolated_by_dip));
  window_ = bindings::V8Window::ToWrappable(isolate, context()->Global());
  window_->SetAgentCrossOriginIsolated(agent_isolated);
  window_->SetIsolatedByDocumentPolicy(isolated_by_dip);
  // Its agent cluster and process are its creator's, as Blink gives a frame's
  // initial empty document its creator's agent, unless a sandbox gives it an
  // opaque origin, whose agent cluster is its own.
  window_->SetAgentClusterOriginKeyed(!creator || origin.opaque() ||
                                      creator_window->AgentClusterOriginKeyed());
  window_->SetInOriginKeyedProcess(creator &&
                                   creator_window->Process().origin_keyed);
  window_->BindToContext(isolate, context());
  storage_ =
      std::make_unique<PageStorageHosts>(runner_->sender(), runner_->refuse());
  if (creator) {
    const v8::Context::Scope context_scope(context());
    Document& document = window_->GetDocument();
    Document& creator_document = creator_window->GetDocument();
    document.SetOrigin(origin);
    // DocumentLoader::CalculateOrigin(): its creator's SecurityOrigin, which
    // the two share, with the domain that document.domain sets on either,
    // unless a sandbox makes its origin opaque. As an initial empty document,
    // it has V8's own token.
    if (!origin_sandboxed_) {
      document.AliasOriginOf(creator_document);
    }
    context()->UseDefaultSecurityToken();
    document.SetSandboxFlags(sandbox);
    document.SetCredentialless(credentialless);
    document.SetInCredentiallessPartition(in_partition);
    document.SetInSandboxedProcess(creator_document.IsInSandboxedProcess());
    // A frame's may navigate the top-level frame where its parent's may, and
    // a top-level frame's may always.
    document.SetCanNavigateTop(!parent_ || creator_document.CanNavigateTop());
    ApplyPermissionsPolicy(document, GURL(), PendingContainerPolicy());
    // Its about base URL is its creator's base URL, as Blink's
    // DocumentInit::WithFallbackBaseURL() gives it, and its cookie URL its
    // creator's too.
    document.SetAboutBaseUrl(creator_document.BaseUrl());
    document.SetCookieUrl(creator_document.CookieUrl());
    // Its policy container is its creator's, as Chrome's browser gives a new
    // frame's, and so are its referrer policy and its
    // Content-Security-Policies, whose parser's messages its console hears
    // again.
    document.SetReferrerPolicy(creator_document.GetReferrerPolicy());
    document.SetEmbedderPolicyIsolates(
        creator_document.EmbedderPolicyIsolates());
    // A new window's initial about:blank takes its opener's insecure request
    // policy too, as a frame's takes its parent's.
    window_->InheritInsecureRequestPolicy(*creator_window);
    document.InitContentSecurityPolicies(
        creator_document.GetContentSecurityPolicy()->GetParsedPolicies());
    // Its document.cookie and storage are its origin's, for one of an HTTP or
    // HTTPS origin.
    if (origin.GetURL().SchemeIsHTTPOrHTTPS()) {
      document.SetCookieJar(&runner_->cookie_jar());
      storage_->GiveTo(document);
    }
  } else {
    // A window with no opener has the sandbox that reaches it all the same,
    // as Blink's CreateNewWindow() gives its page the flags of a sandboxed
    // document that opens it.
    window_->GetDocument().SetSandboxFlags(sandbox);
  }
  PageDocumentCommitted committed;
  committed.sandboxed_origin = IsOriginSandboxed(sandbox);
  committed.downloads_sandboxed = WithholdsDownloads(sandbox);
  committed.credentialless = credentialless;
  AttachWindow(connection, committed);
  // A frame's first document has a record that the library made of what it
  // took of its parent, which the Page holds until no entry names it and the
  // frame shows another document.
  if (parent_) {
    first_document_request_ =
        ParentStartedRequest(*parent_->window_, GURL(url::kAboutBlankURL));
    Top().held_records_.insert(window_->DocumentId());
    // HTMLFrameOwnerElement::LoadOrRedirectSubframe() tells the browser of
    // the element's attributes once the frame is made.
    DidChangeIframeAttributes();
  }
}

v8::Local<v8::Context> PageFrame::context() const {
  return context_.Get(runner_->isolate());
}

Window* PageFrame::DomWindow() const {
  return window_.Get();
}

Frame* PageFrame::Parent() const {
  return parent_;
}

size_t PageFrame::ChildCount() const {
  return children_.size();
}

Frame* PageFrame::ChildAt(size_t index) const {
  return children_.at(index).get();
}

HTMLFrameOwnerElement* PageFrame::Owner() const {
  return owner_.Get();
}

const std::u16string& PageFrame::Name() const {
  return name_;
}

void PageFrame::SetName(std::u16string name) {
  name_ = std::move(name);
}

bool PageFrame::IsLoading() const {
  // Frame::IsLoading(): while a navigation waits or the document loads. A
  // frame's initial about:blank, whose load event never fires, holds nothing
  // back, as Blink's FrameLoader::Init() suppresses its finish.
  if (provisional_ || pending_local_navigation_ || pending_local_url_answer_ ||
      pending_fallback_) {
    return true;
  }
  if (!window_ || !window_->HasDocument()) {
    return false;
  }
  const Document& document = window_->GetDocument();
  // Also while a javascript: URL waits, as Blink's frame has started its
  // progress, which holds back the parent's load even for the initial
  // about:blank.
  return document.HasPendingJavaScriptUrls() ||
         (document.IsInitialEmptyDocument() ? document.LoadEventStillNeeded()
                                            : !document.LoadEventFinished());
}

Frame* PageFrame::CreateChildFrame(HTMLFrameOwnerElement& owner,
                                   std::u16string name) {
  // Page::MaxNumberOfFrames(): Blink makes no more than 1000 frames for a
  // page.
  constexpr size_t kMaxNumberOfFrames = 1000;
  if (runner_->FrameCount(page_window()) >= kMaxNumberOfFrames || !window_) {
    return nullptr;
  }
  children_.push_back(std::make_unique<PageFrame>(
      *runner_, runner_->NextFrameId(), this, &owner, std::move(name)));
  PageFrame& child = *children_.back();
  child.Start(window_->Connection());
  return &child;
}

void PageFrame::NavigateFromOwner(const GURL& url,
                                  FetchReferrerPolicy referrer_policy,
                                  bool replace_current_item) {
  // LocalFrame::Navigate(): any navigation that the element starts takes the
  // place of one that its loading=lazy deferred, the synchronous one to
  // about:blank too.
  CancelOwnerLazyLoad();
  // RenderFrameImpl::BeginNavigation(): the first navigation of a frame on
  // its initial about:blank to about:blank, which its element starts from a
  // document of its origin, commits at once, but for one that differs from
  // the document's URL only in its fragment, which FrameLoader::
  // StartNavigation() takes within the document before, with no load.
  const Document& document = window_->GetDocument();
  if (!navigated_ && url.IsAboutBlank() && document.IsInitialEmptyDocument() &&
      !(url.has_ref() && url.GetWithoutRef() ==
                             GURL(document.UrlForBinding()).GetWithoutRef())) {
    CommitAboutBlankSynchronously(url);
    return;
  }
  navigated_ = true;
  // FrameLoader::StartNavigation() of the frame, from its parent's window, as
  // HTMLFrameOwnerElement::LoadOrRedirectSubframe() navigates a frame that it
  // has: within the document, a javascript: URL, or BeginNavigation().
  v8::Isolate* const isolate = runner_->isolate();
  const v8::HandleScope handle_scope(isolate);
  const v8::Context::Scope context_scope(context());
  FrameLoadRequest request;
  request.url = url;
  request.origin_window = parent_->window_.Get();
  request.referrer_policy = referrer_policy;
  Navigate(*window_, request,
           replace_current_item ? FrameLoadType::kReplaceCurrentItem
                                : FrameLoadType::kStandard);
}

void PageFrame::CommitWithoutNetworkSoon(LocalNavigation navigation) {
  PostCommitWithoutNetwork(QueueLocalNavigation(std::move(navigation)));
}

uint64_t PageFrame::QueueLocalNavigation(LocalNavigation navigation) {
  navigation.number = ++last_local_navigation_;
  if (navigation.start.is_null()) {
    navigation.start = base::TimeTicks::Now();
  }
  const uint64_t number = navigation.number;
  pending_local_navigation_ =
      std::make_unique<LocalNavigation>(std::move(navigation));
  return number;
}

void PageFrame::PostCommitWithoutNetwork(uint64_t number) {
  PostBrowserAnswer({TaskType::kInternalLoading,
                     base::BindOnce(&PageFrame::CommitWithoutNetwork,
                                    weak_factory_.GetWeakPtr(), number)});
}

void PageFrame::PostAnswerLocalUrl(uint64_t number) {
  PostBrowserAnswer({TaskType::kInternalLoading,
                     base::BindOnce(&PageFrame::AnswerLocalUrl,
                                    weak_factory_.GetWeakPtr(), number)});
}

void PageFrame::CommitErrorPageSoon(
    SandboxFlags sandbox,
    ParsedPolicy container_policy,
    scoped_refptr<FrameNavigationEntry> traversed_entry,
    std::optional<size_t> traversed_index,
    bool repeats_request,
    const GURL& final_response_url) {
  CommitErrorPageOfSoon(provisional_request_, sandbox,
                        std::move(container_policy), std::move(traversed_entry),
                        traversed_index, repeats_request, final_response_url);
}

void PageFrame::CommitLocalErrorPageSoon(const NavigationRequest& failed,
                                         SandboxFlags sandbox,
                                         ParsedPolicy container_policy) {
  // A navigation that the frame began, which a traversal asked for before it
  // stops as it would one that waits.
  navigation_began_at_ask_ = Top().traversal_asks_;
  CommitErrorPageOfSoon(failed, sandbox, std::move(container_policy),
                        /*traversed_entry=*/nullptr,
                        /*traversed_index=*/std::nullopt,
                        /*repeats_request=*/false,
                        /*final_response_url=*/GURL());
}

void PageFrame::CommitErrorPageOfSoon(
    const NavigationRequest& failed,
    SandboxFlags sandbox,
    ParsedPolicy container_policy,
    scoped_refptr<FrameNavigationEntry> traversed_entry,
    std::optional<size_t> traversed_index,
    bool repeats_request,
    const GURL& final_response_url) {
  // NavigationRequest::MaybeCancelFailedNavigation(): an object's navigation
  // that fails shows the object's fallback content in place of an error page.
  if (const HTMLFrameOwnerElement* const owner = owner_.Get();
      parent_ && owner &&
      owner->OwnerType() == FrameOwnerElementType::kObject) {
    RenderFallbackContentSoon();
    return;
  }
  // ComputePoliciesForError() gives it default policies, which are not
  // credentialless.
  LocalNavigation navigation;
  navigation.url = GURL(kErrorPageUrl);
  // The URL that the navigation failed at, the one that its parent's policy
  // upgraded to if it did, as NavigationRequest::GetURL() has it.
  navigation.failed_url =
      failed.upgraded_url.is_valid() ? failed.upgraded_url : failed.url;
  // NavigationRequest::GetOriginForURLLoaderFactoryUnchecked(): an opaque
  // origin that comes of the navigation's URL as it failed, that of its final
  // response where one came, as ComputeErrorPageProcess() gives a frame's
  // error page kIsolatedProcess with kIsolateSubframeErrorPages, before it
  // would keep that of a request that was blocked in the frame's process with
  // an opaque origin of none. Of one that failed before a response, the Page
  // has not heard of redirects.
  navigation.origin =
      url::Origin::Create(final_response_url.is_valid() ? final_response_url
                                                        : navigation.failed_url)
          .DeriveNewOpaqueOrigin();
  // In the session history as the navigation that failed would have gone.
  navigation.replace = failed.replace;
  navigation.reload = failed.reload;
  navigation.traversed_entry = std::move(traversed_entry);
  navigation.traversed_index = traversed_index;
  navigation.committed.source = PageDocumentSource::kErrorPage;
  // Its new entry holds it as the record of the request that failed, which a
  // traversal to the entry repeats, where the Session made one of it.
  navigation.committed.holds_record =
      repeats_request && navigation.traversed_entry == nullptr;
  navigation.sandbox = sandbox;
  navigation.container_policy = std::move(container_policy);
  navigation.sandboxed_process = IsOriginSandboxed(navigation.sandbox);
  navigation.committed.sandboxed_origin = navigation.sandboxed_process;
  navigation.committed.downloads_sandboxed =
      WithholdsDownloads(navigation.sandbox);
  CommitWithoutNetworkSoon(std::move(navigation));
}

bool PageFrame::IsBlockedByEmbedderPolicy(bool embedder_policy_isolates,
                                          bool credentialless) const {
  return parent_ && !credentialless && !embedder_policy_isolates &&
         parent_->window_->GetDocument().EmbedderPolicyIsolates();
}

bool PageFrame::OwnerCredentialless() const {
  const HTMLFrameOwnerElement* const owner = owner_.Get();
  return owner && owner->IsCredentialless();
}

bool PageFrame::PendingCredentialless() const {
  return parent_ &&
         (OwnerCredentialless() ||
          parent_->window_->GetDocument().InCredentiallessPartition());
}

void PageFrame::DidChangeIframeAttributes() {
  // RenderFrameHostImpl::DidChangeIframeAttributes(), which the frame's next
  // navigation takes, not its document now. The Session hears of a change of
  // what it keeps only.
  const HTMLFrameOwnerElement* const owner = owner_.Get();
  std::string csp_attribute;
  if (owner && owner->RequiredCsp()) {
    csp_attribute = base::UTF16ToUTF8(*owner->RequiredCsp());
  }
  const bool credentialless = OwnerCredentialless();
  if (csp_attribute == sent_csp_attribute_ &&
      credentialless == sent_credentialless_) {
    return;
  }
  sent_csp_attribute_ = std::move(csp_attribute);
  sent_credentialless_ = credentialless;
  SendFrameAttributes(sent_downloads_sandboxed_);
}

bool PageFrame::ActiveToTheBrowser() {
  // Upstream: content/browser/renderer_host/render_frame_host_impl.cc
  // RenderFrameHostImpl::IsActive(): the browser has a page in the
  // back/forward cache once it freezes, or as its pagehide runs, unless the
  // next document commits in its process, whose renderer dispatches its
  // pagehide and visibilitychange as that document commits, before the
  // browser hears of it.
  const PageFrame& top = Top();
  return top.leaving_ != Leaving::kCached &&
         (top.leaving_ != Leaving::kStays || top.hides_active_);
}

void PageFrame::AddBlockedPopup() {
  // Upstream: components/blocked_content/popup_blocker_tab_helper.cc
  // RenderFrameHostImpl::CreateNewWindow() creates no window for a frame that
  // is not active, so the blocker never sees it.
  if (ActiveToTheBrowser()) {
    Top().blocked_popup_ = true;
  }
}

Frame* PageFrame::CreateNewWindow(const NewWindowParams& params) {
  // Nor does it create one that the pop-up blocker lets through.
  if (!ActiveToTheBrowser()) {
    return nullptr;
  }
  return runner_->OpenWindow(*this, params);
}

bool PageFrame::AllowsPopups() const {
  return runner_->start().allow_popups;
}

std::vector<Frame*> PageFrame::RelatedPages() {
  return runner_->RelatedPages(page_window());
}

bool PageFrame::OpenedByDom() const {
  const PageFrame* top = this;
  while (top->parent_) {
    top = top->parent_;
  }
  return top->page_window_->opened_by_dom();
}

uint64_t PageFrame::SessionStorageNamespace() const {
  const PageFrame* top = this;
  while (top->parent_) {
    top = top->parent_;
  }
  return top->page_window_->id();
}

bool PageFrame::MayCloseWindow() {
  // Whatever the Page's own window would close is the caller's Page, which a
  // page does not close here, a Known Gap.
  if (page_window().id() == kOwnWindow) {
    bindings::PerIsolateData::From(runner_->isolate())
        ->ReportKnownGapOfBehaviour("Window.prototype.close");
    return false;
  }
  return true;
}

void PageFrame::CloseSoon() {
  // Page::CloseSoon(): no name finds the window from now on, and its main
  // frame stops loading, before the browser hears that it closes, which
  // closes it from a later task, after what the current task posted: the
  // renderer asks the browser to, which then tells it to close the page.
  PageFrame& top = Top();
  PageWindow& window = top.page_window();
  if (window.closing()) {
    return;
  }
  window.SetClosing();
  top.closing_ = true;
  top.StopAllLoaders(/*reopens=*/false);
  const scoped_refptr<base::SingleThreadTaskRunner> task_runner =
      EventLoop::Get()->TaskRunner(TaskType::kInternalDefault);
  task_runner->PostTask(
      FROM_HERE,
      base::BindOnce(
          [](scoped_refptr<base::SingleThreadTaskRunner> task_runner,
             base::WeakPtr<PageFrame> top) {
            task_runner->PostTask(
                FROM_HERE, base::BindOnce(
                               [](base::WeakPtr<PageFrame> top) {
                                 if (top) {
                                   top->runner_->CloseWindow(
                                       top->page_window());
                                 }
                               },
                               top));
          },
          task_runner, top.weak_factory_.GetWeakPtr()));
}

PageWindow& PageFrame::page_window() {
  return *Top().page_window_;
}

void PageFrame::CollectLiveBrowsingInstances(std::set<uint64_t>& live) const {
  live.insert(browsing_instance_);
  live.insert(traversal_browsing_instance_);
  for (const auto& [document, browsing_instance] : browsing_instances_) {
    live.insert(browsing_instance);
  }
}

void PageFrame::CloseWindow() {
  DCHECK(!parent_);
  v8::Isolate* const isolate = runner_->isolate();
  const v8::HandleScope handle_scope(isolate);
  // WebContentsImpl's close: the page goes hidden first, each document of
  // its tree from the top, and then its main frame goes, as
  // LocalFrame::DetachImpl() has a frame go: its navigations end, its
  // fetches fail, its document unloads, then its frames go.
  std::vector<PageFrame*> frames = {this};
  while (!frames.empty()) {
    PageFrame* const frame = frames.back();
    frames.pop_back();
    if (frame->window_ && frame->window_->HasDocument()) {
      const v8::Context::Scope context_scope(frame->context());
      frame->window_->GetDocument().HideForClose();
    }
    for (auto child = frame->children_.rbegin();
         child != frame->children_.rend(); ++child) {
      frames.push_back(child->get());
    }
  }
  const base::WeakPtr<PageFrame> self = weak_factory_.GetWeakPtr();
  InformSubtreeAboutCanceledNavigation();
  if (!self) {
    return;
  }
  StopLoaderAndNavigations();
  StopFetchingSubtree();
  if (window_ && window_->HasDocument()) {
    const v8::Context::Scope context_scope(context());
    window_->GetDocument().DispatchUnloadEvents();
  }
  going_ = true;
  DetachChildren();
  if (window_) {
    StopFetching();
    DetachWindow();
  }
  // What the back/forward cache keeps of the window goes, as Chrome's
  // browser evicts each page of a WebContents that it closes, and so does
  // what a traversal waited to restore.
  EndRestore();
  std::vector<uint64_t> stored;
  for (const std::unique_ptr<StoredDocument>& document : stored_documents_) {
    stored.push_back(document->document);
  }
  for (const uint64_t document : stored) {
    EvictDocument(document);
  }
  runner_->KeepStorage(std::move(storage_));
}

void PageFrame::CommitXsltResult(
    std::u16string source,
    const std::u16string& mime_type,
    const std::optional<std::u16string>& encoding) {
  CommitReplacement(std::move(source), mime_type, encoding,
                    PageReplacementReason::kXsltResult);
}

void PageFrame::CommitJavaScriptUrlResult(std::u16string result) {
  CommitReplacement(std::move(result), u"text/html", u"UTF-8",
                    PageReplacementReason::kJavaScriptUrlResult);
}

void PageFrame::CommitReplacement(std::u16string source,
                                  const std::u16string& mime_type,
                                  const std::optional<std::u16string>& encoding,
                                  PageReplacementReason reason) {
  if (!window_ || detaching_ || going_) {
    return;
  }
  v8::Isolate* const isolate = runner_->isolate();
  const v8::HandleScope handle_scope(isolate);
  const cppgc::Persistent<Document> old_document = &window_->GetDocument();
  // What the result takes of the document that it replaces, as Blink's
  // CreateWebNavigationParamsToCloneDocument() and CommitNavigation() take it
  // for CommitReason::kXSLT and kJavascriptUrl: its URL, its referrer, its
  // origin and its window's isolation, and its policy container, sandbox and
  // permissions policy. The Session hears of a replacement, as Chrome's
  // browser hears of no navigation. The initial about:blank keeps its window,
  // as ShouldReuseDOMWindow() keeps it for a document of its origin.
  const bool reuse_window =
      reason == PageReplacementReason::kJavaScriptUrlResult &&
      old_document->IsInitialEmptyDocument();
  const GURL url(old_document->UrlForBinding());
  // A URL too long for the message, which a navigation within the document
  // left to the Page alone and no Chrome would have, takes no result.
  if (url.spec().size() > kMaxPayloadSize - kReplacementOverhead) {
    return;
  }
  const url::Origin origin = old_document->GetOrigin();
  const SandboxFlags sandbox = old_document->GetSandboxFlags();
  const bool credentialless = old_document->IsCredentialless();
  const bool credentialless_partition =
      old_document->InCredentiallessPartition();
  const bool sandboxed_process = old_document->IsInSandboxedProcess();
  const bool can_navigate_top = old_document->CanNavigateTop();
  const std::u16string referrer = old_document->Referrer();
  const FetchReferrerPolicy referrer_policy = old_document->GetReferrerPolicy();
  const bool embedder_policy_isolates = old_document->EmbedderPolicyIsolates();
  const bool coop_suppresses_openers = old_document->CoopSuppressesOpeners();
  const GURL about_base_url = old_document->AboutBaseUrl();
  const bool agent_isolated = window_->AgentCrossOriginIsolated();
  const bool isolated = window_->CrossOriginIsolatedCapability();
  const bool isolated_by_dip = window_->IsolatedByDocumentPolicy();
  // Its agent cluster and process, as
  // CreateWebNavigationParamsToCloneDocument() keeps origin_agent_cluster.
  const bool origin_keyed = window_->AgentClusterOriginKeyed();
  const bool origin_keyed_process = window_->Process().origin_keyed;
  const bool secure_context = bindings::IsSecureContext(context());
  const PageConnection connection = window_->Connection();
  const HistoryItem* const old_item = window_->CurrentHistoryItem();
  const std::optional<HistoryItem> old_history_item =
      old_item ? std::optional<HistoryItem>(*old_item) : std::nullopt;
  // The form's POST that the document's loader keeps, which the clone keeps
  // as its http_method_ and http_body_, but not its http_content_type_, so a
  // reload of the result sends the body again without a Content-Type.
  const scoped_refptr<const base::RefCountedString> post_body =
      old_document->LoaderPostBody();
  PageDocumentCommitted committed;
  committed.source = PageDocumentSource::kReplacement;
  committed.reason = reason;
  committed.replaces = window_->DocumentId();
  committed.url = url.spec();
  // What the Session heard of the frame's sandbox with the document that it
  // replaces, whose sandbox the policies of a response may have restricted.
  committed.sandboxed_origin = committed_sandboxed_origin_;
  committed.downloads_sandboxed = committed_downloads_sandboxed_;
  // The partition that the Session holds the document to, which a frame's
  // initial about:blank takes from its parent, whatever its element says.
  committed.credentialless = credentialless_partition;
  // Whether a traversal to the document's entries repeats a navigation of the
  // Session, which the result keeps, though it has no loader of its own.
  const FrameNavigationEntry* const old_entry =
      parent_ ? history().CurrentFrameEntry(id_) : &history().CurrentRoot();
  const bool has_record = parent_
                              ? old_entry && old_entry->record() != kNoDocument
                              : current_ || replacement_has_record_;
  // Whether a navigation within that document made its entry, which the
  // result's entry stays, with that document's policy then.
  const bool same_document_entry =
      has_record && old_entry && old_entry->same_document_entry();
  const PageReferrerPolicy entry_referrer_policy =
      old_entry ? old_entry->referrer_policy() : PageReferrerPolicy::kDocument;
  // CancelProvisionalLoaderForNewNavigation(): the document stops loading,
  // and the javascript: URLs that wait go with it, as Blink aborts it before
  // it commits a javascript: URL's result, whose URL and entry it took
  // before. What its readystatechange listener does to its URL and entries
  // goes nowhere, as Chrome's browser commits the result at that URL after
  // it, and the listener may take the frame or the document away.
  if (reason == PageReplacementReason::kJavaScriptUrlResult) {
    {
      const base::AutoReset<Leaving> leaving(&leaving_, Leaving::kUnloads);
      const v8::Context::Scope old_scope(context());
      old_document->Abort();
    }
    if (detaching_ || !window_ || !window_->HasDocument() ||
        &window_->GetDocument() != old_document.Get()) {
      return;
    }
  }
  // The old document's loader may be on the stack, as its parse ended in the
  // DOMContentLoaded that started the transform, so it goes from a later
  // task, as Blink keeps it as previous_document_loader_for_xslt_.
  std::unique_ptr<DocumentLoader> old_loader = std::move(current_);
  const auto let_loader_go = [&old_loader] {
    if (old_loader) {
      base::SequencedTaskRunner::GetCurrentDefault()->DeleteSoon(
          FROM_HERE, std::move(old_loader));
    }
  };
  {
    // DetachDocument(): the old document stops loading and unloads, and its
    // frames go, while nothing that runs starts a navigation of this frame,
    // and what its listeners do to its URL and entries goes nowhere, as
    // Chrome's browser ignores a document that it is replacing.
    const FrameNavigationDisabler navigation_disabler(*this);
    const base::AutoReset<Leaving> leaving(&leaving_, Leaving::kUnloads);
    // The old document opens nothing while its frames unload too, as Blink's
    // FrameLoader::DetachDocument() keeps its counter up for them.
    const IgnoreOpensDuringUnloadCountIncrementer ignore_opens_during_unload(
        *old_document);
    {
      const v8::Context::Scope old_scope(context());
      if (old_loader) {
        old_loader->StopLoading();
      }
      old_document->DispatchUnloadEvents();
    }
    if (detaching_) {
      let_loader_go();
      return;
    }
    DetachChildren();
    if (detaching_) {
      let_loader_go();
      return;
    }
  }
  let_loader_go();
  CookieStore* const cookie_store =
      reuse_window ? window_->GetCookieStoreIfExists() : nullptr;
  if (reuse_window) {
    const v8::Context::Scope context_scope(context());
    if (cookie_store) {
      cookie_store->DocumentWillChange();
    }
    EndOldDocumentInWindow();
    window_->SetDocumentId(SendDocumentCommitted(committed));
    // A reused window keeps its time origin, while the new document's timing
    // starts again from the commit.
    document_load_timing().Restart(base::TimeTicks::Now());
  } else {
    if (!parent_) {
      runner_->TopLevelContextGoes(page_window().id());
    }
    // A new window, whose time origin is now, as Blink's new document loader
    // starts its timing at the commit, which the frame's WindowProxy takes.
    const v8::Local<v8::Object> global_proxy = context()->Global();
    DetachWindow();
    context()->DetachGlobal();
    // The old window's fetch, task or callback may be what started the
    // replacement, a sheet's response or a javascript: URL's task among them,
    // so what ran them goes from a later task, where a navigation's next
    // window takes their place at once.
    {
      const scoped_refptr<base::SequencedTaskRunner> later =
          base::SequencedTaskRunner::GetCurrentDefault();
      later->DeleteSoon(FROM_HERE, std::move(timers_));
      later->DeleteSoon(FROM_HERE, std::move(idle_tasks_));
      later->DeleteSoon(FROM_HERE, std::move(animation_frames_));
      later->DeleteSoon(FROM_HERE, std::move(fetcher_));
      later->DeleteSoon(FROM_HERE, std::move(window_tasks_));
      later->DeleteSoon(FROM_HERE, std::move(worker_starter_));
      later->DeleteSoon(FROM_HERE, std::move(worklet_scopes_));
    }
    const v8::Local<v8::Context> new_context =
        NewContext(base::TimeTicks::Now(), origin, secure_context, isolated,
                   isolated_by_dip, global_proxy);
    context_.Reset(isolate, new_context);
    window_ = bindings::V8Window::ToWrappable(isolate, new_context->Global());
    window_->BindToContext(isolate, new_context);
    window_->SetAgentCrossOriginIsolated(agent_isolated);
    window_->SetIsolatedByDocumentPolicy(isolated_by_dip);
    window_->SetAgentClusterOriginKeyed(origin_keyed);
    window_->SetInOriginKeyedProcess(origin_keyed_process);
    AttachWindow(connection, committed);
  }
  // A navigation to a blob: URL that waits commits in the result's place, as
  // the Session has it.
  if (blob_navigation_document_ == committed.replaces) {
    blob_navigation_document_ = window_->DocumentId();
  }
  const v8::Context::Scope context_scope(context());
  // DocumentInit::CreateDocument() of the result's MIME type.
  const bool html = mime_type == u"text/html";
  Document* const document =
      html ? Document::CreateHTML()
           : static_cast<Document*>(XMLDocument::Create(mime_type));
  if (reason == PageReplacementReason::kXsltResult) {
    document->SetIsXsltResult();
  }
  window_->SetDocument(document);
  document->SetLoadTiming(&document_load_timing());
  TimeLocalCommit(document_load_timing(), url, base::UTF16ToUTF8(source).size(),
                  /*reload=*/false);
  document->SetUrl(base::UTF8ToUTF16(url.spec()));
  // HTMLDocument's constructor: a srcdoc document stays in no-quirks mode,
  // whatever its doctype.
  if (url.IsAboutSrcdoc()) {
    document->LockCompatibilityMode();
  }
  // The static response's decoder takes a UTF-8 byte order mark away.
  if (reason == PageReplacementReason::kJavaScriptUrlResult &&
      !source.empty() && source.front() == u'\uFEFF') {
    source.erase(0, 1);
  }
  document->SetOrigin(origin);
  document->CopyDomainOf(*old_document);
  UpdateSecurityToken(*document);
  document->SetSandboxFlags(sandbox);
  document->SetCredentialless(credentialless);
  document->SetInCredentiallessPartition(credentialless_partition);
  document->SetInSandboxedProcess(sandboxed_process);
  document->SetCanNavigateTop(can_navigate_top);
  document->InheritPermissionsPolicyFrom(*old_document);
  // DocumentLoader::CreateWebNavigationParamsToCloneDocument().
  ResetUserActivation(/*keeps_sticky=*/parent_ != nullptr);
  DidShowDocument(*window_);
  document->SetReferrer(referrer);
  document->SetReferrerPolicy(referrer_policy);
  document->SetEmbedderPolicyIsolates(embedder_policy_isolates);
  document->SetCoopSuppressesOpeners(coop_suppresses_openers);
  // It keeps the old document's Content-Security-Policies as its unload
  // listeners left them, as Blink's CreateCSP() takes them from the previous
  // window's policy container.
  InheritInsecureRequestPolicy();
  document->InitContentSecurityPolicies(
      old_document->GetContentSecurityPolicy()->GetParsedPolicies());
  // DidInstallNewDocument() warns of its sandbox as of a navigation's.
  WarnIfSandboxIneffective();
  document->SetHttpStatusCode(old_document->HttpStatusCode());
  document->SetLoaderPost(post_body, std::string());
  // A srcdoc's or an about:blank's base URL stays its creator's, as the
  // cloned navigation's fallback base URL does.
  document->SetAboutBaseUrl(about_base_url);
  // Its cookie URL is the URL it commits at, which a navigation within the old
  // document may have changed, as Blink's DocumentInit has it for the cloned
  // navigation, which has no owner document, and as the Session has it.
  document->SetCookieUrl(url);
  // Its storage and document.cookie are its origin's, for one of an HTTP or
  // HTTPS origin, also an about:blank's or a srcdoc's that inherits one,
  // whose cookie URL, of another scheme, matches no cookies, nor does a
  // blob: URL's, so that only a document.open() that gives it another's
  // gives it cookies, as Blink's cookie jar asks for the current one.
  if (origin.GetURL().SchemeIsHTTPOrHTTPS()) {
    document->SetCookieJar(&runner_->cookie_jar());
    storage_->GiveTo(*document);
  }
  if (cookie_store) {
    cookie_store->DocumentChanged();
  }
  // The result is in UTF-8 as it goes to the parser, and its document says the
  // encoding that xsl:output named, as Blink's DocumentLoader reports it.
  const std::string encoding_name =
      encoding ? CanonicalTextEncodingName(*encoding) : std::string();
  document->SetEncoding(encoding_name.empty() ? "UTF-8" : encoding_name,
                        /*detected_heuristically=*/false,
                        /*saw_decoding_error=*/false);
  // The result replaces the document's entry, as kReplaceCurrentItem at the
  // same URL keeps its key, its sequence numbers and its state, and whether
  // the referrer policy, which the result keeps, hides its URL from other
  // documents' Navigation API.
  HistoryItem item =
      HistoryItem::ForCommit(old_history_item ? &*old_history_item : nullptr,
                             url, FrameLoadType::kReplaceCurrentItem,
                             HistoryNavigationType::kDifferentDocument);
  item.protect_url_in_navigation_api =
      old_history_item && old_history_item->protect_url_in_navigation_api;
  item.form_data = post_body;
  if (parent_) {
    // The frame's entry takes the result, with the record of the document
    // that it replaces where it had one, which the Session gave the result
    // too.
    const uint64_t record = has_record ? window_->DocumentId() : kNoDocument;
    parent_->EnsureHistoryNode();
    Navigation::EntryArrays arrays = history().DidCommitFrameNavigation(
        id_, HistoryParentId(), item, origin,
        FrameLoadType::kReplaceCurrentItem, record,
        /*traversed_item_sequence_number=*/0, std::nullopt,
        /*from_initial_empty_document=*/reuse_window, url,
        EntryLocalState(window_->GetDocument(), url,
                        old_entry ? old_entry->local_state().get() : nullptr));
    if (same_document_entry) {
      history().KeepSameDocumentEntry(id_, entry_referrer_policy);
    }
    window_->SetCurrentHistoryItem(item);
    window_->Navigation()->InitializeForNewWindow(std::move(arrays));
    Top().ReleaseRecords(record);
    Top().NotifyNavigationApiOfDisposedEntries();
  } else {
    Navigation::EntryArrays arrays = history().DidCommitNavigation(
        item, FrameLoadType::kReplaceCurrentItem, window_->DocumentId(),
        /*traversed_item_sequence_number=*/0);
    if (same_document_entry) {
      history().KeepSameDocumentEntry(/*frame_id=*/0, entry_referrer_policy);
    }
    history().TakeRemovedKeys();
    window_->SetCurrentHistoryItem(item);
    window_->Navigation()->InitializeForNewWindow(std::move(arrays));
    // The entry's record names the result now, which stays in the browsing
    // instance of the document that it replaces, as Chrome's entry keeps its
    // SiteInstance.
    browsing_instances_[window_->DocumentId()] = browsing_instance_;
    ReleaseRecords(window_->DocumentId());
  }
  replacement_has_record_ = has_record;
  // The Session hears of its load as of any document's that a loader made,
  // and the top-level one tells the browser of its icons then, and as they
  // change.
  if (!parent_) {
    document->SetUpdateFaviconURL(base::BindRepeating(
        [](const cppgc::WeakPersistent<Document>& document) {
          if (document) {
            UpdateFaviconURL(*document);
          }
        },
        cppgc::WeakPersistent<Document>(document)));
  }
  document->SetDidDispatchLoadEvent(base::BindRepeating(
      [](ScriptRunner* runner, const cppgc::WeakPersistent<Document>& document,
         uint64_t id, bool top_level) {
        runner->requests().SendLoaded(id);
        if (top_level && document) {
          DidFinishLoad(*document);
        }
      },
      base::Unretained(&runner_.get()),
      cppgc::WeakPersistent<Document>(document), window_->DocumentId(),
      !parent_));
  // Document::EnqueuePageRevealEvent(): pagereveal at the window, at the
  // first rendering opportunity once the document is ready to render, as the
  // DocumentLoader that Blink's commit of the result makes enqueues it.
  window_->DeferLifecycleUpdates();
  window_->EnqueueAnimationFrameEvent(*window_,
                                      *PageRevealEvent::CreateTrusted());
  // FillStaticResponse(): the result goes to the parser at once, which reads
  // it whole, as kForceSynchronousParsing has it.
  local_body_ = std::make_unique<TextBody>(*document, std::move(source));
  DocumentParser& parser = document->OpenForNavigation(
      *local_body_,
      html ? DocumentParser::Kind::kHtml : DocumentParser::Kind::kXml);
  parser.SetForceSynchronousParsing();
  parser.DidReceiveData();
  if (document->Parser()) {
    document->Parser()->Finish();
  }
}

void PageFrame::SendFrameAttributes(bool downloads_sandboxed) {
  if (!window_ || !parent_ || detaching_) {
    return;
  }
  sent_downloads_sandboxed_ = downloads_sandboxed;
  runner_->sender()->SendFromContext(
      window_->DocumentId(),
      EncodeFrameAttributes(window_->DocumentId(), sent_credentialless_,
                            downloads_sandboxed, sent_csp_attribute_));
}

void PageFrame::RetellAttributesOnSwap(const RendererProcess& old_process,
                                       bool old_committed) {
  if (!parent_ || !parent_->window_ || !window_) {
    return;
  }
  // RenderDocument gives a document a new RenderFrameHost once the old one has
  // committed a navigation, and another process does too. The parent's
  // renderer swaps in a new frame where the old document or the new one is
  // in its process, whose FrameSwapScope calls DidChangeAttributes(), while a
  // swap in another process tells nothing, as RemoteFrameOwner hears of none.
  const RendererProcess& new_process = window_->Process();
  const RendererProcess& parent_process = parent_->window_->Process();
  if ((old_committed || !IsInSameProcess(old_process, new_process)) &&
      (IsInSameProcess(old_process, parent_process) ||
       IsInSameProcess(new_process, parent_process))) {
    DidChangeIframeAttributes();
  }
}

bool PageFrame::WaitsForJavaScriptUrls(base::OnceClosure again) {
  if (!window_ || !window_->HasDocument() ||
      !window_->GetDocument().HasPendingJavaScriptUrls()) {
    return false;
  }
  EventLoop::Get()
      ->TaskRunner(TaskType::kNetworking)
      ->PostTask(FROM_HERE, std::move(again));
  return true;
}

void PageFrame::CommitWithoutNetwork(uint64_t number) {
  if (!pending_local_navigation_ ||
      pending_local_navigation_->number != number || !window_) {
    return;
  }
  if (WaitsForJavaScriptUrls(base::BindOnce(&PageFrame::CommitWithoutNetwork,
                                            weak_factory_.GetWeakPtr(),
                                            number))) {
    return;
  }
  LocalNavigation navigation = std::move(*pending_local_navigation_);
  pending_local_navigation_.reset();
  // A traversal's, and its error page's, which Chrome commits in a new
  // RenderFrameHost before the old document unloads, though the request that
  // failed let the pending entry go, where unloading_error_page_ gives no
  // other entry.
  const base::AutoReset<std::optional<size_t>> unload_traversal(
      &unload_traversal_index_, navigation.traversed_index);
  committed_any_navigation_ = true;
  const base::AutoReset<std::optional<uint64_t>> failed_traversal_record(
      &failed_traversal_record_,
      navigation.traversed_entry
          ? std::optional<uint64_t>(navigation.traversed_entry->record())
          : std::nullopt);
  CancelOwnerLazyLoad();
  v8::Isolate* const isolate = runner_->isolate();
  const v8::HandleScope handle_scope(isolate);
  const GURL& url = navigation.url;
  PageDocumentCommitted& committed = navigation.committed;
  const url::Origin& origin = navigation.origin;
  Document& old_document = window_->GetDocument();
  // Chrome's browser takes the synchronous about:blank as the initial one
  // until document.open() runs.
  const bool old_document_was_initial =
      old_document.IsInitialOrSynchronousAboutBlank() &&
      !old_document.WasOpened();
  committed.replaces = window_->DocumentId();
  // The entry that a reload's activation comes from, as it was before the old
  // document's pagehide listeners ran.
  const HistoryItem* const item_before_unload = window_->CurrentHistoryItem();
  const std::optional<HistoryItem> from_item =
      item_before_unload ? std::optional<HistoryItem>(*item_before_unload)
                         : std::nullopt;
  // Blink keeps the window of a frame's initial about:blank for a document of
  // its origin, as DocumentLoader::CommitNavigation() reuses it, and makes a
  // new one for any other, or for one of another isolation, as Chrome's
  // origin then differs, an opaque one under a sandbox, or of another
  // credentialless, as ShouldReuseDOMWindow() has it, which compares no
  // storage key: a Storage that an initial about:blank of its parent's
  // partition made stays bound to that area, as DOMWindowStorage keeps it.
  // Chrome compares the agent cluster's isolation, and keeps the window for a
  // document whose permissions policy takes the feature: a Known Gap, as a
  // reused window would keep the clocks, SharedArrayBuffer and members of its
  // isolation. One of another isolation by Document-Isolation-Policy is in
  // another agent cluster, which never reuses it.
  const bool agent_isolated =
      parent_ && parent_->window_->AgentCrossOriginIsolated();
  const bool isolated_by_dip = navigation.isolated_by_document_policy;
  // Chrome's error page is never isolated, whatever its frame's allow.
  const bool isolated =
      committed.source != PageDocumentSource::kErrorPage &&
      (isolated_by_dip ||
       IsolatesDocument(agent_isolated, origin, navigation.container_policy,
                        ParsedPolicy(),
                        /*headerless=*/true, navigation.response_sandboxed));
  // What Chrome's browser decides of its agent cluster, which no header asks
  // of: the one that its origin has in its browsing instance, and Blink
  // keeps a window only for a document of its agent cluster. It registers
  // nothing of an about: URL as no response starts.
  const OriginAgentClusterIsolation agent_cluster = DecideOriginAgentCluster(
      origin, OriginAgentClusterValue::kAbsent, Top().browsing_instance_);
  const bool origin_keyed = agent_cluster.origin_keyed || origin.opaque() ||
                            agent_isolated || isolated_by_dip;
  // A frame's error page is in Chrome's process of error pages, which none of
  // its other documents shares.
  const bool error_page = committed.source == PageDocumentSource::kErrorPage;
  const RendererProcess process =
      error_page ? RendererProcess{.error_pages = true}
                 : RendererProcess{origin, navigation.sandboxed_process,
                                   isolated_by_dip,
                                   agent_cluster.origin_keyed_process};
  // DocumentLoader::CalculateOrigin() of CalculateOwnerFrame(): a srcdoc, or
  // an about:blank whose initiator is of its parent's origin, shares its
  // parent's SecurityOrigin, with the domain that document.domain sets on
  // either, unless a sandbox makes its origin opaque, and only where the
  // parent is a LocalFrame of the process that commits it, as one that
  // Document-Isolation-Policy isolates is not.
  const bool shares_parent_origin =
      parent_ && !committed.sandboxed_origin &&
      IsInSameProcess(parent_->window_->Process(), process) &&
      (url.IsAboutSrcdoc() ||
       (url.IsAboutBlank() &&
        origin.IsSameOriginWith(parent_->window_->GetSecurityOrigin())));
  const bool reuse_window =
      old_document.IsInitialEmptyDocument() &&
      old_document.GetOrigin().IsSameOriginWith(origin) &&
      DomainsLetReuse(old_document, shares_parent_origin
                                        ? &parent_->window_->GetDocument()
                                        : nullptr) &&
      window_->AgentClusterOriginKeyed() == origin_keyed &&
      window_->CrossOriginIsolatedCapability() == isolated &&
      window_->IsolatedByDocumentPolicy() == isolated_by_dip &&
      old_document.IsCredentialless() == navigation.credentialless;
  {
    // DocumentLoader::CommitNavigation(): no script of the old document or
    // of its frames starts a navigation of this frame meanwhile.
    const FrameNavigationDisabler navigation_disabler(*this);
    // What their unload listeners ask of the history counts from an error
    // page's entry, as the session history is to take it.
    std::optional<UnloadingErrorPage> unloading;
    if (error_page) {
      unloading.emplace();
      unloading->frame_id = id_;
      unloading->type = navigation.LoadType();
      unloading->shown.origin = navigation.origin;
      if (navigation.traversed_entry) {
        const HistoryItem& traversed = navigation.traversed_entry->item();
        unloading->traversed_item_sequence_number =
            traversed.item_sequence_number;
        unloading->traversed_index = navigation.traversed_index;
        unloading->shown.item_sequence_number = traversed.item_sequence_number;
        unloading->shown.document_sequence_number =
            traversed.document_sequence_number;
      } else {
        // The error page's new item, which no entry has.
        unloading->shown.item_sequence_number =
            HistoryItem::GenerateSequenceNumber();
        unloading->shown.document_sequence_number =
            HistoryItem::GenerateSequenceNumber();
        if (unloading->type == FrameLoadType::kStandard) {
          unloading->new_entry_id = history().KeepNewEntryId(id_);
        }
      }
    }
    const base::AutoReset<std::optional<UnloadingErrorPage>> unload_error_page(
        &Top().unloading_error_page_, std::move(unloading));
    {
      const v8::Context::Scope old_scope(context());
      if (current_) {
        current_->StopLoading();
      }
      old_document.DispatchUnloadEvents();
    }
    // A listener of the old document's unload events, or of its frames',
    // that removed the frame's element took the frame away, which then
    // commits nothing.
    if (detaching_) {
      return;
    }
    DetachChildren();
    if (detaching_) {
      return;
    }
  }
  // The entry that a reload takes its ID and state from, as the old
  // document's pagehide listeners left it, and that document's origin.
  const HistoryItem* const old_item = window_->CurrentHistoryItem();
  const std::optional<HistoryItem> old_history_item =
      old_item ? std::optional<HistoryItem>(*old_item) : std::nullopt;
  const url::Origin old_origin = old_document.GetOrigin();
  const bool old_document_was_initial_or_synchronous =
      old_document.IsInitialOrSynchronousAboutBlank();
  // PopupBlockerTabHelper::DidFinishNavigation(), as for a response, and for
  // an error page too.
  if (!parent_) {
    blocked_popup_ = false;
  }
  // The session history holds its origin now, but an opaque one.
  if (MayAskForOriginAgentCluster(origin)) {
    runner_->groups().origin_agent_clusters().NoteCommitted(Top().browsing_instance_,
                                               origin);
  }
  // The frame's entry in the session history, a new one, or in place of the
  // current one for a replace or a reload, with the frame's first. A reload
  // within the document's origin, of a frame that has loaded more than its
  // initial about:blank, keeps the entry's ID, its Navigation API state as
  // the pagehide listeners left it, and at the same URL but for the fragment
  // its document sequence and its scroll state, and with the fragment its
  // state and its own sequence, as SetHistoryItemStateForCommit() has it, with
  // a new key, which the opaque origin of a URL such as about:srcdoc keeps from
  // it, and its activation comes from the old entry as it was before them, as
  // Chrome 157 gives a srcdoc's reload. The Navigation API's entries are made
  // again for a window that its initial about:blank left to it, as a
  // response's document has them. An error page's is at the URL that failed,
  // as DocumentLoader::UrlForHistory() gives the unreachable URL, which a
  // traversal to it asks for again.
  // A traversal's commits in the entry that it went to, which keeps its
  // state, key and ID, as a response's does.
  HistoryItem item = HistoryItem::Create(
      navigation.committed.source == PageDocumentSource::kErrorPage &&
              navigation.failed_url.is_valid()
          ? navigation.failed_url
          : url);
  if (navigation.traversal_item) {
    item = *navigation.traversal_item;
    item.url = url;
    item.protect_url_in_navigation_api = false;
  }
  // RenderFrameImpl::CommitFailedNavigation(): the error page of a traversal
  // takes the item of the entry's page state, with its sequence numbers, as
  // the frame's last committed entry is then the one that the traversal went
  // to, which a later traversal compares the frame's entry with.
  if (navigation.traversed_entry) {
    item = navigation.traversed_entry->item();
  }
  std::optional<Navigation::ApiEntry> reloaded_from;
  if (navigation.reload) {
    if (old_history_item && from_item &&
        !old_document_was_initial_or_synchronous &&
        old_origin.IsSameOriginWith(origin)) {
      item.navigation_api_id = old_history_item->navigation_api_id;
      item.navigation_api_state = old_history_item->navigation_api_state;
      if (old_history_item->url.GetWithoutRef() == url.GetWithoutRef()) {
        item.document_sequence_number =
            old_history_item->document_sequence_number;
        // CopyViewStateFrom().
        item.view_state = old_history_item->view_state;
        item.scroll_restoration = old_history_item->scroll_restoration;
      }
      // The same entry, at the same URL.
      if (old_history_item->url == url) {
        item.state = old_history_item->state;
        item.item_sequence_number = old_history_item->item_sequence_number;
      }
      Navigation::ApiEntry previous;
      previous.key = from_item->navigation_api_key;
      previous.id = from_item->navigation_api_id;
      previous.url = base::UTF8ToUTF16(from_item->url.spec());
      previous.document_sequence = from_item->document_sequence_number;
      previous.state = from_item->navigation_api_state;
      reloaded_from = std::move(previous);
    }
  }
  // The Session hears of the document before anything of it: whether it goes
  // on with the document sequence of the entry before it. Not for a srcdoc's
  // traversal, which names its parent, not the entry's record
  // (BeginSrcdocTraversal()), so that the Session knows of no entry that it
  // goes on from, and would take the document that it replaces for it.
  const std::optional<int64_t> sequence_before =
      navigation.traversal_item
          ? std::optional(navigation.traversal_item->document_sequence_number)
      : old_history_item
          ? std::optional(old_history_item->document_sequence_number)
          : std::nullopt;
  committed.continues_document_sequence =
      item.document_sequence_number == sequence_before &&
      !(navigation.traversal_item &&
        committed.source == PageDocumentSource::kSrcdoc);
  const RendererProcess old_process = window_->Process();
  origin_sandboxed_ = navigation.origin_sandboxed;
  response_sandboxed_ = navigation.response_sandboxed;
  Document* document = nullptr;
  CookieStore* const cookie_store =
      reuse_window ? window_->GetCookieStoreIfExists() : nullptr;
  if (reuse_window) {
    const v8::Context::Scope context_scope(context());
    if (cookie_store) {
      cookie_store->DocumentWillChange();
    }
    EndOldDocumentInWindow();
    window_->SetInOriginKeyedProcess(agent_cluster.origin_keyed_process);
    window_->SetDocumentId(SendDocumentCommitted(committed));
    document = Document::CreateHTML();
    // A reused window keeps its time origin, while the new document's
    // timing starts again from the navigation's start.
    document_load_timing().Restart(navigation.start);
    window_->SetDocument(document);
  } else {
    // The frame keeps its WindowProxy, which takes the new window.
    const v8::Local<v8::Object> global_proxy = context()->Global();
    DetachWindow();
    context()->DetachGlobal();
    // The new window's time origin is the navigation's start, as Blink's is,
    // before the old document's unload events and the task that commits.
    const v8::Local<v8::Context> context =
        NewContext(navigation.start, origin, navigation.trustworthy, isolated,
                   isolated_by_dip, global_proxy);
    context_.Reset(isolate, context);
    window_ = bindings::V8Window::ToWrappable(isolate, context->Global());
    window_->BindToContext(isolate, context);
    window_->SetAgentCrossOriginIsolated(agent_isolated);
    window_->SetIsolatedByDocumentPolicy(isolated_by_dip);
    window_->SetAgentClusterOriginKeyed(origin_keyed);
    window_->SetInOriginKeyedProcess(agent_cluster.origin_keyed_process);
    AttachWindow(parent_->window_->Connection(), committed);
    const v8::Context::Scope context_scope(context);
    document = Document::CreateHTML();
    window_->SetDocument(document);
  }
  if (error_page) {
    window_->SetProcess(process);
  }
  current_.reset();
  replacement_has_record_ = false;
  const v8::Context::Scope context_scope(context());
  document->SetLoadTiming(&document_load_timing());
  TimeLocalCommit(document_load_timing(), url,
                  base::UTF16ToUTF8(navigation.body).size(), navigation.reload,
                  navigation.traversal_item.has_value());
  document->SetLoadType(navigation.LoadType());
  document->SetUrl(base::UTF8ToUTF16(url.spec()));
  // HTMLDocument's constructor: a srcdoc document stays in no-quirks mode,
  // whatever its doctype.
  if (url.IsAboutSrcdoc()) {
    document->LockCompatibilityMode();
  }
  document->SetOrigin(origin);
  if (shares_parent_origin && parent_ && parent_->window_->HasDocument()) {
    document->AliasOriginOf(parent_->window_->GetDocument());
  }
  UpdateSecurityToken(*document);
  document->SetSandboxFlags(navigation.sandbox);
  document->SetCredentialless(navigation.credentialless);
  document->SetInCredentiallessPartition(navigation.credentialless);
  document->SetInSandboxedProcess(navigation.sandboxed_process);
  RetellAttributesOnSwap(old_process, !old_document_was_initial_or_synchronous);
  document->SetCanNavigateTop(CanNavigateTop(origin, navigation.sandbox));
  ApplyPermissionsPolicy(*document, url, navigation.container_policy);
  // NavigationPolicyContainerBuilder::IncorporateDeliveredPoliciesForLocalURL():
  // the required policy goes after those that the document inherits.
  required_csp_ = std::move(navigation.required_csp);
  if (required_csp_) {
    navigation.content_security_policies.push_back(*required_csp_);
  }
  InheritInsecureRequestPolicy();
  document->InitContentSecurityPolicies(
      std::move(navigation.content_security_policies));
  ResetUserActivation(KeepsStickyUserActivation(old_origin, origin));
  DidShowDocument(*window_);
  WarnIfSandboxIneffective();
  document->SetReferrer(navigation.referrer);
  document->SetReferrerPolicy(navigation.referrer_policy);
  document->SetEmbedderPolicyIsolates(navigation.embedder_policy_isolates);
  document->SetAboutBaseUrl(navigation.about_base_url);
  // A srcdoc takes its parent's cookie URL as it commits, as Blink's
  // DocumentInit does from its owner document, and as the Session does.
  document->SetCookieUrl(url.IsAboutSrcdoc()
                             ? parent_->window_->GetDocument().CookieUrl()
                             : navigation.cookie_url);
  if (origin.GetURL().SchemeIsHTTPOrHTTPS()) {
    document->SetCookieJar(&runner_->cookie_jar());
    storage_->GiveTo(*document);
  }
  if (cookie_store) {
    cookie_store->DocumentChanged();
  }
  parent_->EnsureHistoryNode();
  // An error page's entry repeats the navigation that failed, and a frame's
  // about:blank's has the record that the Session keeps of what it took of
  // its initiator.
  const uint64_t record =
      navigation.committed.holds_record ||
              (parent_ &&
               navigation.committed.source == PageDocumentSource::kAboutBlank)
          ? window_->DocumentId()
          : kNoDocument;
  // The error page of a traversal that failed goes to the traversal's entry,
  // whose frame's entry stays, as Chrome's keeps the URL that failed.
  Navigation::EntryArrays arrays =
      navigation.traversed_entry
          ? history().DidFailFrameTraversal(id_, navigation.traversed_entry,
                                            navigation.traversed_index)
          : history().DidCommitFrameNavigation(
                id_, HistoryParentId(), item, origin, navigation.LoadType(),
                record,
                navigation.traversal_item
                    ? navigation.traversal_item->item_sequence_number
                    : 0,
                navigation.traversal_item ? navigation.traversed_index
                                          : std::nullopt,
                old_document_was_initial,
                navigation.failed_url.is_valid() ? navigation.failed_url : url,
                EntryLocalState(*document, url, std::move(navigation.request),
                                required_csp_, navigation.response_sandboxed));
  if (record != kNoDocument) {
    Top().ReleaseRecords(record);
  }
  if (navigation.reload) {
    arrays.previous = std::move(reloaded_from);
  }
  window_->SetCurrentHistoryItem(std::move(item));
  document->RestoreScrollPosition();
  window_->Navigation()->InitializeForNewWindow(std::move(arrays));
  Top().NotifyNavigationApiOfDisposedEntries();
  TellOfLocalUrl(url);
  // DocumentLoader::DidInstallNewDocument() enqueues pagereveal for a document
  // of no response too, at the first rendering opportunity once it is ready
  // to render.
  window_->DeferLifecycleUpdates();
  window_->EnqueueAnimationFrameEvent(*window_,
                                      *PageRevealEvent::CreateTrusted());
  // The body, the srcdoc or nothing, goes to the parser as a response's would.
  local_body_ =
      std::make_unique<TextBody>(*document, std::move(navigation.body));
  DocumentParser& parser =
      document->OpenForNavigation(*local_body_, DocumentParser::Kind::kHtml);
  parser.DidReceiveData();
  if (document->Parser()) {
    document->Parser()->Finish();
  }
}

void PageFrame::Detach() {
  if (!parent_ || going_) {
    return;
  }
  v8::Isolate* const isolate = runner_->isolate();
  const v8::HandleScope handle_scope(isolate);
  // LocalFrame::DetachImpl(): the loading stops, the document unloads, then
  // the frame's children go, each in the same order. An unload listener that
  // removes the element again, or takes an ancestor away, has the frame go
  // then, and this returns once the events have.
  if (!detaching_) {
    detaching_ = true;
    // Whose navigateerror listeners may take the frame away.
    const base::WeakPtr<PageFrame> self = weak_factory_.GetWeakPtr();
    InformSubtreeAboutCanceledNavigation();
    if (!self || going_) {
      return;
    }
    StopLoaderAndNavigations();
    // DocumentLoader::StopLoading(): the document's fetches fail while the
    // window's context still runs, keepalive ones too, as in Chrome, where a
    // navigation lets them go with the context unanswered. Its frames' fail
    // first, before any of their documents unloads.
    StopFetchingSubtree();
    if (window_ && window_->HasDocument()) {
      const v8::Context::Scope context_scope(context());
      window_->GetDocument().DispatchUnloadEvents();
    }
    if (going_) {
      return;
    }
  }
  going_ = true;
  DetachChildren();
  const uint64_t document = window_ ? window_->DocumentId() : kNoDocument;
  if (window_) {
    // LocalFrame::DetachImpl() stops the loading again, for what the unload
    // events started.
    StopFetching();
    DetachWindow();
  }
  // Frame::Detach(): no frame has the focus once the one that had it goes,
  // which its window, gone too, hears nothing of.
  if (FocusController* const focus = ExistingFocusController()) {
    focus->FrameDetached(*this);
  }
  // The Session forgets the frame's document and everything under it, so it
  // hears nothing more of the frame's storage, which outlives the frame for
  // what its scripts made of it.
  runner_->sender()->SendContextGone(document);
  runner_->KeepStorage(std::move(storage_));
  if (HTMLFrameOwnerElement* const owner = owner_.Get()) {
    owner->ClearContentFrame();
  }
  // A frame that goes on its own, as a script removes its element, leaves
  // the current entry, as FrameTreeNode::MaybeRemoveFromLastCommittedEntry()
  // removes a frame that a script made, while those of a document that goes
  // stay in the entry that it leaves, whose frames go in Chrome once the next
  // document has committed. A frame that the parser made goes from the entry
  // too, which Chrome keeps, a Known Gap.
  PageFrame& parent = *parent_;
  const bool goes_alone = !parent.detaching_ && !parent.detaching_children_;
  if (goes_alone) {
    history().RemoveCurrentFrameNode(id_);
  }
  parent.RemoveChild(*this);
  // The records that the frame held, such as its first document's, go with
  // it, but for those that an entry still names, as they do once a commit
  // takes the place of the document that a frame went with.
  if (goes_alone) {
    parent.Top().ReleaseRecordsSoon();
  }
  // FrameLoader::DidFinishNavigation() for a frame that goes: its parent
  // checks at once whether it has finished loading, before document.open(),
  // which removes the frame, starts the parent's parser again.
  if (goes_alone && parent.window_ && parent.window_->HasDocument()) {
    const v8::Context::Scope context_scope(parent.context());
    parent.window_->GetDocument().CheckDidFinishLoad();
  }
  CheckParentLoadSoon();
}

void PageFrame::StopFetchingSubtree() {
  // FrameLoader::StopAllLoaders(): each child's first.
  std::vector<base::WeakPtr<PageFrame>> children;
  for (const std::unique_ptr<PageFrame>& child : children_) {
    children.push_back(child->weak_factory_.GetWeakPtr());
  }
  for (const base::WeakPtr<PageFrame>& child : children) {
    if (child) {
      child->StopFetchingSubtree();
    }
  }
  StopFetching();
}

void PageFrame::InformSubtreeAboutCanceledNavigation() {
  if (!window_ || !window_->HasDocument() ||
      window_->GetDocument().PageDismissalEventBeingDispatched()) {
    return;
  }
  const RendererProcess process = window_->Process();
  std::vector<base::WeakPtr<PageFrame>> children;
  for (const std::unique_ptr<PageFrame>& child : children_) {
    if (child->window_ && IsInSameProcess(child->window_->Process(), process)) {
      children.push_back(child->weak_factory_.GetWeakPtr());
    }
  }
  for (const base::WeakPtr<PageFrame>& child : children) {
    if (child) {
      child->InformSubtreeAboutCanceledNavigation();
    }
  }
  if (window_ && window_->HasDocument()) {
    const v8::Context::Scope context_scope(context());
    window_->Navigation()->InformAboutCanceledNavigation();
  }
}

void PageFrame::StopFetching() {
  if (fetcher_) {
    fetcher_->StopFetching();
  }
  if (window_) {
    window_->StopLoading();
  }
}

void PageFrame::CheckParentLoadSoon() {
  if (!parent_) {
    return;
  }
  PageFrame& parent = *parent_;
  // A parent that has loaded checks too, for an ancestor that waits for it.
  if (!parent.detaching_ && !parent.detaching_children_ && parent.window_ &&
      parent.window_->HasDocument()) {
    parent.window_->GetDocument().CheckLoadEventSoon();
  }
}

void PageFrame::DropStorage(Window& window,
                            std::unique_ptr<PageStorageHosts> storage) {
  storage->DocumentGone();
  if (storage->Used()) {
    runner_->KeepStorage(std::move(storage));
  } else {
    PageStorageHosts::TakeFrom(window.GetDocument());
  }
}

void PageFrame::DetachChildren() {
  const base::AutoReset<bool> detaching_children(&detaching_children_, true);
  // Each child takes itself out of `children_` as it goes. One whose children
  // already go, as one of theirs took this frame away, finishes on its own.
  for (;;) {
    const auto child = std::find_if(
        children_.rbegin(), children_.rend(),
        [](const std::unique_ptr<PageFrame>& frame) { return !frame->going_; });
    if (child == children_.rend()) {
      return;
    }
    (*child)->Detach();
  }
}

void PageFrame::RemoveChild(PageFrame& child) {
  const auto found = std::ranges::find_if(
      children_, [&child](const std::unique_ptr<PageFrame>& frame) {
        return frame.get() == &child;
      });
  CHECK(found != children_.end());
  // A script of the child, or of a frame under it, may be what removed it,
  // and still runs, so the child goes once the task ends.
  runner_->KeepRemovedFrame(std::move(*found));
  children_.erase(found);
}

void PageFrame::CommitAboutBlankSynchronously(const GURL& url) {
  CancelOwnerLazyLoad();
  navigated_ = true;
  v8::Isolate* const isolate = runner_->isolate();
  const v8::HandleScope handle_scope(isolate);
  const v8::Context::Scope context_scope(context());
  Window& window = *window_;
  Document& old_document = window.GetDocument();
  // FrameLoader::DetachDocument(), for a frame that has committed no
  // navigation yet: the unload events first. An unload listener that removed
  // the frame's element took the frame away, which then commits nothing.
  old_document.DispatchUnloadEvents();
  if (detaching_) {
    return;
  }
  // DocumentLoader::CommitNavigation() with the initial document's origin, in
  // the same window, which Blink keeps for a document of its origin.
  Document* const document = Document::CreateHTML();
  document->SetSynchronousAboutBlank();
  document->SetUrl(base::UTF8ToUTF16(url.spec()));
  const url::Origin origin = old_document.GetOrigin();
  document->SetOrigin(origin);
  // DocumentLoader::CalculateOrigin(): its parent's SecurityOrigin, or a new
  // window's opener's, with the domain that document.domain sets on either,
  // unless a sandbox makes its origin opaque. It is no initial empty
  // document, so it takes its origin's token unless the domain is set
  // already.
  PageFrame* const creator = Creator();
  if (creator && !origin_sandboxed_) {
    document->AliasOriginOf(creator->window_->GetDocument());
  }
  UpdateSecurityToken(*document);
  document->SetSandboxFlags(old_document.GetSandboxFlags());
  document->SetInSandboxedProcess(old_document.IsInSandboxedProcess());
  document->SetCanNavigateTop(old_document.CanNavigateTop());
  ApplyPermissionsPolicy(*document, url, PendingContainerPolicy());
  if (origin.GetURL().SchemeIsHTTPOrHTTPS()) {
    document->SetCookieJar(&runner_->cookie_jar());
    storage_->GiveTo(*document);
  }
  document_load_timing().Restart(base::TimeTicks::Now());
  document->SetLoadTiming(&document_load_timing());
  TimeLocalCommit(document_load_timing(), url, /*body_size=*/0,
                  /*reload=*/false);
  // It keeps the initial document's about base URL, as Chrome 157 does, not
  // its initiator's base URL of the time, and its cookie URL.
  document->SetAboutBaseUrl(old_document.FallbackBaseUrl());
  document->SetCookieUrl(old_document.CookieUrl());
  document->SetReferrerPolicy(old_document.GetReferrerPolicy());
  document->SetEmbedderPolicyIsolates(old_document.EmbedderPolicyIsolates());
  // And its Cross-Origin-Opener-Policy, as Chrome's browser keeps the frame's
  // policy container for a commit of about:blank at once.
  document->SetCoopSuppressesOpeners(old_document.CoopSuppressesOpeners());
  if (parent_) {
    InheritInsecureRequestPolicy();
  } else if (creator) {
    window.InheritInsecureRequestPolicy(*creator->window_);
  }
  document->InitContentSecurityPolicies(
      old_document.GetContentSecurityPolicy()->GetParsedPolicies());
  // IsDocumentToCommitAnonymous(): it keeps the initial document's
  // credentialless, as the Session does with no new document.
  document->SetCredentialless(old_document.IsCredentialless());
  document->SetInCredentiallessPartition(
      old_document.InCredentiallessPartition());
  // The referrer is the full URL of the document that started it, its
  // parent's or a new window's opener's, as RenderFrameImpl takes it from the
  // initiator frame.
  if (creator && creator->window_ && creator->window_->HasDocument()) {
    document->SetReferrer(creator->window_->GetDocument().UrlForBinding());
  }
  // DocumentLoader::DidCommitNavigation(): what kept the old document's page
  // out of the back/forward cache for good stays behind, as Blink's
  // FrameSchedulerImpl::ResetForNavigation() resets it for this commit too.
  window.ResetBackForwardCacheBlockers();
  window.SetDocument(document);
  // A new window's takes the place of its initial entry, as the browser's
  // RendererDidNavigateToExistingEntry() has the main frame's synchronous
  // commit replace it.
  window.SetCurrentHistoryItem(parent_ ? HistoryItem::Create(url)
                                       : history().CurrentRoot().item());
  // RendererDidNavigateAutoSubframe(): it takes the frame's entry in the
  // current entry, which the frame's next document updates where it is unless
  // document.open() opened it, and which a traversal to it makes again.
  EnsureHistoryNode();
  TellOfLocalUrl(url);
  WarnIfSandboxIneffective();
  // DocumentLoader::DidInstallNewDocument(): pagereveal, as for any document
  // that a navigation commits.
  window.DeferLifecycleUpdates();
  window.EnqueueAnimationFrameEvent(window, *PageRevealEvent::CreateTrusted());
  // An empty body, which the parser ends at once, so that DOMContentLoaded,
  // the window's load and the element's load fire before this returns.
  empty_body_ = std::make_unique<EmptyBody>(*document);
  DocumentParser& parser =
      document->OpenForNavigation(*empty_body_, DocumentParser::Kind::kHtml);
  parser.Finish();
}

PageFrame* PageFrame::Creator() const {
  return parent_ ? parent_.get() : static_cast<PageFrame*>(Opener());
}

void PageFrame::CancelOwnerLazyLoad() {
  if (HTMLFrameOwnerElement* const owner = owner_.Get()) {
    owner->CancelPendingLazyLoad();
  }
}

void PageFrame::ExpectOpeningNavigation() {
  opening_ = std::make_unique<DocumentLoader>(runner_->requests(), *this,
                                              kNavigationRequest);
  runner_->requests().SetNavigationClient(*opening_);
}

void PageFrame::TakeFragmentFromAnotherProcess(bool user_gesture,
                                               base::OnceClosure commit) {
  DidTakeNavigationFromAnotherProcess(user_gesture);
  if (PageFrame& top = Top(); !top.browser_answers_.empty()) {
    top.browser_answers_.push_back(
        AnswerInWindow(TaskType::kInternalLoading, std::move(commit)));
  } else if (window_->GetTasks()) {
    window_->GetTasks()->PostTask(TaskType::kInternalLoading,
                                  std::move(commit));
  }
}

void PageFrame::DidTakeNavigationFromAnotherProcess(bool user_gesture) {
  // Chrome's browser drops its pending entry as it takes the navigation, but
  // for one that it ignores while the frame's history navigation waits, so
  // the next go() counts from the current entry again, also where the entry is
  // that of a traversal whose task has yet to run, which goes there still.
  if (user_gesture || !TraversalWaits()) {
    Top().pending_traversal_index_.reset();
    history().SetPendingIndex(std::nullopt);
  }
}

void PageFrame::BeginNavigation(const NavigationRequest& request) {
  // A navigation that a pagehide listener of a document that the back/forward
  // cache takes starts goes nowhere, a Known Gap: Chrome's goes on.
  if (IgnoresLeavingDocument() || leaving_ == Leaving::kStays) {
    return;
  }
  // Navigator::ShouldIgnoreIncomingRendererRequest(): the browser ignores a
  // navigation that a renderer starts without the user's activation while a
  // history navigation waits.
  const bool ignored = TraversalWaits() && !request.user_gesture;
  if (request.from_another_process) {
    DidTakeNavigationFromAnotherProcess(request.user_gesture);
  }
  // BlockedSchemeNavigationThrottle: the browser cancels it, and the top-level
  // document's console says so.
  if (request.url.SchemeIsFileSystem() && !ignored) {
    Top().DomWindow()->AddConsoleMessage(
        ConsoleLevel::kError,
        base::StrCat({"Not allowed to navigate to filesystem URL: ",
                      request.url.spec()}));
  }
  if (parent_) {
    // The newest navigation of a frame takes the place of a srcdoc or an
    // about:blank that waits, whatever its URL. One to a URL of a scheme that
    // the Page loads nothing of leaves the frame its document, which the
    // navigation aborted, so the parent, whose load event it may have held
    // back, checks again, unless the parent's frame-src refused it, which
    // commits an error page below.
    CancelLocalNavigation();
    if (!request.url.IsAboutSrcdoc() && !request.url.IsAboutBlank() &&
        !request.url.SchemeIs(url::kDataScheme) &&
        !request.url.SchemeIsBlob() && !request.url.SchemeIsHTTPOrHTTPS() &&
        !request.blocked_by_csp) {
      CancelProvisionalNavigation();
      CheckParentLoadSoon();
      return;
    }
  }
  if (parent_ && (request.url.IsAboutSrcdoc() || request.url.IsAboutBlank())) {
    BeginLocalDocumentNavigation(request, /*traversed=*/nullptr,
                                 /*traversed_index=*/std::nullopt);
    return;
  }
  // RenderFrameImpl::BeginNavigation(): the first navigation of a window that
  // a script opened, a GET to about:blank or to no URL, which open() starts
  // as it makes the window, commits at once on its initial about:blank, as
  // one of a frame does.
  if (!parent_) {
    const bool first = !std::exchange(navigated_, true);
    if (first && page_window().opened_by_dom() && !request.post_body &&
        (request.url.is_empty() || request.url.IsAboutBlank()) &&
        window_->GetDocument().IsInitialEmptyDocument()) {
      CommitAboutBlankSynchronously(request.url.is_empty()
                                        ? GURL(url::kAboutBlankURL)
                                        : request.url);
      return;
    }
  }
  if (ignored) {
    return;
  }
  // NavigationRequest::CheckContentSecurityPolicy(): a frame's navigation to
  // a URL that is neither HTTP nor HTTPS that its parent's frame-src refused
  // ends with ERR_BLOCKED_BY_CSP, and the frame commits an error page.
  if (request.blocked_by_csp) {
    StopLoaderAndNavigations();
    CommitLocalErrorPageSoon(request, PendingSandboxFlags(),
                             PendingContainerPolicy());
    return;
  }
  // NavigationRequest::IsSelfReferentialURL(): a navigation to the URL of two
  // of the frame's ancestors' documents, but for the fragment, ends before
  // its request, and the frame keeps its document, so that a document that
  // embeds its own URL is in itself once and no more. A POST may, as some
  // sites build their frames by POSTs to one URL. The Session checks an HTTP
  // or HTTPS URL, after the checks of CheckContentSecurityPolicy() and the
  // upgrade between them, and the Page one that it answers itself.
  if (!request.url.SchemeIsHTTPOrHTTPS() && !request.post_body &&
      IsSelfReferential(request.url)) {
    CancelProvisionalNavigation();
    CheckParentLoadSoon();
    return;
  }
  // Chrome's browser answers a frame's data: URL itself.
  if (parent_ && request.url.SchemeIs(url::kDataScheme)) {
    BeginDataUrlNavigation(request, /*traversal=*/nullptr);
    return;
  }
  // And a blob: URL from its Blob, any frame's.
  if (request.url.SchemeIsBlob()) {
    BeginBlobUrlNavigation(request, /*traversal=*/nullptr);
    return;
  }
  // A form's POST goes nowhere, a Known Gap, into an object's or an embed's
  // frame, which the Session has no Baselines of, and with a body that leaves
  // its request no room in a frame, of nearly 16 MiB, which streaming would
  // send without its size: Chrome sends both. The frame's navigation that
  // waited stopped as the submission was planned, as Chrome's does.
  if (request.post_body) {
    const HTMLFrameOwnerElement* const owner = parent_ ? Owner() : nullptr;
    if (owner && (owner->OwnerType() == FrameOwnerElementType::kObject ||
                  owner->OwnerType() == FrameOwnerElementType::kEmbed)) {
      return;
    }
    const size_t referrer_size =
        request.names_referrer ? request.initiator_referrer.spec().size() : 0;
    // The source URL that the request names, as below.
    const size_t source_url_size =
        request.source_location.url.size() <= url::kMaxURLChars
            ? request.source_location.url.size()
            : 0;
    if (kRequestOverhead + request.url.spec().size() + 4 +
            std::string_view("Content-Type: \n").size() +
            request.post_content_type.size() + referrer_size + source_url_size +
            request.post_body->size() >
        kMaxPayloadSize) {
      return;
    }
  }
  const base::TimeTicks now = base::TimeTicks::Now();
  const SandboxFlags sandbox = PendingSandboxFlags();
  // Navigator::Navigate(): a navigation the same as the one that waits, of
  // the same initiator, origin, referrer and history handling, both GETs,
  // which started less than 3 seconds before while no script wrote a cookie,
  // is dropped, and the one that waits goes on, unless the sandbox has
  // changed since.
  if (provisional_ && !request.post_body && !provisional_request_.post_body &&
      request.url == provisional_request_.url &&
      sandbox == provisional_sandbox_ &&
      request.reload == provisional_request_.reload &&
      request.replace == provisional_request_.replace &&
      request.user_activation == provisional_request_.user_activation &&
      request.initiator == provisional_request_.initiator &&
      request.initiator_origin == provisional_request_.initiator_origin &&
      request.initiator_referrer == provisional_request_.initiator_referrer &&
      request.referrer_policy == provisional_request_.referrer_policy &&
      now - provisional_start_ < kDuplicateWindow &&
      runner_->cookie_jar().cookie_writes() == provisional_cookie_writes_) {
    return;
  }
  // Otherwise the newest wins, as the browser's FrameTreeNode takes the new
  // NavigationRequest, and the one that waited ends with ERR_ABORTED.
  CancelProvisionalNavigation();
  provisional_ = std::make_unique<DocumentLoader>(runner_->requests(), *this);
  // The Session makes the same of it, and tells the parent of an attribute
  // that it discards, after its own checks of the navigation's start.
  const GURL upgraded_url = UpgradedByParent(request.url);
  provisional_->SetRequiredCsp(
      SetUpRequiredCsp(upgraded_url.is_valid() ? upgraded_url : request.url,
                       /*tells_parent=*/false));
  traversal_item_.reset();
  traversal_record_.reset();
  provisional_request_ = request;
  provisional_request_.upgraded_url = upgraded_url;
  ++provisional_request_serial_;
  navigation_began_at_ask_ = Top().traversal_asks_;
  provisional_sandbox_ = sandbox;
  provisional_container_policy_ = PendingContainerPolicy();
  provisional_start_ = now;
  provisional_->SetNavigationStart(now);
  provisional_credentialless_ = parent_ && PendingCredentialless();
  provisional_cookie_writes_ = runner_->cookie_jar().cookie_writes();
  PageRequest page_request;
  // A frame's navigation names the frame's document that the new one takes
  // the place of, which the Session counts the frame tree from, of the
  // destination of its element, as NavigationRequest's
  // GetDestinationFromFrameTreeNode() takes it.
  if (parent_) {
    page_request.kind = PageRequestKind::kIframe;
    if (const HTMLFrameOwnerElement* const owner = Owner()) {
      switch (owner->OwnerType()) {
        case FrameOwnerElementType::kObject:
          page_request.kind = PageRequestKind::kObject;
          break;
        case FrameOwnerElementType::kEmbed:
          page_request.kind = PageRequestKind::kEmbed;
          break;
        case FrameOwnerElementType::kFrame:
          page_request.kind = PageRequestKind::kFrame;
          break;
        case FrameOwnerElementType::kIframe:
          break;
      }
    }
    page_request.target = window_->DocumentId();
  } else {
    page_request.kind = PageRequestKind::kNavigation;
    // One that a document of another window starts, such as the opener's
    // open(), names the window's document that the new one takes the place
    // of, as the Session would take the initiator's own window's otherwise.
    if (request.initiator != kNoDocument &&
        !FindFrameOfDocument(request.initiator)) {
      page_request.target = window_->DocumentId();
    }
  }
  page_request.url = request.url.spec();
  page_request.user_activation = request.user_activation;
  page_request.reload = request.reload;
  // What the Session holds the navigation to its initiator's form-action
  // with, and where a violation that it finds says it began, but for a
  // script whose name or source URL is longer than a URL may be, which goes
  // with no source location so that the request fits in a frame beside its
  // URL and referrer, a Known Gap.
  page_request.form_submission = request.form_submission;
  if (request.source_location.url.size() <= url::kMaxURLChars) {
    page_request.source_url = request.source_location.url;
    page_request.source_line = request.source_location.line;
    page_request.source_column = request.source_location.column;
  }
  page_request.referrer_policy = ToPageReferrerPolicy(request.referrer_policy);
  if (request.names_referrer && request.initiator_referrer.is_empty()) {
    page_request.referrer_policy = PageReferrerPolicy::kNoReferrer;
  } else if (request.names_referrer) {
    page_request.referrer = request.initiator_referrer.spec();
  }
  // A form's POST, with its body and the Content-Type line that takes the
  // place of the Persona's.
  if (request.post_body) {
    page_request.method = "POST";
    if (!request.post_content_type.empty()) {
      page_request.headers =
          base::StrCat({"Content-Type: ", request.post_content_type, "\n"});
    }
    page_request.body = *request.post_body;
  }
  // DidChangeFramePolicy(): the browser takes the frame's sandbox as the
  // navigation starts, which decides whether its response may be a download
  // (NavigationRequest::ComputeDownloadPolicy()).
  if (parent_ && WithholdsDownloads(sandbox) != sent_downloads_sandboxed_) {
    SendFrameAttributes(WithholdsDownloads(sandbox));
  }
  PageFrame* const initiator_frame =
      request.initiator == kNoDocument
          ? nullptr
          : runner_->FindFrameOfDocument(request.initiator);
  Window* const initiator =
      initiator_frame ? initiator_frame->DomWindow() : nullptr;
  // A worker's thread may number a request in between, so the loader learns
  // its number once the request has it.
  provisional_->SetNumber(runner_->requests().StartNavigation(
      request.initiator, initiator, std::move(page_request), *provisional_,
      page_window().id(), FrameBrowsingInstance()));
  // A top-level navigation is held to no address.
  if (parent_ && initiator && network::IsUrlLocalNetworkRequest(request.url) &&
      AllowsNavigationStart(*window_, *initiator, request)) {
    runner_->requests().AskForLocalNetworkOf(*initiator, request.url);
  }
  KeepNavigationNumber();
}

bool PageFrame::MayShowSrcdoc(const NavigationRequest& request) const {
  const Document& document = window_->GetDocument();
  return request.initiator_origin ==
             parent_->window_->GetDocument().GetOrigin() ||
         (GURL(document.UrlForBinding()).IsAboutSrcdoc() &&
          request.initiator_origin.IsSameOriginWith(document.GetOrigin()));
}

bool PageFrame::IsSelfReferential(const GURL& url) const {
  bool found = false;
  for (const PageFrame* frame = parent_; frame; frame = frame->parent_) {
    if (GURL(frame->window_->GetDocument().UrlForBinding())
            .EqualsIgnoringRef(url)) {
      if (found) {
        return true;
      }
      found = true;
    }
  }
  return false;
}

void PageFrame::KeepNavigationNumber() {
  // A message of mixed content comes before the end of the navigation that it
  // names, so a number whose end has come, its request no longer open, goes.
  std::erase_if(navigation_numbers_, [this](uint64_t number) {
    return !runner_->requests().IsOpen(number);
  });
  navigation_numbers_.push_back(provisional_->number());
}

void PageFrame::BeginLocalDocumentNavigation(
    const NavigationRequest& request,
    scoped_refptr<FrameNavigationEntry> traversed,
    std::optional<size_t> traversed_index) {
  if (request.url.IsAboutSrcdoc() && !MayShowSrcdoc(request)) {
    // It fails with ERR_INVALID_URL.
    StopLoaderAndNavigations();
    provisional_sandbox_ = PendingSandboxFlags();
    provisional_container_policy_ = PendingContainerPolicy();
    CommitLocalErrorPageSoon(request, provisional_sandbox_,
                             provisional_container_policy_);
    return;
  }
  // A srcdoc or an about:blank goes through Chrome's browser and commits
  // from a later task, with the srcdoc that an iframe has now.
  LocalNavigation navigation;
  navigation.start = base::TimeTicks::Now();
  navigation.url = request.url;
  // An about:blank that the frame's own document starts has its origin,
  // which a sandbox of its response keeps opaque in Chrome.
  navigation.origin_sandboxed =
      IsOriginSandboxed(PendingSandboxFlags()) ||
      (request.url.IsAboutBlank() && origin_sandboxed_ &&
       request.initiator == window_->DocumentId());
  // A traversal's took it as the entry's navigation did.
  const bool local_traversal = traversed && request.url.IsAboutBlank();
  navigation.response_sandboxed =
      local_traversal ? traversed->local_state()->response_sandboxed()
                      : request.url.IsAboutBlank() && response_sandboxed_ &&
                            request.initiator == window_->DocumentId();
  navigation.reload = request.reload;
  navigation.replace = request.replace;
  // Its document's referrer is what the initiator's outgoing referrer gives
  // a navigation to its URL under the initiator's referrer policy, as
  // Chrome's browser takes it from the navigation's request.
  navigation.referrer =
      base::UTF8ToUTF16(GenerateReferrer(request.referrer_policy, request.url,
                                         request.initiator_referrer)
                            .spec());
  if (request.url.IsAboutSrcdoc()) {
    navigation.committed.source = PageDocumentSource::kSrcdoc;
    // Only an iframe's srcdoc reaches its document, as Chrome's browser
    // takes it.
    HTMLFrameOwnerElement* const owner = owner_.Get();
    const std::u16string* const srcdoc =
        owner && owner->HasHTMLTagName(u"iframe")
            ? owner->FindAttribute(u"srcdoc")
            : nullptr;
    navigation.body = srcdoc ? *srcdoc : std::u16string();
    Document& parent_document = parent_->window_->GetDocument();
    navigation.origin = parent_document.GetOrigin();
    navigation.trustworthy = true;
    navigation.referrer_policy = parent_document.GetReferrerPolicy();
    navigation.embedder_policy_isolates =
        parent_document.EmbedderPolicyIsolates();
    navigation.isolated_by_document_policy =
        parent_->window_->IsolatedByDocumentPolicy();
    navigation.content_security_policies =
        parent_document.GetContentSecurityPolicy()->GetParsedPolicies();
    navigation.about_base_url = parent_document.BaseUrl();
    navigation.cookie_url = parent_document.CookieUrl();
  } else {
    navigation.committed.source = PageDocumentSource::kAboutBlank;
    navigation.committed.initiator = request.initiator;
    navigation.origin = request.initiator_origin;
    // DocumentLoader::CalculateOwnerFrame(): an opaque origin is the parent's
    // own, as trustworthy as that, or no trustworthy one.
    navigation.trustworthy =
        navigation.origin.opaque()
            ? navigation.origin == parent_->window_->GetSecurityOrigin()
            : IsOriginPotentiallyTrustworthy(navigation.origin);
    navigation.referrer_policy = request.initiator_referrer_policy;
    navigation.embedder_policy_isolates =
        request.initiator_embedder_policy_isolates;
    navigation.isolated_by_document_policy =
        request.initiator_isolated_by_document_policy;
    navigation.content_security_policies =
        request.initiator_content_security_policies;
    navigation.about_base_url = request.initiator_base_url;
    navigation.cookie_url = request.initiator_cookie_url;
    navigation.request = RequestToKeep(request);
  }
  // A traversal commits in its entry, with the base URL that the entry kept,
  // as Chrome's NavigationRequest takes the FrameNavigationEntry's
  // initiator_base_url, a srcdoc's with the srcdoc and the policies as they
  // are now, and an about:blank's with what its request took then.
  if (traversed) {
    navigation.traversal_item = traversed->item();
    navigation.traversed_index = traversed_index;
    if (traversed->about_base_url().is_valid()) {
      navigation.about_base_url = traversed->about_base_url();
    }
  }
  const SandboxFlags frame_sandbox = PendingSandboxFlags();
  navigation.container_policy = PendingContainerPolicy();
  navigation.committed.sandboxed_origin = IsOriginSandboxed(frame_sandbox);
  navigation.committed.downloads_sandboxed = WithholdsDownloads(frame_sandbox);
  navigation.credentialless = PendingCredentialless();
  navigation.committed.credentialless = navigation.credentialless;
  // NavigationRequest::SetupCSPEmbeddedEnforcement(), then
  // CheckCSPEmbeddedEnforcement() of a URL that needs no loader, whose
  // document enforces the required policy with its parent's origin for
  // 'self'.
  navigation.required_csp =
      local_traversal ? traversed->local_state()->required_csp()
                      : SetUpRequiredCsp(request.url, /*tells_parent=*/true);
  if (navigation.required_csp) {
    network::AllowsBlanketEnforcementOfRequiredCSP(ParentOrigin(), request.url,
                                                   /*allow_csp_from=*/nullptr,
                                                   *navigation.required_csp);
  }
  // NavigationRequest::ComputeSandboxFlagsToCommit() and GetOriginToCommit():
  // what the frame's sandbox withholds now, with what the policies that the
  // document inherits and the one that its parent requires withhold on top
  // of it, which the Session works out itself for the origin, and an opaque
  // origin without allow-same-origin.
  navigation.sandbox =
      SandboxToCommit(frame_sandbox, navigation.content_security_policies);
  if (navigation.required_csp) {
    navigation.sandbox = navigation.sandbox | navigation.required_csp->sandbox;
  }
  navigation.origin_sandboxed =
      navigation.origin_sandboxed || IsOriginSandboxed(navigation.sandbox);
  navigation.sandboxed_process = request.url.IsAboutBlank()
                                     ? request.initiator_in_sandboxed_process
                                     : IsOriginSandboxed(navigation.sandbox);
  navigation.origin = SandboxedOrigin(navigation.origin, navigation.sandbox);
  StopLoaderAndNavigations();
  // A srcdoc takes its parent's policy, which is compatible with itself. An
  // error page has the frame's sandbox alone (ComputePoliciesForError()).
  if (IsBlockedByEmbedderPolicy(navigation.embedder_policy_isolates,
                                navigation.credentialless)) {
    if (traversed) {
      CommitErrorPageOfSoon(request, frame_sandbox,
                            std::move(navigation.container_policy),
                            std::move(traversed), traversed_index,
                            /*repeats_request=*/false,
                            /*final_response_url=*/GURL());
      return;
    }
    CommitLocalErrorPageSoon(request, frame_sandbox,
                             navigation.container_policy);
    return;
  }
  // The Session takes what the about:blank inherits of its initiator now,
  // and the srcdoc of its parent, once it has heard that a data: URL or an
  // about:blank that waited ends, and a traversal's, which commits once the
  // Session answers it, what it kept of the entry's navigation.
  if (local_traversal) {
    const uint64_t number = QueueLocalNavigation(std::move(navigation));
    SendLocalTraversal(*traversed,
                       base::BindOnce(&PageFrame::PostCommitWithoutNetwork,
                                      weak_factory_.GetWeakPtr(), number));
    return;
  }
  if (navigation.committed.source == PageDocumentSource::kAboutBlank) {
    runner_->send().Run(EncodeAboutBlankNavigation(
        window_->DocumentId(), request.initiator,
        PageLocalNavigationKind::kAboutBlank,
        base::checked_cast<uint32_t>(
            navigation.content_security_policies.size())));
  } else {
    runner_->send().Run(EncodeAboutBlankNavigation(
        window_->DocumentId(), parent_->window_->DocumentId(),
        PageLocalNavigationKind::kSrcdoc,
        base::checked_cast<uint32_t>(
            navigation.content_security_policies.size())));
  }
  if (!traversed) {
    navigation_began_at_ask_ = Top().traversal_asks_;
  }
  CommitWithoutNetworkSoon(std::move(navigation));
}

void PageFrame::BeginDataUrlNavigation(const NavigationRequest& request,
                                       const LocalTraversal* traversal) {
  // A traversal's is held to what its entry's navigation was.
  std::optional<network::ContentSecurityPolicy> required_csp =
      traversal ? traversal->entry->local_state()->required_csp()
                : SetUpRequiredCsp(request.url, /*tells_parent=*/true);
  StopLoaderAndNavigations();
  // Chrome's browser answers a frame's data: URL itself, as
  // DataURLLoaderFactory does, with no request on the wire, from a later
  // task. It takes the initiator's policy container now, as Chrome's browser
  // gives a local URL's document the initiator's as the navigation starts,
  // and the navigation's start is now; the URL waits for that task, which
  // decodes it only if no newer navigation took its place.
  if (!traversal) {
    runner_->send().Run(EncodeAboutBlankNavigation(
        window_->DocumentId(), request.initiator,
        PageLocalNavigationKind::kDataUrl,
        base::checked_cast<uint32_t>(
            request.initiator_content_security_policies.size())));
  }
  provisional_request_ = request;
  ++provisional_request_serial_;
  if (traversal) {
    KeepLocalTraversal(*traversal);
  } else {
    navigation_began_at_ask_ = Top().traversal_asks_;
  }
  provisional_sandbox_ = PendingSandboxFlags();
  provisional_container_policy_ = PendingContainerPolicy();
  provisional_credentialless_ = PendingCredentialless();
  provisional_start_ = base::TimeTicks::Now();
  auto answer = std::make_unique<LocalUrlAnswer>();
  answer->number = ++last_local_url_answer_;
  answer->start = provisional_start_;
  answer->required_csp = std::move(required_csp);
  pending_local_url_answer_ = std::move(answer);
  // A traversal's waits for the Session's answer.
  if (traversal) {
    SendLocalTraversal(*traversal->entry,
                       base::BindOnce(&PageFrame::PostAnswerLocalUrl,
                                      weak_factory_.GetWeakPtr(),
                                      pending_local_url_answer_->number));
    return;
  }
  PostAnswerLocalUrl(pending_local_url_answer_->number);
}

bool PageFrame::BeginBlobUrlNavigation(const NavigationRequest& request,
                                       const LocalTraversal* traversal) {
  // The newest navigation takes the place of the one that waits, which ends
  // with ERR_ABORTED, as the browser's FrameTreeNode takes the new
  // NavigationRequest.
  CancelProvisionalNavigation();
  std::optional<network::ContentSecurityPolicy> required_csp =
      traversal ? traversal->entry->local_state()->required_csp()
                : SetUpRequiredCsp(request.url, /*tells_parent=*/true);
  // PublicURLManager::Resolve() for the navigation's BlobURLToken: the Blob
  // that the URL named as the navigation started, or names now for a
  // traversal, which a revoke after that leaves to the navigation, if the
  // initiator's origin made it. One that names none, or one of an opaque
  // origin, a blob:null URL, whose origin the Session cannot check (a Known
  // Gap), fails as Chrome's BlobURLLoader fails a token of no Blob. So does a
  // form's POST, which Chrome's fails with ERR_METHOD_NOT_SUPPORTED instead, a
  // Known Gap.
  const std::optional<BlobUrlRegistry::Entry> entry =
      request.blob_url_resolved
          ? request.blob_url_entry
          : BlobUrlRegistry::Get().ResolveEntry(request.url);
  const url::Origin url_origin = url::Origin::Create(request.url);
  if (!entry || !entry->blob || url_origin.opaque() ||
      !url_origin.IsSameOriginWith(request.initiator_origin) ||
      request.post_body) {
    // A traversal's initiator, which the entry kept, may be gone: the frame's
    // document asks, as the traversal takes nothing of an initiator then.
    runner_->send().Run(EncodeAboutBlankNavigation(
        window_->DocumentId(),
        traversal ? window_->DocumentId() : request.initiator,
        PageLocalNavigationKind::kBlobUrlNotFound,
        traversal ? 0
                  : base::checked_cast<uint32_t>(
                        request.initiator_content_security_policies.size()),
        request.url.spec()));
    // The navigation fails with ERR_FILE_NOT_FOUND, which leaves the
    // top-level frame its document, and a frame commits its error page in a
    // later task, as Chrome's browser commits one for a frame's navigation
    // that fails, in the entry that a traversal went to.
    if (traversal) {
      CommitErrorPageOfSoon(request, PendingSandboxFlags(),
                            PendingContainerPolicy(), traversal->entry,
                            traversal->index, /*repeats_request=*/false,
                            /*final_response_url=*/GURL());
    } else if (parent_) {
      CommitLocalErrorPageSoon(request, PendingSandboxFlags(),
                               PendingContainerPolicy());
    }
    return false;
  }
  // DidChangeFramePolicy(), as for a navigation through the Session: the
  // browser takes the frame's sandbox as the navigation starts, which decides
  // whether a download is withheld.
  if (parent_ &&
      WithholdsDownloads(PendingSandboxFlags()) != sent_downloads_sandboxed_) {
    SendFrameAttributes(WithholdsDownloads(PendingSandboxFlags()));
  }
  // The Session takes what the document inherits of its initiator now.
  blob_navigation_document_ = window_->DocumentId();
  if (!traversal) {
    runner_->send().Run(EncodeAboutBlankNavigation(
        blob_navigation_document_, request.initiator,
        PageLocalNavigationKind::kBlobUrl,
        base::checked_cast<uint32_t>(
            request.initiator_content_security_policies.size()),
        request.url.spec()));
  }
  provisional_request_ = request;
  ++provisional_request_serial_;
  if (traversal) {
    KeepLocalTraversal(*traversal);
  } else {
    navigation_began_at_ask_ = Top().traversal_asks_;
  }
  provisional_sandbox_ = PendingSandboxFlags();
  provisional_container_policy_ = PendingContainerPolicy();
  provisional_credentialless_ = parent_ && PendingCredentialless();
  provisional_start_ = base::TimeTicks::Now();
  provisional_cookie_writes_ = runner_->cookie_jar().cookie_writes();
  auto answer = std::make_unique<LocalUrlAnswer>();
  answer->number = ++last_local_url_answer_;
  answer->start = provisional_start_;
  answer->blob = entry->blob;
  answer->required_csp = std::move(required_csp);
  pending_local_url_answer_ = std::move(answer);
  // A traversal's waits for the Session's answer.
  if (traversal) {
    SendLocalTraversal(*traversal->entry,
                       base::BindOnce(&PageFrame::PostAnswerLocalUrl,
                                      weak_factory_.GetWeakPtr(),
                                      pending_local_url_answer_->number));
    return true;
  }
  PostAnswerLocalUrl(pending_local_url_answer_->number);
  return true;
}

void PageFrame::AnswerLocalUrl(uint64_t number) {
  if (!pending_local_url_answer_ ||
      pending_local_url_answer_->number != number) {
    return;
  }
  if (WaitsForJavaScriptUrls(base::BindOnce(
          &PageFrame::AnswerLocalUrl, weak_factory_.GetWeakPtr(), number))) {
    return;
  }
  const std::unique_ptr<LocalUrlAnswer> answer =
      std::move(pending_local_url_answer_);
  // The navigation that waits is this one, which no newer one has taken the
  // place of, and its request, with the URL, goes once it ends.
  const uint64_t serial = provisional_request_serial_;
  const auto forget_request = [this, serial] {
    if (provisional_request_serial_ == serial) {
      provisional_request_ = NavigationRequest();
    }
  };
  const NavigationRequest& request = provisional_request_;
  std::optional<DataUrlResponse> data;
  if (answer->blob) {
    // BlobURLLoader: the Blob's bytes, with its type as the Content-Type.
    // Chrome sniffs one of no type, which a Page takes for text/plain, a
    // Known Gap.
    data.emplace();
    data->content_type = answer->blob->GetType().empty()
                             ? std::string("text/plain")
                             : answer->blob->GetType();
    data->mime_type =
        ExtractMimeTypeFromMediaType(data->content_type,
                                     /*accept_comma_separated=*/false)
            .value_or(std::string());
  } else {
    // An error page for a data: URL that does not parse.
    data = ParseDataUrl(request.url);
    if (!data) {
      EndLocalNavigation();
      auto [entry, index] = TakeTraversalEntry();
      CommitErrorPageSoon(provisional_sandbox_, provisional_container_policy_,
                          std::move(entry), index);
      forget_request();
      return;
    }
  }
  // NavigationRequest::OnResponseStarted(): a response that would be a
  // download is no document, and one that would be is held to the embedder
  // policy, then to the parent's frame-src, which a download is too.
  const bool download = !IsSupportedMimeType(data->mime_type) ||
                        MustDownloadMimeType(data->mime_type);
  if ((!download &&
       IsBlockedByEmbedderPolicy(request.initiator_embedder_policy_isolates,
                                 provisional_credentialless_)) ||
      !AllowsLocalNavigationResponse(*window_, request)) {
    EndLocalNavigation();
    auto [entry, index] = TakeTraversalEntry();
    CommitErrorPageSoon(provisional_sandbox_, provisional_container_policy_,
                        std::move(entry), index);
    forget_request();
    return;
  }
  // No document for a download, as for a response: no document of the URL
  // commits, so the Session forgets what it took of the initiator.
  if (download) {
    // Whether the frame started the navigation that the browser drops, as
    // NavigationEndedWithoutDocument() has it.
    const bool started = !traversal_item_ && !request.from_another_process;
    EndLocalNavigation(answer->blob ? PageLocalNavigationKind::kDownloaded
                                    : PageLocalNavigationKind::kEnded);
    forget_request();
    // A traversal that ends so goes nowhere, as a response's that is no
    // document does. The browser drops the navigation, as it drops one whose
    // response is no document.
    traversal_item_.reset();
    traversal_record_.reset();
    if (started) {
      window_->Navigation()->DidDropNavigation();
    }
    CompleteNavigationProgress();
    LetParentCheckCompleted();
    return;
  }
  // The Blob's bytes, which only a document that commits needs.
  if (answer->blob) {
    data->body = std::string(base::as_string_view(answer->blob->Bytes()));
  }
  // Otherwise a document, of an opaque origin for a data: URL and of the
  // URL's for a blob: one, through a DocumentLoader as a response, which has
  // the initiator's referrer policy and Content-Security-Policies too.
  provisional_ = std::make_unique<DocumentLoader>(runner_->requests(), *this);
  provisional_->AnswerByPage();
  provisional_->SetRequiredCsp(std::move(answer->required_csp));
  provisional_->SetInheritedReferrerPolicy(request.initiator_referrer_policy);
  provisional_->SetInheritedContentSecurityPolicies(
      request.initiator_content_security_policies);
  provisional_->SetEmbedderPolicyIsolates(
      request.initiator_embedder_policy_isolates);
  provisional_->SetIsolatedByDocumentPolicy(
      request.initiator_isolated_by_document_policy);
  provisional_->SetCoopSuppressesOpeners(
      !parent_ && request.initiator_coop_suppresses_openers);
  const base::WeakPtr<DocumentLoader> loader = provisional_->GetWeakPtr();
  PageResponseStarted response;
  response.status = 200;
  response.url = request.url.spec();
  response.headers = base::StrCat({"content-type: ", data->content_type, "\n"});
  // Of no connection, and no protocol that ALPN chose.
  response.connection_info = "unknown";
  response.navigation_start =
      (answer->start - base::TimeTicks()).InMicroseconds();
  // The network quality of no host, as a data: or blob: URL has none, not
  // the old document's, which its host rounded.
  response.connection = runner_->start().connection;
  // The document's referrer, which the initiator's outgoing referrer gives a
  // navigation to the URL under the navigation's referrer policy, as for a
  // srcdoc or an about:blank.
  response.referrer = GenerateReferrer(request.referrer_policy, request.url,
                                       request.initiator_referrer)
                          .spec();
  // DataURLLoaderFactory::OnWrite() and BlobURLLoader: the body's encoded
  // size is the payload's.
  PageResponseEnded totals;
  totals.encoded_body_size = base::checked_cast<int64_t>(data->body.size());
  const v8::HandleScope handle_scope(runner_->isolate());
  loader->OnResponseStarted(response);
  if (loader && !data->body.empty()) {
    loader->OnResponseBody(std::move(data->body));
  }
  if (loader) {
    loader->OnResponseTotals(totals);
  }
  if (loader) {
    loader->OnResponseEnded(kNetOk);
  }
  forget_request();
}

void PageFrame::EndLocalNavigation(PageLocalNavigationKind kind) {
  DCHECK(LocalNavigationEnded(kind));
  // From the document's context, which goes nowhere once the Session has
  // forgotten the document.
  runner_->sender()->SendFromContext(
      window_->DocumentId(),
      EncodeAboutBlankNavigation(window_->DocumentId(), kNoDocument, kind,
                                 /*policy_count=*/0));
}

void PageFrame::DidCommitSameDocumentNavigation(const HistoryItem& item,
                                                FrameLoadType type) {
  if (IgnoresLeavingDocument()) {
    return;
  }
  // The traversal has committed, as Chrome's controller drops its pending
  // entry once it hears of the commit, so what its popstate listeners and
  // their microtasks ask counts from the entry it went to. A child frame's
  // goes through the top-level frame, which another frame's may follow in
  // the same traversal.
  committing_traversal_index_.reset();
  std::optional<size_t> traversed_index = Top().traversal_target_index_;
  // A traversal whose commit an intercepted navigate event held back goes to
  // the entry that it was for, and the frames' traversals that wait for it
  // follow from a later task, as Chrome's controller lets them go once it
  // hears of the commit.
  bool deferred_frames_follow = false;
  if (!parent_ && deferred_frame_traversals_) {
    if (type == FrameLoadType::kBackForward &&
        deferred_frame_traversals_->item_sequence_number ==
            item.item_sequence_number) {
      deferred_frames_follow = true;
      if (!traversed_index) {
        traversed_index =
            history().IndexOfId(deferred_frame_traversals_->entry_id);
      }
    } else {
      DropDeferredFrameTraversals(std::nullopt);
    }
  }
  // The document whose navigation the entry repeats, none for one that no
  // navigation's response made, such as the tab's initial about:blank, whose
  // entries no traversal goes to.
  // A frame's document that the Page made without the network has its own
  // record, which its entry holds, as a frame's response does.
  const FrameNavigationEntry* const current_entry =
      parent_ ? history().CurrentFrameEntry(id_) : nullptr;
  // The frame's first entry, as a fragment of its initial about:blank makes
  // it, names the record that the library made of its first document, as
  // EnsureHistoryNode() has the about:blank that it committed at once name it.
  const bool first_document_entry =
      parent_ && !current_entry && !committed_any_navigation_;
  const uint64_t document = current_ || replacement_has_record_ ||
                                    first_document_entry ||
                                    (current_entry && current_entry->record() ==
                                                          window_->DocumentId())
                                ? window_->DocumentId()
                                : kNoDocument;
  // The document's policy, Chrome's own where it has none, as the referrer of
  // a same-document commit goes with it.
  const FetchReferrerPolicy policy = window_->GetDocument().GetReferrerPolicy();
  const PageReferrerPolicy referrer_policy =
      policy == FetchReferrerPolicy::kDefault
          ? PageReferrerPolicy::kStrictOriginWhenCrossOrigin
          : ToPageReferrerPolicy(policy);
  if (parent_) {
    parent_->EnsureHistoryNode();
    history().DidCommitFrameSameDocumentNavigation(
        id_, HistoryParentId(), item, window_->GetDocument().GetOrigin(), type,
        document, referrer_policy, traversed_index,
        first_document_entry
            ? EntryLocalState(window_->GetDocument(), item.url,
                              first_document_request_, std::nullopt,
                              /*response_sandboxed=*/false)
            : EntryLocalState(window_->GetDocument(), item.url,
                              current_entry ? current_entry->local_state().get()
                                            : nullptr));
  } else {
    history().DidCommitSameDocumentNavigation(
        item, window_->GetDocument().GetOrigin(), type, document,
        referrer_policy, traversed_index);
  }
  Top().ReleaseRecords(document);
  // A new entry discards the pending one, which a later go() no longer counts
  // from, as Chrome's controller discards it.
  if (type == FrameLoadType::kStandard) {
    Top().pending_traversal_index_.reset();
  }
  Top().NotifyNavigationApiOfDisposedEntries();
  const std::string& spec = item.url.spec();
  // A URL too long for a frame stays the Page's, which no Chrome would have.
  if (spec.size() <= kMaxPayloadSize - 8) {
    runner_->send().Run(
        EncodeSameDocumentNavigation(window_->DocumentId(), spec));
  }
  // ContentFaviconDriver::DidFinishNavigation() of the top-level frame.
  if (!parent_) {
    DidNavigateWithinDocument(window_->GetDocument());
  }
  if (deferred_frames_follow) {
    PostHistoryTask(base::BindOnce(&PageFrame::RunDeferredFrameTraversals,
                                   weak_factory_.GetWeakPtr(),
                                   item.item_sequence_number));
  }
}

void PageFrame::TellOfLocalUrl(const GURL& url) {
  // Only a URL that is not the bare about:blank or about:srcdoc, which
  // message 70 names, such as about:blank?v=1, as an error page's is known.
  if (!(url.IsAboutBlank() && url != GURL(url::kAboutBlankURL)) &&
      !(url.IsAboutSrcdoc() && url != GURL(url::kAboutSrcdocURL))) {
    return;
  }
  const std::string& spec = url.spec();
  // A URL too long for a frame stays the Page's, which no Chrome would have.
  if (spec.size() <= kMaxPayloadSize - 8) {
    runner_->send().Run(
        EncodeSameDocumentNavigation(window_->DocumentId(), spec));
  }
}

void PageFrame::DidOpenDocument(const Window& opener) {
  runner_->send().Run(
      EncodeDocumentOpened(window_->DocumentId(), opener.DocumentId()));
}

void PageFrame::DidDropNavigation() {
  // FrameLoader::DidDropNavigation() and DidFinishNavigation(): the top-level
  // document that a navigation's start aborted before its load event, as
  // CancelProvisionalLoaderForNewNavigation() does, or whose parse a form's
  // submission's planning cancelled, has stopped loading for good, as Chrome's
  // browser hears DidStopLoading(), which the Session hears of as of the
  // document's load, unless it heard that before. One that still loads, as
  // one whose traversal, which Chrome's browser drives and drops, went to the
  // network, loads on to its load event. The frame's progress that an
  // intercepted navigation held while the dropped one waited completes now.
  CompleteNavigationProgress();
  if (parent_ || !window_ || !window_->HasDocument()) {
    return;
  }
  Document& document = window_->GetDocument();
  if (document.HasStoppedLoading() ||
      document.GetLoadEventProgress() ==
          Document::LoadEventProgress::kLoadEventNotRun) {
    return;
  }
  document.SetStoppedLoading();
  runner_->requests().SendLoaded(window_->DocumentId());
}

void PageFrame::DidAddContentSecurityPolicy(const Window& window,
                                            std::string_view content) {
  // PolicyContainerHost::AddContentSecurityPolicies(), as the Session keeps
  // each document's policies. A document that it never loaded has none there,
  // and one past what a message carries never gets there, a Known Gap.
  const uint64_t document = window.DocumentId();
  if (document == kNoDocument || content.size() > kMaxPayloadSize - 8) {
    return;
  }
  runner_->sender()->SendFromContext(document,
                                     EncodePolicyAdded(document, content));
}

void PageFrame::NotifyNavigationApiOfDisposedEntries() {
  // Each frame hears of the keys of its own entries, in the order of the
  // frames' IDs, from a later task, as RemovedEntriesTracker tells each
  // frame's renderer.
  for (auto& [frame_id, keys] : history().TakeRemovedKeys()) {
    PageFrame* const frame = frame_id == 0 ? this : FindFrame(frame_id);
    if (!frame || !frame->window_) {
      continue;
    }
    frame->PostHistoryTask(base::BindOnce(
        [](std::vector<std::u16string> keys) {
          Window::Current()
              .Navigation()
              ->DisposeEntriesForSessionHistoryRemoval(keys);
        },
        std::move(keys)));
  }
}

void PageFrame::DidUpdateCurrentHistoryItem(const HistoryItem& item) {
  if (leaving_ == Leaving::kUnloads) {
    return;
  }
  if (parent_) {
    history().UpdateCurrentFrameItem(id_, item);
  } else {
    history().UpdateCurrentItem(item);
  }
}

void PageFrame::DidSaveScrollState(const HistoryItem& item) {
  history().SetCurrentViewState(parent_ ? id_ : 0, item);
}

void PageFrame::DidChangeProtectUrlInNavigationApi(bool protect) {
  if (leaving_ == Leaving::kUnloads) {
    return;
  }
  history().SetCurrentProtectUrl(parent_ ? id_ : 0, protect);
}

HistoryCounts PageFrame::GetHistoryCounts() const {
  // The joint session history's, for every frame of the tab, as each of
  // Blink's frames reads its WebView's.
  return history().Counts();
}

size_t PageFrame::CurrentEntryIndex() const {
  // GetCurrentEntryIndex(): the pending entry, which a traversal that waits,
  // or one whose navigate event runs, goes to, or else the current one, of
  // the joint session history, which the top-level frame keeps.
  if (parent_) {
    return const_cast<PageFrame*>(this)->Top().CurrentEntryIndex();
  }
  if (pending_traversal_index_) {
    return *pending_traversal_index_;
  }
  if (committing_traversal_index_) {
    return *committing_traversal_index_;
  }
  // The entry of a frame's error page, which Chrome's browser has committed
  // as the document that it takes the place of unloads, where the commit
  // discards the pending entry.
  if (const std::optional<HistoryCounts> counts = UnloadingErrorPageCounts()) {
    return static_cast<size_t>(counts->index);
  }
  // The entry that the frames' traversals that wait for their responses go
  // to, until one of them, or any other navigation, commits.
  if (const std::optional<size_t> pending = history().pending_index();
      pending && WaitsToTraverseTo(*pending)) {
    return *pending;
  }
  return static_cast<size_t>(history().Counts().index);
}

std::optional<HistoryCounts> PageFrame::UnloadingErrorPageCounts() const {
  if (!unloading_error_page_) {
    return std::nullopt;
  }
  return history().CountsAfterFrameErrorPage(
      unloading_error_page_->frame_id, unloading_error_page_->type,
      unloading_error_page_->traversed_item_sequence_number,
      unloading_error_page_->traversed_index);
}

std::optional<size_t> PageFrame::UnloadingErrorPageNewEntryIndex() const {
  if (!unloading_error_page_ || !unloading_error_page_->new_entry_id) {
    return std::nullopt;
  }
  const size_t next = static_cast<size_t>(history().Counts().index) + 1;
  const std::optional<HistoryCounts> counts = UnloadingErrorPageCounts();
  if (!counts || static_cast<size_t>(counts->index) != next) {
    return std::nullopt;
  }
  return next;
}

PageFrame::EntryRange PageFrame::EntriesLeftByUnloadingErrorPage() const {
  const std::optional<size_t> new_entry = UnloadingErrorPageNewEntryIndex();
  if (!new_entry) {
    return {.first = 0, .end = static_cast<size_t>(history().Counts().length)};
  }
  return {.first = history().OldestDroppedByNewEntry(), .end = *new_entry};
}

uint64_t PageFrame::EntryIdAt(size_t index) const {
  // The error page's new entry, which its commit adds with the ID that the
  // session history keeps for it, so that a traversal to it goes to the
  // entry that the history is then at.
  if (UnloadingErrorPageNewEntryIndex() == index) {
    return unloading_error_page_->new_entry_id;
  }
  return history().IdAt(index);
}

bool PageFrame::WaitsToTraverseTo(size_t index) const {
  if (unload_traversal_index_ == index) {
    return true;
  }
  if (TraversalWaits()) {
    // An about:blank's or a srcdoc's keeps its index with its commit.
    const std::optional<size_t> waiting =
        pending_local_navigation_ && pending_local_navigation_->traversal_item
            ? pending_local_navigation_->traversed_index
            : traversal_index_;
    if (waiting == index) {
      return true;
    }
  }
  if (deferred_frame_traversals_ &&
      history().IndexOfId(deferred_frame_traversals_->entry_id) == index) {
    return true;
  }
  for (const std::unique_ptr<PageFrame>& child : children_) {
    if (child->WaitsToTraverseTo(index)) {
      return true;
    }
  }
  return false;
}

bool PageFrame::TraversalWaits() const {
  // Also while its beforeunload and navigate events run, as Chrome's browser
  // has started the traversal's request by then.
  return ((provisional_ || pending_local_url_answer_) && traversal_item_) ||
         (pending_local_navigation_ &&
          pending_local_navigation_->traversal_item) ||
         pinned_record_;
}

void PageFrame::NavigateBackForward(int offset) {
  // The joint session history moves, which only its top-level frame has
  // entries in so far, for this frame, which asked.
  Top().GoBackForward(offset, *this);
}

void PageFrame::GoBackForward(int offset, PageFrame& asker) {
  CHECK(!parent_);
  // Nothing traverses while a new document commits, as FrameLoader's
  // FrameNavigationDisabler has it while the old document's frames unload.
  if (!IsNavigationAllowed()) {
    return;
  }
  // As a navigation of a document that leaves, which Chrome's browser
  // evicts from its cache before it counts the offset.
  if (IgnoresLeavingDocument() || leaving_ == Leaving::kStays) {
    return;
  }
  // RenderFrameHostImpl::GoToEntryAtOffset(): ignored while a history
  // navigation waits, without the user's activation.
  if (TraversalWaits() && !asker.HasTransientUserActivation()) {
    return;
  }
  // GoToOffsetFromRenderer(): from the entry that a waiting traversal goes
  // to, or the current one, and nowhere past the entries, those that a
  // frame's error page that commits leaves of them too, whose new entry may
  // drop the oldest.
  const HistoryCounts counts =
      UnloadingErrorPageCounts().value_or(history().Counts());
  const int index = static_cast<int>(CurrentEntryIndex()) + offset;
  if (index < static_cast<int>(EntriesLeftByUnloadingErrorPage().first) ||
      index >= counts.length) {
    return;
  }
  const bool held = asker.SandboxedFromTop();
  // NavigateToExistingPendingEntry() stops the loading for the entry that the
  // history is at before it checks the sandbox, which the traversal's task
  // does again (GoToEntry()).
  if (held && index != counts.index &&
      !TraversalStaysWithin(asker, static_cast<size_t>(index))) {
    // GoToIndex() discards the pending entry before it asks.
    pending_traversal_index_.reset();
    history().SetPendingIndex(std::nullopt);
    return;
  }
  QueueTraversal(static_cast<size_t>(index), std::nullopt,
                 asker.weak_factory_.GetWeakPtr(), held);
}

void PageFrame::NavigateToNavigationApiKey(const std::u16string& key) {
  // RenderFrameHostImpl::NavigateToNavigationApiKey(): ignored while a
  // history navigation waits, without the user's activation.
  if (!Top().IsNavigationAllowed() || Top().IgnoresLeavingDocument() ||
      Top().leaving_ == Leaving::kStays ||
      (Top().TraversalWaits() && !HasTransientUserActivation())) {
    return;
  }
  // A child frame's key is among its own entries, and none of those that a
  // frame's error page's new entry prunes or drops, which Chrome's browser
  // has committed by then, as the document that it takes the place of
  // unloads.
  const EntryRange left = Top().EntriesLeftByUnloadingErrorPage();
  const std::optional<size_t> index =
      parent_ ? history().IndexOfFrameKey(id_, key, CurrentEntryIndex(),
                                          left.first, left.end)
              : history().IndexOfKey(key, CurrentEntryIndex(), left.first,
                                     left.end);
  const auto cancel = [&](Navigation::TraverseCancelledReason reason) {
    PostHistoryTask(base::BindOnce(
        [](std::u16string key, Navigation::TraverseCancelledReason reason) {
          Window::Current().Navigation()->TraverseCancelled(key, reason);
        },
        key, reason));
  };
  if (!index) {
    cancel(Navigation::TraverseCancelledReason::kNotFound);
    return;
  }
  const bool held = SandboxedFromTop();
  if (held && !Top().TraversalStaysWithin(*this, *index)) {
    // GoToIndex() discards the pending entry before it asks.
    Top().pending_traversal_index_.reset();
    history().SetPendingIndex(std::nullopt);
    cancel(Navigation::TraverseCancelledReason::kSandboxViolation);
    return;
  }
  Top().QueueTraversal(*index, key, weak_factory_.GetWeakPtr(), held);
}

void PageFrame::QueueTraversal(size_t index,
                               std::optional<std::u16string> key,
                               base::WeakPtr<PageFrame> asker,
                               bool held) {
  pending_traversal_index_ = index;
  ++waiting_traversals_;
  const bool user_gesture = asker && asker->HasTransientUserActivation();
  BrowserAnswer answer = AnswerInWindow(
      TaskType::kDOMManipulation,
      base::BindOnce(&PageFrame::GoToEntry, base::Unretained(this),
                     EntryIdAt(index), std::move(key), std::move(asker), held,
                     user_gesture, ++traversal_asks_));
  answer.is_traversal = true;
  browser_answers_.push_back(std::move(answer));
  // One task for the ask's way to Chrome's browser, and one for the answer's
  // way back, which that one posts: the answer comes behind the tasks that
  // wait now, hashchange among them, and behind those that they queue, such
  // as the one that ends a parse, as in Chrome (tests/test_page_history.py).
  EventLoop::Get()
      ->TaskRunner(TaskType::kDOMManipulation)
      ->PostTask(FROM_HERE, base::BindOnce(&PageFrame::TakeNextTraversal,
                                           weak_factory_.GetWeakPtr()));
}

void PageFrame::PostHistoryTask(base::OnceClosure task) {
  PostBrowserAnswer(
      AnswerInWindow(TaskType::kDOMManipulation, std::move(task)));
}

PageFrame::BrowserAnswer PageFrame::AnswerInWindow(TaskType type,
                                                   base::OnceClosure task) {
  return {type,
          base::BindOnce(
              &ScriptRunner::RunTask, base::Unretained(&*runner_),
              base::BindOnce(&PageFrame::RunInCurrentWindow,
                             weak_factory_.GetWeakPtr(), std::move(task)))};
}

void PageFrame::PostBrowserAnswer(BrowserAnswer answer) {
  // Chrome's browser takes what the page asks for in its order, as all of it
  // comes through one pipe. A change of the document's own URL, as
  // location.hash makes it, asks nothing and waits for nothing.
  if (PageFrame& top = Top(); !top.browser_answers_.empty()) {
    top.browser_answers_.push_back(std::move(answer));
    return;
  }
  EventLoop::Get()
      ->TaskRunner(answer.type)
      ->PostTask(FROM_HERE, std::move(answer.task));
}

bool PageFrame::QueueResponse(uint64_t number) {
  // The answers in the line run one after the other, each in a task of its own,
  // where Chrome's browser takes what the page asked for at once, before a
  // response that comes after it: a second back() finds the first one's load
  // waiting, however quick its response is.
  PageFrame& top = Top();
  if (top.browser_answers_.empty()) {
    return false;
  }
  top.browser_answers_.push_back(
      {TaskType::kInternalLoading,
       base::BindOnce(
           &ScriptRunner::RunTask, base::Unretained(&*runner_),
           base::BindOnce(&PageRequests::DeliverHeld,
                          base::Unretained(&runner_->requests()), number))});
  return true;
}

void PageFrame::TakeNextTraversal() {
  ++taken_traversals_;
  PostNextBrowserAnswer();
}

void PageFrame::PostNextBrowserAnswer() {
  if (browser_answers_.empty()) {
    return;
  }
  BrowserAnswer& next = browser_answers_.front();
  if (next.is_posted || (next.is_traversal && taken_traversals_ == 0)) {
    return;
  }
  next.is_posted = true;
  EventLoop::Get()->TaskRunner(next.type)->PostTask(
      FROM_HERE,
      base::BindOnce(&PageFrame::RunBrowserAnswer, weak_factory_.GetWeakPtr()));
}

void PageFrame::RunBrowserAnswer() {
  base::OnceClosure task = std::move(browser_answers_.front().task);
  if (browser_answers_.front().is_traversal) {
    --taken_traversals_;
  }
  browser_answers_.pop_front();
  const base::WeakPtr<PageFrame> self = weak_factory_.GetWeakPtr();
  std::move(task).Run();
  // The next one comes behind what this one queued, such as the hashchange of
  // a traversal.
  if (self) {
    PostNextBrowserAnswer();
  }
}

void PageFrame::RunInCurrentWindow(base::OnceClosure task) {
  // A frame that goes runs nothing more.
  if (detaching_ || context_.IsEmpty()) {
    return;
  }
  const v8::Context::Scope context_scope(context());
  std::move(task).Run();
}

void PageFrame::GoToEntry(uint64_t entry_id,
                          std::optional<std::u16string> key,
                          base::WeakPtr<PageFrame> asker,
                          bool held,
                          bool user_gesture,
                          uint64_t ask) {
  if (--waiting_traversals_ == 0) {
    pending_traversal_index_.reset();
  }
  const base::AutoReset<uint64_t> running(&running_traversal_ask_, ask);
  // ShouldIgnoreIncomingRendererRequest(): the browser takes a traversal
  // that the page asked for as it comes, and ignores it while one to another
  // document that an earlier ask started waits for its response, unless the
  // user's activation came with it.
  if (TraversalWaits() && !user_gesture) {
    return;
  }
  const std::optional<size_t> index = history().IndexOfId(entry_id);
  if (!index) {
    if (key && asker) {
      asker->CancelTraverseTo(*key);
    }
    return;
  }
  // NavigateToExistingPendingEntry(): a traversal to the entry that the
  // history is at navigates nothing, and stops every frame's loading, as
  // FrameTree::StopLoading() does (tests/test_page_history.py).
  if (*index == static_cast<size_t>(history().Counts().index)) {
    StopLoadingForTraversal();
    if (key && asker) {
      asker->CancelTraverseTo(*key);
    }
    return;
  }
  // A frame that its sandbox held to itself and the frames under it as it
  // asked still is: the traversal goes nowhere once the frame has gone, or
  // once it would navigate outside the frame, as after its parent made an
  // entry meanwhile, where Chrome's controller goes on with the loads that it
  // found as the ask came.
  if (held && (!asker || !TraversalStaysWithin(*asker, *index))) {
    history().SetPendingIndex(std::nullopt);
    if (key && asker) {
      asker->CancelTraverseTo(*key);
    }
    return;
  }
  // Chrome's controller discards the pending entry, and with it the frames'
  // traversals that wait for the top-level document's commit, while a frame's
  // traversal that waits for its response or its commit goes on, and moves
  // the history to its own entry as it commits, but for a frame that this
  // traversal navigates (BeginFrameTraversal()). Those of the frames under a
  // frame that goes to another document go as its document commits, as
  // FindFramesToNavigate() does not look below that frame.
  DropDeferredFrameTraversals(std::nullopt);
  const base::AutoReset<std::optional<size_t>> committing(
      &committing_traversal_index_, *index);
  const base::AutoReset<std::optional<size_t>> target(&traversal_target_index_,
                                                      *index);
  // The entry becomes the pending one, which the next go() counts from while
  // the loads that this traversal starts wait (GoToIndex()).
  history().SetPendingIndex(*index);
  // A traversal that went nowhere ends the traverseTo() that asked for it.
  if (!GoToIndex(*index)) {
    history().SetPendingIndex(std::nullopt);
    if (key && asker) {
      asker->CancelTraverseTo(*key);
    }
    return;
  }
  // Frames' traversals that wait for the top-level document's commit end it
  // if they go nowhere.
  if (deferred_frame_traversals_) {
    deferred_frame_traversals_->key = std::move(key);
    deferred_frame_traversals_->asker = std::move(asker);
  }
}

void PageFrame::CancelTraverseTo(std::u16string key) {
  if (detaching_ || context_.IsEmpty() || !window_) {
    return;
  }
  const v8::Context::Scope context_scope(context());
  window_->Navigation()->TraverseCancelled(
      key, Navigation::TraverseCancelledReason::kAbortedBeforeCommit);
}

bool PageFrame::SandboxedFromTop() const {
  return window_ && window_->HasDocument() &&
         window_->GetDocument().IsSandboxed(SandboxFlags::kTopNavigation);
}

bool PageFrame::TraversalStaysWithin(PageFrame& frame, size_t index) {
  CHECK(!parent_);
  if (&frame == this) {
    return true;
  }
  // FindFramesToNavigate()'s loads, of frames that are there, or else the
  // top-level frame's.
  const SessionHistory::FramesToNavigate frames = history().FramesToNavigateTo(
      index, [this](uint64_t id) { return ShownEntryOf(id); },
      [this](uint64_t id, const FrameNavigationEntry& entry) {
        return MakesDocumentAgain(id, entry);
      });
  if (frames.root) {
    return false;
  }
  bool any = false;
  for (const auto& [frame_id, entry] : frames.frames) {
    if (!FindFrame(frame_id)) {
      continue;
    }
    if (!frame.FindFrame(frame_id)) {
      return false;
    }
    any = true;
  }
  return any;
}

std::optional<SessionHistory::ShownEntry> PageFrame::ShownEntryOf(
    uint64_t frame_id) {
  CHECK(!parent_);
  PageFrame* const frame = frame_id == 0 ? this : FindFrame(frame_id);
  if (!frame) {
    return std::nullopt;
  }
  // A frame's error page, which Chrome's browser has committed as the
  // document that it takes the place of unloads.
  if (unloading_error_page_ && unloading_error_page_->frame_id == frame_id) {
    return unloading_error_page_->shown;
  }
  // The item that the frame's document is at, as the frame's last committed
  // entry is, which a frame's traversal that committed while the history was
  // elsewhere keeps apart from the current entry.
  if (frame->window_ && frame->window_->HasDocument()) {
    if (const HistoryItem* const item = frame->window_->CurrentHistoryItem()) {
      return SessionHistory::ShownEntry{
          .item_sequence_number = item->item_sequence_number,
          .document_sequence_number = item->document_sequence_number,
          .origin = frame->window_->GetDocument().GetOrigin()};
    }
  }
  // A frame whose window has no item: its entry in the current one.
  const FrameNavigationEntry* const entry =
      frame == this ? &history().CurrentRoot()
                    : history().CurrentFrameEntry(frame_id);
  if (!entry) {
    return std::nullopt;
  }
  return SessionHistory::ShownEntry{
      .item_sequence_number = entry->item().item_sequence_number,
      .document_sequence_number = entry->item().document_sequence_number,
      .origin = entry->origin()};
}

bool PageFrame::MakesDocumentAgain(uint64_t frame_id,
                                   const FrameNavigationEntry& entry) {
  const PageFrame* const frame = FindFrame(frame_id);
  return frame && !frame->committed_any_navigation_ &&
         MayMakeAgainLocally(entry);
}

bool PageFrame::GoToIndex(size_t index) {
  Window& window = Window::Current();
  const HistoryItem* const current = window.CurrentHistoryItem();
  if (!current || !window.HasContext()) {
    return false;
  }
  SessionHistory::FramesToNavigate frames = history().FramesToNavigateTo(
      index, [this](uint64_t id) { return ShownEntryOf(id); },
      [this](uint64_t id, const FrameNavigationEntry& entry) {
        return MakesDocumentAgain(id, entry);
      });
  bool started = false;
  if (frames.root) {
    const HistoryItem target = history().RootAt(index).item();
    if (target.document_sequence_number != current->document_sequence_number) {
      return BeginTraversal(history().RootAt(index), index);
    }
    // FrameTreeNode::TakeNavigationRequest(): within the document too, it
    // takes the place of the top-level frame's own navigation that began
    // before the page asked for it and has not committed, as Chrome for
    // Testing 157 stops one to another document (tests/test_page_history.py).
    if (target.item_sequence_number != current->item_sequence_number &&
        navigation_began_at_ask_ < running_traversal_ask_ &&
        HasProvisionalNavigation()) {
      CancelProvisionalNavigation();
    }
    // The document commits it, and the history hears of it then, and the
    // frames of the document that differ follow, as Chrome's controller holds
    // their traversals until the top-level one commits
    // (SubframeHistoryNavigationThrottle): a navigate listener that cancels
    // it cancels the whole traversal.
    if (!CommitSameDocumentHistoryNavigation(window, target)) {
      return false;
    }
    // A navigate listener that intercepted it with precommit handlers holds
    // the commit back, and the frames' traversals wait for it, or go nowhere
    // once the navigation aborts, as a handler that rejects aborts it.
    const HistoryItem* const now = window.CurrentHistoryItem();
    if (!now || now->item_sequence_number != target.item_sequence_number) {
      NavigateEvent* const event = window.Navigation()->OngoingNavigateEvent();
      if (event && !event->Signal()->Aborted()) {
        DeferredFrameTraversals deferred;
        deferred.item_sequence_number = target.item_sequence_number;
        deferred.entry_id = history().IdAt(index);
        deferred.frames = std::move(frames.frames);
        deferred.ask = running_traversal_ask_;
        deferred_frame_traversals_ = std::move(deferred);
        event->Signal()->AddAlgorithm(
            bindings::MakeGarbageCollected<ClosureAbortAlgorithm>(
                base::BindOnce(&PageFrame::DropDeferredFrameTraversals,
                               weak_factory_.GetWeakPtr(),
                               target.item_sequence_number)));
      }
      return true;
    }
    started = true;
  }
  // Each frame whose entry differs, as the controller navigates each, and
  // where none does, such as for the entry of a frame that is gone, a
  // traversal within the top-level document to its own entry, which moves
  // the history there, as the controller schedules a redundant one.
  if (BeginFrameTraversals(frames.frames, index)) {
    started = true;
  }
  if (!started) {
    history().SetCurrentIndex(index);
  }
  return true;
}

bool PageFrame::BeginFrameTraversals(
    const std::vector<std::pair<uint64_t, scoped_refptr<FrameNavigationEntry>>>&
        frames,
    size_t index) {
  bool started = false;
  for (const auto& [frame_id, entry] : frames) {
    PageFrame* const frame = FindFrame(frame_id);
    if (frame && frame != this && frame->BeginFrameTraversal(entry, index)) {
      started = true;
    }
  }
  return started;
}

void PageFrame::RunDeferredFrameTraversals(int64_t item_sequence_number) {
  if (!deferred_frame_traversals_ ||
      deferred_frame_traversals_->item_sequence_number !=
          item_sequence_number) {
    return;
  }
  DeferredFrameTraversals deferred =
      *std::exchange(deferred_frame_traversals_, std::nullopt);
  const std::optional<size_t> index = history().IndexOfId(deferred.entry_id);
  const base::AutoReset<std::optional<size_t>> committing(
      &committing_traversal_index_, index);
  const base::AutoReset<std::optional<size_t>> target(&traversal_target_index_,
                                                      index);
  const base::AutoReset<uint64_t> running(&running_traversal_ask_,
                                          deferred.ask);
  if ((!index || !BeginFrameTraversals(deferred.frames, *index)) &&
      deferred.key && deferred.asker) {
    deferred.asker->CancelTraverseTo(*deferred.key);
  }
}

void PageFrame::DropDeferredFrameTraversals(
    std::optional<int64_t> item_sequence_number) {
  if (!deferred_frame_traversals_ ||
      (item_sequence_number &&
       deferred_frame_traversals_->item_sequence_number !=
           *item_sequence_number)) {
    return;
  }
  DeferredFrameTraversals dropped =
      *std::exchange(deferred_frame_traversals_, std::nullopt);
  if (dropped.key && dropped.asker) {
    dropped.asker->CancelTraverseTo(*dropped.key);
  }
}

bool PageFrame::BeginFrameTraversal(scoped_refptr<FrameNavigationEntry> entry,
                                    size_t index) {
  if (detaching_ || !window_ || context_.IsEmpty()) {
    return false;
  }
  const v8::Context::Scope context_scope(context());
  Window& window = *window_;
  Document& document = window.GetDocument();
  // What the entry holds, before any listener can change the history, and the
  // origin that its document committed with, an error page's opaque one,
  // which its URL, the one that failed, does not say.
  const HistoryItem target = entry->item();
  const url::Origin target_origin = entry->origin();
  const HistoryItem* const current = window.CurrentHistoryItem();
  // An about:blank's, a data: URL's or a blob: URL's that the Page made, whose
  // record the Session keeps, which Chrome's browser commits again from what
  // the FrameNavigationEntry kept of its initiator. The document made again
  // shares the history bases of the record that the traversal names, so the
  // library lets a traversal from there on to the document's other entries
  // stay within it, at URLs that document.open() gave it too. An entry at
  // such a URL itself, which the document made again would not be at, goes
  // nowhere, below.
  const LocalDocumentState* const local_state = entry->local_state().get();
  const bool made_again_locally = MayMakeAgainLocally(*entry);
  // NavigationControllerImpl::FindFramesToNavigate(): within the document only
  // for an entry of its document sequence and of its origin, which one that a
  // traversal or a reload made again of another origin, such as an opaque one
  // that a sandbox gave it since, does not have, and in a frame that has
  // committed a navigation (DetermineActionForHistoryNavigation()): the
  // about:blank that a frame committed at once, which document.open() and a
  // navigation within it gave another entry, is made again for its own. An
  // entry of it at a URL that the about:blank made again would not be at,
  // which Chrome's browser loads as another document, stays within it, a
  // Known Gap.
  if (current &&
      target.document_sequence_number == current->document_sequence_number &&
      (target.item_sequence_number == current->item_sequence_number ||
       ((committed_any_navigation_ || !made_again_locally) &&
        target_origin.IsSameOriginWith(document.GetOrigin())))) {
    // The entry that the frame is at already, where a traversal that went
    // nowhere left it as the history moved on, which commits nothing: the
    // history moves there, as Chrome's controller does for a traversal that
    // changes no frame.
    if (target.item_sequence_number == current->item_sequence_number) {
      return false;
    }
    // FrameTreeNode::TakeNavigationRequest(): the traversal's navigation,
    // within the document too, takes the place of the frame's own that has
    // not committed, which it resets with ERR_ABORTED: a traversal, which an
    // earlier ask started, and any other if it began before the page asked
    // for this traversal.
    if (Traverses() ||
        (navigation_began_at_ask_ < Top().running_traversal_ask_ &&
         HasProvisionalNavigation())) {
      CancelProvisionalNavigation();
      CheckParentLoadSoon();
    }
    CommitSameDocumentHistoryNavigation(window, target);
    return true;
  }
  // FrameTreeNode::TakeNavigationRequest(): the traversal's navigation to
  // another document takes the place of the frame's traversal that waits as
  // the controller makes it, before the beforeunload listeners run, also
  // where it goes nowhere below.
  if (Traverses()) {
    CancelProvisionalNavigation();
    CheckParentLoadSoon();
  }
  // A srcdoc's, which Chrome's browser loads from the iframe's srcdoc as it is
  // now, with the policies that the parent and the csp attribute give it now,
  // as NavigationPolicyContainerBuilder::ComputeFinalPolicies() ignores the
  // entry's for about:srcdoc, and the base URL that the entry kept. One whose
  // document has an entry at a URL other than an about:srcdoc one, which
  // document.open() and a navigation within the document gave it, goes
  // nowhere, a Known Gap: the srcdoc's navigation names its parent, not the
  // entry's record, so the document made again has history bases of its own,
  // which would not let a traversal on to that entry stay within it.
  if (target.url.IsAboutSrcdoc()) {
    if (!MayLocalDocumentTakeEntries(history(), id_, target, target.url)) {
      return false;
    }
    return BeginSrcdocTraversal(std::move(entry), index);
  }
  if (made_again_locally) {
    return BeginLocalTraversal(std::move(entry), index);
  }
  // Another document, whose navigation the Session made, repeated as the
  // frame's, as Chrome's browser repeats the frame entry's.
  PageTraversalRequest traversal;
  traversal.record = entry->record();
  traversal.same_document_entry = entry->same_document_entry();
  traversal.referrer_policy = entry->referrer_policy();
  traversal.url = target.url.spec();
  // The Session repeats only a request that it made: an entry of a document
  // that the Page made, which document.open() and a navigation within the
  // document gave an entry at another URL, goes nowhere, where Chrome's
  // browser makes the document again or, for that entry, loads its URL, a
  // Known Gap.
  if (traversal.record == kNoDocument || local_state ||
      !target.url.SchemeIsHTTPOrHTTPS() ||
      traversal.url.size() > kMaxPayloadSize - kTraversalOverhead ||
      !IsNavigationAllowed() || IgnoresLeavingDocument() ||
      leaving_ == Leaving::kStays ||
      document.PageDismissalEventBeingDispatched()) {
    return false;
  }
  {
    // The Session keeps the record while the beforeunload listeners of the
    // document and of its frames run, as Chrome's request holds its
    // FrameNavigationEntry.
    const base::AutoReset<std::optional<uint64_t>> pinned(&pinned_record_,
                                                          traversal.record);
    if (!DispatchBeforeUnloadEvents(window) || !window.HasContext() ||
        detaching_) {
      return false;
    }
  }
  CancelProvisionalNavigation();
  provisional_ = std::make_unique<DocumentLoader>(runner_->requests(), *this);
  // A history navigation of the frame takes the csp attribute that it has
  // now, as any navigation does.
  provisional_request_ = NavigationRequest();
  provisional_request_.url = target.url;
  provisional_request_.upgraded_url = UpgradedByParent(target.url);
  provisional_->SetRequiredCsp(
      SetUpRequiredCsp(provisional_request_.upgraded_url.is_valid()
                           ? provisional_request_.upgraded_url
                           : target.url,
                       /*tells_parent=*/false));
  ++provisional_request_serial_;
  provisional_start_ = base::TimeTicks::Now();
  provisional_->SetNavigationStart(provisional_start_);
  provisional_sandbox_ = PendingSandboxFlags();
  provisional_container_policy_ = PendingContainerPolicy();
  provisional_credentialless_ = PendingCredentialless();
  provisional_cookie_writes_ = runner_->cookie_jar().cookie_writes();
  traversal_item_ = target;
  traversal_record_ = traversal.record;
  traversal_index_ = index;
  traversal_entry_ = std::move(entry);
  if (WithholdsDownloads(provisional_sandbox_) != sent_downloads_sandboxed_) {
    SendFrameAttributes(WithholdsDownloads(provisional_sandbox_));
  }
  provisional_->SetNumber(runner_->requests().StartTraversal(
      std::move(traversal), *provisional_, page_window().id(),
      FrameBrowsingInstance()));
  KeepNavigationNumber();
  MaybeDispatchNavigateEventForCrossDocumentTraversal(window, target,
                                                      target_origin);
  return true;
}

bool PageFrame::BeginSrcdocTraversal(scoped_refptr<FrameNavigationEntry> entry,
                                     size_t index) {
  Window& window = *window_;
  Document& document = window.GetDocument();
  Window* const parent_window = parent_->window_.Get();
  if (!parent_window || !parent_window->HasContext() ||
      !IsNavigationAllowed() || IgnoresLeavingDocument() ||
      leaving_ == Leaving::kStays ||
      document.PageDismissalEventBeingDispatched()) {
    return false;
  }
  if (!DispatchBeforeUnloadEvents(window) || !window.HasContext() ||
      detaching_ || !parent_window->HasContext()) {
    return false;
  }
  const HistoryItem target = entry->item();
  const url::Origin target_origin = entry->origin();
  const NavigationRequest request =
      ParentStartedRequest(*parent_window, target.url);
  CancelLocalNavigation();
  BeginLocalDocumentNavigation(request, entry, index);
  MaybeDispatchNavigateEventForCrossDocumentTraversal(window, target,
                                                      target_origin);
  return true;
}

bool PageFrame::BeginLocalTraversal(scoped_refptr<FrameNavigationEntry> entry,
                                    size_t index) {
  Window& window = *window_;
  Document& document = window.GetDocument();
  const HistoryItem target = entry->item();
  const url::Origin target_origin = entry->origin();
  if (target.url.spec().size() > kMaxPayloadSize - kLocalTraversalOverhead ||
      !IsNavigationAllowed() || IgnoresLeavingDocument() ||
      leaving_ == Leaving::kStays ||
      document.PageDismissalEventBeingDispatched()) {
    return false;
  }
  {
    // The Session keeps the record while the beforeunload listeners of the
    // document and of its frames run, as Chrome's request holds its
    // FrameNavigationEntry.
    const base::AutoReset<std::optional<uint64_t>> pinned(&pinned_record_,
                                                          entry->record());
    if (!DispatchBeforeUnloadEvents(window) || !window.HasContext() ||
        detaching_) {
      return false;
    }
  }
  // The navigation's request as it started, with what it took of an
  // initiator that may be gone, which the record names in its place.
  NavigationRequest request = *entry->local_state()->request();
  request.url = target.url;
  request.initiator = entry->record();
  CancelLocalNavigation();
  if (target.url.IsAboutBlank()) {
    BeginLocalDocumentNavigation(request, entry, index);
  } else {
    const LocalTraversal traversal{.entry = entry, .index = index};
    if (target.url.SchemeIsBlob()) {
      BeginBlobUrlNavigation(request, &traversal);
    } else {
      BeginDataUrlNavigation(request, &traversal);
    }
  }
  MaybeDispatchNavigateEventForCrossDocumentTraversal(window, target,
                                                      target_origin);
  return true;
}

void PageFrame::SendLocalTraversal(const FrameNavigationEntry& entry,
                                   base::OnceClosure commit) {
  DCHECK(!local_traversal_answer_);
  local_traversal_answer_ =
      std::make_unique<LocalTraversalAnswer>(*this, std::move(commit));
  local_traversal_answer_->set_number(runner_->requests().StartLocalTraversal(
      window_->DocumentId(), entry.record(), entry.item().url.spec(),
      *local_traversal_answer_));
}

void PageFrame::OnLocalTraversalAnswered(int net_error) {
  std::unique_ptr<LocalTraversalAnswer> answer =
      std::move(local_traversal_answer_);
  base::OnceClosure commit = answer->TakeCommit();
  // The client is on the stack below this, so it goes from a later task.
  base::SequencedTaskRunner::GetCurrentDefault()->DeleteSoon(FROM_HERE,
                                                             std::move(answer));
  if (net_error == kNetOk) {
    std::move(commit).Run();
    return;
  }
  // The Session let the entry's record go, though the Page holds it, and the
  // traversal goes nowhere, as one through the Session to such a record
  // does, with nothing of it for the Session to forget.
  if (pending_local_url_answer_) {
    pending_local_url_answer_.reset();
    provisional_request_ = NavigationRequest();
    ++provisional_request_serial_;
  }
  pending_local_navigation_.reset();
  traversal_entry_.reset();
  traversal_item_.reset();
  traversal_record_.reset();
  traversal_index_.reset();
  if (!window_) {
    return;
  }
  const v8::Context::Scope context_scope(context());
  DidDropNavigation();
  LetParentCheckCompleted();
}

void PageFrame::CancelLocalTraversalAnswer() {
  if (!local_traversal_answer_) {
    return;
  }
  runner_->requests().Cancel(local_traversal_answer_->number());
  local_traversal_answer_.reset();
}

void PageFrame::KeepLocalTraversal(const LocalTraversal& traversal) {
  traversal_item_ = traversal.entry->item();
  traversal_index_ = traversal.index;
  traversal_record_ = traversal.entry->record();
  traversal_entry_ = traversal.entry;
}

PageFrame::TraversedEntry PageFrame::TakeTraversalEntry() {
  TraversedEntry traversed;
  // Only a frame's traversal has an entry, and a top-level blob: URL's keeps
  // what it went to for its own end.
  if (!traversal_entry_) {
    return traversed;
  }
  if (traversal_item_ && traversal_entry_->item().item_sequence_number ==
                             traversal_item_->item_sequence_number) {
    traversed.entry = traversal_entry_;
    traversed.index = traversal_index_;
  }
  traversal_entry_.reset();
  traversal_item_.reset();
  traversal_record_.reset();
  traversal_index_.reset();
  return traversed;
}

PageFrame* PageFrame::FindFrame(uint64_t id) {
  if (id_ == id) {
    return this;
  }
  for (const std::unique_ptr<PageFrame>& child : children_) {
    if (PageFrame* const found = child->FindFrame(id)) {
      return found;
    }
  }
  return nullptr;
}

PageFrame* PageFrame::FindFrameOfDocument(uint64_t document) {
  if (window_ && window_->DocumentId() == document) {
    return this;
  }
  for (const std::unique_ptr<PageFrame>& child : children_) {
    if (PageFrame* const found = child->FindFrameOfDocument(document)) {
      return found;
    }
  }
  return nullptr;
}

bool PageFrame::MixedContentFound(const PageMixedContent& found,
                                  const Window& mixed_content) {
  // The frame numbers its navigations in the order it starts them, and the
  // Session names one only before its end.
  if (!std::ranges::binary_search(navigation_numbers_, found.navigation) ||
      !runner_->requests().IsOpen(found.navigation)) {
    return false;
  }
  if (!provisional_ || provisional_->number() != found.navigation) {
    return true;
  }
  // The request context that Chrome's browser names: a traversal's LOCATION,
  // as NavigationRequest::Create() gives a navigation that the browser
  // starts, a POST's too, and one that a document of another process asks
  // the browser for, a form's too, and for one that the frame's process
  // started, Blink's of its navigation's type: a form's FORM, its POST's
  // reload's too, a link's HYPERLINK, a reload's INTERNAL, and any other's
  // IFRAME, as a location change's LOCATION becomes.
  // Upstream: content/browser/renderer_host/navigation_request.cc
  // Upstream: third_party/blink/renderer/core/loader/frame_loader.cc
  std::string_view context = "frame";
  if (traversal_item_ || provisional_request_.from_another_process) {
    context = "resource";
  } else if (provisional_request_.form_submission) {
    context = "form action";
  } else if (provisional_request_.hyperlink || provisional_request_.reload) {
    context = "resource";
  }
  // GetRedirectChain()[0]: a client redirect's chain starts at the URL of
  // the frame's document as it began, not at the request's first URL.
  // Upstream: content/browser/renderer_host/navigation_request.cc
  const GURL url_before_redirects =
      provisional_request_.client_redirect_url.value_or(
          GURL(found.url_before_redirects));
  MixedContentChecker::MixedContentFound(*window_, mixed_content,
                                         GURL(found.mixed_content_document_url),
                                         GURL(found.mixed_content_url), context,
                                         found.allowed, url_before_redirects);
  return true;
}

uint64_t PageFrame::HistoryParentId() const {
  return parent_ && parent_->parent_ ? parent_->id_ : 0;
}

void PageFrame::EnsureHistoryNode() {
  if (!parent_ || history().CurrentFrameEntry(id_) || !window_) {
    return;
  }
  parent_->EnsureHistoryNode();
  // The entry of a document that came without a navigation of the session
  // history's, such as an about:blank that commits at once, as Chrome's
  // controller takes one for a frame that holds a frame. The frame's first
  // document's names the record that the library made of it.
  if (const HistoryItem* const item = window_->CurrentHistoryItem()) {
    const bool first_document = !committed_any_navigation_;
    history().DidCommitFrameNavigation(
        id_, HistoryParentId(), *item, window_->GetSecurityOrigin(),
        FrameLoadType::kReplaceCurrentItem,
        first_document ? window_->DocumentId() : kNoDocument,
        /*traversed_item_sequence_number=*/0, std::nullopt,
        /*from_initial_empty_document=*/false, item->url,
        EntryLocalState(window_->GetDocument(), item->url,
                        first_document ? first_document_request_ : std::nullopt,
                        std::nullopt, /*response_sandboxed=*/false));
  }
}

void PageFrame::StopLoadingForTraversal() {
  CHECK(!parent_);
  // DiscardNonCommittedEntries(): the pending entry goes, with the frames'
  // traversals that wait for the top-level document's commit.
  history().SetPendingIndex(std::nullopt);
  DropDeferredFrameTraversals(std::nullopt);
  // FrameTreeNode::StopLoading() for each frame, then the top-level frame's
  // renderer stops as window.stop() stops it, with the frames in its process:
  // their documents' loading, their navigations that Blink's FrameLoader
  // starts, and the Navigation API's navigations, which end with
  // navigateerror, the frames' traversals too.
  ResetNavigations();
  StopAllLoaders(/*reopens=*/false);
}

void PageFrame::ResetNavigations() {
  // The frame's navigation that has not committed ends with ERR_ABORTED, as
  // FrameTreeNode::StopLoading() resets its request: a traversal, an
  // about:blank's or a srcdoc's that waits for the Session's answer or for
  // its task too, but for one that began after the page asked for the
  // traversal, which Chrome's browser has not heard of yet.
  if (Traverses() ||
      (navigation_began_at_ask_ < Top().running_traversal_ask_ &&
       HasProvisionalNavigation())) {
    CancelProvisionalNavigation();
    CheckParentLoadSoon();
  }
  for (const std::unique_ptr<PageFrame>& child : children_) {
    child->ResetNavigations();
  }
}

void PageFrame::CollectTraversalRecords(std::set<uint64_t>& records) const {
  for (const std::optional<uint64_t>& record :
       {traversal_record_, pinned_record_, failed_traversal_record_}) {
    if (record) {
      records.insert(*record);
    }
  }
  // The error page of a traversal that failed, which the history may give
  // the record to once it commits.
  if (pending_local_navigation_ && pending_local_navigation_->traversed_entry) {
    records.insert(pending_local_navigation_->traversed_entry->record());
  }
  // The first document of a frame that shows it, whose entry may come to name
  // it, once the frame has its document.
  if (parent_ && !committed_any_navigation_ && window_ &&
      window_->DocumentId() != kNoDocument) {
    records.insert(window_->DocumentId());
  }
  for (const std::unique_ptr<PageFrame>& child : children_) {
    child->CollectTraversalRecords(records);
  }
}

bool PageFrame::BeginTraversal(const FrameNavigationEntry& entry,
                               size_t index) {
  // What the entry holds, before any listener can change the history.
  const HistoryItem target = entry.item();
  PageTraversalRequest traversal;
  traversal.record = entry.record();
  traversal.same_document_entry = entry.same_document_entry();
  traversal.referrer_policy = entry.referrer_policy();
  traversal.url = target.url.spec();
  // The tab's initial entry holds no navigation, and no traversal goes there,
  // nor to a URL that a Page message cannot carry, which no Chrome would have.
  if (traversal.record == kNoDocument ||
      traversal.url.size() > kMaxPayloadSize - kTraversalOverhead) {
    return false;
  }
  // The Session keeps the record while the traversal needs it, though a
  // listener's new entry prunes the entry meanwhile, or starts a navigation,
  // as Chrome's request holds its FrameNavigationEntry.
  const base::AutoReset<std::optional<uint64_t>> pinned(&pinned_record_,
                                                        traversal.record);
  Window& window = Window::Current();
  Document& document = window.GetDocument();
  if (document.PageDismissalEventBeingDispatched()) {
    return false;
  }
  // Navigator::Navigate(): the browser runs the document's beforeunload
  // first.
  bool did_allow_navigation = false;
  if (!document.DispatchBeforeUnloadEvent(did_allow_navigation) ||
      !window.HasContext()) {
    return false;
  }
  // MaybeDispatchNavigateEventForCrossDocumentTraversal(): for an entry of
  // the document's origin only, once the request has started, as Chrome's
  // browser tells the renderer of the traversal without waiting for it.
  const auto dispatch_navigate_event = [&window, &document, &target] {
    if (document.GetOrigin().IsSameOriginWith(
            url::Origin::Create(target.url))) {
      Navigation::NavigateParams params;
      params.url = target.url;
      params.load_type = FrameLoadType::kBackForward;
      params.destination_item = &target;
      params.cross_document = true;
      window.Navigation()->DispatchNavigateEvent(params);
    }
  };
  // Chrome's back/forward cache keeps only a document of an HTTP or HTTPS
  // URL, so the entry of a blob: URL's document repeats its navigation, which
  // the Page answers from the Blob that the URL names now, of the current
  // document's origin, or which fails with ERR_FILE_NOT_FOUND. Its document
  // has no referrer, and a document of another origin finds no Blob, Known
  // Gaps.
  if (target.url.SchemeIsBlob()) {
    NavigationRequest request;
    request.url = target.url;
    request.referrer_policy = FetchReferrerPolicy::kNoReferrer;
    request.initiator = window.DocumentId();
    request.initiator_origin = window.GetSecurityOrigin();
    request.initiator_url = GURL(document.UrlForBinding());
    request.initiator_referrer_policy = document.GetReferrerPolicy();
    request.initiator_content_security_policies =
        document.GetContentSecurityPolicy()->GetParsedPolicies();
    request.initiator_embedder_policy_isolates =
        document.EmbedderPolicyIsolates();
    request.initiator_isolated_by_document_policy =
        window.IsolatedByDocumentPolicy();
    request.initiator_coop_suppresses_openers =
        PolicyContainerCoopSuppressesOpeners(window);
    if (!BeginBlobUrlNavigation(request, /*traversal=*/nullptr)) {
      return false;
    }
    traversal_item_ = target;
    traversal_index_ = index;
    traversal_record_ = traversal.record;
    traversal_browsing_instance_ = BrowsingInstanceOf(traversal.record);
    traversal_start_ = provisional_start_;
    // EvictFramesInRelatedSiteInstances(): the pages whose browsing instance
    // the traversal goes into, as no stored document restores the entry.
    EvictBrowsingInstance(traversal_browsing_instance_);
    dispatch_navigate_event();
    return true;
  }
  // It takes the place of a navigation that waits, which ends with
  // ERR_ABORTED, a data: or blob: URL's that waits for its answer too. The
  // document keeps loading until the response commits, as Chrome's browser
  // tells its renderer nothing of the traversal till then.
  CancelProvisionalNavigation();
  provisional_ = std::make_unique<DocumentLoader>(runner_->requests(), *this);
  provisional_request_ = NavigationRequest();
  provisional_request_.url = target.url;
  provisional_start_ = base::TimeTicks::Now();
  provisional_cookie_writes_ = runner_->cookie_jar().cookie_writes();
  traversal_item_ = target;
  traversal_index_ = index;
  traversal_record_ = traversal.record;
  traversal_browsing_instance_ = BrowsingInstanceOf(traversal.record);
  traversal_start_ = provisional_start_;
  EndRestore();
  // The entry that a stored document was stored at restores it, if the
  // Session agrees, and another entry of its document evicts it, as Chrome
  // evicts a page whose browsing instance a traversal goes to.
  StoredDocument* stored = FindStoredDocument(target.item_sequence_number);
  // It comes back, or goes as the traversal ends otherwise, unless a request
  // for one of its locks has just taken it, from whichever thread.
  if (stored) {
    if (LockManager* const locks = stored->window->GetLockManagerIfExists();
        locks && !locks->Reactivate(*stored->lock_stay)) {
      stored = nullptr;
    }
  }
  if (stored) {
    traversal.stored_document = stored->document;
    restore_document_ = stored->document;
  } else {
    // EvictFramesInRelatedSiteInstances(): the pages whose browsing instance
    // the traversal goes into, this one's entry among them.
    EvictBrowsingInstance(traversal_browsing_instance_);
  }
  provisional_->SetNumber(runner_->requests().StartTraversal(
      std::move(traversal), *provisional_, page_window().id(),
      FrameBrowsingInstance()));
  KeepNavigationNumber();
  dispatch_navigate_event();
  return true;
}

void PageFrame::ReleaseRecordsSoon() {
  if (release_records_soon_) {
    return;
  }
  release_records_soon_ = true;
  base::SequencedTaskRunner::GetCurrentDefault()->PostTask(
      FROM_HERE, base::BindOnce(&PageFrame::ReleaseRecordsOfRemovedFrames,
                                weak_factory_.GetWeakPtr()));
}

void PageFrame::ReleaseRecordsOfRemovedFrames() {
  if (!release_records_soon_) {
    return;
  }
  release_records_soon_ = false;
  ReleaseRecords(kNoDocument);
}

void PageFrame::ReleaseRecords(uint64_t live_document) {
  // The Session forgot the records of a window that has closed.
  if (!parent_ && going_) {
    return;
  }
  std::set<uint64_t> held = history().RecordsHeld();
  if (live_document != kNoDocument) {
    held.insert(live_document);
  }
  CollectTraversalRecords(held);
  // A document that a frame shows keeps the record that it holds, as the
  // frame's last committed entry keeps Chrome's FrameNavigationEntry, also
  // once no entry holds it, as after the frame's traversal that committed
  // while the history was elsewhere, whose same-document entries name it.
  const auto keep_shown = [this, &held](const PageFrame& frame,
                                        const auto& self) -> void {
    if (frame.window_ && held_records_.contains(frame.window_->DocumentId())) {
      held.insert(frame.window_->DocumentId());
    }
    for (const std::unique_ptr<PageFrame>& child : frame.children_) {
      self(*child, self);
    }
  };
  keep_shown(Top(), keep_shown);
  // A stored document's own, which no entry may hold though one restores it,
  // repeats its navigation for the entries that it makes once it is back.
  for (const std::unique_ptr<StoredDocument>& stored : stored_documents_) {
    held.insert(stored->document);
  }
  std::vector<uint64_t> released;
  for (const uint64_t record : held_records_) {
    if (!held.contains(record)) {
      // The library ends the Page for a release of no document.
      DCHECK(record != kNoDocument);
      released.push_back(record);
    }
  }
  std::erase_if(browsing_instances_, [&held](const auto& entry) {
    return !held.contains(entry.first);
  });
  // The current browsing instance of each window, and those that a commit or
  // a traversal may go into next, keep theirs too.
  held_records_ = std::move(held);
  runner_->KeepLiveOriginAgentClusters();
  if (!released.empty()) {
    runner_->send().Run(EncodeRecordsReleased(released));
  }
}

NavigationRateLimiter& PageFrame::GetNavigationRateLimiter() {
  return navigation_rate_limiter_;
}

SessionHistory& PageFrame::history() const {
  const PageFrame* top = this;
  while (top->parent_) {
    top = top->parent_;
  }
  return top->page_window_->history();
}

PageFrame& PageFrame::Top() {
  PageFrame* top = this;
  while (top->parent_) {
    top = top->parent_;
  }
  return *top;
}

bool PageFrame::HasProvisionalNavigation() const {
  // A srcdoc, an about:blank, a data: or a blob: URL that waits to commit,
  // or to end as a download, is the browser's navigation that FrameLoader's
  // client navigation stands for, but for a traversal.
  return !Traverses() &&
         (provisional_ != nullptr || pending_local_navigation_ != nullptr ||
          pending_local_url_answer_ != nullptr);
}

void PageFrame::CancelClientNavigation() {
  if (!window_ || !HasProvisionalNavigation()) {
    return;
  }
  // The navigateerror listeners may take the frame away, or start another
  // navigation of it.
  const base::WeakPtr<PageFrame> self = weak_factory_.GetWeakPtr();
  {
    const v8::Context::Scope context_scope(context());
    window_->Navigation()->InformAboutCanceledNavigation();
  }
  if (!self || detaching_ || Traverses()) {
    return;
  }
  CancelProvisionalNavigation();
}

bool PageFrame::Traverses() const {
  return traversal_item_.has_value() ||
         (pending_local_navigation_ &&
          (pending_local_navigation_->traversed_entry ||
           pending_local_navigation_->traversal_item));
}

void PageFrame::StopAllLoaders(bool reopens) {
  // FrameLoader::StopAllLoaders(): nothing while the frame may not navigate,
  // or while its document dispatches a page dismissal event, and no navigation
  // of it starts meanwhile.
  if (!window_ || !window_->HasDocument() || !IsNavigationAllowed() ||
      window_->GetDocument().PageDismissalEventBeingDispatched()) {
    return;
  }
  const FrameNavigationDisabler navigation_disabler(*this);
  // Each child's first, of those in this frame's process, as Blink reaches
  // only its local frames, and not what is under a remote one.
  const RendererProcess process = window_->Process();
  std::vector<base::WeakPtr<PageFrame>> children;
  for (const std::unique_ptr<PageFrame>& child : children_) {
    if (child->window_ && IsInSameProcess(child->window_->Process(), process)) {
      children.push_back(child->weak_factory_.GetWeakPtr());
    }
  }
  for (const base::WeakPtr<PageFrame>& child : children) {
    if (child) {
      child->StopAllLoaders(reopens);
    }
  }
  if (detaching_ || !window_ || !window_->HasDocument()) {
    return;
  }
  const base::WeakPtr<PageFrame> self = weak_factory_.GetWeakPtr();
  {
    const v8::Context::Scope context_scope(context());
    // The parse stops, with no DOMContentLoaded, load or pageshow after it,
    // and the javascript: URLs that wait go; its readystatechange listener
    // may take the frame away. For window.stop(), the top-level document
    // whose load event has not run has then stopped loading, which the
    // Session hears of as its load, so that the caller waits no more, as
    // Chrome's browser hears DidStopLoading(), with no favicon, while a
    // document that document.open() opens loads anew.
    const bool load_waits = window_->GetDocument().GetLoadEventProgress() ==
                            Document::LoadEventProgress::kLoadEventNotRun;
    window_->GetDocument().CancelParsing();
    if (!self || detaching_ || !window_) {
      return;
    }
    if (!reopens && load_waits && !parent_) {
      window_->GetDocument().SetStoppedLoading();
      runner_->requests().SendLoaded(window_->DocumentId());
    }
    if (!self || detaching_ || !window_) {
      return;
    }
    window_->Navigation()->InformAboutCanceledNavigation();
    if (!self || detaching_ || !window_) {
      return;
    }
    // DocumentLoader::StopLoading(): the document's fetches fail, those of
    // now alone, so that one that a client starts as it hears of the stop
    // goes on, whatever its URL: its resources' first, those that wait for
    // their turn among them, so that none starts as the others end, then the
    // rest, and those that the Page answers itself, and the loader stops
    // reading its body.
    std::map<uint64_t, base::OnceClosure> local_fetches =
        window_->TakeStopLoadingCallbacks();
    const std::vector<uint64_t> requests =
        fetcher_ ? fetcher_->OpenRequests() : std::vector<uint64_t>();
    if (ResourceFetcher* const resources =
            window_->GetDocument().ExistingFetcher()) {
      resources->StopFetching();
    }
    if (!self || detaching_ || !window_) {
      return;
    }
    if (fetcher_) {
      fetcher_->StopForWindow(requests);
    }
    if (!self || detaching_ || !window_) {
      return;
    }
    window_->RunStopLoadingForWindow(std::move(local_fetches));
    if (!self || detaching_ || !window_) {
      return;
    }
  }
  if (current_) {
    current_->StopLoading();
  }
  // CancelClientNavigation(): the navigation that the frame started and that
  // waits ends with ERR_ABORTED, a local one with no document, while a
  // traversal, which Chrome's browser drives, goes on.
  if (!Traverses()) {
    CancelProvisionalNavigation();
  }
  // The navigation that a form's submission planned does not start.
  if (window_) {
    window_->CancelFormSubmission();
  }
  // DidFinishNavigation(): the frame's progress completes, and the parent
  // checks at once whether it has loaded.
  CompleteNavigationProgress();
  LetParentCheckCompleted();
}

void PageFrame::StopLoaderAndNavigations() {
  if (current_) {
    current_->StopLoading();
  }
  CancelProvisionalNavigation();
  CancelLocalNavigation();
}

void PageFrame::CancelProvisionalNavigation() {
  // A data: or blob: URL that waits for its task, or for the Session's
  // answer to its traversal, ends with no document, and its request goes
  // with it, which holds the URL.
  if (pending_local_url_answer_) {
    CancelLocalTraversalAnswer();
    pending_local_url_answer_.reset();
    provisional_request_ = NavigationRequest();
    ++provisional_request_serial_;
    EndLocalNavigation();
  }
  if (provisional_) {
    if (!provisional_->answered_by_page()) {
      runner_->requests().Cancel(provisional_->number());
    }
    provisional_.reset();
    provisional_request_.post_body.reset();
  }
  traversal_item_.reset();
  traversal_index_.reset();
  traversal_record_.reset();
  EndRestore();
  CancelLocalNavigation();
}

void PageFrame::CancelLocalNavigation() {
  if (!pending_local_navigation_) {
    return;
  }
  // One that waits for the Session's answer to its traversal too.
  CancelLocalTraversalAnswer();
  // An about:blank or a srcdoc that the Session took its initiator's or its
  // parent's state for ends with no document.
  if (pending_local_navigation_->committed.source ==
          PageDocumentSource::kAboutBlank ||
      pending_local_navigation_->committed.source ==
          PageDocumentSource::kSrcdoc) {
    EndLocalNavigation();
  }
  pending_local_navigation_.reset();
  CheckParentLoadSoon();
}

Document* PageFrame::CommitNavigation(
    DocumentLoader& loader,
    const GURL& url,
    base::TimeTicks navigation_start,
    const PageConnection& connection,
    PageCrossOriginIsolation isolation,
    const PermissionsPolicyHeaders& policy_headers,
    OriginAgentClusterValue origin_agent_cluster,
    const std::optional<std::u16string>& xml_content_type) {
  std::unique_ptr<DocumentLoader> committing = Take(loader);
  CancelOwnerLazyLoad();
  Document& old_document = Window::Current().GetDocument();
  // Chrome's browser takes the synchronous about:blank as the initial one
  // until document.open() runs.
  const bool old_document_was_initial =
      old_document.IsInitialOrSynchronousAboutBlank() &&
      !old_document.WasOpened();
  // The loader of the Page's opening navigation, which the library started,
  // and not one of a data: URL, which the Page answered itself.
  const bool opening = !committing->answered_by_page() &&
                       committing->number() == kNavigationRequest;
  // The entry that a traversal goes to, which the commit takes before any
  // listener runs.
  std::optional<HistoryItem> traversal_target;
  if (!opening) {
    traversal_target = std::exchange(traversal_item_, std::nullopt);
    traversal_entry_.reset();
  }
  const bool traversal = traversal_target.has_value();
  const base::AutoReset<std::optional<size_t>> unload_traversal(
      &unload_traversal_index_, traversal ? traversal_index_ : std::nullopt);
  // How the navigation goes in the session history, and the entry it comes
  // from.
  const FrameLoadType type =
      traversal ? FrameLoadType::kBackForward : LoadTypeOf(opening);
  pending_traversal_index_.reset();
  const HistoryItem* const old_item = Window::Current().CurrentHistoryItem();
  std::optional<HistoryItem> old_history_item =
      old_item ? std::optional<HistoryItem>(*old_item) : std::nullopt;
  // A traversal that may have restored a stored document has a response
  // instead, as the Session would not restore it: the document goes.
  EndRestore();
  // The next document's browsing instance: a traversal's entry's, a new one
  // where the browser swaps proactively, and otherwise the current one's.
  const bool proactive_swap =
      !traversal && SwapsBrowsingInstance(old_document, type, url);
  uint64_t next_browsing_instance =
      traversal        ? traversal_browsing_instance_
      : proactive_swap ? runner_->groups().NewBrowsingInstance()
                       : browsing_instance_;
  // A new one too where the response's Cross-Origin-Opener-Policy, or that of
  // a redirect before it, takes the window into a browsing context group of
  // its own, as the Session said (BrowsingContextGroupSwap::kCoopSwap).
  const bool coop_swap = !parent_ && committing->coop_swap();
  if (coop_swap && next_browsing_instance == browsing_instance_) {
    next_browsing_instance = runner_->groups().NewBrowsingInstance();
  }
  // What Chrome's browser keeps of the response's origin and decides of the
  // next document's agent cluster as the response starts, while the old
  // document is still there, of the origin that it commits with
  // (GetOriginToCommit()): a data: URL's, which its initiator's makes, or one
  // that a sandbox makes opaque, the iframe's or that of the document's
  // policies.
  const uint64_t agent_browsing_instance =
      parent_ ? Top().browsing_instance_ : next_browsing_instance;
  RegisterOriginAgentClusterResponse(url, origin_agent_cluster,
                                     agent_browsing_instance);
  const SandboxFlags committing_sandbox =
      SandboxToCommit(provisional_sandbox_,
                      committing->content_security_policies());
  const url::Origin committing_origin = SandboxedOrigin(
      parent_ && url.SchemeIs(url::kDataScheme)
          ? url::Origin::Resolve(url, provisional_request_.initiator_origin)
          : url::Origin::Create(url),
      committing_sandbox);
  const OriginAgentClusterIsolation agent_cluster = DecideOriginAgentCluster(
      committing_origin, origin_agent_cluster, agent_browsing_instance);
  const bool may_store = CanStoreDocument(old_document, next_browsing_instance);
  // The next document's process, as CommitDocument() gives it a window, which
  // Chrome commits it in as the response starts.
  const RendererProcess next_process{
      committing_origin, IsOriginSandboxed(committing_sandbox),
      IsolatesByDocumentPolicy(isolation), agent_cluster.origin_keyed_process};
  // A document that the back/forward cache takes has pagehide, persisted,
  // and visibilitychange in place of its unload events, as Chrome's renderer
  // dispatches them for the old page as the new one commits, and keeps
  // loading. What its listeners do to its URL and entries is its entry's,
  // until the browser has it in the cache, where it freezes.
  const bool store =
      may_store &&
      LeaveForBackForwardCache(
          old_document, next_browsing_instance, Leaving::kStays,
          // The next document commits in the old one's process, as Chrome
          // has it for a page of its site, or of its origin where either has
          // a process of its origin's own, and of its isolation.
          /*hides_active=*/IsInSameProcess(window_->Process(), next_process) &&
              window_->AgentCrossOriginIsolated() ==
                  IsolatesAgentCluster(isolation));
  // What the old document's unload listeners do to its URL and entries goes
  // nowhere, as Chrome's browser ignores a document that it is replacing, and
  // nothing after them runs a script.
  const base::AutoReset<Leaving> leaving(&leaving_, Leaving::kUnloads);
  {
    // DocumentLoader::CommitNavigation(): no script of the old document or
    // of its frames starts a navigation of this frame meanwhile.
    const FrameNavigationDisabler navigation_disabler(*this);
    if (may_store) {
      // It had its events.
    } else if (old_document.IsInitialEmptyDocument()) {
      // FrameLoader::DetachDocument(), for a frame that has committed no
      // navigation yet: the unload events first, then the loading stops.
      old_document.DispatchUnloadEvents();
      if (current_) {
        current_->StopLoading();
      }
    } else {
      // LocalFrame::DetachImpl(), as RenderDocument swaps in a new frame for
      // each later document: the loading stops first, then the unload
      // events.
      if (current_) {
        current_->StopLoading();
      }
      old_document.DispatchUnloadEvents();
    }
    // The old document's frames go with it, and the Session forgets them
    // with it. A listener of the old document's unload events, or of its
    // frames', that removed the frame's element took the frame away, which
    // then commits nothing: the response goes, and so does its loader, from
    // a later task, since it is on the stack below this.
    if (!detaching_) {
      DetachChildren();
    }
    if (detaching_) {
      if (!committing->answered_by_page()) {
        runner_->requests().Cancel(committing->number());
      }
      base::SequencedTaskRunner::GetCurrentDefault()->DeleteSoon(
          FROM_HERE, std::move(committing));
      return nullptr;
    }
  }
  // A reload's entry takes where the unload events left the viewport, and the
  // anchor that they saved, as Blink's commit reads the old entry after them.
  if (const HistoryItem* const item = Window::Current().CurrentHistoryItem();
      item && old_history_item &&
      item->item_sequence_number == old_history_item->item_sequence_number) {
    old_history_item->view_state = item->view_state;
  }
  // The session history holds its origin now, but an opaque one.
  if (MayAskForOriginAgentCluster(committing_origin)) {
    runner_->groups().origin_agent_clusters().NoteCommitted(agent_browsing_instance,
                                               committing_origin);
  }
  const GURL old_url(old_document.UrlForBinding());
  const base::TimeTicks unload_event_start = old_document.UnloadEventStart();
  const base::TimeTicks unload_event_end = old_document.UnloadEventEnd();
  const RendererProcess old_process = Window::Current().Process();
  const bool old_committed = !old_document.IsInitialOrSynchronousAboutBlank();
  if (store) {
    StoreDocument(std::exchange(current_, std::move(committing)));
  } else {
    current_ = std::move(committing);
    replacement_has_record_ = false;
  }
  // PopupBlockerTabHelper::DidFinishNavigation(): the top-level frame's
  // commit of another document lets the blocked pop-ups go.
  if (!parent_) {
    blocked_popup_ = false;
  }
  // A page of another browsing instance than the one it leaves, as
  // RenderFrameHostManager::ShouldProactivelySwapBrowsingInstance() swaps
  // it for the back/forward cache, has nothing of that one open it.
  if (!parent_ && next_browsing_instance != browsing_instance_) {
    SetOpener(nullptr);
  }
  // RenderFrameHostManager::CommitPending() for a COOP swap: each window that
  // this one opened loses its opener too, the window goes into a browsing
  // context group of its own, where no window of the old one finds it by its
  // name, and the old one's windows hold its old window, which reads closed,
  // as the browser deletes the proxies of the old browsing instance. Its name
  // goes, as the browser commits with ShouldClearWindowName(), but where the
  // browser had swapped proactively, as it made the new frame host with the
  // name as the navigation started.
  if (coop_swap) {
    for (PageWindow* const window : runner_->Windows()) {
      if (window->frame().Opener() == this) {
        window->frame().SetOpener(nullptr);
      }
    }
    page_window().SetGroup(runner_->groups().NewGroup());
    ForgetRemoteWindows();
    if (!proactive_swap) {
      name_.clear();
    }
  }
  // The new document's entry, which the Session hears of before the
  // document: whether it goes on with the document sequence of the entry
  // before it. A traversal's document takes the entry's own item, its state,
  // key, ID and scrollRestoration among it, at the URL its response came from.
  HistoryItem item;
  int64_t traversed_item_sequence_number = 0;
  if (traversal) {
    traversed_item_sequence_number = traversal_target->item_sequence_number;
    // A redirect leaves nothing of the entry for the response: no state, and
    // a new key, ID and document, as Chrome's NavigationRequest resets the
    // entry's page state on any redirect, also one that ends at its URL.
    item =
        current_->redirected() ? HistoryItem::Create(url) : *traversal_target;
    item.url = url;
    // Whether it protects its URL is the new document's, as its response's
    // policy says once it commits, as for any new document in Chrome.
    item.protect_url_in_navigation_api = false;
  } else {
    item = HistoryItem::ForCommit(
        old_history_item ? &*old_history_item : nullptr, url, type,
        HistoryNavigationType::kDifferentDocument);
  }
  const std::optional<int64_t> sequence_before =
      traversal ? std::optional(traversal_target->document_sequence_number)
      : old_history_item
          ? std::optional(old_history_item->document_sequence_number)
          : std::nullopt;
  new_window_proxy_ = coop_swap;
  Document& document = CommitDocument(
      current_->number(), url, navigation_start, connection, isolation,
      policy_headers, origin_agent_cluster, agent_cluster, xml_content_type,
      item.document_sequence_number == sequence_before);
  new_window_proxy_ = false;
  RetellAttributesOnSwap(old_process, old_committed);
  if (!parent_) {
    browsing_instance_ = next_browsing_instance;
    browsing_instances_[document.DefaultView()->DocumentId()] =
        next_browsing_instance;
  }
  // The old document's unload times go to a new one of its origin, as
  // Blink's UnloadEventTimingInfo carries them, but not to one in another
  // process, which one of its origin of another isolation by
  // Document-Isolation-Policy is, whose renderer never saw them.
  DocumentLoadTiming& timing = document_load_timing();
  timing.unload_event_start = unload_event_start;
  timing.unload_event_end = unload_event_end;
  timing.has_same_origin_as_previous_document =
      url::IsSameOriginWith(old_url, url) &&
      IsInSameProcess(old_process, document.DefaultView()->Process());
  timing.is_reload = !traversal && !opening && provisional_request_.reload;
  timing.is_back_forward = traversal;
  document.SetLoadType(type);
  // The new document's entry, which the session history takes, before any of
  // its scripts runs. The isolate's current context is the old document's
  // again here.
  // The form's POST that the navigation sent, a traversal's from its entry,
  // which the document's loader keeps, and its entry with it, for a reload to
  // send again, as SetHistoryItemStateForCommit() has it, if the Session says
  // that the last hop was a POST: a 303 made it a GET.
  scoped_refptr<const base::RefCountedString> post_body;
  std::string post_content_type;
  if (current_->posted() && traversal) {
    post_body = traversal_target->form_data;
    post_content_type = traversal_target->form_content_type;
  } else if (current_->posted() && !opening && provisional_request_.post_body) {
    post_body = base::MakeRefCounted<base::RefCountedString>(
        *std::move(provisional_request_.post_body));
    post_content_type = provisional_request_.post_content_type;
  }
  // The request keeps no body past its commit: the entry holds it, or a 303
  // ended it.
  if (!opening) {
    provisional_request_.post_body.reset();
  }
  if (traversal) {
    traversal_record_.reset();
  }
  if (!post_body) {
    post_content_type.clear();
  }
  document.SetLoaderPost(post_body, post_content_type);
  item.form_data = std::move(post_body);
  item.form_content_type = std::move(post_content_type);
  Window& window = *document.DefaultView();
  if (parent_) {
    // A child frame's document has its frame's entry in the session history,
    // which a traversal repeats the navigation of where the Session made it,
    // and entries of the Navigation API of its own, made again for a window
    // that its initial about:blank left to it.
    // A data: or blob: URL's, which the Page answered itself, has the record
    // that the Session keeps of what it took of its initiator.
    const uint64_t record = window.DocumentId();
    parent_->EnsureHistoryNode();
    Navigation::EntryArrays arrays = history().DidCommitFrameNavigation(
        id_, HistoryParentId(), item, document.GetOrigin(), type, record,
        traversed_item_sequence_number,
        std::exchange(traversal_index_, std::nullopt), old_document_was_initial,
        url,
        EntryLocalState(document, url,
                        current_->answered_by_page()
                            ? std::optional(RequestToKeep(provisional_request_))
                            : std::nullopt,
                        required_csp_, /*response_sandboxed=*/false));
    window.SetCurrentHistoryItem(item);
    document.RestoreScrollPosition();
    window.Navigation()->InitializeForNewWindow(std::move(arrays));
    Top().ReleaseRecords(record);
    // A new entry may have dropped the oldest, which the top-level document
    // hears of.
    Top().NotifyNavigationApiOfDisposedEntries();
    return &document;
  }
  Navigation::EntryArrays arrays = history().DidCommitNavigation(
      item, type, window.DocumentId(), traversed_item_sequence_number,
      std::exchange(traversal_index_, std::nullopt));
  // The new document's entries come from the history as it is, without the
  // entries that it dropped, which no other document shows.
  history().TakeRemovedKeys();
  window.SetCurrentHistoryItem(item);
  document.RestoreScrollPosition();
  window.Navigation()->InitializeForNewWindow(std::move(arrays));
  ReleaseRecords(window.DocumentId());
  return &document;
}

void PageFrame::RestoreDocument(DocumentLoader& loader) {
  v8::Isolate* const isolate = runner_->isolate();
  const v8::HandleScope handle_scope(isolate);
  // The traversal's loader is on the stack below this, so it goes from a
  // later task.
  base::SequencedTaskRunner::GetCurrentDefault()->DeleteSoon(FROM_HERE,
                                                             Take(loader));
  // The Page keeps the document that a traversal may restore until it ends,
  // so the Session restores only what is here.
  CHECK(restore_document_);
  const uint64_t restored = *std::exchange(restore_document_, std::nullopt);
  const auto found = std::ranges::find_if(
      stored_documents_,
      [restored](const auto& stored) { return stored->document == restored; });
  CHECK(found != stored_documents_.end());
  std::unique_ptr<StoredDocument> stored = std::move(*found);
  stored_documents_.erase(found);
  // Its microtasks go to the isolate's queue again, while no context is
  // entered, as V8 has it. Nothing of it runs before it thaws.
  CHECK(!isolate->InContext());
  if (stored->microtasks) {
    stored->context.Get(isolate)->SetMicrotaskQueue(
        context()->GetMicrotaskQueue());
  }
  traversal_item_.reset();
  pending_traversal_index_.reset();
  // The Session keeps the document's own record, and the entry's, until the
  // history is at the entry again.
  pinned_record_ = restored;
  {
    // The current document leaves as at any commit, into the cache, or it
    // unloads, but the browser has committed the restore already, so what it
    // does to its URL and entries goes nowhere.
    const v8::Context::Scope current_scope(context());
    Document& old_document = window_->GetDocument();
    const bool may_store =
        CanStoreDocument(old_document, stored->browsing_instance);
    const bool store = may_store && LeaveForBackForwardCache(
                                        old_document, stored->browsing_instance,
                                        Leaving::kCached,
                                        /*hides_active=*/false);
    const base::AutoReset<Leaving> leaving(&leaving_, Leaving::kUnloads);
    const FrameNavigationDisabler navigation_disabler(*this);
    if (!may_store) {
      if (current_) {
        current_->StopLoading();
      }
      old_document.DispatchUnloadEvents();
    }
    runner_->TopLevelContextGoes(page_window().id());
    if (store) {
      StoreDocument(std::move(current_));
    } else {
      DetachChildren();
      DetachWindow();
      DropStorage(*window_, std::move(storage_));
      context()->DetachGlobal();
    }
  }
  // PopupBlockerTabHelper::DidFinishNavigation(), as for a response, which a
  // restore is to the browser.
  blocked_popup_ = false;
  // RestoreEntry(): the stored window becomes the frame's again.
  context_ = std::move(stored->context);
  window_ = stored->window.Get();
  timers_ = std::move(stored->timers);
  idle_tasks_ = std::move(stored->idle_tasks);
  animation_frames_ = std::move(stored->animation_frames);
  fetcher_ = std::move(stored->fetcher);
  window_tasks_ = std::move(stored->window_tasks);
  worker_starter_ = std::move(stored->worker_starter);
  worklet_scopes_ = std::move(stored->worklet_scopes);
  storage_ = std::move(stored->storage);
  chrome_object_data_ = stored->chrome_object_data;
  name_ = std::move(stored->name);
  SetOpener(stored->opened_itself ? this : nullptr);
  origin_sandboxed_ = stored->origin_sandboxed;
  current_ = std::move(stored->loader);
  replacement_has_record_ = false;
  browsing_instance_ = stored->browsing_instance;
  // NavigationRequest restores the page in the browsing instance that it had,
  // which no other window shares, with a security swap, which keeps proxies,
  // openers and names. So a window that a Cross-Origin-Opener-Policy swap took
  // into another group since goes into a group of its own again, where no
  // window that it opened meanwhile finds it by its name, nor it them.
  // Upstream: content/browser/renderer_host/navigation_request.cc
  if (stored->group != page_window().group()) {
    page_window().SetGroup(runner_->groups().NewGroup());
  }
  MemoryInfo::SetProcessLockedToSite(true);
  const v8::Local<v8::Context> context = this->context();
  const v8::Context::Scope context_scope(context);
  Window& window = *window_;
  window.SetFrame(this);
  if (FocusController* const focus = ExistingFocusController()) {
    focus->RestoreFocusedFrame(stored->had_focus ? this : nullptr);
  }
  RestoreUserActivation(stored->user_activation);
  DidShowDocument(window);
  window.SetNavigationClient(this);
  window.SetBackForwardCacheEviction(base::RepeatingClosure());
  runner_->sender()->SendDocumentRestored(page_window_->id(),
                                         window.DocumentId());
  // ContentFaviconDriver::DidFinishNavigation() of the top-level frame.
  if (!parent_) {
    DidCommitNavigation(window.GetDocument());
  }
  // The session history goes to the document's entry, and the Navigation API
  // takes the entries around it while the page is still frozen.
  Navigation::EntryArrays arrays = history().DidRestoreDocument(
      std::move(stored->entry), std::exchange(traversal_index_, std::nullopt));
  traversal_record_.reset();
  pinned_record_.reset();
  window.Navigation()->SetEntriesForRestore(arrays);
  // RemoveBackForwardCacheEviction(), then SetPageFrozen(false): what waited
  // runs from its tasks, the responses that came meanwhile among them.
  window.SetIsInBackForwardCache(false);
  std::vector<ExecutionContext::HeldTask> held = window.TakeHeldTasks();
  const auto post = [&window, &held](bool delayed) {
    for (ExecutionContext::HeldTask& task : held) {
      if (task.delayed != delayed) {
        continue;
      }
      if (task.runner) {
        task.runner->PostTask(FROM_HERE, std::move(task.task));
      } else {
        PostTaskInContext(&window, task.type, std::move(task.task));
      }
    }
  };
  post(/*delayed=*/false);
  timers_->Resume();
  idle_tasks_->Resume();
  window_tasks_->Resume();
  worklet_scopes_->Resume();
  storage_->Resume();
  for (const uint64_t request : runner_->requests().HeldRequestsOf(window)) {
    EventLoop::Get()
        ->TaskRunner(TaskType::kNetworkingUnfreezable)
        ->PostTask(FROM_HERE,
                   base::BindOnce(
                       &ScriptRunner::RunTask, base::Unretained(&*runner_),
                       base::BindOnce(&PageRequests::DeliverHeld,
                                      base::Unretained(&runner_->requests()),
                                      request)));
  }
  // The microtasks that waited run as the page thaws, then what they queued,
  // which no script that they ran on the way checks for, as one queue has it.
  if (stored->microtasks) {
    {
      const v8::Isolate::SuppressMicrotaskExecutionScope suppress(
          isolate, context->GetMicrotaskQueue());
      stored->microtasks->PerformCheckpoint(isolate);
    }
    v8::MicrotasksScope::PerformCheckpoint(isolate);
  }
  // LocalFrame::DidResume()'s resume, then the page shows again, then its
  // pageshow, persisted, with the traversal's start as its time.
  Document& document = window.GetDocument();
  document.DispatchResumeEvent();
  document.ShowFromBackForwardCache();
  document.DispatchPersistedPageshowEvent(traversal_start_);
  // What was delayed, and came due while the page was frozen, comes after what
  // the listeners posted.
  post(/*delayed=*/true);
  if (idle_tasks_) {
    idle_tasks_->ResumeDelayed();
  }
  // Document::EnqueuePageRevealEvent(): pagereveal in the page's first frame
  // again, before its callbacks, as WebViewImpl enqueues it once the page
  // shows.
  window.EnqueueAnimationFrameEvent(window, *PageRevealEvent::CreateTrusted());
  // The compositor begins the page's frames only once the page shows, so that
  // the first comes after the tasks that waited.
  base::SequencedTaskRunner::GetCurrentDefault()->PostTask(
      FROM_HERE,
      base::BindOnce(&PageFrame::ResumeAnimationFrames,
                     weak_factory_.GetWeakPtr(), window.DocumentId()));
  ReleaseRecords(window.DocumentId());
}

void PageFrame::FocusTopLevelFrame() {
  FocusController* const focus = ExistingFocusController();
  if (!parent_ && focus && !focus->FocusedFrame()) {
    focus->SetFocusedFrame(this);
  }
}

void PageFrame::ResumeAnimationFrames(uint64_t document) {
  // None if the page has been left since.
  if (window_ && window_->DocumentId() == document && animation_frames_) {
    animation_frames_->Resume();
  }
}

bool PageFrame::LeaveForBackForwardCache(Document& document,
                                         uint64_t next_browsing_instance,
                                         Leaving leaving,
                                         bool hides_active) {
  left_page_evicted_ = false;
  leaving_lock_stay_ = base::MakeRefCounted<LockStay>(LockStayState::kInactive);
  if (!hides_active) {
    SetLocksInactive(*window_, leaving_lock_stay_);
  }
  {
    const base::AutoReset<Leaving> hiding(&leaving_, leaving);
    const base::AutoReset<bool> hiding_active(&hides_active_, hides_active);
    document.HideForBackForwardCache();
  }
  if (window_) {
    SetLocksInactive(*window_, leaving_lock_stay_);
    const base::AutoReset<Leaving> freezing(&leaving_, Leaving::kCached);
    document.DispatchFreezeEvent();
  }
  // A feature that is not sticky counts only now, as the browser asks once the
  // page has frozen: kWebAuthentication, kIndexedDBEvent and kWebXR. The
  // library evicts a page whose version change it has sent meanwhile. A page
  // that the pop-up blocker refused a window goes as the next document commits,
  // as PopupBlockerTabHelper::DidFinishNavigation() disables the cache for it
  // (kPopupBlockerTabHelper).
  if (window_ && !left_page_evicted_ && !blocked_popup_ &&
      !window_->HasPublicKeyRequest() && !window_->AskedXrSystem() &&
      !storage_->KeepsDocumentActive() &&
      CanStoreDocument(document, next_browsing_instance)) {
    return true;
  }
  if (window_) {
    SetLocksActive(*window_, std::move(leaving_lock_stay_));
  }
  if (current_) {
    current_->StopLoading();
  }
  return false;
}

void PageFrame::SetLocksInactive(Window& window, scoped_refptr<LockStay> stay) {
  LockManager* const locks = window.GetLockManagerIfExists();
  if (!locks) {
    return;
  }
  // kWebLocksContention, from whichever thread, from a task of the main
  // thread's, as what asks for the lock is on the stack.
  locks->SetInactive(
      std::move(stay),
      base::BindRepeating(
          [](scoped_refptr<base::SequencedTaskRunner> main_thread,
             base::WeakPtr<PageFrame> frame, uint64_t document) {
            main_thread->PostTask(
                FROM_HERE,
                base::BindOnce(&PageFrame::EvictDocument, frame, document));
          },
          base::SequencedTaskRunner::GetCurrentDefault(),
          weak_factory_.GetWeakPtr(), window.DocumentId()));
}

// static
void PageFrame::SetLocksActive(Window& window, scoped_refptr<LockStay> stay) {
  if (LockManager* const locks = window.GetLockManagerIfExists()) {
    locks->SetActive(std::move(stay));
  }
}

bool PageFrame::IgnoresLeavingDocument() {
  if (leaving_ == Leaving::kCached) {
    left_page_evicted_ = true;
  }
  return leaving_ == Leaving::kCached || leaving_ == Leaving::kUnloads;
}

// static
bool PageFrame::HasStickyBlocker(const Document& document,
                                 const Window& window,
                                 bool no_store_context) {
  // PopulateStickyReasonsForDocument(): an unload listener, which the window
  // has where the seed does not deprecate unload for its document. The sticky
  // features that a Page has: a parser that was stopped while it parsed,
  // WebOTP and the password store, and, in a no-store context, a script's
  // request whose response said no-store too.
  return window.HasEventListeners(u"unload") || document.ParserAborted() ||
         window.UsedBackForwardCacheBlocker() ||
         (no_store_context && window.ReceivedNoStoreForScriptRequest());
}

bool PageFrame::MayStoreDocument(const Document& document) const {
  // Upstream: content/browser/back_forward_cache/back_forward_cache_impl.cc
  // PopulateReasonsForMainDocument(): a response of status 200, and a document
  // whose method is GET, as Chrome's last_http_method() is the method of its
  // navigation's last hop until pushState() or replaceState() makes it GET.
  if (!current_ || !window_ || current_->status() != 200 ||
      document.LoaderPostBody()) {
    return false;
  }
  // The sticky reasons of each document of the page, as
  // NotRestoredReasonBuilder walks the frame tree, where a frame's document of
  // the page's origin is in the no-store context of a no-store page.
  const bool no_store = current_->no_store();
  if (HasStickyBlocker(document, *window_, no_store)) {
    return false;
  }
  const url::Origin origin = window_->GetSecurityOrigin();
  std::vector<const PageFrame*> frames;
  for (const std::unique_ptr<PageFrame>& child : children_) {
    frames.push_back(child.get());
  }
  while (!frames.empty()) {
    const PageFrame* const frame = frames.back();
    frames.pop_back();
    const Window* const window = frame->window_.Get();
    if (window && window->HasDocument() &&
        HasStickyBlocker(
            window->GetDocument(), *window,
            no_store && window->GetSecurityOrigin().IsSameOriginWith(origin))) {
      return false;
    }
    for (const std::unique_ptr<PageFrame>& child : frame->children_) {
      frames.push_back(child.get());
    }
  }
  return true;
}

bool PageFrame::SwapsBrowsingInstance(const Document& document,
                                      FrameLoadType type,
                                      const GURL& url) const {
  // From a tab's page of an HTTP or HTTPS URL, which the cache may keep, and
  // neither in place of the entry, nor a reload, nor to the same URL but for
  // its fragment.
  const GURL document_url(document.UrlForBinding());
  // Nor while another window is in its browsing instance, as Chrome's
  // SiteInstance has related active contents then.
  return !parent_ && !document.IsInitialEmptyDocument() &&
         document_url.SchemeIsHTTPOrHTTPS() &&
         type != FrameLoadType::kReplaceCurrentItem &&
         type != FrameLoadType::kReload &&
         !document_url.EqualsIgnoringRef(url) &&
         !runner_->HasRelatedWindow(*page_window_, browsing_instance_) &&
         MayStoreDocument(document);
}

bool PageFrame::CanStoreDocument(const Document& document,
                                 uint64_t next_browsing_instance) const {
  // A tab's page, which a navigation's response loaded, whose browsing
  // instance the next page does not share: kBrowsingInstanceNotSwapped.
  // Nor one that another window shares its browsing instance with:
  // kRelatedActiveContentsExist.
  if (parent_ || !current_ || !window_ || document.IsInitialEmptyDocument() ||
      next_browsing_instance == browsing_instance_ ||
      runner_->HasRelatedWindow(*page_window_, browsing_instance_) ||
      !GURL(document.UrlForBinding()).SchemeIsHTTPOrHTTPS() ||
      !MayStoreDocument(document)) {
    return false;
  }
  // PopulateNonStickyReasonsForDocument(): not before DOMContentLoaded.
  if (!chrome_object_data_ || chrome_object_data_->load_timing
                                  ->dom_content_loaded_event_end.is_null()) {
    return false;
  }
  // Known Gaps: the cache keeps no frames and freezes no workers yet.
  return children_.empty() &&
         !(worker_starter_ && worker_starter_->HasStarted());
}

std::optional<uint64_t> PageFrame::FrameBrowsingInstance() {
  return parent_ ? std::optional<uint64_t>(Top().browsing_instance_)
                 : std::nullopt;
}

uint64_t PageFrame::BrowsingInstanceOf(uint64_t document) {
  const auto found = browsing_instances_.find(document);
  return found != browsing_instances_.end()
             ? found->second
             : runner_->groups().NewBrowsingInstance();
}

void PageFrame::RegisterCommittingNavigations(
    const url::Origin& origin,
    uint64_t frame_browsing_instance,
    OriginAgentClusters& clusters) const {
  for (const DocumentLoader* const loader :
       {opening_.get(), provisional_.get()}) {
    if (!loader || !loader->HasCommittingOrigin(origin)) {
      continue;
    }
    // That of the frame host that Chrome's browser picked for a response
    // that has started.
    const std::optional<uint64_t> instance =
        loader->response_waits()
            ? loader->picked_browsing_instance()
            : std::optional<uint64_t>(frame_browsing_instance);
    if (instance) {
      clusters.RegisterDefault(*instance, origin);
    }
  }
  // A navigation that failed, whose error page waits to commit, as Chrome's
  // counts from WILL_FAIL_REQUEST on, at the URL that it failed at, which the
  // error page's opaque origin comes of.
  const LocalNavigation* const pending = pending_local_navigation_.get();
  if (pending && pending->committed.source == PageDocumentSource::kErrorPage &&
      pending->origin.GetTupleOrPrecursorTupleIfOpaque() ==
          origin.GetTupleOrPrecursorTupleIfOpaque()) {
    clusters.RegisterDefault(frame_browsing_instance, origin);
  }
}

std::optional<uint64_t> PageFrame::PickBrowsingInstance(
    const DocumentLoader& loader,
    const GURL& url) {
  if (parent_) {
    return Top().browsing_instance_;
  }
  const bool opening = &loader == opening_.get();
  std::optional<uint64_t> picked;
  if (!opening && traversal_item_) {
    picked = traversal_browsing_instance_;
  } else if (!SwapsBrowsingInstance(window_->GetDocument(), LoadTypeOf(opening),
                                    url)) {
    picked = browsing_instance_;
  }
  // A response whose Cross-Origin-Opener-Policy takes the window into a
  // browsing context group of its own leaves the current one.
  if (loader.coop_swap() && picked == browsing_instance_) {
    return std::nullopt;
  }
  return picked;
}

FrameLoadType PageFrame::LoadTypeOf(bool opening) const {
  return opening                        ? FrameLoadType::kReplaceCurrentItem
         : provisional_request_.reload  ? FrameLoadType::kReload
         : provisional_request_.replace ? FrameLoadType::kReplaceCurrentItem
                                        : FrameLoadType::kStandard;
}

void PageFrame::RecordOriginAgentClusterRequest(
    const GURL& url,
    OriginAgentClusterValue requested) {
  const url::Origin origin = url::Origin::Create(url);
  if (!MayAskForOriginAgentCluster(origin)) {
    return;
  }
  OriginAgentClusters& clusters = runner_->groups().origin_agent_clusters();
  if (requested != OriginAgentClusterValue::kAbsent &&
      clusters.RecordRequest(origin)) {
    // WebContentsImpl::RegisterExistingOriginAsHavingDefaultIsolation(), which
    // walks the frame tree of every tab, each window's here, as
    // FrameTree::RegisterExistingOriginAsHavingDefaultIsolation() walks one: a
    // frame whose document's opaque origin, of a sandbox or a data: URL, has
    // it as its precursor counts as one of it, in its own browsing instance.
    for (PageWindow* const window : runner_->Windows()) {
      const PageFrame& top = window->frame();
      std::vector<const PageFrame*> frames = {&top};
      while (!frames.empty()) {
        const PageFrame* const frame = frames.back();
        frames.pop_back();
        const url::Origin& shown = frame->window_->GetSecurityOrigin();
        if (shown.opaque() && shown.GetTupleOrPrecursorTupleIfOpaque() ==
                                  origin.GetTupleOrPrecursorTupleIfOpaque()) {
          clusters.RegisterDefault(top.browsing_instance_, origin);
        }
        // So does a navigation of the frame other than the one that asks,
        // which has reached its response at a URL of the origin, from its own
        // agent cluster request on, and has yet to commit, as the walk asks
        // each frame's navigation whether it HasCommittingOrigin().
        frame->RegisterCommittingNavigations(origin, top.browsing_instance_,
                                             clusters);
        for (const std::unique_ptr<PageFrame>& child : frame->children_) {
          frames.push_back(child.get());
        }
      }
    }
  }
}

void PageFrame::RegisterOriginAgentClusterResponse(
    const GURL& url,
    OriginAgentClusterValue requested,
    uint64_t browsing_instance) {
  const url::Origin origin = url::Origin::Create(url);
  if (MayAskForOriginAgentCluster(origin)) {
    runner_->groups().origin_agent_clusters().RegisterResponse(browsing_instance, origin,
                                                  requested);
  }
}

OriginAgentClusterIsolation PageFrame::DecideOriginAgentCluster(
    const url::Origin& origin,
    OriginAgentClusterValue requested,
    uint64_t browsing_instance) {
  const OriginAgentClusters& clusters = runner_->groups().origin_agent_clusters();
  if (MayAskForOriginAgentCluster(origin)) {
    return clusters.Determine(browsing_instance, origin, requested);
  }
  // CreateNonIsolatedByDefault(), and the process of the documents of its
  // precursor's origin, as Chrome commits a data: URL's document in its
  // initiator's process, and an about:blank that takes its origin with it.
  const url::Origin precursor =
      url::Origin::Create(origin.GetTupleOrPrecursorTupleIfOpaque().GetURL());
  if (!origin.opaque() || !MayAskForOriginAgentCluster(precursor)) {
    return {};
  }
  return {.origin_keyed_process =
              clusters
                  .Determine(browsing_instance, precursor,
                             OriginAgentClusterValue::kAbsent)
                  .origin_keyed_process};
}

void PageFrame::StoreDocument(std::unique_ptr<DocumentLoader> loader) {
  v8::Isolate* const isolate = runner_->isolate();
  const v8::HandleScope handle_scope(isolate);
  auto stored = std::make_unique<StoredDocument>();
  Window& window = *window_;
  stored->document = window.DocumentId();
  stored->browsing_instance = browsing_instance_;
  stored->group = page_window().group();
  stored->item_sequence_number =
      window.CurrentHistoryItem()
          ? window.CurrentHistoryItem()->item_sequence_number
          : 0;
  stored->entry = history().CurrentRootRef();
  stored->name = name_;
  stored->opened_itself = Opener() == this;
  stored->origin_sandboxed = origin_sandboxed_;
  if (const FocusController* const focus = ExistingFocusController()) {
    stored->had_focus = focus->FocusedFrame() == this;
  }
  stored->user_activation = user_activation_state();
  stored_origin_ = window.GetSecurityOrigin();
  stored->context = std::move(context_);
  stored->window = window_.Get();
  window_ = nullptr;
  stored->timers = std::move(timers_);
  stored->idle_tasks = std::move(idle_tasks_);
  stored->animation_frames = std::move(animation_frames_);
  stored->fetcher = std::move(fetcher_);
  stored->window_tasks = std::move(window_tasks_);
  stored->worker_starter = std::move(worker_starter_);
  stored->worklet_scopes = std::move(worklet_scopes_);
  stored->storage = std::move(storage_);
  stored->chrome_object_data = std::exchange(chrome_object_data_, nullptr);
  const bool no_store = loader->no_store();
  stored->loader = std::move(loader);
  const uint64_t document = stored->document;
  {
    // It is no frame's window while the cache keeps it, and evicts itself
    // once a script tries to run in it.
    const v8::Context::Scope context_scope(stored->context.Get(isolate));
    window.SetFrame(nullptr);
    window.SetNavigationClient(nullptr);
    window.SetIsInBackForwardCache(true);
    // Its deferred requests go now, as FetchLaterManager's
    // ContextEnteredBackForwardCache() has them.
    if (window.FindDeferredFetches()) {
      window.GetDeferredFetches()->SendAll();
    }
    window.SetBackForwardCacheEviction(base::BindRepeating(
        [](base::WeakPtr<PageFrame> frame, uint64_t document) {
          // From a task, as the script that tried to run is on the stack.
          base::SequencedTaskRunner::GetCurrentDefault()->PostTask(
              FROM_HERE,
              base::BindOnce(&PageFrame::EvictDocument, frame, document));
        },
        weak_factory_.GetWeakPtr(), document));
  }
  // Its freeze listeners may have reached its Web Locks first.
  stored->lock_stay =
      leaving_lock_stay_
          ? std::move(leaving_lock_stay_)
          : base::MakeRefCounted<LockStay>(LockStayState::kInactive);
  SetLocksInactive(window, stored->lock_stay);
  Freeze(*stored);
  // The Session keeps its context, before it hears of the next document.
  runner_->sender()->SendDocumentStored(document);
  stored->time_to_live.Start(FROM_HERE,
                             no_store ? kNoStoreTimeToLive : kTimeToLive,
                             base::BindOnce(&PageFrame::EvictDocument,
                                            base::Unretained(this), document));
  stored->loading_grace_period.Start(
      FROM_HERE, kLoadingGracePeriod,
      base::BindOnce(&PageFrame::EvictLoadingDocument, base::Unretained(this),
                     document));
  stored_documents_.push_front(std::move(stored));
  // BackForwardCacheImpl::EnforceCacheSizeLimit(): the oldest go past the
  // limit, but one that a traversal may restore.
  while (stored_documents_.size() > kBackForwardCacheSize) {
    const auto oldest = std::ranges::find_if(
        stored_documents_.rbegin(), stored_documents_.rend(),
        [this](const auto& stored) {
          return stored->document != restore_document_;
        });
    if (oldest == stored_documents_.rend()) {
      break;
    }
    EvictDocument((*oldest)->document);
  }
}

void PageFrame::Freeze(StoredDocument& stored) {
  stored.timers->Freeze(*stored.window);
  stored.idle_tasks->Freeze();
  stored.animation_frames->Freeze();
  stored.window_tasks->Freeze(*stored.window);
  stored.worklet_scopes->Freeze();
  stored.storage->Freeze(*stored.window);
}

PageFrame::StoredDocument* PageFrame::FindStoredDocument(
    int64_t item_sequence_number) {
  for (const std::unique_ptr<StoredDocument>& stored : stored_documents_) {
    if (stored->item_sequence_number == item_sequence_number) {
      return stored.get();
    }
  }
  return nullptr;
}

void PageFrame::PauseStoredMicrotasks() {
  v8::Isolate* const isolate = runner_->isolate();
  // V8 gives a context another queue only while it runs and enters nothing.
  if (isolate->InContext() ||
      v8::MicrotasksScope::GetCurrentDepth(isolate) > 0 ||
      v8::MicrotasksScope::IsRunningMicrotasks(isolate)) {
    return;
  }
  const v8::HandleScope handle_scope(isolate);
  for (const std::unique_ptr<StoredDocument>& stored : stored_documents_) {
    if (!stored->microtasks) {
      stored->microtasks =
          v8::MicrotaskQueue::New(isolate, v8::MicrotasksPolicy::kScoped);
      stored->context.Get(isolate)->SetMicrotaskQueue(stored->microtasks.Get());
    }
  }
}

void PageFrame::EvictLoadingDocument(uint64_t document) {
  const auto found = std::ranges::find_if(
      stored_documents_,
      [document](const auto& stored) { return stored->document == document; });
  if (found != stored_documents_.end() &&
      runner_->requests().IsLoading(*(*found)->window)) {
    EvictDocument(document);
  }
}

void PageFrame::EvictDocument(uint64_t document) {
  if (document == restore_document_) {
    return;
  }
  const auto found = std::ranges::find_if(
      stored_documents_,
      [document](const auto& stored) { return stored->document == document; });
  if (found == stored_documents_.end()) {
    return;
  }
  std::unique_ptr<StoredDocument> stored = std::move(*found);
  stored_documents_.erase(found);
  v8::Isolate* const isolate = runner_->isolate();
  const v8::HandleScope handle_scope(isolate);
  const v8::Local<v8::Context> context = stored->context.Get(isolate);
  Window& window = *stored->window;
  {
    // Its requests go, and what came of them meanwhile. What waits in its
    // queues goes with it.
    const v8::Context::Scope context_scope(context);
    window.SetBackForwardCacheEviction(base::RepeatingClosure());
    SetLocksActive(window, stored->lock_stay);
    window.SetIsInBackForwardCache(false);
    window.TakeHeldTasks();
    // A keepalive request outlives the page, as it would outlive an unload,
    // which its fetcher lets go, before what else the window asked for goes.
    stored->fetcher->Stop();
    runner_->requests().CancelAllOf(window);
    window.SetTimers(nullptr);
    window.SetIdleTasks(nullptr);
    window.SetAnimationFrames(nullptr);
    window.SetFetcher(nullptr);
    window.SetTasks(nullptr);
    window.SetWorkerStarter(nullptr);
    window.SetLocalNetworkPermissionHost(nullptr);
    window.SetWorkletScopeFactory(nullptr);
  }
  stored->timers->Stop();
  stored->idle_tasks->Stop();
  stored->animation_frames->Stop();
  stored->window_tasks->Stop();
  stored->loader->StopLoading();
  runner_->reporter().ContextDestroyed(context);
  stored->chrome_object_data->detached = true;
  DropStorage(window, std::move(stored->storage));
  runner_->sender()->SendDocumentEvicted(document);
  // What ran in it may be on the stack, so it goes from a later task.
  base::SequencedTaskRunner::GetCurrentDefault()->PostTask(
      FROM_HERE, base::BindOnce(&PageFrame::Drop, base::Unretained(isolate),
                                std::move(stored)));
}

// static
void PageFrame::Drop(v8::Isolate* isolate,
                     std::unique_ptr<StoredDocument> stored) {
  const v8::HandleScope handle_scope(isolate);
  // V8 keeps what waits in a queue, and the context of each, until its queue
  // has had its turn, which passes over those of a context without one.
  stored->context.Get(isolate)->DetachGlobal();
  if (stored->microtasks) {
    stored->microtasks->PerformCheckpoint(isolate);
  }
}

void PageFrame::OnEvictDocument(uint64_t document) {
  // One that a traversal waited to restore goes now, which the Session will
  // not restore.
  if (document == restore_document_) {
    if (provisional_) {
      runner_->requests().ForbidRestore(provisional_->number());
    }
    EndRestore();
    return;
  }
  EvictDocument(document);
}

void PageFrame::EvictBrowsingInstance(uint64_t browsing_instance) {
  std::vector<uint64_t> documents;
  for (const std::unique_ptr<StoredDocument>& stored : stored_documents_) {
    if (stored->browsing_instance == browsing_instance) {
      documents.push_back(stored->document);
    }
  }
  for (const uint64_t document : documents) {
    EvictDocument(document);
  }
}

void PageFrame::EndRestore() {
  if (const std::optional<uint64_t> document =
          std::exchange(restore_document_, std::nullopt)) {
    EvictDocument(*document);
  }
}

void PageFrame::NavigationEndedWithoutDocument(DocumentLoader& loader,
                                               int net_error) {
  const bool opening = opening_.get() == &loader;
  // A navigation that the frame started, which Blink's FrameLoader keeps as
  // its client navigation, rather than a traversal, which Chrome's browser
  // drives, the Session's, or one that a frame of another process started.
  const bool started = provisional_.get() == &loader && !traversal_item_ &&
                       !provisional_request_.from_another_process;
  // The entry of the traversal that failed, which its error page takes.
  scoped_refptr<FrameNavigationEntry> traversed_entry;
  std::optional<size_t> traversed_index;
  if (provisional_.get() == &loader) {
    if (traversal_item_ && traversal_entry_ &&
        traversal_entry_->item().item_sequence_number ==
            traversal_item_->item_sequence_number) {
      traversed_entry = traversal_entry_;
      traversed_index = traversal_index_;
    }
    traversal_entry_.reset();
    traversal_item_.reset();
    traversal_record_.reset();
    traversal_index_.reset();
    EndRestore();
    // Nor a body, which neither the frame's document nor an error page takes:
    // the Session keeps the record of what failed.
    provisional_request_.post_body.reset();
  }
  // The loader is on the stack below this, so it goes from a later task.
  base::SequencedTaskRunner::GetCurrentDefault()->DeleteSoon(FROM_HERE,
                                                             Take(loader));
  // NavigationRequest::OnRequestFailedInternal(): a child frame's navigation
  // that fails commits Chrome's error page, whose load its parent waits for.
  // One that ends with no document, a 204, a 205 or a download, or that
  // another took the place of, ends with ERR_ABORTED, and the frame keeps
  // its document.
  if (parent_ && net_error != kNetErrorAborted && net_error != kNetOk) {
    CommitErrorPageSoon(provisional_sandbox_, provisional_container_policy_,
                        std::move(traversed_entry), traversed_index,
                        /*repeats_request=*/true, loader.final_response_url());
    return;
  }
  // The browser drops one that ends with ERR_ABORTED, one that a policy
  // refused, a 204, a 205 or a download, as it tells the frame.
  if (net_error == kNetErrorAborted) {
    // The tab keeps the initial empty document that FrameLoader::Init()
    // committed with an empty URL, which a top-level document does not take,
    // so its Document::Url() is null, where a Page that opened at about:blank,
    // which the Session sends no navigation of, has that URL, as Chrome's
    // browser commits it.
    if (opening && window_->GetDocument().IsInitialEmptyDocument()) {
      window_->GetDocument().SetUrlIsNull();
    }
    // CancelClientNavigation() tells the Navigation API that it was dropped.
    if (started && window_) {
      window_->Navigation()->DidDropNavigation();
    }
    DidDropNavigation();
  }
  LetParentCheckCompleted();
}

void PageFrame::RenderFallbackContentSoon() {
  const uint64_t number = pending_fallback_ = ++last_fallback_;
  EventLoop::Get()
      ->TaskRunner(TaskType::kInternalLoading)
      ->PostTask(FROM_HERE, base::BindOnce(&PageFrame::RenderFallbackContent,
                                           weak_factory_.GetWeakPtr(), number));
}

void PageFrame::RenderFallbackContent(uint64_t number) {
  // A navigation that the frame started since does not stop it, as Blink's
  // Frame::RenderFallbackContent() shows the fallback whenever the browser's
  // message comes.
  if (pending_fallback_ != number) {
    return;
  }
  pending_fallback_ = 0;
  HTMLFrameOwnerElement* const owner = owner_.Get();
  if (owner && parent_ && parent_->window_ && parent_->window_->HasDocument()) {
    const base::WeakPtr<PageFrame> self = weak_factory_.GetWeakPtr();
    {
      v8::Isolate* const isolate = runner_->isolate();
      const v8::HandleScope handle_scope(isolate);
      const v8::Context::Scope context_scope(parent_->context());
      owner->RenderFallbackContent(*this);
    }
    // The frame goes with the object's fallback content.
    if (!self) {
      return;
    }
  }
  LetParentCheckCompleted();
}

void PageFrame::CompleteNavigationProgress() {
  if (!window_ || !window_->HasContext()) {
    return;
  }
  v8::Isolate* const isolate = runner_->isolate();
  const v8::HandleScope handle_scope(isolate);
  const v8::Context::Scope context_scope(context());
  window_->Navigation()->DidFinishNavigation();
}

void PageFrame::LetParentCheckCompleted() {
  // FrameLoader::DidFinishNavigation(): a frame that no longer loads has its
  // parent check whether all of its frames have loaded.
  if (!parent_ || IsLoading() || !parent_->window_ ||
      !parent_->window_->HasDocument()) {
    return;
  }
  v8::Isolate* const isolate = runner_->isolate();
  const v8::HandleScope handle_scope(isolate);
  const v8::Context::Scope context_scope(parent_->context());
  parent_->window_->GetDocument().CheckCompleted();
}

DocumentLoadTiming& PageFrame::document_load_timing() {
  return *chrome_object_data_->load_timing;
}

url::Origin PageFrame::ParentOrigin() const {
  if (!parent_ || !parent_->window_) {
    return url::Origin();
  }
  // RenderFrameHostImpl::GetLastCommittedOrigin(), which is opaque where a
  // sandbox withholds the origin: the frame's or that of the document's
  // policies, which the document has, or one above it, which the frames under
  // it take with its active sandbox flags, as the Session holds them
  // (PageHost::InheritsResponseSandbox()).
  const url::Origin origin = parent_->window_->GetSecurityOrigin();
  if (origin.opaque()) {
    return origin;
  }
  for (const PageFrame* frame = parent_; frame; frame = frame->parent_) {
    if (frame->origin_sandboxed_) {
      return origin.DeriveNewOpaqueOrigin();
    }
  }
  return origin;
}

std::optional<network::ContentSecurityPolicy> PageFrame::SetUpRequiredCsp(
    const GURL& url,
    bool tells_parent) {
  if (!parent_) {
    return std::nullopt;
  }
  RequiredCspSetup setup = SetupCSPEmbeddedEnforcement(
      sent_csp_attribute_, parent_->RequiredCsp(), url);
  if (tells_parent && !setup.console_error.empty() && parent_->window_) {
    parent_->window_->AddConsoleMessage(ConsoleLevel::kError,
                                        std::move(setup.console_error));
  }
  return std::move(setup.required_csp);
}

GURL PageFrame::UpgradedByParent(const GURL& url) const {
  if (!parent_ || !parent_->window_) {
    return GURL();
  }
  const ContentSecurityPolicy* const policy =
      parent_->window_->GetDocument().GetContentSecurityPolicy();
  if (!policy ||
      !network::ShouldUpgradeInsecureRequest(policy->GetParsedPolicies())) {
    return GURL();
  }
  GURL upgraded = url;
  network::UpgradeInsecureRequest(&upgraded);
  return upgraded == url ? GURL() : upgraded;
}

Document& PageFrame::CommitDocument(
    uint64_t navigation,
    const GURL& url,
    base::TimeTicks navigation_start,
    const PageConnection& connection,
    PageCrossOriginIsolation isolation,
    const PermissionsPolicyHeaders& policy_headers,
    OriginAgentClusterValue origin_agent_cluster,
    OriginAgentClusterIsolation agent_cluster,
    const std::optional<std::u16string>& xml_content_type,
    bool continues_document_sequence) {
  committed_any_navigation_ = true;
  // What the Session said of its page's agent cluster, and whether its own
  // document isolation policy, or a data: URL's initiator's, gives it an agent
  // cluster of its own, cross-origin isolated whatever its permissions policy
  // says.
  const bool cross_origin_isolated = IsolatesAgentCluster(isolation);
  const bool isolated_by_dip = IsolatesByDocumentPolicy(isolation);
  v8::Isolate* const isolate = runner_->isolate();
  const v8::HandleScope handle_scope(isolate);
  // A script that the Session evaluated in the top-level frame's window and
  // that waits for one of its promises fails, as DevTools' do when a page
  // navigates.
  if (!parent_) {
    runner_->TopLevelContextGoes(page_window().id());
  }
  // A frame's document takes the place of the frame's in the Session: the
  // response of its navigation, or a data: URL's, which the Session never
  // saw, and a blob: URL's that of any frame, which the Page answered from
  // its Blob.
  PageDocumentCommitted committed;
  committed.source = url.SchemeIsBlob() ? PageDocumentSource::kBlob
                     : parent_ && url.SchemeIs(url::kDataScheme)
                         ? PageDocumentSource::kDataUrl
                         : PageDocumentSource::kNavigationResponse;
  committed.navigation = navigation;
  // A frame's document is credentialless as its navigation started, which the
  // Session works out itself for a response, and hears of for a data: or a
  // blob: URL's.
  const bool credentialless = parent_ && provisional_credentialless_;
  if (committed.source == PageDocumentSource::kDataUrl ||
      committed.source == PageDocumentSource::kBlob) {
    committed.initiator = provisional_request_.initiator;
    committed.url = url.spec();
    committed.credentialless = credentialless;
  }
  if (committed.source == PageDocumentSource::kBlob) {
    committed.replaces = blob_navigation_document_;
  } else if (parent_) {
    committed.replaces = window_->DocumentId();
  }
  // NavigationRequest::ComputeSandboxFlagsToCommit(): the frame's sandbox as
  // the navigation started, which the Session holds the document to, and what
  // the document's own policies withhold on top of it, which the Session
  // works out itself from the response for the origin.
  const SandboxFlags frame_sandbox = provisional_sandbox_;
  const SandboxFlags sandbox =
      SandboxToCommit(frame_sandbox, current_->content_security_policies());
  committed.sandboxed_origin = IsOriginSandboxed(frame_sandbox);
  committed.downloads_sandboxed = WithholdsDownloads(frame_sandbox);
  committed.continues_document_sequence = continues_document_sequence;
  // A data: URL's origin is opaque, made for its initiator's, in whose process
  // Chrome has it, and a sandboxed document's, made for its URL's.
  const url::Origin url_origin =
      committed.source == PageDocumentSource::kDataUrl
          ? url::Origin::Resolve(url, provisional_request_.initiator_origin)
          : url::Origin::Create(url);
  const url::Origin origin = SandboxedOrigin(url_origin, sandbox);
  // A page that went into the back/forward cache took its window with it.
  const url::Origin old_origin =
      window_ ? window_->GetSecurityOrigin() : stored_origin_;
  // Its agent cluster is the top-level document's, as the Session says, and a
  // frame's its page's: one of a data: URL, which the Session never saw, too.
  // The Session says not isolated for a frame's response that sandboxes its
  // origin under an isolated agent cluster.
  const bool agent_isolated = parent_
                                  ? parent_->window_->AgentCrossOriginIsolated()
                                  : cross_origin_isolated;
  const bool response_sandboxed =
      parent_ && committed.source != PageDocumentSource::kDataUrl &&
      committed.source != PageDocumentSource::kBlob && agent_isolated &&
      !cross_origin_isolated;
  // What its response's headers declare of its permissions policy, which its
  // isolation needs before its window is made.
  std::vector<PolicyMessage> policy_messages;
  ParsedPolicy declared = ParsePolicyHeaders(
      policy_headers, origin,
      bindings::PerIsolateData::From(isolate)->features(), policy_messages);
  const ParsedPolicy container_policy =
      parent_ ? provisional_container_policy_ : ParsedPolicy();
  const bool headerless = url.IsAboutBlank() || url.IsAboutSrcdoc() ||
                          url.SchemeIs(url::kDataScheme) || url.SchemeIsBlob();
  const bool isolated =
      isolated_by_dip ||
      IsolatesDocument(agent_isolated, origin, container_policy, declared,
                       headerless, response_sandboxed);
  origin_sandboxed_ = IsOriginSandboxed(sandbox) || response_sandboxed;
  response_sandboxed_ = response_sandboxed;
  // is_origin_keyed_for_renderer: its agent cluster is keyed by its origin
  // where the browser decided so, and where its origin is opaque or its agent
  // cluster cross-origin isolated.
  const bool origin_keyed = agent_cluster.origin_keyed || origin.opaque() ||
                            agent_isolated || isolated_by_dip;
  // Blink keeps the window of a frame's initial about:blank for a document of
  // its origin, agent cluster and isolation, as
  // DocumentLoader::CommitNavigation() reuses it (but see
  // CommitWithoutNetwork()). A top-level frame's initial about:blank has an
  // opaque origin, so it never does, and one whose window the back/forward
  // cache took has none.
  const bool reuse_window =
      window_ && window_->GetDocument().IsInitialEmptyDocument() &&
      window_->GetDocument().GetOrigin().IsSameOriginWith(origin) &&
      DomainsLetReuse(window_->GetDocument(), /*owner=*/nullptr) &&
      window_->AgentClusterOriginKeyed() == origin_keyed &&
      window_->CrossOriginIsolatedCapability() == isolated &&
      window_->IsolatedByDocumentPolicy() == isolated_by_dip &&
      window_->GetDocument().IsCredentialless() == credentialless &&
      !new_window_proxy_;
  CookieStore* const cookie_store =
      reuse_window ? window_->GetCookieStoreIfExists() : nullptr;
  if (reuse_window) {
    const v8::Context::Scope context_scope(context());
    if (cookie_store) {
      cookie_store->DocumentWillChange();
    }
    EndOldDocumentInWindow();
    window_->SetAgentCrossOriginIsolated(agent_isolated);
    window_->SetInOriginKeyedProcess(agent_cluster.origin_keyed_process);
    window_->SetDocumentId(SendDocumentCommitted(committed));
  } else {
    // The frame keeps its WindowProxy, which takes the new window, as
    // LocalWindowProxy detaches the old global object from it. A window that
    // the back/forward cache took keeps its context and its global proxy, and
    // the new window gets a WindowProxy of its own, as Chrome's proactive
    // browsing instance swap gives the next page a new frame. So does one
    // that a COOP swap leaves, whose old WindowProxy keeps the old window,
    // which has no frame, as what the old browsing instance held of the frame.
    v8::Local<v8::Object> global_proxy;
    if (!context_.IsEmpty()) {
      if (new_window_proxy_) {
        DetachWindow();
      } else {
        global_proxy = context()->Global();
        DetachWindow();
        context()->DetachGlobal();
      }
    }
    // What the new document's DOMHighResTimeStamp counts from, as Blink takes
    // it from the navigation's start.
    const base::TimeTicks now = base::TimeTicks::Now();
    const base::TimeTicks time_origin =
        navigation_start.is_null() || navigation_start > now ? now
                                                             : navigation_start;
    // Chrome's site isolation locks a renderer to the site of a top-level
    // document at an HTTP or HTTPS URL.
    if (!parent_) {
      MemoryInfo::SetProcessLockedToSite(url.SchemeIsHTTPOrHTTPS());
    }
    const v8::Local<v8::Context> context = NewContext(
        time_origin, origin, IsOriginPotentiallyTrustworthy(url_origin),
        isolated, isolated_by_dip, global_proxy);
    context_.Reset(isolate, context);
    window_ = bindings::V8Window::ToWrappable(isolate, context->Global());
    window_->BindToContext(isolate, context);
    window_->SetAgentCrossOriginIsolated(agent_isolated);
    window_->SetIsolatedByDocumentPolicy(isolated_by_dip);
    window_->SetAgentClusterOriginKeyed(origin_keyed);
    window_->SetInOriginKeyedProcess(agent_cluster.origin_keyed_process);
    AttachWindow(connection, committed);
  }
  const v8::Context::Scope context_scope(context());
  Document* const document =
      xml_content_type
          ? static_cast<Document*>(XMLDocument::Create(*xml_content_type))
          : Document::CreateHTML();
  if (reuse_window) {
    // The window keeps its time origin, and the document's times start
    // again at the navigation's start.
    const base::TimeTicks now = base::TimeTicks::Now();
    document_load_timing().Restart(navigation_start.is_null() ||
                                           navigation_start > now
                                       ? now
                                       : navigation_start);
    document->SetLoadTiming(&document_load_timing());
  }
  document->SetUrl(base::UTF8ToUTF16(url.spec()));
  // The origin stays the one it was committed with, whatever URL an
  // about:blank frame that opens the document gives it, as Blink's does.
  document->SetOrigin(origin);
  if (reuse_window) {
    UpdateSecurityToken(*document);
  }
  document->SetSandboxFlags(sandbox);
  document->SetCredentialless(credentialless);
  document->SetInCredentiallessPartition(credentialless);
  document->SetInSandboxedProcess(IsOriginSandboxed(sandbox));
  document->SetCanNavigateTop(CanNavigateTop(origin, sandbox));
  ApplyPermissionsPolicy(*document, url, provisional_container_policy_,
                         std::move(declared));
  // Blink's Document::CookieURL() is the URL it was made at, which a
  // navigation within it leaves, as the Session keeps it too.
  document->SetCookieUrl(url);
  // Only a document that the Session loaded over HTTP or HTTPS has cookies
  // there; another's origin is opaque to them, as a sandboxed one's is. A
  // blob: URL's document of such an origin has its storage, but no cookies,
  // as in Chrome.
  if (url.SchemeIsHTTPOrHTTPS() && !origin.opaque()) {
    document->SetCookieJar(&runner_->cookie_jar());
    storage_->GiveTo(*document);
  } else if (url.SchemeIsBlob() && !origin.opaque() &&
             origin.GetURL().SchemeIsHTTPOrHTTPS()) {
    document->SetCookieUrlOfNoCookies();
    storage_->GiveTo(*document);
  }
  Window::Current().SetDocument(document);
  if (!parent_) {
    ClearPolicyMessages();
  }
  for (PolicyMessage& message : policy_messages) {
    window_->AddConsoleMessage(
        message.is_error ? ConsoleLevel::kError : ConsoleLevel::kWarning,
        std::move(message.text));
  }
  // Its Content-Security-Policies, whose parser's messages come after those
  // of its permissions policy and before the sandbox's warning, as Blink's
  // DidInstallNewDocument() binds them, and the policy that it is required
  // to enforce.
  InheritInsecureRequestPolicy();
  document->InitContentSecurityPolicies(
      current_->TakeContentSecurityPolicies());
  required_csp_ = current_->TakeRequiredCsp();
  document->SetHttpStatusCode(current_->status());
  ResetUserActivation(KeepsStickyUserActivation(old_origin, origin));
  DidShowDocument(*window_);
  FocusTopLevelFrame();
  WarnIfSandboxIneffective();
  // NavigationRequest::ProcessOriginAgentClusterEndResult(), once the browser
  // has heard of the commit, of what the browser decided, which a sandbox's
  // opaque origin has none of.
  if (std::optional<std::string> warning = OriginAgentClusterWarning(
          url, origin_agent_cluster, agent_cluster.origin_keyed)) {
    window_->AddConsoleMessage(ConsoleLevel::kWarning, *std::move(warning));
  }
  // The reused window's CookieStore listens as its new document.
  if (cookie_store) {
    cookie_store->DocumentChanged();
  }
  return *document;
}

bool PageFrame::IsolatesDocument(bool agent_isolated,
                                 const url::Origin& origin,
                                 const ParsedPolicy& container_policy,
                                 const ParsedPolicy& declared,
                                 bool headerless,
                                 bool response_sandboxed) const {
  // ExecutionContext::CrossOriginIsolatedCapability(): the agent cluster's
  // isolation and the document's cross-origin-isolated feature, so a frame of
  // another origin, of an opaque one or in a sandbox has it where its
  // element's allow lets it, and a document whose Permissions-Policy takes it
  // has not.
  if (!agent_isolated || response_sandboxed) {
    return false;
  }
  for (const PageFrame* frame = parent_; frame; frame = frame->parent_) {
    if (frame->response_sandboxed_) {
      return false;
    }
  }
  return AllowsIsolation(origin, container_policy, declared, headerless);
}

bool PageFrame::AllowsIsolation(const url::Origin& origin,
                                const ParsedPolicy& container_policy,
                                const ParsedPolicy& declared,
                                bool headerless) const {
  const PermissionsPolicyState state(
      parent_ ? &parent_->window_->GetDocument().GetPermissionsPolicyState()
              : nullptr,
      container_policy, origin, /*unload_deprecated=*/false, headerless,
      declared);
  return state.IsEnabled(PolicyFeatureNamed("cross-origin-isolated"));
}

bool PageFrame::CanNavigateTop(const url::Origin& origin,
                               SandboxFlags sandbox) const {
  if (!parent_) {
    return true;
  }
  const PageFrame* top = parent_;
  while (top->parent_) {
    top = top->parent_;
  }
  return origin.IsSameOriginWith(top->window_->GetSecurityOrigin()) ||
         (parent_->window_->GetDocument().CanNavigateTop() &&
          sandbox != SandboxFlags::kNone &&
          (sandbox & SandboxFlags::kTopNavigation) == SandboxFlags::kNone);
}

ParsedPolicy PageFrame::PendingContainerPolicy() const {
  const HTMLFrameOwnerElement* const owner = owner_.Get();
  return owner ? owner->GetContainerPolicy() : ParsedPolicy();
}

void PageFrame::ApplyPermissionsPolicy(Document& document,
                                       const GURL& url,
                                       ParsedPolicy container_policy,
                                       ParsedPolicy declared) {
  if (!parent_ && declared.empty()) {
    return;
  }
  // SecurityContextInit::ApplyPermissionsPolicy(): a sandboxed frame has it
  // only if its element says so.
  if (document.IsSandboxed(SandboxFlags::kNavigation) &&
      bindings::PerIsolateData::From(runner_->isolate())
          ->features()
          .IsEnabled(
              bindings::RuntimeFeature::kBlockingFocusWithoutUserActivation)) {
    DisallowIfNotPresent("focus-without-user-activation", container_policy);
  }
  document.ApplyPermissionsPolicy(
      parent_ ? &parent_->window_->GetDocument() : nullptr, container_policy,
      runner_->start().features.deprecated_unload,
      url.IsAboutBlank() || url.IsAboutSrcdoc() ||
          url.SchemeIs(url::kDataScheme) || url.SchemeIsBlob(),
      std::move(declared));
}

// DocumentLoader::WarnIfSandboxIneffective(): a sandbox with allow-scripts and
// allow-same-origin of a document in a frame of the top-level frame of its
// origin, or of the top-level document itself, a policy's, whose window is
// its own parent.
void PageFrame::WarnIfSandboxIneffective() {
  const SandboxFlags sandbox = window_->GetDocument().GetSandboxFlags();
  if (sandbox != SandboxFlags::kNone && !IsOriginSandboxed(sandbox) &&
      (sandbox & SandboxFlags::kScripts) == SandboxFlags::kNone &&
      (!parent_ ||
       (!parent_->parent_ && window_->GetSecurityOrigin().IsSameOriginWith(
                                 parent_->window_->GetSecurityOrigin())))) {
    window_->AddConsoleMessage(
        ConsoleLevel::kWarning,
        "An iframe which has both allow-scripts and allow-same-origin for its "
        "sandbox attribute can escape its sandboxing.");
  }
}

v8::Local<v8::Context> PageFrame::NewContext(
    base::TimeTicks time_origin,
    const url::Origin& origin,
    bool is_trustworthy,
    bool cross_origin_isolated,
    bool isolated_by_document_policy,
    v8::Local<v8::Object> global_proxy) {
  v8::Isolate* const isolate = runner_->isolate();
  ChromeObjectData& chrome_object_data =
      runner_->NewChromeObjectData(time_origin);
  chrome_object_data_ = &chrome_object_data;
  ContextInit init;
  init.time_origin = time_origin;
  // A [SecureContext] member is installed when a context is made. A frame's
  // is a secure context only under one, as the HTML Standard's secure
  // context takes each ancestor's.
  init.secure_context =
      is_trustworthy &&
      (!parent_ || bindings::IsSecureContext(parent_->context()));
  init.cross_origin_isolated = cross_origin_isolated;
  PageReporter& reporter = runner_->reporter();
  const v8::Local<v8::Context> context = NewPageContext(
      isolate, init, u"", global_proxy,
      [&reporter, &chrome_object_data](v8::Local<v8::Context> context) {
        // As LocalWindowProxy::Initialize(): V8Initializer's settings of the
        // context, then the inspector, then the embedder.
        InitializePageContext(context);
        reporter.ContextCreated(context);
        InstallChromeObject(context, chrome_object_data);
      });
  SetOriginSecurityToken(context, origin, isolated_by_document_policy);
  return context;
}

void PageFrame::SetOriginSecurityToken(v8::Local<v8::Context> context,
                                       const url::Origin& origin,
                                       bool isolated_by_document_policy) const {
  v8::Isolate* const isolate = runner_->isolate();
  // LocalWindowProxy::SetSecurityToken(): contexts of one origin share a
  // token, so that V8 lets each reach the others' objects.
  // V8 compares tokens as objects, so the token is an internalized string,
  // the same object for the same text, as Blink's V8AtomicString is. One that
  // Document-Isolation-Policy isolates is in an agent cluster apart from the
  // rest of its origin, as Blink's token takes the agent cluster with the
  // origin, so V8 asks AccessCheckCallback() of each access between them.
  if (!origin.opaque()) {
    const std::string token = base::StrCat(
        {origin.Serialize(), isolated_by_document_policy ? " isolated" : ""});
    context->SetSecurityToken(
        v8::String::NewFromUtf8(isolate, token.data(),
                                v8::NewStringType::kInternalized,
                                base::checked_cast<int>(token.size()))
            .ToLocalChecked());
  } else if (const v8::Local<v8::Value> token =
                 TokenOfOpaqueOrigin(origin, isolated_by_document_policy);
             !token.IsEmpty()) {
    // Blink gives a context of an opaque origin V8's own token, and its
    // CanAccess() lets the same opaque origin through, which a frame's
    // document has when it takes its parent's or its initiator's. Here the
    // context takes the token of one whose document has that origin, so that
    // every context of an opaque origin shares the first one's. One of
    // another opaque origin keeps its own.
    context->SetSecurityToken(token);
  }
}

void PageFrame::UpdateSecurityToken(const Document& document) {
  // LocalWindowProxy::SetSecurityToken() as a document commits in the window:
  // V8's own token, the global object, for an initial empty document, so
  // that each access asks its CanAccess(), which lets one of the same origin
  // through and tells the browser, which a Page has none of, and for one
  // whose domain document.domain set, else its origin's.
  if (document.IsInitialEmptyDocument() || document.DomainSetInDom()) {
    context()->UseDefaultSecurityToken();
    return;
  }
  SetOriginSecurityToken(context(), document.GetOrigin(),
                         window_->IsolatedByDocumentPolicy());
}

uint64_t PageFrame::SendDocumentCommitted(PageDocumentCommitted committed) {
  committed_sandboxed_origin_ = committed.sandboxed_origin;
  committed_downloads_sandboxed_ = committed.downloads_sandboxed;
  // Documents and workers share the IDs, which the Session holds in order. A
  // frame's document comes under its parent's current document, in place of
  // the frame's document that it replaces, if any.
  const auto encode = [&committed](uint64_t id) {
    committed.document = id;
    return EncodeDocumentCommitted(committed);
  };
  if (std::optional<PageWindowOpened> opened =
          std::exchange(window_opened_, std::nullopt)) {
    // A new window's initial about:blank, whose ID names the window from now
    // on.
    page_window_->set_id(runner_->sender()->SendWindowOpened(
        opened->opener, opened->flags, encode));
  } else if (!parent_) {
    runner_->sender()->SendTopLevelDocument(page_window_->id(), encode);
  } else {
    committed.parent = parent_->window_->DocumentId();
    if (committed.replaces != kNoDocument) {
      runner_->sender()->SendFrameDocument(committed.parent, committed.replaces,
                                           encode);
    } else {
      runner_->sender()->SendContext(committed.parent, encode);
    }
  }
  // What the frame's document before asked of the Session's storage goes
  // with it, unless the back/forward cache took that document with its own.
  if (!storage_) {
    storage_ = std::make_unique<PageStorageHosts>(runner_->sender(),
                                                  runner_->refuse());
  }
  storage_->DocumentCommitted(committed.document);
  return committed.document;
}

v8::Local<v8::Value> PageFrame::TokenOfOpaqueOrigin(
    const url::Origin& origin,
    bool isolated_by_document_policy) const {
  // A window that a page opened has its opener's opaque origin, as a frame
  // has its parent's.
  std::vector<const PageFrame*> frames;
  for (const PageWindow* const window : runner_->Windows()) {
    frames.push_back(&window->frame());
  }
  while (!frames.empty()) {
    const PageFrame* const frame = frames.back();
    frames.pop_back();
    if (frame->window_ && frame->window_->HasDocument() &&
        frame->window_->GetDocument().GetOrigin() == origin &&
        frame->window_->IsolatedByDocumentPolicy() ==
            isolated_by_document_policy) {
      return frame->context()->GetSecurityToken();
    }
    for (const std::unique_ptr<PageFrame>& child : frame->children_) {
      frames.push_back(child.get());
    }
  }
  return v8::Local<v8::Value>();
}

void PageFrame::AttachWindow(const PageConnection& connection,
                             const PageDocumentCommitted& committed_as) {
  v8::Isolate* const isolate = runner_->isolate();
  const v8::Local<v8::Context> context = context_.Get(isolate);
  const v8::Context::Scope context_scope(context);
  // The Session hears of the document before anything that it sends.
  const uint64_t document = SendDocumentCommitted(committed_as);
  const PageDocumentSource source = committed_as.source;
  timers_ = std::make_unique<DOMTimerCoordinator>(isolate, context);
  idle_tasks_ = std::make_unique<IdleTaskController>(isolate, context);
  animation_frames_ =
      std::make_unique<AnimationFrameController>(isolate, context);
  fetcher_ = std::make_unique<PageFetcher>(
      runner_->requests(), PageFetcher::Kind::kDocument, Window::Current());
  window_tasks_ = std::make_unique<WindowTasks>(isolate, context);
  // The window's dedicated workers, whose errors that nothing canceled end
  // up at the Session, as the window's own do.
  DedicatedWorkerMessagingProxy::Creator creator(runner_->requests());
  creator.sender = runner_->sender();
  creator.refuse = runner_->refuse();
  creator.report_uncaught = base::BindRepeating(
      [](const SendFrame& send, const ErrorMessageInfo& error) {
        send.Run(EncodeUncaughtError(base::UTF16ToUTF8(error.message)));
      },
      runner_->send());
  worker_starter_ = std::make_unique<PageWorkerStarter>(std::move(creator));
  Window& window = Window::Current();
  window.SetTimers(timers_.get());
  window.SetIdleTasks(idle_tasks_.get());
  window.SetAnimationFrames(animation_frames_.get());
  window.SetFetcher(fetcher_.get());
  window.SetNavigationClient(this);
  window.SetFrame(this);
  window.SetTasks(window_tasks_.get());
  window.SetWorkerStarter(worker_starter_.get());
  window.SetLocalNetworkPermissionHost(&runner_->local_network_permissions());
  if (source == PageDocumentSource::kInitialEmpty) {
    window.GetDocument().SetInitialEmptyDocument();
    // It has begun rendering before it had any frames, and paints something
    // only once it has changed. A frame before that, or one for the document
    // that a new window has until its own one comes, would take the vsync at
    // which the next document can have its first.
    window.GetDocument().RequestLayoutAtNextChange(LayoutReason::kPaintTiming);
    // The tab's initial entry, which the first navigation replaces, and a
    // child frame's own about:blank, which has none in the session history
    // until frames have entries of their own.
    window.SetCurrentHistoryItem(
        parent_ ? HistoryItem::Create(GURL(url::kAboutBlankURL))
                : history().CurrentRoot().item());
  }
  // A frame's viewport is its element's content box, which Window::
  // SetLayoutSize() tells it once that is laid out. The rest is the Machine's,
  // as its window's is.
  PageStart start = runner_->start();
  if (parent_) {
    start.viewport_width = 0;
    start.viewport_height = 0;
  }
  window.SetStart(start, connection);
  window.SetDocumentId(document);
  window.SetDocumentLoadTiming(chrome_object_data_->load_timing.Get());
  const ExecutionContext::ConsoleSink console = base::BindRepeating(
      [](const SendFrame& send, ConsoleLevel level, std::string text) {
        PageConsoleMessage message;
        message.level = level;
        // A message may hold what a page gave, such as the value that an
        // enumeration lacks, and goes no further than a Page message can.
        base::TruncateUTF8ToByteSize(text, kMaxConsoleTextSize, &message.text);
        send.Run(EncodeConsole(message));
      },
      runner_->send());
  window.SetConsoleSink(console);
  // Its worklets' scopes, whose console is the window's.
  worklet_scopes_ = std::make_unique<PageWorkletScopes>(
      isolate, runner_->reporter(), console);
  window.SetWorkletScopeFactory(worklet_scopes_.get());
  window.GetDocument().GetContentSecurityPolicy()->BindToDelegate(window);
}

void PageFrame::InheritInsecureRequestPolicy() {
  // A parent in another process replicates its policy and set to the frame's,
  // as RemoteSecurityContext has them.
  if (parent_) {
    window_->InheritInsecureRequestPolicy(*parent_->window_);
  }
}

void PageFrame::EndOldDocumentInWindow() {
  // Its fetches fail, as Chrome's do, and the next document starts with none
  // of its responses; the old fetcher goes from a later task, in case one of
  // its clients runs below.
  fetcher_->Abort();
  base::SequencedTaskRunner::GetCurrentDefault()->DeleteSoon(
      FROM_HERE, std::move(fetcher_));
  fetcher_ = std::make_unique<PageFetcher>(
      runner_->requests(), PageFetcher::Kind::kDocument, *window_);
  window_->SetFetcher(fetcher_.get());
  worker_starter_->TerminateWorkers();
  animation_frames_->DropEvents();
  window_->ResetBackForwardCacheBlockers();
  // Document::Shutdown(): its slots fire no slotchange that waits, and the
  // mouse is over none of its elements and holds none down. Its view
  // transitions end.
  if (window_->HasDocument()) {
    MutationObserver::CleanSlotChangeList(window_->GetDocument());
    window_->GetDocument().ClearHoverAndActive();
    if (DocumentViewTransitions* const transitions =
            window_->GetDocument().GetViewTransitions()) {
      transitions->DidShutDownDocument();
    }
  }
}

void PageFrame::DetachWindow() {
  v8::Isolate* const isolate = runner_->isolate();
  const v8::Local<v8::Context> context = context_.Get(isolate);
  {
    // LocalDOMWindow::FrameDestroyed(): every listener of the document's
    // nodes and of the window goes, before the context does, so that none of
    // them runs again, not even one of a node that moves to another document.
    const v8::Context::Scope old_scope(context);
    Window::Current().GetDocument().RemoveAllEventListenersRecursively();
    // The old window's timers and fetches stop with its context.
    Window::Current().SetTimers(nullptr);
    Window::Current().SetIdleTasks(nullptr);
    Window::Current().SetAnimationFrames(nullptr);
    Window::Current().SetFetcher(nullptr);
    Window::Current().SetNavigationClient(nullptr);
    Window::Current().SetFrame(nullptr);
    Window::Current().SetTasks(nullptr);
    Window::Current().SetWorkerStarter(nullptr);
    Window::Current().SetLocalNetworkPermissionHost(nullptr);
    Window::Current().SetWorkletScopeFactory(nullptr);
    // Document::Shutdown(): its slots fire no slotchange that waits, and the
    // mouse is over none of its elements and holds none down.
    if (Window::Current().HasDocument()) {
      MutationObserver::CleanSlotChangeList(Window::Current().GetDocument());
      Window::Current().GetDocument().ClearHoverAndActive();
    }
  }
  // A timer, an idle or animation frame callback, a task or a fetch's client
  // of the window may be what removed its frame, and still run, so what runs
  // them only stops now. It goes with the frame, which the runner keeps until
  // the task ends, or once the next window's takes its place.
  timers_->Stop();
  idle_tasks_->Stop();
  animation_frames_->Stop();
  fetcher_->Stop();
  window_tasks_->Stop();
  runner_->reporter().ContextDestroyed(context);
  chrome_object_data_->detached = true;
}

std::unique_ptr<DocumentLoader> PageFrame::Take(DocumentLoader& loader) {
  if (opening_.get() == &loader) {
    return std::move(opening_);
  }
  CHECK_EQ(provisional_.get(), &loader);
  return std::move(provisional_);
}

}  // namespace mitto
