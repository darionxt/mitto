// Copyright (C) 2006, 2007, 2008, 2009, 2010, 2011, 2012 Apple Inc. All rights
// reserved.
// Copyright (C) 2012 Google Inc. All rights reserved.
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
// What a window's navigations ask of the Page program: a navigation of the
// window's frame to another document, which the Session makes, word of a
// navigation within the document, and the session history that history and
// the Navigation API read and traverse. The Page program gives the window
// one, and the DOM knows nothing of how it reaches the Session, as with the
// Fetcher.
//
// Upstream: third_party/blink/renderer/core/frame/local_frame_client.h

#ifndef MITTO_DOM_NAVIGATION_CLIENT_H_
#define MITTO_DOM_NAVIGATION_CLIENT_H_

#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "base/functional/callback.h"
#include "mitto/content_security_policy.h"
#include "mitto/dom/blob_url_registry.h"
#include "mitto/dom/fetcher.h"
#include "mitto/dom/frame_loader.h"
#include "url/gurl.h"
#include "url/origin.h"

namespace mitto {

class Window;

// What a navigation to another document that a document starts says of
// itself, as Blink's WebNavigationInfo does. Its Initiator is the document,
// which the Session works out.
struct NavigationRequest {
  GURL url;
  // The initiator's frame had transient user activation, so Sec-Fetch-User goes
  // with it, unless the initiator is in another process.
  bool user_activation = false;
  // The same in any process: a history navigation that waits holds back no
  // navigation that the user started.
  bool user_gesture = false;
  // location.reload() and a refresh to the document's URL, which validate
  // what the cache holds.
  bool reload = false;
  // One that replaces the current entry of the session history.
  bool replace = false;
  // A form's POST, as Blink's FormSubmission puts it in the request: its body
  // and its Content-Type, none for an action of no body. None for a GET.
  std::optional<std::string> post_body;
  std::string post_content_type;
  // The referrer policy of the document that starts it.
  FetchReferrerPolicy referrer_policy = FetchReferrerPolicy::kDefault;
  // The document that starts it, its initiator, by its ID in the Page, and
  // its origin and URL, which an about:blank that it commits takes, as its
  // origin and its referrer.
  uint64_t initiator = 0;
  url::Origin initiator_origin;
  GURL initiator_url;
  // The initiator's base URL and cookie URL, which an about:blank that it
  // commits takes as its about base URL and its cookie URL.
  GURL initiator_base_url;
  GURL initiator_cookie_url;
  // The initiator's own referrer policy, which an about:blank that it commits
  // takes with its policy container, beside the navigation's above.
  FetchReferrerPolicy initiator_referrer_policy = FetchReferrerPolicy::kDefault;
  // The initiator's outgoing referrer, as Blink's Document::OutgoingReferrer()
  // gives it: its document's URL, or for a srcdoc document its parent's,
  // stripped for use as a referrer, and empty for an opaque origin.
  GURL initiator_referrer;
  // Whether that, which is taken as the navigation starts, is another than the
  // initiator has as it leaves, so its request names it, or names none.
  bool names_referrer = false;
  // Whether the initiator is in a process for sandboxed documents, which an
  // about:blank that it commits is in too.
  bool initiator_in_sandboxed_process = false;
  // The initiator's Content-Security-Policies, which a local URL's document
  // that it commits takes with its policy container.
  std::vector<network::ContentSecurityPolicy>
      initiator_content_security_policies;
  // Whether the initiator's embedder policy, which such a document takes too,
  // is compatible with cross-origin isolation, and whether its document
  // isolation policy, which it takes too, isolates it.
  bool initiator_embedder_policy_isolates = false;
  bool initiator_isolated_by_document_policy = false;
  // Whether the Cross-Origin-Opener-Policy of the initiator's policy container
  // suppresses openers (PolicyContainerCoopSuppressesOpeners()), which a
  // top-level blob: URL's document takes too.
  bool initiator_coop_suppresses_openers = false;
  // For a blob: URL, whether what it names was resolved as the navigation
  // started, before its navigate and beforeunload listeners ran, as Blink's
  // FrameLoadRequest::SetFrameType() resolves its BlobURLToken, and what it
  // named then, if anything, which a revoke after that leaves to it.
  bool blob_url_resolved = false;
  std::optional<BlobUrlRegistry::Entry> blob_url_entry;
  // A form's submission, whose initiator's form-action Chrome's browser holds
  // it to as it starts and at each redirect.
  bool form_submission = false;
  // A link's, of request context HYPERLINK, which Chrome's browser names in
  // what it tells the frame of mixed content that the navigation finds.
  bool hyperlink = false;
  // One that a document of another process starts, which asks Chrome's
  // browser for it (RemoteFrame::Navigate()), a form's too: the browser
  // starts it as its own, with request context LOCATION
  // (NavigationRequest::Create()), which it names in the same.
  bool from_another_process = false;
  // A client redirect's: the URL of the frame's document as the navigation
  // began, which RenderFrameImpl::BeginNavigationInternal() names as
  // client_side_redirect_url and Chrome's browser puts first in the
  // navigation's redirect chain, the URL before redirects of the mixed
  // content that it tells the frame of.
  std::optional<GURL> client_redirect_url;
  // A frame's, which its parent's upgrade-insecure-requests took from `url`
  // to this as it started, as the Session does, where an error page of it
  // is, else empty. The frame sets it.
  GURL upgraded_url;
  // Where it started, as Blink's FrameLoadRequest captured it, which a
  // violation that Chrome's browser finds of it names.
  network::SourceLocation source_location;
  // A frame's navigation to a URL that is neither HTTP nor HTTPS nor about:
  // that its parent's frame-src refused as it started, which Chrome's browser
  // ends with ERR_BLOCKED_BY_CSP: the frame commits an error page.
  bool blocked_by_csp = false;
  // The parent's policies as the navigation started, which Chrome's browser
  // holds its response to too (PolicyContainerBuilder::ParentPolicies()), for
  // a frame's navigation to a data: or blob: URL that the Page answers.
  std::optional<std::vector<network::ContentSecurityPolicy>>
      parent_content_security_policies;
};

struct HistoryItem;

// Where the window's frame is in the session history, as Blink's WebViewImpl
// counts it for history.length and history.go()'s checks: the current entry's
// index and how many entries there are.
struct HistoryCounts {
  int index = 0;
  int length = 1;
};

class NavigationClient {
 public:
  // LocalFrameClient::BeginNavigation(), once the window's document has let
  // the navigation go on: the Session starts it, and its response, unless it
  // has no document, takes the place of the window's document.
  virtual void BeginNavigation(const NavigationRequest& request) = 0;
  // NavigateFromFrameProxy(): Chrome's browser takes a navigation within the
  // window's document that a document of another process asked it for, as
  // BeginNavigation() tells of the others. `commit` makes it, from a task of
  // the window behind the traversals that the page asked for before.
  // `user_gesture` is NavigationRequest's.
  virtual void TakeFragmentFromAnotherProcess(bool user_gesture,
                                              base::OnceClosure commit) = 0;

