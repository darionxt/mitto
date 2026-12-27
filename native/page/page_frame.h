// Copyright (C) 1998, 1999 Torben Weis <weis@kde.org>
//                     1999 Lars Knoll <knoll@kde.org>
//                     1999 Antti Koivisto <koivisto@kde.org>
//                     2000 Simon Hausmann <hausmann@kde.org>
//                     2000 Stefan Schimanski <1Stein@gmx.de>
//                     2001 George Staikos <staikos@kde.org>
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009, 2010, 2011 Apple Inc. All
// rights reserved.
// Copyright (C) 2005 Alexey Proskuryakov <ap@nypop.com>
// Copyright (C) 2008 Nokia Corporation and/or its subsidiary(-ies)
// Copyright (C) 2008 Eric Seidel <eric@webkit.org>
// Copyright (C) 2008 Google Inc.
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
// Copyright (C) 2008, 2009, 2011 Google Inc. All rights reserved.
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
//
// Copyright 2013 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// A frame of a Page, on the Page program's main thread: its window's context,
// with what the window runs in it, and the loader of its document and that of
// the navigation that waits for its response, as Blink's LocalFrame,
// LocalWindowProxy and FrameLoader, and content's RenderFrameImpl, keep them.
// Each document that the frame loads gets a window in a context of its own,
// whose timers, idle callbacks, animation frames, fetches, tasks and workers
// the frame keeps until the next document takes its place.
//
// It is each of its windows' NavigationClient: a navigation that a document
// starts goes to the Session as a request of Kind navigation, and its
// response, unless it has none, takes the place of the document once the old
// one has unloaded, as Blink's FrameLoader::CommitNavigation() has it.
//
// A Page's frames make a tree: the top-level frame, which the Page opens
// with, and a child for each iframe or frame element of a frame's document,
// which holds the child as long as the element is in that document.
//
// Upstream: third_party/blink/renderer/core/frame/local_frame.cc
// Upstream: third_party/blink/renderer/bindings/core/v8/local_window_proxy.cc
// Upstream: third_party/blink/renderer/core/loader/frame_loader.cc
// Upstream: content/renderer/render_frame_impl.cc

#ifndef MITTO_PAGE_PAGE_FRAME_H_
#define MITTO_PAGE_PAGE_FRAME_H_

#include <stdint.h>

#include <list>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "base/containers/circular_deque.h"
#include "base/functional/callback.h"
#include "base/memory/raw_ptr.h"
#include "base/memory/raw_ref.h"
#include "base/memory/scoped_refptr.h"
#include "base/memory/weak_ptr.h"
#include "base/time/time.h"
#include "mitto/content_security_policy.h"
#include "mitto/dom/blob_data.h"
#include "mitto/dom/document_parser.h"
#include "mitto/dom/event_loop.h"
#include "mitto/dom/fetcher.h"
#include "mitto/dom/frame.h"
#include "mitto/dom/history_item.h"
#include "mitto/dom/lock_service.h"
#include "mitto/dom/navigation_client.h"
#include "mitto/dom/navigation_rate_limiter.h"
#include "mitto/dom/permissions_policy_state.h"
#include "mitto/dom/sandbox_flags.h"
#include "mitto/page/browsing_context_groups.h"
#include "mitto/page/origin_agent_cluster.h"
#include "mitto/page/session_history.h"
#include "mitto/page_messages.h"
#include "url/gurl.h"
#include "url/origin.h"
#include "v8/include/cppgc/persistent.h"
#include "v8/include/v8-context.h"
#include "v8/include/v8-local-handle.h"
#include "v8/include/v8-persistent-handle.h"

namespace mitto {

class AnimationFrameController;
struct ChromeObjectData;
class DOMTimerCoordinator;
class Document;
class DocumentLoadTiming;
class DocumentLoader;
class IdleTaskController;
class PageFetcher;
class HTMLFrameOwnerElement;
class PageStorageHosts;
class PageWindow;
class PageWorkerStarter;
class PageWorkletScopes;
class ScriptRunner;
class Window;
class WindowTasks;

class PageFrame final : public NavigationClient, public Frame {
 public:
  // A frame of the Page that `runner` runs, whose ID in the Page is `id`: the
  // top-level one, or for a `parent` the child that `owner` holds, named
  // `name`.
  PageFrame(ScriptRunner& runner,
            uint64_t id,
            PageFrame* parent = nullptr,
            HTMLFrameOwnerElement* owner = nullptr,
            std::u16string name = std::u16string());

  PageFrame(const PageFrame&) = delete;
  PageFrame& operator=(const PageFrame&) = delete;

  ~PageFrame() override;

  // The frame's ID in the Page, which it keeps as long as it lives and no
  // other frame of the Page ever has, as Chrome's FrameTreeNode ID.
  uint64_t id() const { return id_; }

  // Makes the frame's first window, whose document is an initial about:blank,
  // as Blink makes a frame's, and whose navigator.connection gives
  // `connection`: a top-level frame's has an opaque origin, as a tab's has,
  // and a child's its parent's document's origin.
  void Start(const PageConnection& connection);
  // The same for the top-level frame of a window that `opener`'s current
  // document opens as `params` asks, as Chrome's browser makes its main frame
  // and Blink its initial about:blank: of the opener's document's origin, with
  // its policies, in its agent cluster, and a secure context if the opener's
  // is, unless the window has no opener or the sandbox that it takes of the
  // opener's makes its origin opaque. The Session hears that the window opened
  // before it hears of the document.
  void StartWindow(const PageConnection& connection,
                   PageFrame& opener,
                   const NewWindowParams& params);
  // The window that the frame's tree is of, as its top-level frame belongs to
  // it.
  PageWindow& page_window();
  void SetPageWindow(PageWindow* window) { page_window_ = window; }
  // The top-level frame's: the browsing instance of its current document, and
  // those that it keeps the agent clusters of, which are that one, those that
  // a traversal may go into and those of the documents that its records hold.
  uint64_t browsing_instance() const { return browsing_instance_; }
  void CollectLiveBrowsingInstances(std::set<uint64_t>& live) const;
  // The top-level frame of a window that closes, as Chrome's browser closes
  // its WebContents: the window's page goes hidden, its loading stops, its
  // documents unload and go, and so does each that its back/forward cache
  // keeps.
  void CloseWindow();

  // The context of the frame's current window, or an empty one before
  // Start().
  v8::Local<v8::Context> context() const;
  // The frame among this one and those under it whose window's document the
  // Session knows as `document`, or null.
  PageFrame* FindFrameOfDocument(uint64_t document);

  // LocalFrameMojoHandler::MixedContentFound(): the frame hears of mixed
  // content that Chrome's browser found of its navigation `found.navigation`,
  // which `mixed_content`'s document makes mixed content: its window's
  // console says so, at the place that it began, and each of its policies
  // with block-all-mixed-content reports the URL that it started at. Nothing
  // for a navigation that has ended or that the frame let go of, and false
  // for a number that is no navigation of the frame whose request is still
  // open, as the Session sends the message before the request's end.
  bool MixedContentFound(const PageMixedContent& found,
                         const Window& mixed_content);

  // Has the navigation that the Session makes when the Page opens load the
  // frame's document, if it makes one.
  void ExpectOpeningNavigation();

  // Frame:
  Window* DomWindow() const override;
  Frame* Parent() const override;
  size_t ChildCount() const override;
  Frame* ChildAt(size_t index) const override;
  HTMLFrameOwnerElement* Owner() const override;
  const std::u16string& Name() const override;
  void SetName(std::u16string name) override;
  bool IsLoading() const override;
  Frame* CreateChildFrame(HTMLFrameOwnerElement& owner,
                          std::u16string name) override;
  void NavigateFromOwner(const GURL& url,
                         FetchReferrerPolicy referrer_policy,
                         bool replace_current_item) override;
  void Detach() override;
  NavigationRateLimiter& GetNavigationRateLimiter() override;
  void DidChangeIframeAttributes() override;
  void AddBlockedPopup() override;
  Frame* CreateNewWindow(const NewWindowParams& params) override;
  std::vector<Frame*> RelatedPages() override;
  bool OpenedByDom() const override;
  bool AllowsPopups() const override;
  uint64_t SessionStorageNamespace() const override;
  bool MayCloseWindow() override;
  void CloseSoon() override;
  void CommitXsltResult(std::u16string source,
                        const std::u16string& mime_type,
                        const std::optional<std::u16string>& encoding) override;
  void CommitJavaScriptUrlResult(std::u16string result) override;

  // NavigationClient:
  void BeginNavigation(const NavigationRequest& request) override;
  void TakeFragmentFromAnotherProcess(bool user_gesture,
                                      base::OnceClosure commit) override;
  void DidCommitSameDocumentNavigation(const HistoryItem& item,
                                       FrameLoadType type) override;
  void DidUpdateCurrentHistoryItem(const HistoryItem& item) override;
  void DidSaveScrollState(const HistoryItem& item) override;
  void DidChangeProtectUrlInNavigationApi(bool protect) override;
  HistoryCounts GetHistoryCounts() const override;
  void NavigateBackForward(int offset) override;
  void NavigateToNavigationApiKey(const std::u16string& key) override;
  void DidOpenDocument(const Window& opener) override;
  void DidAddContentSecurityPolicy(const Window& window,
                                   std::string_view content) override;
  void DidDropNavigation() override;
  bool HasProvisionalNavigation() const override;
  void CancelClientNavigation() override;
  void StopAllLoaders(bool reopens) override;
  // As the frame goes: its fetches that end then fail
  // (PageFetcher::StopFetching()), and its window's that the Page answers
  // itself (ExecutionContext::StopLoading()), and its frames' first in the
  // subtree's.
  void StopFetching();
  void StopFetchingSubtree();
  // FrameLoader::StopAllLoaders() with abort_client, as the frame goes: the
  // ongoing navigate event of each window of the subtree in the frame's
  // process aborts, its frames' first, such as one of a navigation that
  // Chrome's browser dropped, which stays ongoing until then.
  void InformSubtreeAboutCanceledNavigation();

  // NavigationRequest::CheckForIsolationOptIn(), as the final response of a
  // navigation in the top-level frame's tree at `url` asks for `requested`
  // and Chrome's browser has yet to decide what comes of it: the first time
  // that the response's origin, where it may ask, asks for either agent
  // cluster, each browsing instance where a document of the origin committed,
  // or where another navigation's response of it waits to commit, keeps the
  // default isolation for it. Of the top-level frame, which hears it whether
  // or not the navigating frame is there still.
  void RecordOriginAgentClusterRequest(const GURL& url,
                                       OriginAgentClusterValue requested);
  // AddOriginAgentClusterStateIfNecessary(), as Chrome's browser picks the
  // frame host of a response of `url`, which asked for `requested`, in
  // browsing instance `browsing_instance`: what the Page's
  // OriginAgentClusters keeps for its URL's origin, whatever sandbox the
  // document gets, where that origin may ask. Of the top-level frame too, for
  // a frame's response, whether or not the frame is there still.
  void RegisterOriginAgentClusterResponse(const GURL& url,
                                          OriginAgentClusterValue requested,
                                          uint64_t browsing_instance);
  base::WeakPtr<PageFrame> GetWeakPtr() { return weak_factory_.GetWeakPtr(); }

  // What a loader of the frame calls.
  //
  // RenderFrameHostManager's pick of the frame host for the response of
  // `loader`'s navigation at `url`, which has started: its browsing instance,
  // as CommitNavigation() picks it, a traversal's entry's, a new one, which
  // this gives as none, where the browser swaps proactively or for the
  // response's Cross-Origin-Opener-Policy, and otherwise the current one, the
  // top-level frame's for a frame.
  std::optional<uint64_t> PickBrowsingInstance(const DocumentLoader& loader,
                                               const GURL& url);
  // The response of `loader`'s navigation has come: the frame's document
  // stops loading and unloads, and a new context's document at `url` takes
  // its place, which this returns: an XMLDocument of `xml_content_type`
  // where one is given, in a cross-origin isolated agent if
  // `cross_origin_isolated`, in an agent cluster that its response's
  // Origin-Agent-Cluster header, which asked for `origin_agent_cluster`, and
  // the documents of its origin before it decide. `loader` becomes the
  // document's. Null if a listener of the old document's unload events, or
  // of its frames', took the frame away: the response goes, and so does
  // `loader`, from a later task.
  Document* CommitNavigation(
      DocumentLoader& loader,
      const GURL& url,
      base::TimeTicks navigation_start,
      const PageConnection& connection,
      PageCrossOriginIsolation isolation,
      const PermissionsPolicyHeaders& policy_headers,
      OriginAgentClusterValue origin_agent_cluster,
      const std::optional<std::u16string>& xml_content_type = std::nullopt);
  // `loader`'s navigation ended with no response, with `net_error`: the frame
  // keeps its document, or a child frame commits Chrome's error page for a
  // navigation that failed. `loader` goes.
  void NavigationEndedWithoutDocument(DocumentLoader& loader, int net_error);
  // The Session restores the document that `loader`'s traversal goes to,
  // which the back/forward cache keeps, in place of a response: the frame's
  // document is stored or unloads, as at any commit, and the kept one takes
  // its place, thaws, and shows again, as Chrome's browser restores a page
  // from its BackForwardCacheImpl. `loader` goes.
  void RestoreDocument(DocumentLoader& loader);
  // The response of the frame's navigation `number` has come, or its end or its
  // restore. While the page's asks before it wait for their answers, it goes
  // behind them, and PageRequests::DeliverHeld() hands it over. Returns whether
  // it waits.
  bool QueueResponse(uint64_t number);
  // A top-level frame takes the focus if no frame has it, as a navigation has
  // given it a new document: the frame that had the focus went with the last
  // one. RenderFrameHostManager::CommitPending() focuses the view of the new
  // page, and Blink's FocusController::FocusHasChanged() then its main frame.
  void FocusTopLevelFrame();
  // The Session asks for the stored document `document` to go, as another of
  // its documents waits for what that one holds, or as the traversal that
  // waits to restore it gets a response instead. One that is back, or has
  // gone, is not stored.
  void OnEvictDocument(uint64_t document);
  // The microtasks of the documents that the back/forward cache keeps wait from
  // now, at a task's end, until they come back.
  void PauseStoredMicrotasks();
  // How the current window's document loads, which its document's loading
  // fills in, and performance.timing and window.chrome read.
  DocumentLoadTiming& document_load_timing();
  // The origin that the frame's parent's document committed, which CSP
  // Embedded Enforcement checks a response's Allow-CSP-From against and gives
  // a local URL's required policy for 'self', or an opaque one for the
  // top-level frame.
  url::Origin ParentOrigin() const;
  // The policy that CSP Embedded Enforcement requires the frame's document to
  // enforce, which the frame's children's navigations take, as
  // RenderFrameHostImpl keeps it from the navigation that committed it, or
  // null.
  const network::ContentSecurityPolicy* RequiredCsp() const {
    return required_csp_ ? &*required_csp_ : nullptr;
  }