  // A navigation within the window's document gave it the entry `item`: a
  // new one for kStandard, one in place of the current one for
  // kReplaceCurrentItem, or for kBackForward the one that the session history
  // went to. The session history takes it, and the Session hears of its URL,
  // as Blink tells its browser with DidCommitSameDocumentNavigation().
  virtual void DidCommitSameDocumentNavigation(const HistoryItem& item,
                                               FrameLoadType type) = 0;
  // The current entry changed in place, its scrollRestoration or its
  // Navigation API state, as Blink's DidUpdateCurrentHistoryItem() and
  // NotifyCurrentHistoryItemChanged() say.
  virtual void DidUpdateCurrentHistoryItem(const HistoryItem& item) = 0;
  // The entry has the scroll offset of `item` from now on, if it is still of
  // that item, also while the document unloads. FrameLoader::SaveScrollState()
  // tells the browser by DidUpdateCurrentHistoryItem() too.
  virtual void DidSaveScrollState(const HistoryItem& item) = 0;
  // The document's referrer policy changed whether its entry keeps its URL
  // from other documents' Navigation API entries, which Chrome's
  // NavigationControllerImpl::DidChangeReferrerPolicy() sets on the frame's
  // entry in the last committed entry, whatever item that is of.
  virtual void DidChangeProtectUrlInNavigationApi(bool protect) = 0;

  // LocalFrameClient::BackForwardLength() and the counts behind it.
  virtual HistoryCounts GetHistoryCounts() const = 0;
  // GoToEntryAtOffset(): the session history goes `offset` entries back or
  // forward from where it is when a later task runs, as Chrome's browser
  // takes the renderer's message.
  virtual void NavigateBackForward(int offset) = 0;
  // NavigateToNavigationApiKey(): the same, to the frame's entry of `key`.
  virtual void NavigateToNavigationApiKey(const std::u16string& key) = 0;
  // The Session hears that the document of `opener`, another window of the
  // window's document's origin, opened that document with document.open(),
  // as Blink tells its browser with DidOpenDocumentInputStream().
  virtual void DidOpenDocument(const Window& opener) = 0;
  // HttpEquiv::ProcessHttpEquivContentSecurityPolicy(): a meta element of the
  // document of `window`, the window's, added the enforced policy `content`,
  // which Chrome's browser keeps in the document's policy container too.
  virtual void DidAddContentSecurityPolicy(const Window& window,
                                           std::string_view content) = 0;
  // FrameLoader::DidDropNavigation(): Chrome's browser dropped a navigation
  // that the window's frame started, which ends with no document.
  virtual void DidDropNavigation() = 0;

  // FrameLoader::HasProvisionalNavigation(): a navigation that a document
  // started waits for its response, which a traversal, which Chrome's browser
  // drives, is not.
  virtual bool HasProvisionalNavigation() const = 0;
  // FrameLoader::CancelClientNavigation(), as a form's submission to the
  // window's frame takes precedence over the navigation that the frame
  // started and that waits: its ongoing Navigation API navigation aborts, and
  // the navigation ends with ERR_ABORTED, a local one with no document, while
  // a traversal, which Chrome's browser drives, goes on.
  virtual void CancelClientNavigation() = 0;
  // FrameLoader::StopAllLoaders(abort_client=true), as window.stop() runs it,
  // and document.open() while a navigation or a refresh due now waits: the
  // frame's frames stop first, then its document's parse, its ongoing
  // Navigation API navigation, its fetches, and the navigation that it
  // started and that waits, and the navigation that a form's submission
  // planned, unless the frame may not navigate now. With
  // `reopens`, for document.open(), the document loads anew, so it has not
  // stopped loading for the Session, which hears of its load once it has
  // loaded again.
  virtual void StopAllLoaders(bool reopens) = 0;

 protected:
  virtual ~NavigationClient() = default;
};

}  // namespace mitto

#endif  // MITTO_DOM_NAVIGATION_CLIENT_H_