 private:
  // Takes `loader` from where the frame holds it, as the opening navigation's
  // or the one that waits.
  std::unique_ptr<DocumentLoader> Take(DocumentLoader& loader);
  // Has the history go to entry `index` from a later task, as Chrome's
  // browser takes the renderer's message: the entry it is when asked, which
  // a navigation that commits meanwhile does not change, and whose traversal
  // a later go() counts from until the history moves. A traversal that goes
  // nowhere ends the traverseTo() of `key` in the window of `asker`, the frame
  // that asked, which `held` says that its sandbox holds to itself and the
  // frames under it.
  void QueueTraversal(size_t index,
                      std::optional<std::u16string> key,
                      base::WeakPtr<PageFrame> asker,
                      bool held);
  // Runs `task` from a later task of the DOM manipulation task source, in the
  // frame's window of that time, as Chrome's browser answers the frame,
  // unless the frame has gone.
  void PostHistoryTask(base::OnceClosure task);
  // What Chrome's browser does for a page that asked for it: a task, and the
  // type to run it as.
  struct BrowserAnswer {
    TaskType type;
    base::OnceClosure task;
    // A traversal, whose ask takes a task to come to the browser.
    bool is_traversal = false;
    bool is_posted = false;
  };
  // One that runs `task` as PostHistoryTask() does.
  BrowserAnswer AnswerInWindow(TaskType type, base::OnceClosure task);
  // Posts `answer`, or has it wait behind the traversals that the page asked
  // for before, while one is on its way.
  void PostBrowserAnswer(BrowserAnswer answer);
  // Of the top-level frame: the next traversal of the line has come to the
  // browser, and the answer that is first in the line is posted, once its ask
  // has come, and runs.
  void TakeNextTraversal();
  void PostNextBrowserAnswer();
  void RunBrowserAnswer();
  void RunInCurrentWindow(base::OnceClosure task);
  // The task of a traversal to the entry of ID `entry_id`, which goes nowhere
  // if a new entry has pruned it since, and cancels the traverseTo() of `key`
  // then.
  void GoToEntry(uint64_t entry_id,
                 std::optional<std::u16string> key,
                 base::WeakPtr<PageFrame> asker,
                 bool held,
                 bool user_gesture,
                 uint64_t ask);
  // Ends the traverseTo() of `key` in the frame's window, from a later task.
  void CancelTraverseTo(std::u16string key);
  // Of the top-level frame: back() or forward() of `asker`'s window, by
  // `offset` entries.
  void GoBackForward(int offset, PageFrame& asker);
  // NavigateToExistingPendingEntry(): whether the frame's sandbox keeps it
  // from navigating the top-level frame, which holds its traversals to itself
  // and the frames under it. The controller discards any other that it asks
  // for as the ask comes, with the pending entry, before any frame's
  // navigation changes.
  bool SandboxedFromTop() const;
  // DoesSandboxNavigationStayWithinSubtree(): whether the traversal to the
  // entry at `index` navigates only `frame` and frames under it, which the
  // top-level frame's traversal within its document, where no frame's entry
  // differs, does not. Called on the top-level frame.
  bool TraversalStaysWithin(PageFrame& frame, size_t index);
  // NotifyNavigationApiOfDisposedEntries(): each frame's document hears of
  // the entries of its frame that the session history dropped. Called on the
  // top-level frame.
  void NotifyNavigationApiOfDisposedEntries();
  // NavigateToExistingPendingEntry() for the top-level frame: a traversal to
  // entry `index`, of the top-level frame if its entry differs, within its
  // document if it is of the document's, or else of each frame whose entry
  // differs, which a frame that is gone leaves to a traversal within the
  // top-level document. Returns whether it went there or to a document's
  // navigate event, which may cancel it, but false where the top-level
  // document's canceled it, which cancels the frames' traversals too.
  bool GoToIndex(size_t index);
  // Whether a traversal of frame `frame_id` to `entry`, of its document's
  // sequence, makes the document again: one that has committed no navigation,
  // as Chrome's controller asks each frame's RenderFrameHost
  // (DetermineActionForHistoryNavigation()), to an entry that the document
  // made again may be at, while it stays within the document for another, a
  // Known Gap, where Chrome's browser loads that URL.
  bool MakesDocumentAgain(uint64_t frame_id, const FrameNavigationEntry& entry);
  // What frame `frame_id`, 0 for this top-level frame, shows now, as
  // SessionHistory::FramesToNavigateTo() compares an entry with it: its
  // window's item and its document's origin, or its entry in the current
  // entry for a window with no item. Nothing for a frame that is not there.
  std::optional<SessionHistory::ShownEntry> ShownEntryOf(uint64_t frame_id);
  // A traversal of this child frame to `entry`, of entry `index`: within the
  // document for one of the document's, a srcdoc's as BeginSrcdocTraversal()
  // says, else as BeginTraversal() for another document whose navigation the
  // Session made. Returns whether it started; an entry of another document
  // that the Page made itself, such as an about:blank's, starts nothing, a
  // Known Gap.
  bool BeginFrameTraversal(scoped_refptr<FrameNavigationEntry> entry,
                           size_t index);
  // Starts the traversals of the frames of `frames` to their entries, of
  // entry `index`. Returns whether any started.
  bool BeginFrameTraversals(
      const std::vector<
          std::pair<uint64_t, scoped_refptr<FrameNavigationEntry>>>& frames,
      size_t index);
  // Starts the frames' traversals that wait for the top-level document's
  // commit of item `item_sequence_number`, if that is the item they wait for,
  // and drops them otherwise.
  void RunDeferredFrameTraversals(int64_t item_sequence_number);
  // Drops the frames' traversals that wait, those for the top-level
  // document's item `item_sequence_number` where given, and ends the
  // traverseTo() that asked for them.
  void DropDeferredFrameTraversals(std::optional<int64_t> item_sequence_number);
  // The frame of ID `id` among this one and those under it, or null.
  PageFrame* FindFrame(uint64_t id);
  // The ID by which the session history knows the frame's parent: 0 for the
  // top-level frame, whose entry is the root.
  uint64_t HistoryParentId() const;
  // Adds the records that the traversals of this frame and its frames keep,
  // and that of each first document that one of them shows, whose entry may
  // name it yet.
  void CollectTraversalRecords(std::set<uint64_t>& records) const;
  // NavigateToExistingPendingEntry() for a traversal to the entry that the
  // history is at: discards the pending entry and stops every frame's
  // loading. Called on the top-level frame.
  void StopLoadingForTraversal();
  // FrameTreeNode::StopLoading() for this frame and its frames: ends each
  // one's navigation that has not committed, but for one that began after
  // the page asked for the running traversal.
  void ResetNavigations();
  // Gives this frame, and each frame above it, an entry in the current entry
  // where it has none yet, from its document's current item, such as the
  // about:blank of a frame that holds a frame.
  void EnsureHistoryNode();
  // The index that Chrome's controller counts a renderer's traversal from.
  size_t CurrentEntryIndex() const;
  // Where the history is once the error page of unloading_error_page_
  // commits, from the entries as they are, or null. Top-level only.
  std::optional<HistoryCounts> UnloadingErrorPageCounts() const;
  // The index of the new entry that the error page of unloading_error_page_
  // adds after the current one, in place of the forward ones, or null.
  // Top-level only.
  std::optional<size_t> UnloadingErrorPageNewEntryIndex() const;
  // The session history's entries that the error page of
  // unloading_error_page_ leaves, from `first` up to before `end`, as they
  // are before it commits: all of them where it adds no entry, and else
  // none of those that its entry prunes or drops. Top-level only.
  struct EntryRange {
    size_t first = 0;
    size_t end = 0;
  };
  EntryRange EntriesLeftByUnloadingErrorPage() const;
  // The ID of the session history's entry at `index`, or of the new entry
  // that the error page of unloading_error_page_ adds there. Top-level only.
  uint64_t EntryIdAt(size_t index) const;
  // Whether a traversal to the session history's entry at `index` waits in
  // this frame or in a frame under it, or commits there until the session
  // history has it, or, for the top-level frame, waits for its document to
  // commit, as a NavigationRequest of a traversal holds Chrome's pending
  // entry while it lives.
  bool WaitsToTraverseTo(size_t index) const;
  // The tab's session history, which the top-level frame keeps entries in,
  // and the top-level frame, which a child's traversals go through until
  // frames have entries of their own.
  SessionHistory& history() const;
  PageFrame& Top();
  // For a frame, the browsing instance of its page, where Chrome's browser
  // picks the frame host of its navigation's response; none for the
  // top-level frame, whose next document may go to another.
  std::optional<uint64_t> FrameBrowsingInstance();
  // A traversal to `entry`, of entry `index`, of another document: the
  // document's beforeunload, then its navigate event for an entry of its
  // origin, which the page can neither cancel nor intercept, then the Session
  // repeats the navigation that the entry holds, and its response takes the
  // document's place with the entry's own state. Returns whether the Session
  // was asked.
  bool BeginTraversal(const FrameNavigationEntry& entry, size_t index);
  // Tells the Session of the records that no entry holds any more, nor the
  // document `live_document`.
  void ReleaseRecords(uint64_t live_document);
  // ReleaseRecords() from a task of its own, once for the frames that a task
  // removes, however many, so that the history is gone through once, or
  // before the library makes another frame's record, whichever comes first.
  void ReleaseRecordsSoon();
  void ReleaseRecordsOfRemovedFrames();
  // Whether a traversal to another document waits for its response, or runs
  // its beforeunload and navigate events, which Chrome's browser lets nothing
  // that the page starts take the place of.
  bool TraversalWaits() const;
  // Chrome's browser takes a navigation of the frame that a document of another
  // process asked it for.
  void DidTakeNavigationFromAnotherProcess(bool user_gesture);

  // What the browser makes of what the old document asks as its last events
  // run and another takes its place: nothing, as it unloads; its history
  // changes, as the back/forward cache takes it; or nothing, and the cache
  // lets it go, once it is there, as IsInactiveAndDisallowActivation() evicts
  // a page.
  enum class Leaving { kNo, kUnloads, kStays, kCached };

  // The back/forward cache of the top-level frame, as Chrome's
  // BackForwardCacheImpl keeps a tab's pages: a document that a navigation
  // leaves, if Chrome would keep it, stays with its context and what runs in
  // it, frozen, until a traversal to its own entry restores it, or it goes.
  struct StoredDocument;
  // Whether `document`, in `window`, has one of the reasons of Chrome's that
  // keep its page out of the cache for good, those of a document of a no-store
  // page's origin too where `no_store_context`.
  static bool HasStickyBlocker(const Document& document,
                               const Window& window,
                               bool no_store_context);
  // The reasons of Chrome's that keep the current document, `document`, out
  // of the cache whenever it is left, and that the browser knows before a
  // navigation starts, its frames' among them:
  // GetFutureBackForwardCacheEligibilityPotential().
  bool MayStoreDocument(const Document& document) const;
  // RenderFrameHostManager::ShouldProactivelySwapBrowsingInstance(): whether
  // a navigation of `type` to `url` gives the next document a browsing
  // instance of its own, which the cache needs to keep the current one.
  bool SwapsBrowsingInstance(const Document& document,
                             FrameLoadType type,
                             const GURL& url) const;
  // BackForwardCacheImpl::CanStorePageNow(), with the reasons that a Page can
  // have: whether the current document, `document`, goes into the cache as
  // the next document commits in browsing instance `next_browsing_instance`.
  bool CanStoreDocument(const Document& document,
                        uint64_t next_browsing_instance) const;
  // Runs the events of the current document, `document`, as the cache takes
  // it and the next one commits in `next_browsing_instance`, where the browser
  // has it as `leaving` says while it hides and in the cache while it freezes.
  // Its Web Locks have it in the cache as it hides unless `hides_active`, as
  // Chrome's browser has it but for a new page of the same site, which commits
  // in the same process. Returns whether it goes into the cache: a listener
  // may keep it out after all, which unloads it with no more events, as Chrome
  // evicts it once it has stored it.
  bool LeaveForBackForwardCache(Document& document,
                                uint64_t next_browsing_instance,
                                Leaving leaving,
                                bool hides_active);
  // The back/forward cache keeps the document of `window`, or no longer does:
  // once it does, who asks for a lock that the window holds evicts it.
  // `stay` is its stay as the lock service has it.
  void SetLocksInactive(Window& window, scoped_refptr<LockStay> stay);
  static void SetLocksActive(Window& window, scoped_refptr<LockStay> stay);
  // Whether the browser ignores what the old document asks as it leaves, which
  // lets it go if the cache has it already.
  bool IgnoresLeavingDocument();
  // The browsing instance of document `document`, which a traversal to an
  // entry of its puts the new document in, as Chrome's entry keeps its
  // SiteInstance.
  uint64_t BrowsingInstanceOf(uint64_t document);
  // RenderFrameHostImpl::HasCommittingNavigationRequestForOrigin() and
  // NavigationRequest::HasCommittingOrigin(), as the walk of
  // RecordOriginAgentClusterRequest() asks them of the frame: where the
  // frame's navigation that the Session makes as the Page opens, or that a
  // document started, has reached its response at a URL of `origin`, which
  // has yet to commit, or failed there and its error page has yet to commit,
  // its browsing instance keeps the default isolation for the origin in
  // `clusters`. That is the frame's, `frame_browsing_instance`, until Chrome's
  // browser picks the frame host as the response starts, and the one that
  // the response commits in from then on, but for a new one, where the
  // commit gives what the walk would, as the origin has asked by then.
  void RegisterCommittingNavigations(const url::Origin& origin,
                                     uint64_t frame_browsing_instance,
                                     OriginAgentClusters& clusters) const;
  // How a navigation that is not a traversal goes in the session history:
  // the opening one, if `opening`, in place of the initial entry.
  FrameLoadType LoadTypeOf(bool opening) const;
  // What Chrome's NavigationRequest decides of the agent cluster of a
  // document of `origin`, the one that it commits with, which a sandbox or a
  // data: URL may have made opaque, that commits in this frame in browsing
  // instance `browsing_instance` and asked for `requested`: none, keyed by its
  // site, for an origin that IsValidOriginForOriginAgentClusterOptIn()
  // refuses, in the process of its precursor's documents for an opaque one,
  // where the renderer still keys an opaque one by itself, and otherwise what
  // the Page's OriginAgentClusters gives.
  OriginAgentClusterIsolation DecideOriginAgentCluster(
      const url::Origin& origin,
      OriginAgentClusterValue requested,
      uint64_t browsing_instance);
  // The current window, whose document has had its pagehide,
  // visibilitychange and freeze, goes into the cache, frozen, with `loader`,
  // and the Session hears of it before the next document.
  void StoreDocument(std::unique_ptr<DocumentLoader> loader);
  // The stored document that a traversal to the entry of item
  // `item_sequence_number` restores: the one that the cache stored at that
  // entry, or null.
  StoredDocument* FindStoredDocument(int64_t item_sequence_number);
  // The stored documents of `browsing_instance` go, as the pages that a
  // traversal takes a new page into, or out of, conflict with them.
  void EvictBrowsingInstance(uint64_t browsing_instance);
  // The stored document `document` goes, with no event, as Chrome evicts a
  // page, and the Session hears of it, unless a traversal waits to restore
  // it, which takes it anyway.
  void EvictDocument(uint64_t document);
  // `stored`, which the cache let go, goes with its context.
  static void Drop(v8::Isolate* isolate,
                   std::unique_ptr<StoredDocument> stored);
  // The same if a request of it is still open, once its time is up:
  // kNetworkRequestTimeout.
  void EvictLoadingDocument(uint64_t document);
  // The traversal that waited to restore a stored document ended otherwise:
  // the document goes, as Chrome's GetOrEvictEntry() evicts it then.
  void EndRestore();
  // Freezes what runs in `stored`'s context, which waits until it thaws.
  static void Freeze(StoredDocument& stored);
  // Frames come again to the restored document `document`.
  void ResumeAnimationFrames(uint64_t document);

  // Makes a new context, whose window has an empty document at `url`, the
  // response of navigation `navigation`, in place of the current one, tells
  // the Session of it, and returns the document. The old window's timers,
  // idle callbacks, animation frames, fetches, tasks and workers stop with
  // its context. The new window's performance.timeOrigin is
  // `navigation_start`, and its navigator.connection gives `connection`, and
  // its agent is cross-origin isolated if `cross_origin_isolated`, and its
  // response's headers say `policy_headers` of its permissions policy. With
  // `xml_content_type`, the document is an XMLDocument of that MIME type, as
  // Blink's DocumentInit makes one for an XML response, and otherwise an
  // HTMLDocument. Its agent cluster is as `agent_cluster` says, which Chrome's
  // browser decided of the response's Origin-Agent-Cluster header, which
  // asked for `origin_agent_cluster`, and which the console warns of where
  // the two differ.
  Document& CommitDocument(
      uint64_t navigation,
      const GURL& url,
      base::TimeTicks navigation_start,
      const PageConnection& connection,
      PageCrossOriginIsolation isolation,
      const PermissionsPolicyHeaders& policy_headers,
      OriginAgentClusterValue origin_agent_cluster,
      OriginAgentClusterIsolation agent_cluster,
      const std::optional<std::u16string>& xml_content_type,
      bool continues_document_sequence);
  // Makes a window's context, with what Chrome's renderer adds to it, whose
  // time origin is `time_origin` and whose document's origin is `origin`,
  // which decides whether it is a secure context and its security token, in
  // a cross-origin isolated agent if `cross_origin_isolated`, and in an agent
  // cluster of its own, whose token is its own, if
  // `isolated_by_document_policy`. A frame that had
  // a context passes its WindowProxy, the old context's global proxy, which
  // the old context has let go, so that the new context takes it, as
  // LocalWindowProxy reinitializes on the same global proxy.
  // Whether its document's origin is potentially trustworthy, or was before a
  // sandbox made it opaque, decides with the parent's context whether the
  // context is a secure one.
  v8::Local<v8::Context> NewContext(
      base::TimeTicks time_origin,
      const url::Origin& origin,
      bool is_trustworthy,
      bool cross_origin_isolated,
      bool isolated_by_document_policy,
      v8::Local<v8::Object> global_proxy = v8::Local<v8::Object>());
  // The security token of a context of the Page whose document has
  // `origin`, an opaque one, in the same isolation by
  // Document-Isolation-Policy, or an empty handle if no frame's document of
  // any window has it.
  v8::Local<v8::Value> TokenOfOpaqueOrigin(
      const url::Origin& origin,
      bool isolated_by_document_policy) const;
  // Gives `context` the security token of a document of `origin`, which
  // contexts of one origin share.
  void SetOriginSecurityToken(v8::Local<v8::Context> context,
                              const url::Origin& origin,
                              bool isolated_by_document_policy) const;
  // Gives the frame's context the security token of `document`, which
  // commits in its window, as Blink's window proxy takes it then.
  void UpdateSecurityToken(const Document& document);
  // Whether a document of `origin` that the frame makes is cross-origin
  // isolated, CrossOriginIsolatedCapability(): its agent cluster is, as
  // `agent_isolated` says, and its permissions policy, of `container_policy`
  // and `declared` (AllowsIsolation()), has the cross-origin-isolated feature.
  // `response_sandboxed` is whether its response's Content-Security-Policy
  // sandboxes its origin, as the Session says, which the Page does not apply:
  // that opaque origin would have the feature only where the frame's allow
  // lists every origin, a Known Gap, and no document under it would.
  bool IsolatesDocument(bool agent_isolated,
                        const url::Origin& origin,
                        const ParsedPolicy& container_policy,
                        const ParsedPolicy& declared,
                        bool headerless,
                        bool response_sandboxed) const;
  // Whether the permissions policy that a document of `origin` would have in
  // the frame, CreateFromParentPolicy() of its parent's, with
  // `container_policy` and `declared`, has the cross-origin-isolated feature,
  // whose default allowlist is 'self'.
  bool AllowsIsolation(const url::Origin& origin,
                       const ParsedPolicy& container_policy,
                       const ParsedPolicy& declared,
                       bool headerless) const;
  // What the frame's element lets a document that it navigates to now inherit
  // of its parent's permissions policy, and gives `document` that, with what
  // its response's headers declare: one that a navigation to `url` makes, or a
  // frame's initial about:blank, which has no URL here, as in Blink.
  ParsedPolicy PendingContainerPolicy() const;
  void ApplyPermissionsPolicy(Document& document,
                              const GURL& url,
                              ParsedPolicy container_policy,
                              ParsedPolicy declared = {});
  // NavigationRequest::CommitNavigation(): whether a document of `origin` that
  // the frame commits under `sandbox` may navigate the top-level frame, as a
  // document of that frame's origin may, and one of another origin only where
  // the sandbox lets it and its parent's document may too.
  bool CanNavigateTop(const url::Origin& origin, SandboxFlags sandbox) const;
  // Warns of a sandbox that its frame's document can take away.
  void WarnIfSandboxIneffective();
  // DocumentLoader::InitializeWindow(): a frame's window takes its parent's
  // insecure request policy and upgrade insecure navigations set as its new
  // document commits, before the document's own policies add to them.
  void InheritInsecureRequestPolicy();
  // Gives the current context's window its timers, what its fetch() goes
  // through, and what it reads of the browser and the machine, with
  // `connection` for its document, and the ID of its document, which it tells
  // the Session of as made of what `committed` says.
  void AttachWindow(const PageConnection& connection,
                    const PageDocumentCommitted& committed);
  // Tells the Session of the frame's new document, as `committed` says what it
  // is made of, and returns its ID, before anything that it sends. What the
  // document before asked of the Session's storage goes with it.
  uint64_t SendDocumentCommitted(PageDocumentCommitted committed);
  // What goes with the current window's context: its timers, idle callbacks,
  // animation frames, fetches, tasks and workers, and the inspector's and
  // window.chrome's hold on it. What runs them stops, and goes with the frame
  // or once the next window's takes its place, as one of them may be what
  // ended the context.
  void DetachWindow();
  // The storage of a document of `window` that the frame no longer has goes,
  // but for what its objects may still call.
  void DropStorage(Window& window, std::unique_ptr<PageStorageHosts> storage);
  // The frame's children go, each as Detach() has it, when the frame goes or
  // its document goes and its elements with it.
  void DetachChildren();
  // A frame that loaded held its parent's load event back, or an ancestor's,
  // which checks again once the frame stops, as Blink's does: from a task,
  // since the element's removal may still be under way, and not while the
  // parent's own document goes.
  void CheckParentLoadSoon();
  // A srcdoc or an about:blank that waits commits nothing then, and the
  // parent, whose load event it held back, checks again.
  void CancelLocalNavigation();
  // Whether the navigation that waits is a traversal, which Chrome's browser
  // drives, and which its renderer has no client navigation for.
  bool Traverses() const;
  // What the frame's own navigations stop as they start, and as the frame
  // goes: the document's loader and the navigation that waits.
  void StopLoaderAndNavigations();
  // A navigation through the Session that waits for its response ends, as a
  // newer one takes its place.
  void CancelProvisionalNavigation();
  // The window that a frame's initial about:blank leaves to a document of
  // its origin keeps it, as Blink's does, but the Session forgets the old
  // document: its fetches fail, as Chrome's do, its dedicated workers, which
  // Chrome keeps with the window, are terminated, and what kept its page out
  // of the back/forward cache for good stays behind.
  void EndOldDocumentInWindow();
  // The about:blank, data: or blob: URL of type 72 that waited ends with no
  // document, as `kind` says: the Session forgets what it took of the
  // initiator for it.
  void EndLocalNavigation(
      PageLocalNavigationKind kind = PageLocalNavigationKind::kEnded);
  // FrameLoader::CommitNavigation(): a commit in the frame ends the wait of
  // the navigation that its element's loading=lazy deferred.
  void CancelOwnerLazyLoad();
  // NavigationRequest::CheckAboutSrcDoc(): whether `request`, for about:srcdoc,
  // is of a document of the parent's origin, whose srcdoc it is, or of the
  // frame's srcdoc document itself.
  bool MayShowSrcdoc(const NavigationRequest& request) const;
  // Whether two of the frame's ancestors' documents are at `url`, but for the
  // fragment.
  bool IsSelfReferential(const GURL& url) const;
  // Keeps the number of the navigation that waits, in navigation_numbers_.
  void KeepNavigationNumber();
  // The Session records a document that the frame commits without the network
  // at the bare about:blank or about:srcdoc, since message 70 names no URL,
  // so it hears the URL that the document committed at, such as
  // about:blank?v=1, as Chrome's browser knows it.
  void TellOfLocalUrl(const GURL& url);
  // The child frame `child` has gone: this hands it to the runner, which lets
  // go of it once the task ends.
  void RemoveChild(PageFrame& child);
  // RenderFrameImpl::SynchronouslyCommitAboutBlankForBug778318(): the first
  // navigation of a frame's initial about:blank to about:blank, from a
  // document of its origin, commits a new about:blank document at `url` in the
  // same window before it returns, which loads at once, so that its load
  // event and its element's fire then. Chrome keeps the document's token, so
  // the Session knows it by the initial document's ID.
  void CommitAboutBlankSynchronously(const GURL& url);
  // The frame whose document a synchronous about:blank takes its origin and
  // referrer of: its parent, or a top-level frame's opener while it is there.
  PageFrame* Creator() const;
  // Start() and StartWindow(): the frame's first window, whose document takes
  // what `creator`'s current one gives it, if there is one.
  void StartFrom(const PageConnection& connection, PageFrame* creator);
  // A navigation of the frame that commits without the network: to a srcdoc
  // or an about:blank.
  // A child frame's navigation to a data: URL, or one to a blob: URL, which
  // waits for a later task, which a newer navigation takes the place of. A
  // blob: URL's has the Blob that its URL named as the navigation started.
  struct LocalUrlAnswer {
    LocalUrlAnswer();
    ~LocalUrlAnswer();

    uint64_t number = 0;
    base::TimeTicks start;
    scoped_refptr<BlobDataHandle> blob;
    // The policy that the document is required to enforce, as the navigation
    // started.
    std::optional<network::ContentSecurityPolicy> required_csp;
  };
  struct LocalNavigation {
    LocalNavigation();
    LocalNavigation(LocalNavigation&&);
    LocalNavigation& operator=(LocalNavigation&&);
    ~LocalNavigation();

    // Its number among the frame's, which the newest takes, and when it
    // started.
    uint64_t number = 0;
    base::TimeTicks start;
    GURL url;
    // Its source, kSrcdoc, kAboutBlank or kErrorPage, and an about:blank's
    // initiator.
    PageDocumentCommitted committed;
    // Its document's origin and referrer policy, the parent document's for a
    // srcdoc, the initiator's for an about:blank, and an opaque origin that
    // comes of the URL that failed and the default for an error page, and its
    // referrer, none for an error page.
    url::Origin origin;
    FetchReferrerPolicy referrer_policy = FetchReferrerPolicy::kDefault;
    // What the sandbox withholds from it, and whether its origin was
    // potentially trustworthy before that made it opaque, where a srcdoc's is
    // if its parent's is, which its parent's context says.
    SandboxFlags sandbox = SandboxFlags::kNone;
    bool trustworthy = false;
    bool sandboxed_process = false;
    ParsedPolicy container_policy;
    std::u16string referrer;
    // Its document's about base URL, the parent document's base URL for a
    // srcdoc and the initiator's for an about:blank, and its cookie URL, the
    // parent document's or the initiator's, as Blink's DocumentInit takes it
    // from the owner document.
    GURL about_base_url;
    GURL cookie_url;
    // Whether its document's embedder policy, the parent document's for a
    // srcdoc, the initiator's for an about:blank and none for an error page, is
    // compatible with cross-origin isolation, and whether its document
    // isolation policy, which it takes from the same, isolates it.
    bool embedder_policy_isolates = false;
    bool isolated_by_document_policy = false;
    // Its document's Content-Security-Policies, the parent document's for a
    // srcdoc, the initiator's for an about:blank and none for an error page,
    // as Chrome's browser gives a local URL's document its policy container.
    std::vector<network::ContentSecurityPolicy> content_security_policies;
    // Whether the frame's sandbox gave it an opaque origin as it started, or
    // the document that started it had one of its response's sandbox, whose
    // origin an about:blank takes, and whether that was its response's.
    bool origin_sandboxed = false;
    bool response_sandboxed = false;
    // Whether its document is credentialless, as it started.
    bool credentialless = false;
    // The policy that its document is required to enforce, which it does as a
    // local URL's, after those that it inherits.
    std::optional<network::ContentSecurityPolicy> required_csp;
    // A srcdoc's markup.
    std::u16string body;
    // Whether it reloads the frame's document, as location.reload() does,
    // and whether it replaces the frame's entry in the session history.
    bool reload = false;
    bool replace = false;
    // For Chrome's error page, the URL that failed, which Chrome's commit
    // carries.
    GURL failed_url;
    // For Chrome's error page of a traversal whose request failed, the
    // frame's entry that the traversal went to, and the index of the
    // session history's entry.
    scoped_refptr<FrameNavigationEntry> traversed_entry;
    std::optional<size_t> traversed_index;
    // For a traversal to the entry of a srcdoc's or an about:blank's
    // document, the frame's item in that entry, which the document commits
    // in, of the entry at `traversed_index`.
    std::optional<HistoryItem> traversal_item;
    // For an about:blank's, its request as it started, which its entry keeps
    // for a traversal to start again.
    std::optional<NavigationRequest> request;

    // How it goes in the session history: kBackForward for a traversal to a
    // srcdoc's or an about:blank's entry, kReload, kReplaceCurrentItem, or
    // else kStandard.
    FrameLoadType LoadType() const;
  };
  // Commits `navigation` from a later task, as Chrome's browser commits it,
  // unless a newer navigation of the frame takes its place first.
  void CommitWithoutNetworkSoon(LocalNavigation navigation);
  // FrameLoader::CommitNavigation() of a document that takes the place of
  // the frame's at its URL, of its origin, with no navigation, for `reason`:
  // `source` of `mime_type`, in `encoding` where it says one, in a new window
  // of the origin, or in the window of the initial about:blank that a
  // javascript: URL's result takes the place of.
  void CommitReplacement(std::u16string source,
                         const std::u16string& mime_type,
                         const std::optional<std::u16string>& encoding,
                         PageReplacementReason reason);
  // The same with Chrome's error page, as a navigation that started under
  // `sandbox` and `container_policy` has failed: the latest one that asked the
  // network or went to a data: URL, or a local one that the parent's embedder
  // policy blocks.
  // A traversal's, to `traversed_entry` of the entry at `traversed_index`,
  // commits in that entry. With `repeats_request`, for a navigation whose
  // request failed, a new entry holds the error page as the record that a
  // traversal to it repeats. `final_response_url` is the URL of the final
  // response of one that failed after its response came, if it did.
  void CommitErrorPageSoon(
      SandboxFlags sandbox,
      ParsedPolicy container_policy,
      scoped_refptr<FrameNavigationEntry> traversed_entry = nullptr,
      std::optional<size_t> traversed_index = std::nullopt,
      bool repeats_request = false,
      const GURL& final_response_url = GURL());
  // The same for `failed`, a navigation that the frame began and that failed
  // without the network, such as a srcdoc that may not show or a blob: URL of
  // no Blob, whose entry repeats nothing.
  void CommitLocalErrorPageSoon(const NavigationRequest& failed,
                                SandboxFlags sandbox,
                                ParsedPolicy container_policy);
  void CommitErrorPageOfSoon(
      const NavigationRequest& failed,
      SandboxFlags sandbox,
      ParsedPolicy container_policy,
      scoped_refptr<FrameNavigationEntry> traversed_entry,
      std::optional<size_t> traversed_index,
      bool repeats_request,
      const GURL& final_response_url);
  // NavigationRequest::CheckResponseAdherenceToCoep(): whether the frame's
  // parent has an embedder policy that is compatible with cross-origin
  // isolation and a document that the frame makes without the network would
  // take one that is not, but for a credentialless one (CoepBlockIframe()).
  bool IsBlockedByEmbedderPolicy(bool embedder_policy_isolates,
                                 bool credentialless) const;
  // Whether the frame's element is credentialless now.
  bool OwnerCredentialless() const;
  // Tells the Session the frame's attributes, which its next navigation takes:
  // its element's csp value and whether it is credentialless, as the element
  // last told of them, and whether its sandbox withholds downloads, as
  // RenderFrameHostImpl hears them.
  void SendFrameAttributes(bool downloads_sandboxed);
  // FrameSwapScope, as a document of the frame has committed after one in
  // `old_process`, which is neither the frame's initial about:blank nor its
  // synchronous one if `old_committed`: the element tells the browser of its
  // attributes again where its renderer swaps in a new frame.
  void RetellAttributesOnSwap(const RendererProcess& old_process,
                              bool old_committed);
  // IsDocumentToCommitAnonymous(): whether a document that the frame
  // navigates to now is credentialless, as its element is, or its parent's
  // document.
  bool PendingCredentialless() const;
  // NavigationRequest::SetupCSPEmbeddedEnforcement() as the frame's
  // navigation to `url` starts: the policy that its document is required to
  // enforce, of the csp attribute that the Session last heard of and the
  // parent document's own, if any. Where `tells_parent`, the parent's console
  // hears of an attribute that is discarded; the Session tells it of a
  // navigation that it makes.
  std::optional<network::ContentSecurityPolicy> SetUpRequiredCsp(
      const GURL& url,
      bool tells_parent);
  // NavigationRequest::CheckContentSecurityPolicy() as the frame's network
  // navigation to `url` starts: the URL that its parent's
  // upgrade-insecure-requests takes it to, as the Session takes it, which its
  // csp attribute and an error page of it are held to, else none.
  GURL UpgradedByParent(const GURL& url) const;
  // A child frame's navigation to its srcdoc or to about:blank, which
  // commits without the network from a later task, as Chrome's browser
  // commits it; for a traversal, in `traversed`, the frame's entry in the
  // entry at `traversed_index`.
  void BeginLocalDocumentNavigation(
      const NavigationRequest& request,
      scoped_refptr<FrameNavigationEntry> traversed,
      std::optional<size_t> traversed_index);
  // A traversal of this child frame to `entry`, a srcdoc's, of entry `index`,
  // which its parent starts, as its element would. Returns whether it
  // started.
  bool BeginSrcdocTraversal(scoped_refptr<FrameNavigationEntry> entry,
                            size_t index);
  // A traversal of this child frame to `entry`, of entry `index`, an
  // about:blank's, a data: URL's or a blob: URL's that the Page made, whose
  // record the Session keeps, which starts the navigation again from the
  // request that the entry kept, as Chrome's browser does from the
  // FrameNavigationEntry, with type 72 of kind 7, once the Session answers
  // it. Returns whether it started.
  bool BeginLocalTraversal(scoped_refptr<FrameNavigationEntry> entry,
                           size_t index);
  // A frame's traversal to the entry of a data: URL's or a blob: URL's
  // document: the frame's entry and the index of its entry.
  struct LocalTraversal {
    scoped_refptr<FrameNavigationEntry> entry;
    size_t index = 0;
  };
  // A child frame's navigation to a data: URL, which the Page answers itself
  // from a later task, through a DocumentLoader as a response, or for
  // `traversal`, to that entry again.
  void BeginDataUrlNavigation(const NavigationRequest& request,
                              const LocalTraversal* traversal);
  // A navigation to a blob: URL, which the Page answers itself from a later
  // task, through a DocumentLoader as a response, from the Blob that the URL
  // names now, if its initiator's origin made it, as Chrome's browser answers
  // it from the Blob of the token that the renderer takes as the navigation
  // starts, or for a frame's `traversal`, from the Blob that the URL names
  // now, as Chrome's browser resolves it again. Returns whether it holds
  // such a Blob: otherwise the navigation ends at once with
  // ERR_FILE_NOT_FOUND and the top-level frame keeps its document, while a
  // frame commits an error page, in the traversal's entry for one.
  bool BeginBlobUrlNavigation(const NavigationRequest& request,
                              const LocalTraversal* traversal);
  // Sends the type 72 of kind 7 of a traversal of this frame to `entry`,
  // whose record the Session keeps, and runs `commit` once the Session
  // answers that it commits. One to a record that the Session let go of
  // goes nowhere, with the navigation that waits for the answer.
  void SendLocalTraversal(const FrameNavigationEntry& entry,
                          base::OnceClosure commit);
  // The Session's answer to the local traversal that waits, of net error
  // `net_error`.
  void OnLocalTraversalAnswered(int net_error);
  // Lets the local traversal that waits for the Session's answer go, as a
  // newer navigation takes its place: the answer goes nowhere.
  void CancelLocalTraversalAnswer();
  // Makes `navigation` the one that waits to commit without the network,
  // and returns its number.
  uint64_t QueueLocalNavigation(LocalNavigation navigation);
  // Commits the navigation numbered `number` without the network from a
  // later task, if it still waits then.
  void PostCommitWithoutNetwork(uint64_t number);
  // Answers the data: or blob: URL's navigation numbered `number` from a
  // later task, if it still waits then.
  void PostAnswerLocalUrl(uint64_t number);
  // Makes `traversal` the traversal of the data: or blob: URL that waits.
  void KeepLocalTraversal(const LocalTraversal& traversal);
  // The frame's entry that a traversal went to, and the index of its entry,
  // none for no traversal.
  struct TraversedEntry {
    scoped_refptr<FrameNavigationEntry> entry;
    std::optional<size_t> index;
  };
  // Takes the entry of the traversal of a data: or blob: URL that waits,
  // which its error page commits in.
  TraversedEntry TakeTraversalEntry();
  // Gives the loader of the data: or blob: URL's navigation numbered
  // `number`, if it still waits, its response.
  void AnswerLocalUrl(uint64_t number);
  // Whether the frame's document has javascript: URLs that wait, whose task
  // Blink runs before a commit that Chrome's browser sends can come, in which
  // case `again` goes after that task, on its queue.
  bool WaitsForJavaScriptUrls(base::OnceClosure again);
  // Has the parent check whether all of its frames have loaded, once this
  // frame no longer loads.
  void LetParentCheckCompleted();
  // FrameLoader::DidFinishNavigation(): completes the frame's progress that
  // the Navigation API holds once the frame loads nothing, which tells of the
  // top-level document's icons again.
  void CompleteNavigationProgress();
  // NavigationRequest::RenderFallbackContentForObjectTag(): from a later task,
  // as the parent's renderer hears it, the frame's element shows its fallback
  // content, while the frame still loads.
  void RenderFallbackContentSoon();
  void RenderFallbackContent(uint64_t number);
  // Commits `navigation`, unless another has taken its place: in the same
  // window for a document of the initial about:blank's origin, as Blink's
  // DocumentLoader::CommitNavigation() reuses it, and otherwise in a new
  // context that the frame's WindowProxy takes.
  void CommitWithoutNetwork(uint64_t number);

  const raw_ref<ScriptRunner> runner_;
  const uint64_t id_;
  const raw_ptr<PageFrame> parent_;
  // The element that holds the frame in its parent's document.
  cppgc::WeakPersistent<HTMLFrameOwnerElement> owner_;
  std::u16string name_;
  // Whether the commit under way is a COOP swap's, whose new window gets a
  // WindowProxy of its own (CommitDocument()).
  bool new_window_proxy_ = false;
  // The frame's children, in the order they were made.
  std::vector<std::unique_ptr<PageFrame>> children_;
  v8::Global<v8::Context> context_;
  // The window of the frame's current context.
  cppgc::Persistent<Window> window_;
  // Whether a navigation of the frame has committed, or started, since its
  // initial about:blank, which only its first may replace synchronously.
  bool navigated_ = false;
  // RenderFrameHostImpl::has_committed_any_navigation(): whether a navigation
  // has committed in the frame, which neither its initial about:blank nor the
  // one that it commits at once as it is inserted is, nor a document that
  // takes another's place. A frame that has committed none shows its first
  // document, whose record the library made as the frame was made.
  bool committed_any_navigation_ = false;
  // Whether ReleaseRecordsSoon() has a task that waits.
  bool release_records_soon_ = false;
  // What a child frame's first document took of its parent as the frame was
  // made, as the request that a traversal to its entry repeats.
  std::optional<NavigationRequest> first_document_request_;
  // Whether Detach() has started, whose unload events may remove the element
  // again, and whether the frame's children and window have started to go
  // after them.
  bool detaching_ = false;
  bool going_ = false;
  // Whether DetachChildren() runs, whose children's going checks nothing of
  // the parent's load.
  bool detaching_children_ = false;
  // What the parser of a synchronously committed about:blank reads: nothing.
  std::unique_ptr<DocumentParser::Client> empty_body_;
  // What the parser of a document that the frame committed without the
  // network reads.
  std::unique_ptr<DocumentParser::Client> local_body_;
  // The number of the last navigation of the frame that commits without the
  // network, and the one that waits to commit, if any, which the newest
  // takes the place of.
  uint64_t last_local_navigation_ = 0;
  std::unique_ptr<LocalNavigation> pending_local_navigation_;
  // The number of the last data: or blob: URL that the frame answered itself,
  // and the answer that waits, if any.
  uint64_t last_local_url_answer_ = 0;
  std::unique_ptr<LocalUrlAnswer> pending_local_url_answer_;
  // The traversal to the entry of a document that the Page made that waits
  // for the Session's answer, if any, whose navigation waits meanwhile as
  // the one that commits without the network or as the data: or blob: URL's
  // answer, with no task yet.
  class LocalTraversalAnswer;
  std::unique_ptr<LocalTraversalAnswer> local_traversal_answer_;
  // The number of the last fallback that the frame asked its element for,
  // and the one that waits, if any, 0 for none.
  uint64_t last_fallback_ = 0;
  uint64_t pending_fallback_ = 0;
  // The frame's document as its blob: URL's navigation started, which the
  // document that it commits takes the place of, though the back/forward
  // cache may have taken the window by then.
  uint64_t blob_navigation_document_ = kNoDocument;
  // What the current window runs in its context, which stops with it.
  std::unique_ptr<DOMTimerCoordinator> timers_;
  std::unique_ptr<IdleTaskController> idle_tasks_;
  std::unique_ptr<AnimationFrameController> animation_frames_;
  std::unique_ptr<PageFetcher> fetcher_;
  std::unique_ptr<WindowTasks> window_tasks_;
  std::unique_ptr<PageWorkerStarter> worker_starter_;
  std::unique_ptr<PageWorkletScopes> worklet_scopes_;
  // The frame's Cache API, IndexedDB and Storage Buckets, which ask the
  // Session as the frame's current document.
  std::unique_ptr<PageStorageHosts> storage_;
  // What window.chrome of the current window reads, which the runner keeps
  // as long as the Page, for a callback of a window that has gone.
  raw_ptr<ChromeObjectData> chrome_object_data_ = nullptr;
  // The loader of the frame's document, none for about:blank.
  std::unique_ptr<DocumentLoader> current_;
  // The navigation that the Session makes when the Page opens, until it ends.
  std::unique_ptr<DocumentLoader> opening_;
  // The navigation that a document started, while it waits for its response,
  // and what RenderFrameImpl compares a new one with to drop it as the same.
  std::unique_ptr<DocumentLoader> provisional_;
  NavigationRequest provisional_request_;
  // The number of each navigation that the frame has asked the Session for,
  // in order, which a message of mixed content may name, while its end has
  // not come, as the Session sends that message before the end.
  std::vector<uint64_t> navigation_numbers_;
  // Counts the requests that have waited, so that a data: URL's navigation
  // lets its request go only while it is still the one that waits.
  uint64_t provisional_request_serial_ = 0;
  // What the sandbox withheld, and the element's container policy, as the
  // navigation started.
  SandboxFlags provisional_sandbox_ = SandboxFlags::kNone;
  ParsedPolicy provisional_container_policy_;
  base::TimeTicks provisional_start_;
  // Whether the document of the network navigation is credentialless, as it
  // started.
  bool provisional_credentialless_ = false;
  // Whether the frame's sandbox withholds downloads, as the Session last
  // heard it, which it hears of before a navigation whose sandbox differs.
  bool sent_downloads_sandboxed_ = false;
  // The csp value of the frame's element in UTF-8, empty for none, and whether
  // it is credentialless, as the element last told the browser of them
  // (HTMLIFrameElement::DidChangeAttributes()). An invalid csp value leaves
  // the element none but tells of it only with its next change.
  std::string sent_csp_attribute_;
  bool sent_credentialless_ = false;
  // The policy that the frame's document is required to enforce, which a
  // document that the Page makes in its place without a navigation keeps.
  std::optional<network::ContentSecurityPolicy> required_csp_;
  // Whether a sandbox, its frame's or its policies', gives the document an
  // opaque origin in Chrome.
  bool origin_sandboxed_ = false;
  // The origin of the last page that went into the back/forward cache.
  url::Origin stored_origin_;
  // What the Session heard of the frame's sandbox as the document committed,
  // whether it withholds the origin and downloads, which a replacement of the
  // document repeats.
  bool committed_sandboxed_origin_ = false;
  bool committed_downloads_sandboxed_ = false;
  // Whether that sandbox is its response's, which only the Session's isolation
  // tells of.
  bool response_sandboxed_ = false;
  uint64_t provisional_cookie_writes_ = 0;
  // The entry that the latest traversal asked for goes to, while one waits,
  // as Chrome's pending entry, which the next go() counts from.
  std::optional<size_t> pending_traversal_index_;
  int waiting_traversals_ = 0;
  // The traversals that are on their way through Chrome's browser, and what
  // the page has asked for behind the first of them. Top-level only.
  base::circular_deque<BrowserAnswer> browser_answers_;
  // How many of the line's traversals, the first ones, have come to the
  // browser.
  int taken_traversals_ = 0;
  // How many traversals the page has asked for, and which of them runs, as
  // Chrome's browser makes the frames' history navigations when the ask
  // comes, each in place of its frame's navigation that began before then,
  // which a traversal within the document so stops. Top-level only.
  uint64_t traversal_asks_ = 0;
  uint64_t running_traversal_ask_ = 0;
  // The ask that the frame's latest navigation to another document began
  // after.
  uint64_t navigation_began_at_ask_ = 0;
  // The entry that the traversal whose navigate event runs goes to, until it
  // commits, and the one that each document's commit of the traversal that
  // runs goes to, for the top-level frame and its frames alike.
  std::optional<size_t> committing_traversal_index_;
  std::optional<size_t> traversal_target_index_;
  // The frames' traversals of a traversal within the top-level document,
  // which wait for the document to commit it while an intercepted navigate
  // event's precommit handlers hold the commit back, and go nowhere if it
  // never commits, as Chrome's SubframeHistoryNavigationThrottle holds them.
  struct DeferredFrameTraversals {
    DeferredFrameTraversals();
    DeferredFrameTraversals(DeferredFrameTraversals&&);
    DeferredFrameTraversals& operator=(DeferredFrameTraversals&&);
    ~DeferredFrameTraversals();

    // The top-level document's item that they wait for.
    int64_t item_sequence_number = 0;
    // The entry that the traversal goes to.
    uint64_t entry_id = 0;
    std::vector<std::pair<uint64_t, scoped_refptr<FrameNavigationEntry>>>
        frames;
    // The traverseTo() that asked for the traversal, if any.
    std::optional<std::u16string> key;
    base::WeakPtr<PageFrame> asker;
    // The ask that the traversal comes from.
    uint64_t ask = 0;
  };
  std::optional<DeferredFrameTraversals> deferred_frame_traversals_;
  // Whether the browser has the page as an active one, which it may open a
  // window from, and not in its back/forward cache.
  bool ActiveToTheBrowser();
  // How the old document leaves, as its last events run.
  Leaving leaving_ = Leaving::kNo;
  // Whether the browser still has the document that hides for the cache as
  // its pagehide and visibilitychange run, as it has when the next document
  // commits in the same process.
  bool hides_active_ = false;
  // PopupBlockerTabHelper's blocked_popups_, of the top-level frame: whether
  // the pop-up blocker has refused a window to a document of the page since
  // the frame last committed another document.
  bool blocked_popup_ = false;
  // Whether the document that leaves asked something once the cache had it.
  bool left_page_evicted_ = false;
  NavigationRateLimiter navigation_rate_limiter_;
  // The entry that the navigation that waits goes to, for a traversal, and
  // for a child frame's the index of the session history's entry.
  std::optional<HistoryItem> traversal_item_;
  std::optional<size_t> traversal_index_;
  // The entry that the frame's traversal goes to while it commits, from when
  // the commit takes the traversal until the session history has it: what
  // the old document's unload listeners ask counts from there, as Chrome's
  // browser has the entry by then, as its pending one, or as the committed
  // one where the next document, an error page among them, commits in a new
  // RenderFrameHost before the old one unloads.
  std::optional<size_t> unload_traversal_index_;
  // A frame's error page that commits, while the document that it takes the
  // place of, and that document's frames, run their unload listeners: what
  // they ask of the history counts from the error page's entry, and fits the
  // entries that it leaves, as Chrome's browser has committed the error page
  // by then, in a new RenderFrameHost before the old document unloads. Where
  // the entry is comes of the entries as they are when they ask, which their
  // own pushState() may have changed. Top-level only.
  struct UnloadingErrorPage {
    uint64_t frame_id = 0;
    FrameLoadType type = FrameLoadType::kStandard;
    // A traversal's entry's item, and the index of that entry.
    std::optional<int64_t> traversed_item_sequence_number;
    std::optional<size_t> traversed_index;
    // The ID that the session history keeps for the new entry that it adds,
    // if any, or 0.
    uint64_t new_entry_id = 0;
    // What the frame shows once it has committed, which a check of the
    // frames that a traversal navigates compares with: the item of a
    // traversal's entry, or else one of no entry, and the error page's
    // origin.
    SessionHistory::ShownEntry shown;
  };
  std::optional<UnloadingErrorPage> unloading_error_page_;
  // A child frame's traversal's frame entry, of the item of traversal_item_
  // while it waits.
  scoped_refptr<FrameNavigationEntry> traversal_entry_;
  // The record of the document whose navigation the traversal that waits
  // repeats, which the Session keeps until it ends.
  std::optional<uint64_t> traversal_record_;
  // The record of the traversal whose beforeunload and navigate events run,
  // or the document that a restore puts in place of one whose events run,
  // which the Session keeps whatever their listeners do.
  std::optional<uint64_t> pinned_record_;
  // The record of the frame entry that the error page of a traversal that
  // failed gives the history, which the Session keeps while the error page
  // commits, whatever the old document's listeners do to the history.
  std::optional<uint64_t> failed_traversal_record_;
  // Whether the document that a replacement committed, which has no loader,
  // repeats a navigation of the Session for its entries, as the document
  // that it replaced did.
  bool replacement_has_record_ = false;
  // The records that the Session keeps for the history.
  std::set<uint64_t> held_records_;
  // The stay of the document that LeaveForBackForwardCache() leaves, as the
  // lock service has it, which StoreDocument() takes.
  scoped_refptr<LockStay> leaving_lock_stay_;
  // The documents that the back/forward cache keeps, the newest first, and
  // the one that the traversal that waits may restore, which stays until
  // the traversal ends.
  std::list<std::unique_ptr<StoredDocument>> stored_documents_;
  std::optional<uint64_t> restore_document_;
  // When the traversal that waits started, which a restored document's
  // pageshow gives as its timeStamp.
  base::TimeTicks traversal_start_;
  // The browsing instance of the current document, as Chrome's
  // BrowsingInstance, and that of each document that the records hold, which
  // the next document of a traversal takes, as the traversal that waits does.
  // The Page's BrowsingContextGroups numbers them, and keeps the isolation of
  // each origin in each, while a window's current document or a record holds
  // a document of it.
  uint64_t browsing_instance_ = BrowsingContextGroups::kFirstBrowsingInstance;
  std::map<uint64_t, uint64_t> browsing_instances_;
  uint64_t traversal_browsing_instance_ =
      BrowsingContextGroups::kFirstBrowsingInstance;
  // The top-level frame's: the window that its tree is of, and while it starts
  // a window that a document opened, that document and the flags of its
  // message 340.
  raw_ptr<PageWindow> page_window_ = nullptr;
  std::optional<PageWindowOpened> window_opened_;
  // Whether the window that the top-level frame's tree is of closes, from
  // when close() asked for it, which stops what would load in it.
  bool closing_ = false;
  base::WeakPtrFactory<PageFrame> weak_factory_{this};
};

}  // namespace mitto

#endif  // MITTO_PAGE_PAGE_FRAME_H_
