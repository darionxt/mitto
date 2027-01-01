// Copyright 2017 The Chromium Authors
// Copyright 2018 The Chromium Authors
// Copyright 2024 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Copyright (C) 2006, 2007, 2008, 2009, 2010, 2011, 2012, 2013 Apple Inc. All
// Rights Reserved.
// Copyright (C) 2008 Torch Mobile Inc. All rights reserved.
// (http://www.torchmobile.com/)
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
// The library's side of a Page: its process and its end of the channel, on the
// network thread, and the events that wait for whichever thread holds the
// Page's handle.

#ifndef MITTO_PAGE_HOST_H_
#define MITTO_PAGE_HOST_H_

#include <stdint.h>

#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <vector>

#include "base/containers/circular_deque.h"
#include "base/functional/callback.h"
#include "base/memory/raw_ref.h"
#include "base/memory/ref_counted.h"
#include "base/memory/scoped_refptr.h"
#include "base/memory/weak_ptr.h"
#include "base/synchronization/condition_variable.h"
#include "base/synchronization/lock.h"
#include "base/thread_annotations.h"
#include "base/time/time.h"
#include "base/unguessable_token.h"
#include "mitto/cross_origin_policies.h"
#include "mitto/fonts/font_tables.h"
#include "mitto/ip_address_space.h"
#include "mitto/navigation_csp.h"
#include "mitto/network_quality.h"
#include "mitto/orb.h"
#include "mitto/page_channel.h"
#include "mitto/page_launcher.h"
#include "mitto/page_messages.h"
#include "mitto/page_storage_buckets.h"
#include "mitto/policy_allowlist.h"
#include "mitto/request_client.h"
#include "mitto/request_options.h"
#include "mitto/storage/storage_key.h"
#include "mitto/url_user_info.h"
#include "net/cookies/canonical_cookie.h"
#include "net/cookies/cookie_access_result.h"
#include "net/cookies/cookie_change_dispatcher.h"
#include "net/cookies/cookie_partition_key.h"
#include "net/cookies/site_for_cookies.h"
#include "net/http/http_request_headers.h"
#include "url/gurl.h"
#include "url/origin.h"

namespace net {
class CookieStore;
}  // namespace net

namespace mitto {

class CacheStorageContext;
class IndexedDbContext;
class PageCacheStorage;
class PageIndexedDb;
class PageHost;
class PreconnectManager;
class ReadyRequests;
class StorageQuota;
class SessionStorageNamespace;
class StorageContext;
class WindowsFonts;

// What a request of one Request Kind sends, as the Session's Persona says: its
// header lines in their order, and its options, with no Initiator, which the
// library sets to the Page's document.
struct PageRequestTemplate {
  PageRequestTemplate();
  PageRequestTemplate(const PageRequestTemplate&);
  PageRequestTemplate& operator=(const PageRequestTemplate&);
  ~PageRequestTemplate();

  net::HttpRequestHeaders headers;
  RequestOptions options;
};

// What mitto_page_open() reads.
struct PageOptions {
  PageOptions();
  PageOptions(PageOptions&&);
  PageOptions& operator=(PageOptions&&);
  ~PageOptions();

  PageStart start;
  // Where the Page navigates when it opens. Without one it stays at
  // about:blank.
  std::optional<GURL> url;
  // When the navigation started: when the caller opened the Page, before its
  // process started, as Chrome's NavigationRequest starts a tab's navigation
  // before its renderer runs. What its document's timeOrigin counts from.
  base::TimeTicks navigation_start;
  // What a request of each Request Kind sends, and for a kind whose requests
  // can have a body, what one with a body sends, whose lines hold the
  // Content-Type where the Persona puts it, which the page's script gives, or
  // which goes if it gives none.
  std::map<PageRequestKind, PageRequestTemplate> requests;
  std::map<PageRequestKind, PageRequestTemplate> requests_with_body;
};

// Returns what mitto_page_open() reads from `json`, or nullopt if it holds an
// unknown key or an invalid value.
std::optional<PageOptions> ParsePageOptions(std::string_view json);

// How many requests a Page may have open at once, as many as Chrome's network
// service allows a renderer process. One that asks for more is refused.
// Upstream: services/network/network_context.h
inline constexpr size_t kMaxPageRequests = 2700;

// The keepalive requests in flight, and the bytes of their URLs and header
// lines, as the network service's KeepaliveStatisticsRecorder counts them, of
// a Session or of one of its Pages. Each request counts until it ends, after
// its Page has gone too.
// Upstream: services/network/keepalive_statistics_recorder.h
struct KeepaliveInFlight final : public base::RefCounted<KeepaliveInFlight> {
  KeepaliveInFlight();

  size_t requests = 0;
  size_t bytes = 0;

 private:
  friend class base::RefCounted<KeepaliveInFlight>;
  ~KeepaliveInFlight();
};

// How many keepalive requests may be in flight at once, of a Session and of
// one Page, which stands for its top-level frame, and how many bytes of URLs
// and header lines one Page's may hold. One past these fails with
// ERR_INSUFFICIENT_RESOURCES.
// Upstream: services/network/url_loader_factory.h
inline constexpr size_t kMaxKeepaliveRequests = 2048;
inline constexpr size_t kMaxKeepaliveRequestsPerPage = 256;
inline constexpr size_t kMaxKeepaliveBytesPerPage = 512 * 1024;

// How many bytes of fetchLater() requests one document, and one Page, may hold
// at once, counted by their URLs without the fragment, their methods,
// referrers, header lines and bodies: three times what Blink's quotas let a
// document queue, no more than the 512 KiB of a top-level control document,
// and a frame tree, those 512 KiB and the 64 KiB that an iframe's allow may
// give each of a page's at most 1,000 frames, since a string body counts there
// by its UTF-16 length and comes as UTF-8, of up to three bytes for each unit.
// One more is dropped.
// Upstream: third_party/blink/renderer/core/fetch/fetch_later_util.h
// Upstream: third_party/blink/renderer/core/page/page.cc
inline constexpr size_t kMaxDeferredBytesPerDocument = 3 * 512 * 1024;
inline constexpr size_t kMaxDeferredBytesPerPage =
    3 * (512 * 1024 + 1000 * 64 * 1024);

// What a Page's Session gives it, on the network thread: its requests and its
// cookies.
class PageNetwork {
 public:
  // Starts a request for a Page, which tells `client` how it goes until it
  // finishes or the client abandons it. It is the Session's, as a request of
  // the C API's is. A body that streams, for `options.stream_body`, is read
  // from `body_channel`, which the client writes.
  virtual base::WeakPtr<RunningRequest> StartPageRequest(
      RequestClient& client,
      GURL url,
      net::HttpRequestHeaders headers,
      RequestOptions options,
      std::optional<std::vector<char>> body,
      scoped_refptr<RequestChannel> body_channel) = 0;

  virtual net::CookieStore& cookie_store() = 0;

  // The keepalive requests of the Session's Pages in flight.
  virtual const scoped_refptr<KeepaliveInFlight>& keepalive_in_flight() = 0;

  // The Session's network estimate and salts, or null for a Session that has
  // none.
  virtual const NetworkQuality* GetNetworkQuality() const = 0;

  // Hands a BroadcastChannel message of a context of the Page `from`, whose
  // storage key is `storage_key`, to each other Page of the Session, as
  // Chrome's browser process hands it to the renderers of other tabs.
  virtual void BroadcastFromPage(const PageHost& from,
                                 const StorageKey& storage_key,
                                 const PageBroadcast& broadcast) = 0;
  // The Session's Cache API, which its Pages share, and the quota of its
  // storage.
  virtual CacheStorageContext& cache_storage() = 0;
  virtual StorageQuota& storage_quota() = 0;
  // The Session's IndexedDB, which its Pages share.
  virtual IndexedDbContext& indexed_db() = 0;

  // The Session's storage, which all its Pages share.
  virtual StorageContext& storage_context() = 0;

  // What resolves and connects as its Pages' documents hint, as Chrome's
  // browser has one PreconnectManager for a profile.
  virtual PreconnectManager& preconnect_manager() = 0;

  // What the Session remembers that `origin` was refused of Local Network
  // Access, and an ask for the permission for `space`, as
  // LocalNetworkPermissions::Refuse() takes it. It tells each of its Pages that
  // has a context of `origin`'s that read them before of a new refusal, as
  // Chrome's browser tells its PermissionStatus observers.
  virtual network::LocalNetworkRefusals LocalNetworkRefusalsOf(
      const url::Origin& origin) = 0;
  virtual void RefuseLocalNetwork(const url::Origin& origin,
                                  const network::ClientSecurityState& asker,
                                  network::IPAddressSpace space) = 0;

  // The caller's copies of Windows' font files, which the Session's Pages
  // share, or null for a Session without a folder of them.
  virtual WindowsFonts* windows_fonts() = 0;

 protected:
  virtual ~PageNetwork() = default;
};

// How long a Page process has to end once its channel has closed, before it is
// killed. It ends at once when it reads the end of the stream, whatever its
// scripts are doing.
inline constexpr base::TimeDelta kPageExitGrace = base::Seconds(2);

// How many console messages and uncaught errors of a Page wait untaken at most,
// and how many bytes of their text, so that a Page that writes without end
// cannot fill the memory of the process that holds the library. V8's inspector
// keeps as many console messages for DevTools.
inline constexpr size_t kMaxWaitingReports = 1000;
inline constexpr size_t kMaxWaitingReportBytes = 32 * 1024 * 1024;

// One event of a Page. Each MITTO_PAGE_EVENT type uses the fields that
// MittoPageEvent says it does.
struct PageEvent {
  PageEvent();
  PageEvent(PageEvent&&);
  PageEvent& operator=(PageEvent&&);
  ~PageEvent();

  int32_t type = 0;
  int32_t error = 0;
  uint64_t call = 0;
  std::string json;
  std::string message;
  int32_t level = 0;
  int32_t status = 0;
  int32_t net_error = 0;
  // INPUT_PLAYED and LOCATED: how it went, one of the MITTO_PAGE_INPUT values.
  int32_t outcome = 0;
  // LOCATED.
  PagePlaces places;
  std::string url;
  // NAVIGATED: whether the back/forward cache restored the document.
  bool restored = false;
  // The window that it concerns, by the number that the caller knows it by.
  uint64_t window = 0;
};

// Carries a Page's events from the network thread to whichever thread holds the
// Page's handle. It outlives the Page's Session, so that a call made after the
// Session has gone still gets its event.
class PageEvents : public base::RefCountedThreadSafe<PageEvents> {
 public:
  PageEvents();

  PageEvents(const PageEvents&) = delete;
  PageEvents& operator=(const PageEvents&) = delete;

  // Called on any thread. Returns the number of a new call.
  uint64_t NewCall();

  // Called on any thread.
  //
  // Takes the next event into `event` and returns net::OK. Waits for one for up
  // to `timeout`, or for as long as it takes if that is nullopt. Returns
  // net::ERR_IO_PENDING if none arrived in that time, and at once after
  // EndWaits().
  int NextEvent(std::optional<base::TimeDelta> timeout, PageEvent& event);

  // Called on any thread. Ends each wait of NextEvent(), and makes each later
  // one return at once.
  void EndWaits();

  // The rest is called on the network thread.

  void Push(PageEvent event);

  // Pushes a console message or an uncaught error, unless kMaxWaitingReports of
  // them, or kMaxWaitingReportBytes of their text, wait untaken. Then it drops
  // it, and the next one that has room comes after a console warning that says
  // how many were dropped. Returns how many events it pushed.
  int PushReport(PageEvent event);

  // Counts `count` console messages that were dropped before they came here,
  // which the warning before the next one that has room takes.
  void CountDroppedReports(uint64_t count);

  // Pushes the MITTO_PAGE_EVENT_ENDED event, and remembers why, for the calls
  // that come later.
  void PushEnded(int32_t error, std::string message);

  // Pushes the failure of `call`, of the caller's `window`, which came after
  // the Page ended, as an event of `type`.
  void PushCallAfterEnd(int32_t type, uint64_t call, uint64_t window);

  // Called on any thread. The number of the last window that a
  // MITTO_PAGE_EVENT_WINDOW_OPENED event gave, 0 before the first.
  uint64_t LastWindow();

 private:
  friend class base::RefCountedThreadSafe<PageEvents>;

  ~PageEvents();

  void AddReport(PageEvent event) EXCLUSIVE_LOCKS_REQUIRED(lock_);

  base::Lock lock_;
  base::ConditionVariable event_waiting_{&lock_};
  base::circular_deque<PageEvent> events_ GUARDED_BY(lock_);
  uint64_t next_call_ GUARDED_BY(lock_) = 1;
  // Why the Page ended, once it has.
  int32_t ended_error_ GUARDED_BY(lock_) = 0;
  std::string ended_message_ GUARDED_BY(lock_);
  bool waits_ended_ GUARDED_BY(lock_) = false;
  uint64_t last_window_ GUARDED_BY(lock_) = 0;
  // The console messages and uncaught errors among `events_`, and their text.
  size_t waiting_reports_ GUARDED_BY(lock_) = 0;
  size_t waiting_report_bytes_ GUARDED_BY(lock_) = 0;
  // How many were dropped since the last one that had room.
  uint64_t dropped_reports_ GUARDED_BY(lock_) = 0;
};

// A frame's document's history bases, the URLs that the URLs of its entries
// come from: the URL that it committed at and each that document.open() gave
// it, one of each class of URL that CanChangeToUrlForHistoryApi() lets it take
// within itself, each kept as far as its class needs, such as an HTTP URL's
// origin. The documents of its document sequence share them, those
// that traversals make again under its entries and one that a reload or a
// replace of its URL makes, and so do the records of each, as Chrome's entries
// of one document share its document sequence number, whichever of those
// documents document.open() gave a URL.
struct HistoryBases final : public base::RefCounted<HistoryBases> {
  // One of them: what its class needs of a URL, and the origin of the
  // document that it came from, for which alone it counts.
  struct Base {
    GURL url;
    url::Origin origin;
  };

  // Those of a document of `origin` that committed at `committed_url`, which
  // they keep unless it passes kMaxHistoryBaseBytes alone, as the document
  // keeps it too (Context::committed_url).
  HistoryBases(const GURL& committed_url, const url::Origin& origin);

  std::vector<Base> bases;
  // The bytes of their URLs, which kMaxHistoryBaseBytes bounds.
  size_t bytes = 0;

 private:
  friend class base::RefCounted<HistoryBases>;
  ~HistoryBases();
};

// One Page, on the network thread, where its Session owns it until the Page
// closes or the Session goes. Its events go into its PageEvents, and each lists
// the Page's handle in the Session's ReadyRequests, beside its requests.
//
// It serves what the Page asks of its Session: requests, which it starts from
// the template of their Request Kind with the Page's document as their
// Initiator, and the document's cookies, as Chrome's network service serves a
// renderer.
class PageHost final : public PageChannel::Delegate {
 public:
  PageHost(scoped_refptr<PageEvents> events,
           scoped_refptr<PageProcess> process,
           ReadyRequests& ready,
           uintptr_t handle,
           PageNetwork& network);

  PageHost(const PageHost&) = delete;
  PageHost& operator=(const PageHost&) = delete;

  // Abandons the Page's requests and closes the channel, which ends the Page
  // process. Whoever closes the Page reaps it.
  ~PageHost() override;

  // Starts to read `ours`, tells the Page how to start, and starts the
  // navigation, if `options` has a URL. Returns false if it cannot read
  // `ours`.
  bool Start(PageChannelEnd ours, PageOptions options);

  // Runs `script` in the window that the caller knows by the number `window`,
  // 0 for the Page's own, which a MITTO_PAGE_EVENT_WINDOW_OPENED event gave.
  void Evaluate(uint64_t call, uint64_t window, std::string script);

  // Plays `input` in the window of its `window`, a number as Evaluate() takes
  // it, whose samples InputSamplesRefusal() finds nothing wrong with.
  void PlayInput(PageInput input);

  // Asks the Page where the element of `locate` is, in the window of its
  // `window`, a number as Evaluate() takes it. SelectorRefusal() finds nothing
  // wrong with its selector.
  void Locate(PageLocate locate);

  // Ends each call in progress and the Page, because its Session is being
  // destroyed, and closes the channel.
  void EndWithSession();

  const scoped_refptr<PageProcess>& process() const { return process_; }

  // Sends the Page a BroadcastChannel message of a context of another Page of
  // the Session, whose storage key is `storage_key`, if the Page has a context
  // of that key.
  void DeliverBroadcast(const StorageKey& storage_key,
                        const PageBroadcast& broadcast);

  // The Session refused `origin` one of the permissions of Local Network
  // Access: each context of the Page's that asked about them as `origin` hears
  // what they are now.
  void DeliverLocalNetworkPermissions(const url::Origin& origin);

  base::WeakPtr<PageHost> GetWeakPtr() { return weak_factory_.GetWeakPtr(); }

 private:
  class ResponseChecks;
  class Request;

  // PageChannel::Delegate:
  void OnFrame(uint32_t type, std::string payload) override;
  void OnChannelClosed(PageChannel::Closed closed, std::string why) override;

  // A context of the Page's: a document, or a dedicated worker, by the ID
  // that the Page gave it.
  // Where a document's frame is in the frame tree: the top-level document's
  // origin, and whether a document from this one up is of another site, or of
  // another origin, than the top-level one, and for a credentialless document,
  // the nonce of the top-level document's credentialless frames, which
  // partitions its requests, cookies and storage. A worker is in its creator's
  // frame.
  struct FrameTree {
    url::Origin top_frame_origin;
    bool is_top_level = true;
    bool cross_site = false;
    bool cross_origin = false;
    std::optional<base::UnguessableToken> nonce;
  };

  struct Context {
    // The URL that Chrome's browser last committed for the document, which
    // RenderFrameHostImpl::DidOpenDocumentInputStream() leaves where
    // document.open() gives the document another.
    const GURL& LastCommittedUrl() const {
      return url_before_open ? *url_before_open : url;
    }

    // A document's URL, as the library loaded it after its navigation's
    // redirects, or about:blank; a worker's script's final URL, or its blob:
    // or data: URL.
    GURL url;
    // A document's URL as it was before document.open() gave it another,
    // until a navigation within the document commits one.
    std::optional<GURL> url_before_open;
    // A frame's document's URL as it committed, in whose class lie the URLs
    // of the entries that it made before document.open() gave it another,
    // which its history bases may not hold, such as for one that a traversal
    // made again at another URL than the record's, as upgrade-insecure-
    // requests gives its request.
    GURL committed_url;
    // A frame's document's history bases. None for an error page's, and for
    // the top-level document's, whose entries MayHaveAboutBlankEntry()
    // covers.
    scoped_refptr<HistoryBases> history_bases;
    // For a replacement, the first document whose place a replacement took,
    // through any replacements since: the one document that Chrome's browser
    // counts them all as, since it hears of no navigation of a replacement.
    std::optional<uint64_t> replaced_first;
    // A document's origin, its URL's, or for a frame's initial about:blank its
    // parent's; a worker's, its creator's, or an opaque one for data:.
    url::Origin origin;
    // Its place in the frame tree, and what its storage is keyed by, if it has
    // any: CalculateStorageKey()'s. AddContext() works them out.
    FrameTree frame_tree;
    std::optional<StorageKey> storage_key;
    // The document whose frame element holds a document's frame, or the
    // context that started a worker; kNoDocument for the top-level document.
    uint64_t parent = kNoDocument;
    bool is_worker = false;
    // Whether it asked about the permissions of Local Network Access, so that
    // it hears when one of them changes.
    bool asked_local_network_permissions = false;
    // Whether a sandbox makes a document's origin opaque, and with it that of
    // each document under it.
    bool sandboxed_origin = false;
    // Whether a document's frame's sandbox withholds downloads, as the Page
    // says, so that its navigations may start none, as the sandbox directive
    // of its policies may say too.
    bool downloads_sandboxed = false;
    // For a top-level document: whether its page has warned of a download
    // that a sandbox withholds, which Chrome does once in the page's life.
    bool warned_download_in_sandbox = false;
    // Its embedder policy, as the policy container that Chrome's browser
    // keeps for it holds it: a document's from its navigation's response, a
    // worker's from its script's, and a frame's initial about:blank's and a
    // blob: or data: worker's from its parent or creator.
    CrossOriginEmbedderPolicy coep;
    // Its document isolation policy, which the same policy container holds: a
    // document's from its navigation's response, a frame's initial
    // about:blank's and a srcdoc's from its parent, an about:blank's and a
    // data: URL's from the document that started its navigation, and a
    // dedicated worker's from its creator, whatever its script's response
    // says, as DedicatedWorkerHost takes it. A document of one that isolates
    // is in an agent cluster of its own, which the Page makes cross-origin
    // isolated.
    DocumentIsolationPolicy dip;
    // Whether a document's agent cluster is cross-origin isolated: the
    // top-level document's, which Chrome's browser isolates for each frame of
    // its page (AgentIsCrossOriginIsolated()). The Page has the document's
    // CrossOriginIsolatedCapability(), with its cross-origin-isolated
    // feature, which its permissions policy says.
    bool cross_origin_isolated = false;
    // A top-level document's Cross-Origin-Opener-Policy, as the same policy
    // container holds it: its response's, sanitized and augmented with its
    // embedder policy, its opener's for a window's initial about:blank
    // (OpenerCoopOf()), and its initiator's for a blob: URL's document, as the
    // navigation started, as Chrome's browser gives a local URL's document its
    // initiator's policy container. A frame's document has the one that
    // OpenerCoopOf() works out.
    CrossOriginOpenerPolicyValue coop =
        CrossOriginOpenerPolicyValue::kUnsafeNone;
    // Whether a top-level document is its window's initial about:blank, as
    // FrameTreeNode::is_on_initial_empty_document() says, until another
    // window's document.open() opens it (message 73).
    bool initial_empty_document = false;
    // For a top-level document: whether its entry has the user's activation,
    // as Chrome's NavigationEntryImpl holds the transition and the gesture for
    // all of its frames. One that the caller opened does. It stays when the
    // bound lets go of the document's record. False for a document that no
    // request made, as only a script takes a window to about:blank or a blob:
    // URL, whose entry is a link's without a gesture.
    bool entry_has_user_activation = false;
    // Whether a document is credentialless, as each under it is, and a
    // worker's creator: its policy container's is_credentialless, fixed as
    // its navigation started.
    bool credentialless = false;
    // For a frame's document: whether its frame's element is credentialless,
    // as the Page last said with message 250, which the frame's next
    // navigation takes, as Chrome's FrameTreeNode keeps it for the frame, and
    // whether the frame's sandbox withholds downloads, as its frame policy
    // that the Page last said.
    bool frame_credentialless = false;
    bool frame_downloads_sandboxed = false;
    // For a frame's document: the csp attribute of the frame's element, as
    // the Page last said with message 250, empty for none, which the frame's
    // next navigation takes, as FrameTreeNode keeps it.
    std::string frame_csp_attribute;
    // The policy that CSP Embedded Enforcement requires the document to
    // enforce, which RenderFrameHostImpl keeps from the navigation that
    // committed it for the navigations of the frames under it.
    std::optional<network::ContentSecurityPolicy> required_csp;
    // The frame that the document is in, which each document of the frame
    // keeps, as Chrome's FrameTreeNode: 0 for the top-level frame.
    uint64_t frame = 0;
    // The window that the context is in, as the Page names it: kOwnWindow,
    // or the ID of the initial about:blank of a window that a page opened.
    // AddContext() takes a frame's document's and a worker's from its parent.
    uint64_t window = kOwnWindow;
    // Whether the Content-Security-Policy of a document's response sandboxes
    // its origin, or for an about:blank or a data: URL's document that of its
    // initiator or of a document above that, as the policy container that it
    // takes says, which Chrome's browser commits opaque, as the Page does,
    // with each document under it: the frame-ancestors and X-Frame-Options of
    // a frame under it hold them so.
    bool response_sandboxed_origin = false;
    // What the headers of a document's response say of its permissions policy,
    // which PermissionsPolicyHeaders::Allows() answers.
    PermissionsPolicyHeaders policy_headers;
    // The URL whose cookies a document's cookie calls read and write, as
    // Blink's Document::CookieURL(): for a frame's about:blank or srcdoc its
    // creator's or its initiator's, and empty for a document's own URL, as
    // ContextUrl() speaks for it.
    GURL cookie_url;
    // The final URLs of the context's requests that have finished, which a
    // request of the context may name as its referrer, as a module names the
    // module that imports it, or a style sheet the sheet that imports it, in
    // Chrome, whose browser takes the renderer's word for a referrer.
    std::set<GURL> response_urls;
    // What Opaque Response Blocking remembers of its requests, as Chrome keeps
    // it for the URLLoaderFactory of each document: the URLs that it sniffed
    // as media, which a request shares while ORB decides on it.
    std::shared_ptr<network::orb::PerFactoryState> orb_state =
        std::make_shared<network::orb::PerFactoryState>();
    // A document's Content-Security-Policies, as Chrome's browser keeps them
    // in its policy container: its response's, or those of the document it
    // inherits them from, as NavigationPolicyContainerBuilder gives them,
    // with each that a meta element added since (message 322). A replacement
    // keeps its frame's document's container, and a worker has none here.
    scoped_refptr<PolicyContainer> policy_container =
        base::MakeRefCounted<PolicyContainer>();
    // The security state that Chrome's policy container keeps beside them, of a
    // worker too: its response's, or that of the document or worker that it
    // inherits them from. Its requests are held to it. Of an unknown address
    // space, which counts as public, and no secure context where nothing says
    // more, as for an error page and for a window with no opener.
    network::ClientSecurityState security_state;
  };

  // What a document's cookie calls are made for, as its frame's
  // RestrictedCookieManager has them: its URL, its frame's site for cookies,
  // and its partition.
  struct CookieContext {
    CookieContext();
    CookieContext(const CookieContext&);
    CookieContext& operator=(const CookieContext&);
    ~CookieContext();

    GURL url;
    net::SiteForCookies site_for_cookies;
    std::optional<net::CookiePartitionKey> partition_key;
  };

  // What the Page asks for. Each of these that comes from a context has what
  // the library loaded it as, never what the Page names.
  void OnRequest(PageRequest asked, uint64_t context_id);
  void OnCredit(const PageCredit& credit);
  void OnUploadProgressTaken(uint64_t number);
  void OnGetCookies(uint64_t question, const CookieContext& context);
  void OnSetCookie(const std::string& line, const CookieContext& context);
  void OnGetLocalNetworkPermissions(const PageLocalNetworkQuestion& question,
                                    uint64_t context_id);
  // Tells context `id` what it is refused of Local Network Access, as the
  // answer to `question`, or unasked for 0.
  void SendLocalNetworkPermissions(uint64_t id, uint64_t question);
  // The origin whose permissions of Local Network Access context `id` has, as
  // PermissionUtil::GetCanonicalOrigin() gives it: that of the top-level
  // document over a document, or the one that a sandbox made it from, and a
  // worker's own.
  url::Origin PermissionOriginOf(uint64_t id);
  void OnCancel(uint64_t number);
  void OnSendDeferredRequest(uint64_t number);
  void OnRequestPriority(const PageRequestPriority& raised);
  // A redirect of request `number`, and whether //net upgraded it, which the
  // Page answers with kFollowRedirect, or kCancel to refuse it
  // (Request::HoldsRedirect()).
  void SendRedirect(uint64_t number,
                    const GURL& new_url,
                    bool insecure_scheme_was_upgraded);
  void OnFollowRedirect(uint64_t number);
  // A fetch()'s body that streams from the Page, which a request of
  // `options.stream_body` reads.
  void OnRequestBodyPart(const PageRequestBodyPart& part);
  void OnRequestBodyEnded(const PageRequestBodyEnded& ended);
  // The request of `number` whose body streams and has not ended, for `what`
  // of it that the Page sent; null if the request has ended since, or if the
  // Page breaks the protocol, which this refuses.
  Request* RequestWithBodyStream(uint64_t number, std::string_view what);
  // What the document's CookieStore asks, as Chrome's RestrictedCookieManager
  // answers it, always for the document that the Session loaded.
  void OnCookieStoreGet(PageCookieStoreGet get, const CookieContext& context);
  void OnCookieStoreSet(PageCookieStoreSet set, const CookieContext& context);
  void OnCookieStoreListen(uint64_t subscription,
                           uint64_t document,
                           const CookieContext& context);
  // A message of one of the document's BroadcastChannels, for the Session's
  // other Pages of the document's origin, which the library takes from the
  // document it loaded, not from the Page.
  void OnBroadcast(const PageBroadcast& broadcast, uint64_t context_id);
  // A document that the Page has made, which takes the place of the
  // top-level one, or of its frame's document, or is a frame's first one.
  void OnDocumentCommitted(const PageDocumentCommitted& committed);
  // What the Page says of the attributes of the frame of a document.
  void OnFrameAttributes(uint64_t document,
                         bool credentialless,
                         bool downloads_sandboxed,
                         std::string csp_attribute);
  // The policy of a meta element that a document took, which its policy
  // container in Chrome's browser takes too.
  void OnPolicyAdded(uint64_t document, const std::string& content);
  // A dedicated worker that a context has started.
  void OnWorkerStarted(const PageWorkerStarted& started);
  // A context that goes while its parent stays.
  void OnContextGone(uint64_t context_id);
  // A navigation within document `document` that gave it the URL `url`.
  void OnSameDocumentNavigation(uint64_t document, const std::string& url);
  // A navigation of document `document`'s frame to about:blank that document
  // `initiator` started, which took the first `policy_count` of its policies.
  void OnAboutBlankNavigation(uint64_t document,
                              uint64_t initiator,
                              PageLocalNavigationKind kind,
                              uint32_t policy_count,
                              const std::string& url);
  // Document `opener` of another window opened document `document`.
  void OnDocumentOpened(uint64_t document, uint64_t opener);
  // A page of the Page opened a window, whose initial about:blank the next
  // document that the Page tells of is.
  void OnWindowOpened(const PageWindowOpened& opened);
  // Takes the window that message 340 told of into `context`, the initial
  // about:blank that the Page tells of next, which the window opens with as
  // `committed` says. False after refusing it.
  bool OpenWindow(const PageDocumentCommitted& committed, Context& context);
  // A window that a page of the Page opened has closed.
  void OnWindowClosed(uint64_t window);
  // A traversal of the session history that leaves document `document` for
  // an entry of another document: the navigation that made the record's
  // document again, from what the library kept of it, never from what the
  // Page names, and taking what the cache holds, as Chrome's browser repeats
  // an entry's navigation.
  void OnTraversalRequest(const PageTraversalRequest& traversal,
                          uint64_t document);
  // A traversal of document `document`'s frame to the entry of document
  // `record_id`, an about:blank's, a data: URL's or a blob: URL's, at
  // `url_spec` (type 72 of kind 7), which commits a document as that one's
  // navigation did, with what the library kept of it, once the library
  // answers `number` with net::OK.
  void OnLocalTraversal(uint64_t document,
                        uint64_t record_id,
                        const std::string& url_spec,
                        uint64_t number);
  // Records that no entry of the session history holds any more.
  void OnRecordsReleased(const std::vector<uint64_t>& records);
  // The Page's back/forward cache keeps the top-level document `document`,
  // whose context the library keeps apart, though another takes its place.
  void OnDocumentStored(uint64_t document);
  // The Page restored the stored document `document`, as the library asked,
  // which takes the place of the top-level document and of everything under
  // it.
  void OnDocumentRestored(uint64_t document);
  // The stored document `document` goes.
  void OnDocumentEvicted(uint64_t document);
  // Watches the cookies of `url`, a no-store response's, for changes, which
  // keep the back/forward cache from restoring `document`.
  void WatchNoStoreCookies(uint64_t document, const GURL& url);
  // Top-level document `id`, of `context`, takes the place of the one before
  // it in its window and of everything under it, whose messages all came
  // before this.
  void ReplaceTopLevelDocument(uint64_t id, Context context);
  // The contexts of `window`, but its stored documents.
  std::set<uint64_t> ContextsOfWindow(uint64_t window) const;
  // Pushes MITTO_PAGE_EVENT_NAVIGATED for a navigation of `window` that ended
  // at `url` with `net_error`, and `status` for one that kept the document, or
  // that the back/forward cache `restored`.
  void PushNavigated(uint64_t window,
                     std::string url,
                     int32_t status,
                     int32_t net_error,
                     bool restored = false);
  // Pushes `event`, which concerns `window`, unless the window has closed.
  void PushOfWindow(uint64_t window, PageEvent event);
  // Context `id`, a stored document's included, or null.
  Context* FindContext(uint64_t id);
  // Context `id`, or null after refusing a message of `type` that names a
  // context that is not the Page's. A message of a document that the
  // back/forward cache keeps goes unheard, but for its storage's messages,
  // which go on only with what it began, and its question for the permissions
  // of Local Network Access, whose answer waits in the Page.
  const Context* ContextOf(uint64_t id, uint32_t type);
  // The URL that what a context asks for is judged by: its own, or its
  // origin's for a frame's initial about:blank or a worker of a blob: URL.
  static GURL ContextUrl(const Context& context);
  // Context `id` and each context under it: the documents of its frames, the
  // workers it started, and theirs.
  std::set<uint64_t> ContextsUnder(uint64_t id) const;
  // The navigations of the frame of document `from` that wait to commit, to
  // a response, to about:blank or to an error page, go on in the place of
  // document `to`, the replacement that took `from`'s place, as Chrome's
  // browser keeps the frame's navigation, which commits after the result.
  void RetargetFrameNavigations(uint64_t from, uint64_t to);
  // Forgets `ids`, which go, with what waits for them, and lets their
  // keepalive requests go on without them.
  void ForgetContexts(const std::set<uint64_t>& ids);
  // Lets go of what `ids`, which go, hold of the Session's storage.
  void ForgetStorageOf(const std::set<uint64_t>& ids);
  // Whether context `id` is active. A document that the back/forward cache
  // keeps is not, unless a traversal restores it already, and the Page lets it
  // go, as IsInactiveAndDisallowActivation() evicts a page.
  bool DisallowInactiveContext(uint64_t id);
  // Only a document's keepalive request goes on without it in Chrome, in the
  // browser's KeepAliveURLLoaderService. The network service ends a worker's
  // once its thread has ended.
  bool IsOfWorker(const Request& request) const;
  // Lets each keepalive request of `ids`, or of every context for null, go on
  // without the Page, which hears that it ended, but a worker's, whose requests
  // all end.
  void LetKeepaliveRequestsGo(const std::set<uint64_t>* ids);
  // What a request of context `id` goes as, beside its Kind's: its
  // Initiator, its referrer's source, and its frame's place in the frame
  // tree. For a frame's navigation, `parent` is the frame's parent, from
  // which the tree counts.
  void FillContextFetch(uint64_t id, uint64_t parent, FetchParams& fetch) const;
  // What the cookie calls of document `id` are made for.
  CookieContext CookieContextOf(uint64_t id) const;
  // The cookie URL of a context, which a frame's document that takes the
  // place of its creator's or initiator's takes, as Blink's
  // DocumentInit::GetCookieUrl() does from its owner document.
  static GURL CookieUrlOf(const Context& context);
  // Whether the agent cluster of a frame's document under document `parent` is
  // cross-origin isolated: its page's, whatever its origin.
  bool AgentIsCrossOriginIsolated(uint64_t parent) const;
  // The embedder policy of a frame's document under document `parent` that
  // the response that `event` describes makes.
  CrossOriginEmbedderPolicy FrameEmbedderPolicyOf(
      uint64_t parent,
      const RequestEvent& event) const;
  // Whether a frame's navigation, whose response that `event` describes makes
  // a document of embedder policy `coep`, is blocked by its parent's.
  static bool BlocksFrameNavigation(const Request& request,
                                    const RequestEvent& event,
                                    const CrossOriginEmbedderPolicy& coep);
  // Ends a frame's navigation that its parent's embedder policy blocks, or
  // its own frame-ancestors or X-Frame-Options, with
  // ERR_BLOCKED_BY_RESPONSE, or its parent's frame-src, with
  // ERR_BLOCKED_BY_CSP.
  void BlockFrameNavigation(Request& request, int net_error);
  // NavigationRequest::CheckCSPEmbeddedEnforcement() of a frame's response,
  // as it reaches the browser, before anything decides whether it makes a
  // document: one that neither lets the parent enforce the policy required of
  // it nor delivers policies at least as strict ends with ERR_BLOCKED_BY_CSP.
  // Ends a navigation that it blocks, and returns whether it did; otherwise
  // the frame's record keeps what the document takes of it.
  bool BlocksNavigationByEmbeddedEnforcement(Request& request,
                                             const RequestEvent& event);
  // NavigationRequest::OnResponseStarted()'s check of a frame's navigation
  // against its parent's frame-src, which only a report-only policy, or one
  // that the parent added after the navigation started, finds a violation of
  // there. Ends a navigation that it blocks, and returns whether it did.
  bool BlocksNavigationResponseByCsp(Request& request,
                                     const RequestEvent& event);
  // Document `id`'s policies as they are now, which a navigation that starts
  // holds, with the origin that it last committed.
  NavigationCspDocument NavigationCspDocumentOf(uint64_t id) const;
  // Sends each violation to its document, as RenderFrameHostCSPContext
  // reports one to its frame, but to a document that is not its frame's any
  // longer.
  void SendViolations(std::vector<NavigationCspViolation> violations);
  // What MixedContentNavigationThrottle tells the frame of mixed content that
  // a navigation numbered `navigation` of the frame of `document`, whose
  // parent's document is `parent`, finds, but for its URL: the document that
  // makes it mixed content, as the browser's InWhichFrameIsContentMixed()
  // finds it, the root's, then the parent's, whose origin restricts mixed
  // content, and where the navigation started, which the frame hears of only
  // if `document` is of its origin. None where neither document restricts it.
  std::optional<PageMixedContent> FrameMixedContentOf(
      uint64_t document,
      uint64_t parent,
      uint64_t navigation,
      const std::string& source_url,
      uint32_t source_line,
      uint32_t source_column) const;
  // MixedContentNavigationThrottle::WillStartRequest() of a frame's
  // navigation to `url`, of which `frame` says what the frame hears: sends
  // the mixed content that it finds, and returns whether it is blocked.
  bool BlocksMixedContentNavigation(
      const std::optional<PageMixedContent>& frame,
      const GURL& url);
  // Sends `found` to its document, if it is still the frame's
  // (MixedContentFound()).
  void SendMixedContent(std::optional<PageMixedContent> found);
  // The origins that the documents from `parent` up last committed, an opaque
  // one where a response's Content-Security-Policy sandboxed it.
  std::vector<url::Origin> AncestorOrigins(uint64_t parent) const;
  // Whether the response of `document`, or of a document above it, sandboxed
  // its origin, which its sandbox flags carry to each document under it.
  bool InheritsResponseSandbox(uint64_t document) const;
  // Whether the active sandbox of `context`, a document, makes its origin
  // opaque, as its frames take it: its frame's, which the Page says, or that
  // of its policies, which the library reads itself.
  static bool ContextSandboxesOrigin(const Context& context);
  // Whether the active sandbox of `context`, a document, withholds downloads
  // from the navigations that it starts, as its frames take it: its frame's,
  // which the Page says, or that of its policies, which the library keeps.
  static bool ContextWithholdsDownloads(const Context& context);
  // Whether `document`, or a replacement that took its place, is still the
  // Page's or in its back/forward cache, as Chrome's browser counts a
  // replacement as the same document (Context::replaced_first).
  bool BrowserDocumentLives(uint64_t document) const;
  // RenderFrameHostImpl::GetLastCommittedOrigin() of document `id`, opaque
  // where a response's Content-Security-Policy sandboxed it.
  url::Origin LastCommittedOriginOf(uint64_t id) const;
  // NavigationRequest::SetupCSPEmbeddedEnforcement() of a navigation to `url`
  // of the frame whose document is `frame_document`, under `parent`: the
  // policy that the frame's next document is required to enforce, of the csp
  // attribute that the Page last said and the parent's required policy. The
  // Page's console hears of an attribute that is discarded, where
  // `tells_parent`: the Page tells it of a navigation that it answers itself.
  std::optional<network::ContentSecurityPolicy> SetUpRequiredCsp(
      uint64_t frame_document,
      uint64_t parent,
      const GURL& url,
      bool tells_parent);
  // An error on the Page's console.
  void PushConsoleError(std::string message);
  // Pushes what was deferred to the console of a document as it commits.
  void PushDeferredConsole(std::vector<std::string> messages);
  // Chrome's warning of a navigation's download that a sandbox withholds,
  // the first in the life of the page of `window`'s top-level document.
  void WarnOfDownloadInSandbox(uint64_t window);
  // That warning, for a response of `request`, a navigation, that is a
  // download, as soon as it is known to be one, where a sandbox withholds
  // its downloads, whatever comes of it after.
  void WarnIfDownloadWithheld(const Request& request);
  // What the document's Cache API asks, which PageCacheStorage serves,
  // with the storage key of the document that asks.
  void OnCacheStorage(PageCacheStorageCall call,
                      uint64_t context_id,
                      const GURL& document_url);
  // What a context's IndexedDB asks, which PageIndexedDb serves, with the
  // storage key of the context that asks.
  void OnIndexedDb(PageIndexedDbCall call,
                   uint64_t context_id,
                   const GURL& document_url);
  // What a context's Storage Buckets API asks, which PageStorageBuckets
  // serves, with the storage key of the context that asks.
  void OnStorageBuckets(PageStorageBucketCall call,
                        uint64_t context_id,
                        const GURL& document_url);
  // The storage key of context `context_id`'s IndexedDB and Cache API, as
  // ContextSerializedStorageKey() gives it, if the context is a secure one,
  // as the Cache API and the Storage Buckets API need.
  std::optional<std::string> SecureContextStorageKey(uint64_t context_id,
                                                     const GURL& url);
  // Where a call that names bucket `bucket` of context `context_id` goes, of
  // the storage key `storage_key`: its default bucket for 0, made if it has
  // none, as Chrome makes it once IndexedDB or the Cache API reaches it.
  // None, after the Page has been refused, for a bucket that it was not
  // given.
  std::optional<PageStorageBuckets::Target> LocateBucket(
      uint64_t bucket,
      uint64_t context_id,
      const std::string& storage_key);
  // What a document's localStorage and sessionStorage ask, as Chrome's
  // storage service answers a renderer: an area takes its storage key from the
  // URL that the library loaded the document at that binds it.
  void OnStorageBind(const PageStorageBind& bind, uint64_t document);
  void OnStorageGetAll(const PageStorageGetAll& get_all);
  void OnGetFontTables(const fonts::FaceFile& face);
  void OnStorageMutation(PageMessage type, PageStorageMutation mutation);
  void OnStorageUnbind(uint64_t area);
  // A connection that document `document` hints it will want, as Chrome's
  // NetworkHintsHandlerImpl hears of it, with the network anonymization key
  // of the document's subresources.
  void OnNetworkHint(const PageNetworkHint& hint, uint64_t document);

  // What the library checks of a Page's request as it goes, each hop and
  // redirect included.
  struct FetchChecks {
    // Mode cors, a fetch's or an element's, whose responses from another
    // origin pass the CORS check.
    bool cors = false;
    // Mode same-origin: no hop may go to another origin.
    bool same_origin = false;
    // Mode no-cors: a response from another origin is opaque, and needs no
    // CORS check.
    bool no_cors = false;
    // Credentials mode include, whose CORS check wants the request's own
    // origin and Access-Control-Allow-Credentials.
    bool credentials = false;
    // A request that outlives its document and its Page.
    bool keepalive = false;
    // A subresource: the user and the password of the URL of the document or
    // worker that asks, which a redirect to a URL with any is held to. Not for
    // a navigation, nor for a worker's script, which Chrome's browser asks
    // for, nor for an XMLHttpRequest.
    std::optional<UrlUserInfo> client_user_info;
    // Whether Chrome's browser follows the request's redirects before its
    // renderer hears of them, as KeepAliveURLLoader follows a document's
    // keepalive request's.
    bool browser_follows_redirects = false;
    // A navigation, whose response the Page makes a document of, unless it
    // is a 204, a 205 or a download.
    bool is_navigation = false;
    // A navigation of the top-level frame, which the caller hears of, and
    // whose COOP and COEP make the Page's agent cluster.
    bool top_level = false;
    // Whether the entry of a top-level navigation has the user's activation,
    // which a traversal to it repeats, where that is not the navigation's own.
    std::optional<bool> entry_has_user_activation;
    // Whether its response is sniffed, as a navigation's is.
    bool sniffs = false;
    // An image, the only request whose priority the Page may raise.
    bool is_image = false;
    // Whether its destination is the empty string, as a fetch()'s, a beacon's,
    // a hyperlink's ping's and a prefetch's are, of which Opaque Response
    // Blocking makes an empty response where it fails any other with
    // ERR_BLOCKED_BY_ORB.
    bool empty_destination = false;
    // A navigation whose response may not be a download, which then ends it:
    // as Chrome's download policy disallows it for the frame's sandbox as it
    // starts, from NavigationRequest::ComputeDownloadPolicy(), or that of the
    // document that starts it, from initiator_frame_has_download_sandbox_flag.
    bool downloads_withheld = false;
    // A dedicated worker's script: its creator's embedder policy, which the
    // worker's has to be compatible with, as DedicatedWorkerHost::CheckCOEP()
    // holds it.
    std::optional<CrossOriginEmbedderPolicy> creator_embedder_policy;
    // The embedder policy and the document isolation policy of the document
    // or worker that asks, which the Cross-Origin-Resource-Policy check of a
    // request of mode no-cors reads.
    CrossOriginEmbedderPolicy embedder_policy;
    DocumentIsolationPolicy document_isolation_policy;
    // A frame's navigation: the URLs of the frame's ancestors' documents, from
    // its parent's up, as they were when it started.
    std::vector<GURL> frame_ancestor_urls;
    // A frame's navigation: its parent's embedder policy and origin, which
    // NavigationRequest::EnforceCOEP() and CheckResponseAdherenceToCoep()
    // hold each of its responses to.
    std::optional<CrossOriginEmbedderPolicy> parent_embedder_policy;
    url::Origin parent_origin;
    // A frame's navigation: the URL that Chrome's browser last committed for
    // its parent's document as it started, which
    // CheckCredentialedSubresource() holds each redirect to.
    std::optional<GURL> parent_committed_url;
    // A navigation: the policies that NavigationRequest holds it to as it
    // starts, at each redirect and at its response.
    std::optional<NavigationCsp> navigation_csp;
    // A document's keepalive request, whose redirects Chrome's browser
    // follows: the policy container of the document that asked, whose
    // connect-src KeepAliveURLLoader::WillFollowRedirect() holds each of them
    // to, as the container is then.
    scoped_refptr<PolicyContainer> keepalive_policies;
    // Whether the document's top-level document or its own restricts mixed
    // content, which KeepAliveURLLoader::WillFollowRedirect() holds the
    // redirects to while the document lives.
    bool keepalive_restricts_mixed_content = false;
    // Whether the document lives, as KeepAliveURLLoader's GetInitiator()
    // finds it, in the back/forward cache too, which a deferred request asks
    // as well once its job goes on without the Page.
    base::RepeatingCallback<bool()> keepalive_document_lives;
    // A top-level navigation of a form's submission from a document of an
    // https: origin, which InsecureFormNavigationThrottle ends at a 307 or a
    // 308 of its POST to an insecure URL.
    bool secure_form_submission = false;
    // A frame's navigation, a traversal's too: what the frame hears of mixed
    // content that it finds as it starts and at each redirect, but for the
    // URL (FrameMixedContentOf()).
    std::optional<PageMixedContent> frame_mixed_content;
  };

  // Starts a request numbered `number`, whose client is a Request that
  // `requests_` holds, and which goes on only as `checks` allow, for context
  // `context_id` of `document_origin`, opaque for a navigation, and for a
  // top-level navigation, of `window`.
  void StartRequest(uint64_t number,
                    uint64_t context_id,
                    uint64_t window,
                    const url::Origin& document_origin,
                    GURL url,
                    net::HttpRequestHeaders headers,
                    RequestOptions options,
                    std::optional<std::vector<char>> body,
                    scoped_refptr<RequestChannel> body_channel,
                    FetchChecks checks);

  // fetchLater()'s request, which waits until the Page asks for it, its
  // document goes or the Page ends, as Chrome's FetchLaterLoader waits in the
  // browser, with what StartRequest() then takes.
  struct DeferredRequest {
    DeferredRequest();
    DeferredRequest(DeferredRequest&&);
    DeferredRequest& operator=(DeferredRequest&&);
    ~DeferredRequest();

    uint64_t context_id = 0;
    url::Origin document_origin;
    GURL url;
    net::HttpRequestHeaders headers;
    RequestOptions options;
    std::optional<std::vector<char>> body;
    FetchChecks checks;
    // What it holds against kMaxDeferredBytesPerPage.
    size_t bytes = 0;
  };
  // Whether one more keepalive request of `url` and `headers` is past what
  // the network service allows in flight, of the Session or of the Page.
  bool IsPastKeepaliveLimits(const GURL& url,
                             const net::HttpRequestHeaders& headers) const;
  // Starts the deferred request numbered `number`, if one waits, and lets it
  // go on without the Page, which hears nothing of it, as the browser answers
  // a FetchLaterLoader's request to nobody.
  void SendDeferredRequest(uint64_t number);
  // Sends the deferred requests of the contexts `ids`, or of every context.
  void SendDeferredRequests(const std::set<uint64_t>* ids);

  // What a Request hears of its job.
  void OnResponseStarted(Request& request, RequestEvent event);
  void OnBodyRead(Request& request, size_t size);
  // Reads more of the body of the navigation numbered `number`, and sends
  // what waits of it if the read waits for the network.
  void ReadNavigationBody(uint64_t number);
  // Sends what waits of a navigation's body, if anything does.
  void SendHeldPiece(Request& request);
  // NavigationRequest::CheckForIsolationOptIn(): the Page hears what a
  // navigation's final response asks of its document's agent cluster, once,
  // as Chrome's browser records it as the response reaches it, after CSP
  // Embedded Enforcement and before anything else decides what comes of the
  // response: whether it makes a document, and whether its parent's embedder
  // policy, its parent's frame-src, its frame-ancestors or its
  // X-Frame-Options refuse it. `refused_after_frame_host_picked` for one that
  // Chrome renders, and then refuses once
  // SelectFrameHostForOnResponseStarted() has registered the request in the
  // browsing instance: a download that fails, outside an object, the parent's
  // frame-src, and frame-ancestors or X-Frame-Options, which AncestorThrottle
  // checks.
  void SendAgentClusterRequest(Request& request,
                               const RequestEvent& event,
                               bool refused_after_frame_host_picked = false);
  // A navigation whose response the Page makes no document of: it keeps its
  // document, and the library reads the body to its end and drops it.
  void DropNavigation(Request& request, const RequestEvent& event);
  // A navigation whose response would be a download but whose status is not a
  // success: it fails as one that failed before its response, with
  // ERR_INVALID_RESPONSE, so that a frame commits Chrome's error page, and the
  // request goes with no download.
  void FailDownloadNavigation(Request& request, const RequestEvent& event);
  // NavigationRequest::OnResponseStarted() of such a response, of
  // `mime_type` as the browser sees it, which Chrome renders as its error
  // page, but for an object's, which shows its fallback content. A frame
  // refuses it before SelectFrameHostForOnResponseStarted() picks the frame
  // host if it is MHTML, which no frame takes, or else if the parent's
  // embedder policy refuses it, as one that makes a document; the frame host
  // picked, it fails. The Page hears its agent cluster request first.
  void FailDownload(Request& request,
                    const RequestEvent& event,
                    std::string_view mime_type);
  // A navigation whose response is a 304, which aborts as one that is no
  // document, before anything decides whether it is a download, and whose
  // request the browser cancels.
  void AbortNotModifiedNavigation(Request& request, const RequestEvent& event);
  // Ends request `number` from a later task, as the browser's cancel reaches
  // the network service's URLLoader: the body reads on until then, and one
  // that has not come whole by then closes its connection.
  void AbandonFromLaterTask(uint64_t number);
  // Whether `event`, the response to `request`, is an object's frame's whose
  // status is not a success, which makes no document and no download, but
  // the object's fallback content once its body has drained.
  bool RendersObjectFallback(const Request& request,
                             const RequestEvent& event) const;
  // Reads the body of such a response to its end, which reaches the Page as
  // the navigation's failure once it has.
  void DrainForFallback(Request& request);
  // Tells the Page that the response of `request` has started.
  // Returns whether the response reached the Page: a frame's navigation that
  // its parent's embedder policy blocks ended instead.
  bool StartResponse(Request& request, const RequestEvent& event);
  // The same, with the header lines that URLLoader parsed into the response's
  // head, `parsed_lines`, before Opaque Response Blocking stripped its lines,
  // the Unencoded-Digest that Blink checks the body against among them, and
  // the MIME type that sniffing gave the head, `sniffed_mime_type`, empty for
  // none.
  bool StartResponse(Request& request,
                     const RequestEvent& event,
                     std::string_view parsed_lines,
                     std::string_view sniffed_mime_type = {});
  // Ends the sniffing of a navigation's response: a download, or the
  // response with what was read of its body.
  void FinishSniffing(Request& request);
  // Ends the sniffing of Opaque Response Blocking with `decision`: the
  // response with what was read of its body, or BlockForOrb().
  void FinishOrbSniffing(Request& request,
                         network::orb::ResponseAnalyzer::Decision decision,
                         bool finished);
  // URLLoader::BlockResponseForOrb(): the Page gets the response with no
  // header lines and an empty body, or ERR_BLOCKED_BY_ORB, and a request that
  // has not `finished` closes its connection and goes, from a later task.
  void BlockForOrb(Request& request, RequestEvent response, bool finished);
  // This deletes `request`.
  void OnRequestFinished(Request& request, int net_error);
  // Tells the Page why the address that `request` connected to ended it, if it
  // did, just before its end.
  void SendCorsError(const Request& request);
  // Reads more of the body of `request` if the Page has given credit for it.
  void ReadIfCredited(Request& request);

  void SendCookies(uint64_t question,
                   const net::CookieAccessResultList& cookies,
                   const net::CookieAccessResultList& excluded);
  void SendCookieStoreCookies(const PageCookieStoreGet& get,
                              const net::CookieAccessResultList& cookies,
                              const net::CookieAccessResultList& excluded);
  void OnCookieStoreChange(uint64_t document,
                           uint64_t subscription,
                           const net::CookieChangeInfo& change);

  // Whether a document at `document_url` can have cookies, which only one that
  // the Session loaded over HTTP or HTTPS can.
  static bool DocumentHasCookies(const GURL& document_url);
  // The partition of the cookies of a frame of `frame_origin` under a
  // top-level frame of `top_frame_origin`, with `site_for_cookies`, as
  // Chrome's RestrictedCookieManager has it, and `nonce` for a credentialless
  // document's.
  static std::optional<net::CookiePartitionKey> FramePartitionKey(
      const url::Origin& top_frame_origin,
      const url::Origin& frame_origin,
      const net::SiteForCookies& site_for_cookies,
      const std::optional<base::UnguessableToken>& nonce);
  // Keeps `context`, a document or a worker that the Page has made, as `id`.
  void AddContext(uint64_t id, Context context);
  // The security state that a traversal of a frame of window `window` is held
  // to. Chrome's is that of the document that called history.back(), which the
  // Page does not tell the library, so it is that of the most public of the
  // window's documents, the first of several, any of which may have, but an
  // error page, which runs no script: one of the internet takes no frame back
  // to the device or its network.
  network::ClientSecurityState TraversalSecurityStateOf(uint64_t window) const;
  // The top-level document over context `id`, or `id` itself.
  uint64_t TopDocumentOf(uint64_t id) const;
  // IsOpenerSameOriginFrame() of render_frame_host_impl.cc: whether document
  // `id` has the origin that its top-level document last committed, as an
  // opaque one only the top-level document itself does here.
  bool IsSameOriginWithTop(uint64_t id) const;
  // The COOP that the policy container of document `id` holds, which the
  // initial about:blank of a window that it opens takes: a top-level
  // document's own, and for a frame's, as NavigationRequest sets it as the
  // frame's response commits, its top-level document's where it is of the
  // same origin, and unsafe-none otherwise, which its local documents take.
  CrossOriginOpenerPolicyValue OpenerCoopOf(uint64_t id) const;
  // CrossOriginOpenerPolicyStatus of a top-level navigation of a window: the
  // COOP and the origin of where it is, from the window's document as the
  // navigation started through each of its responses so far, whether that
  // document was the window's initial about:blank, and whether a response
  // takes the window into a browsing context group of its own, which the
  // navigation's message 300 says.
  struct CoopStatus {
    CrossOriginOpenerPolicyValue coop =
        CrossOriginOpenerPolicyValue::kUnsafeNone;
    url::Origin origin;
    bool from_initial_empty_document = true;
    bool swap = false;
  };
  // Where a top-level navigation of window `window` starts from: its current
  // top-level document, or the Page's first about:blank before it has one.
  CoopStatus CoopStatusOf(uint64_t window) const;
  // SanitizeResponse() and EnforceCOOP() of a response of a top-level
  // navigation of window `window`, a redirect's or the last, with `status`
  // as the hops before left it: net::ERR_BLOCKED_BY_RESPONSE for a response
  // whose COOP is not unsafe-none in a window of sandbox flags, which the
  // navigation fails with, and net::OK otherwise.
  int EnforceCoop(CoopStatus& status,
                  uint64_t window,
                  const RequestEvent& event) const;
  // The nonce of the credentialless frames under top-level document `top`,
  // made at the first, as Chrome's PageImpl keeps one for each main document.
  const base::UnguessableToken& CredentiallessNonce(uint64_t top);

  // The storage key of `context`, as Chrome works it out for a frame with
  // third-party storage partitioning, which it turns on: the document's
  // origin, the site of the top-level document and whether a document from
  // this one up is of another site. None for a document of an opaque origin, or
  // one that is not of an HTTP or HTTPS URL, which have no storage, and for a
  // document under a top-level one of an opaque origin, or a credentialless
  // one, whose key no other top-level document ever has.
  static std::optional<StorageKey> CalculateStorageKey(const Context& context);

  // The storage key of context `id`'s IndexedDB and Cache API, as
  // StorageKey::Serialize() writes it: CalculateStorageKey()'s, or for a
  // credentialless context one of its frame tree's nonce, or for a context
  // under a top-level document of an opaque origin one of that document's own,
  // which the Session keeps in memory. None for a context of an opaque origin,
  // or one that is not of an HTTP or HTTPS URL.
  std::optional<std::string> ContextSerializedStorageKey(uint64_t id);

  // Lets go of every storage area that the Page bound.
  void ReleaseStorage();

  // What navigator.connection gives a document at `url`: what the renderer
  // process of its site gives for its host, as for a subresource to it.
  PageConnection ConnectionOf(const GURL& url) const;

  // Abandons each request in progress.
  void AbandonRequests();
  // The requests in flight: the Page's, and those of its gone workers that
  // //net has yet to send, which still count, as their loaders would in
  // Chrome's network service until the worker's end reached it.
  size_t RequestsInFlight();

  // Refuses what the Page sent: tells it why, closes the channel and kills the
  // process, because a Page that sends what it should not may be hostile.
  void Refuse(std::string why);

  // Closes the channel, and finds out how the process ended, without blocking
  // the network thread.
  void WaitForExit();
  void OnExited(std::string how);

  // Fails each call in progress, and then pushes MITTO_PAGE_EVENT_ENDED.
  void End(int32_t error, std::string message);

  void Push(PageEvent event);
  void PushReport(PageEvent event);
  // The warning on a frame's parent's console that its navigation to a URL
  // with credentials is blocked.
  void WarnOfCredentialedSubresource();

  const scoped_refptr<PageEvents> events_;
  const scoped_refptr<PageProcess> process_;
  const raw_ref<ReadyRequests> ready_;
  const uintptr_t handle_;
  const raw_ref<PageNetwork> network_;
  std::unique_ptr<PageChannel> channel_;
  PageOptions options_;
  // The Page's contexts, its documents and dedicated workers, by the ID that
  // the Page gave each: the Initiator of their requests, and whose cookies a
  // document's document.cookie reads and writes. A Page has one top-level
  // document once it has told the library of it, and the documents of its
  // frames and its workers under it.
  std::map<uint64_t, Context> contexts_;
  // The largest ID the Page has given a context.
  uint64_t last_context_id_ = kNoDocument;
  // How many bodies of forms' POSTs the library holds for the Page, for their
  // requests, navigations' responses that the Page has made no document of
  // yet, frames' error pages and documents' records, each of which counts as
  // one of the Page's requests at once while it lives (RequestsInFlight()),
  // so that the Page cannot make the library hold any number of them.
  class HeldPostCount : public base::RefCounted<HeldPostCount> {
   public:
    HeldPostCount();
    HeldPostCount(const HeldPostCount&) = delete;
    HeldPostCount& operator=(const HeldPostCount&) = delete;

    size_t value() const { return value_; }
    void Add() { ++value_; }
    void Remove() { --value_; }

   private:
    friend class base::RefCounted<HeldPostCount>;
    ~HeldPostCount();

    size_t value_ = 0;
  };
  // A POST's body, which a navigation's request, its response, its record and
  // the records copied from it share, as Blink's entries share an
  // EncodedFormData, and which HeldPostCount counts while it lives.
  class HeldPostBody : public base::RefCounted<HeldPostBody> {
   public:
    HeldPostBody(std::vector<char> bytes, scoped_refptr<HeldPostCount> count);
    HeldPostBody(const HeldPostBody&) = delete;
    HeldPostBody& operator=(const HeldPostBody&) = delete;

    const std::vector<char>& bytes() const { return bytes_; }

   private:
    friend class base::RefCounted<HeldPostBody>;
    ~HeldPostBody();

    const std::vector<char> bytes_;
    const scoped_refptr<HeldPostCount> count_;
  };
  // A form's POST that a navigation's last hop sent, which a traversal to its
  // document repeats from the cache alone, as Chrome's FrameNavigationEntry
  // keeps its post data: its body, its Content-Type and the identifier that
  // the cache keys its response by.
  struct NavigationPost {
    scoped_refptr<const HeldPostBody> body;
    std::string content_type;
    int64_t upload_identifier = 0;
  };
  const scoped_refptr<HeldPostCount> held_post_count_ =
      base::MakeRefCounted<HeldPostCount>();
  // The navigations of frames whose responses the Page has and has not made a
  // document of yet, by number: the final URL, the frame's parent and its
  // document that the new one replaces.
  struct FrameNavigationResponse {
    GURL url;
    uint64_t parent = kNoDocument;
    uint64_t target = kNoDocument;
    // The embedder policy, the document isolation policy and the isolation of
    // the document that the response makes, and whether Chrome's browser
    // ignored the response's Document-Isolation-Policy, saying so on the
    // document's console.
    CrossOriginEmbedderPolicy coep;
    DocumentIsolationPolicy dip;
    bool cross_origin_isolated = false;
    bool dip_ignored = false;
    // Whether the document is credentialless, as the navigation started.
    bool credentialless = false;
    PermissionsPolicyHeaders policy_headers;
    // Whether its Content-Security-Policy sandboxes its document's origin, and
    // the errors that its document's console takes as it commits.
    bool sandboxes_origin = false;
    std::vector<std::string> console_errors;
    // The Content-Security-Policies of its header lines, which its document
    // takes.
    std::vector<network::ContentSecurityPolicy> policies;
    network::ClientSecurityState security_state;
    // What the navigation's last hop asked with, and its Referer, which the
    // record of the frame's document keeps for a traversal to repeat.
    FetchParams fetch;
    std::string referrer;
    std::optional<NavigationPost> post;
    // Its Request Kind, one of a frame's navigation, which a traversal that
    // repeats it goes as.
    PageRequestKind kind = PageRequestKind::kIframe;
    // The policy that CSP Embedded Enforcement requires its document to
    // enforce, as it started, which the response is held to and the document
    // keeps, and whether the response lets the parent enforce it on the
    // document, before the response's own.
    std::optional<network::ContentSecurityPolicy> required_csp;
    bool blanket = false;
    // Whether it is a traversal's, which repeats a record's navigation.
    bool traversal = false;
    // For a traversal's, the history bases of the document whose record it
    // named, which its document shares, unless a redirect took it elsewhere.
    scoped_refptr<HistoryBases> history_bases;
    // Whether a redirect took a traversal's elsewhere, where the Page makes
    // its document a new document sequence, with history bases of its own.
    bool traversal_redirected = false;
  };
  std::map<uint64_t, FrameNavigationResponse> frame_navigation_responses_;
  // The errors that the console of the error page that commits in place of a
  // frame's document takes, by that document, for a navigation that its
  // frame-ancestors or X-Frame-Options blocked.
  std::map<uint64_t, std::vector<std::string>> error_page_console_;

  // The navigations of frames to about:blank that have started and not
  // committed yet, by the frame's document that the about:blank takes the
  // place of: the document that started it, and what of it the about:blank
  // takes.
  struct AboutBlankNavigation {
    PageLocalNavigationKind kind = PageLocalNavigationKind::kAboutBlank;
    uint64_t initiator = kNoDocument;
    // A blob: URL's, which its document has to be at.
    GURL url;
    url::Origin origin;
    CrossOriginEmbedderPolicy coep;
    DocumentIsolationPolicy dip;
    // The Cross-Origin-Opener-Policy of the initiator's policy container as it
    // started (OpenerCoopOf()), which a top-level blob: URL's document takes.
    CrossOriginOpenerPolicyValue coop =
        CrossOriginOpenerPolicyValue::kUnsafeNone;
    GURL cookie_url;
    // Whether its document is credentialless, as it started.
    bool credentialless = false;
    // Whether the response of the initiator, or of a document above it,
    // sandboxed its origin, as the policy container that it takes says.
    bool response_sandboxed_origin = false;
    // Whether a blob: URL's download is withheld, as a response's would be.
    bool downloads_withheld = false;
    // The initiator's Content-Security-Policies as it started, which the
    // document takes, and a frame's required policy after them.
    std::vector<network::ContentSecurityPolicy> policies;
    // The initiator's security state, which the document takes.
    network::ClientSecurityState security_state;
    // The policy that CSP Embedded Enforcement requires a frame's document to
    // enforce, as it started, which the document keeps.
    std::optional<network::ContentSecurityPolicy> required_csp;
    // Whether a traversal to the entry of a document that the Page made
    // started it (type 72 of kind 7), from what the library kept of that
    // document, whose source the new one has, and its history bases, which
    // the new one shares.
    bool traversal = false;
    scoped_refptr<HistoryBases> history_bases;
  };
  std::map<uint64_t, AboutBlankNavigation> about_blank_navigations_;
  // The responses of the scripts of workers that the Page has and has not
  // started yet, by number: the context that asked and the final URL.
  struct WorkerScript {
    uint64_t creator = kNoDocument;
    GURL url;
    bool redirected = false;
    // The embedder policy and the security state that the response gives the
    // worker.
    CrossOriginEmbedderPolicy coep;
    network::ClientSecurityState security_state;
  };
  std::map<uint64_t, WorkerScript> worker_scripts_;
  // The navigations whose responses the Page has and has not made a document
  // of yet, by number: the final URL, the status, the embedder policy and the
  // document isolation policy that it gives the document, how many of its
  // responses had a COOP that Chrome's browser ignored, and whether it ignored
  // the last one's Document-Isolation-Policy, saying so on the document's
  // console.
  struct NavigationResponse {
    GURL url;
    int32_t status = 0;
    CrossOriginEmbedderPolicy coep;
    CrossOriginOpenerPolicyValue coop =
        CrossOriginOpenerPolicyValue::kUnsafeNone;
    DocumentIsolationPolicy dip;
    bool cross_origin_isolated = false;
    int coop_ignored = 0;
    bool dip_ignored = false;
    // What the navigation went as, and the Referer it sent last, which a
    // traversal to its document repeats.
    FetchParams fetch;
    std::string referrer;
    std::optional<NavigationPost> post;
    // Whether its Cache-Control says no-store.
    bool no_store = false;
    // Whether its Content-Security-Policy sandboxes its document's origin.
    bool sandboxes_origin = false;
    PermissionsPolicyHeaders policy_headers;
    // The Content-Security-Policies of its header lines, which its document
    // takes.
    std::vector<network::ContentSecurityPolicy> policies;
    network::ClientSecurityState security_state;
    // The window that it navigates.
    uint64_t window = kOwnWindow;
  };
  std::map<uint64_t, NavigationResponse> navigation_responses_;
  // The top-level documents that the Page's back/forward cache keeps, by ID:
  // each one's context, apart from the Page's, and its response's status.
  struct StoredDocument {
    Context context;
    int32_t status = 0;
    // Whether the library has told the Page to let it go, and hears nothing
    // of it any more but that it went.
    bool evicting = false;
  };
  std::map<uint64_t, StoredDocument> stored_documents_;
  // The traversal to the entry of a stored document that the library may
  // restore, until the Page restores the document, or the library makes the
  // request after all, or the Page lets it go.
  struct PendingRestore {
    uint64_t number = 0;
    uint64_t document = kNoDocument;
  };
  // A window of the Page's, each with a top-level document of its own, as
  // Chrome's tabs and popups have: its own, and each that a page of its
  // opened.
  struct WindowScope {
    WindowScope();
    WindowScope(WindowScope&&);
    WindowScope& operator=(WindowScope&&);
    ~WindowScope();

    // The number that the caller knows it by: 0 for the Page's own, and from
    // 1 for those that its pages opened, in the order they opened.
    uint64_t number = 0;
    bool closed = false;
    // Whether the sandbox that a window took of its opener makes the origin
    // of each of its documents opaque, and withholds downloads, as Blink's
    // frame keeps the sandbox flags that CreateNewWindow() gave it: each
    // top-level document of the window is in it, and the Page's own window
    // has none.
    bool sandboxed_origin = false;
    bool downloads_sandboxed = false;
    // Whether it took any sandbox flags of its opener (flag kWindowSandboxed
    // of message 340), which Chrome's browser keeps as the frame policy of its
    // top-level frame: CrossOriginOpenerPolicyStatus::SanitizeResponse() fails
    // each of its navigations at a response whose COOP is not unsafe-none.
    bool sandboxed = false;
    // Whether it opened with no opener, so that Chrome's browser itself loads
    // its URL.
    bool no_opener = false;
    // The status of its top-level document's response, which a stored
    // document keeps.
    int32_t top_level_status = 0;
    // The traversal of the window that the library may restore a document
    // for.
    std::optional<PendingRestore> pending_restore;
    // Its sessionStorage, which lasts as long as the window, as Chrome's
    // session storage namespace lasts as long as its tab, and the areas of it
    // that the Page still binds after it closes.
    std::unique_ptr<SessionStorageNamespace> session_storage;
  };
  // The windows, by the ID that the Page names each by, kOwnWindow for its
  // own and the ID of its initial about:blank for one that a page opened
  // (message 340), which stays after it closes.
  std::map<uint64_t, WindowScope> windows_;
  // The number of the last window that a page of the Page opened.
  uint64_t last_window_number_ = 0;
  // A window that message 340 told of, until the Page tells of its initial
  // about:blank: what the message said, what the about:blank takes of the
  // opener's document, and the copy of the opener's window's sessionStorage
  // that the window takes, as Chrome clones it as it opens the window.
  struct OpeningWindow {
    OpeningWindow();
    OpeningWindow(OpeningWindow&&);
    OpeningWindow& operator=(OpeningWindow&&);
    ~OpeningWindow();

    PageWindowOpened opened;
    Context initial;
    bool opener_sandboxes_origin = false;
    bool opener_withholds_downloads = false;
    bool no_opener = false;
    std::unique_ptr<SessionStorageNamespace> session_storage;
  };
  std::optional<OpeningWindow> opening_window_;
  // The window that `id` names, if it is open, or null.
  WindowScope* OpenWindowScope(uint64_t id);
  // Lets the sessionStorage of the window that `window_id` names go, if it
  // has closed and the Page binds no area of it.
  void ReleaseSessionStorageOfClosedWindow(uint64_t window_id);
  // For each top-level document of a no-store response, the current one or a
  // stored one, by ID: whether a cookie of its URL has changed since it
  // committed, which keeps it from being restored, as Chrome's
  // RenderFrameHostImpl::CookieChangeListener counts.
  struct NoStoreWatch {
    NoStoreWatch();
    NoStoreWatch(NoStoreWatch&&);
    NoStoreWatch& operator=(NoStoreWatch&&);
    ~NoStoreWatch();

    std::unique_ptr<net::CookieChangeSubscription> subscription;
    bool cookie_changed = false;
  };
  std::map<uint64_t, NoStoreWatch> no_store_watches_;
  // What the library kept of the navigation that made each document that an
  // entry of the Page's session history may go back to, by the document's
  // ID, as Chrome's FrameNavigationEntry keeps it: what the navigation went
  // as, its URL after its redirects, the Referer it sent last, and the URLs
  // that navigations within the document gave it, the most recent last, with
  // how many bytes they hold.
  struct NavigationRecord {
    NavigationRecord();
    NavigationRecord(const NavigationRecord&);
    NavigationRecord& operator=(const NavigationRecord&);
    NavigationRecord(NavigationRecord&&);
    NavigationRecord& operator=(NavigationRecord&&);
    ~NavigationRecord();

    FetchParams fetch;
    GURL url;
    std::string referrer;
    // The POST of a form that the navigation's last hop sent, which a
    // traversal to an entry of the navigation's takes from the cache alone.
    std::optional<NavigationPost> post;
    std::vector<GURL> same_document_urls;
    size_t same_document_url_bytes = 0;
    // Whether document.open() gave the document about:blank, or a traversal
    // took it there, so that an entry of its may be at it.
    bool had_about_blank = false;
    // The parent of a frame's document, which a traversal that repeats its
    // navigation in a frame has to be under: kNoDocument for a top-level one,
    // and the frame that it was in, which that traversal has to be of.
    uint64_t parent = kNoDocument;
    uint64_t frame = 0;
    // The window that the document was in, which a traversal to its entry
    // has to be of, and whose records go as it closes.
    uint64_t window = kOwnWindow;
    // The origin that the document committed with, an opaque one under a
    // sandbox, which an entry within the document goes as.
    url::Origin origin;
    // For a frame's, the Request Kind of its navigation, which a traversal
    // repeats it as, as Chrome's controller takes the destination from the
    // frame's element.
    PageRequestKind kind = PageRequestKind::kIframe;
    // Whether the bound let go of one of `same_document_urls`.
    bool same_document_urls_dropped = false;
    // Whether the library made it of a frame's first document, as it does for
    // every frame, which a bound of their own holds, so that no frame that
    // never navigates takes a response's record.
    bool first_document = false;
    // A frame's document's history bases, which the document that a
    // traversal to its entry makes again shares.
    scoped_refptr<HistoryBases> history_bases;
    // For a frame's document that the Page made without the network, an
    // about:blank's, a data: URL's or a blob: URL's, and its first document,
    // which took them of its parent, what a traversal to its entry (type 72
    // of kind 7) commits a document with again, as Chrome's
    // FrameNavigationEntry keeps the initiator's origin and the policy
    // container that the document took: none for a response's.
    struct LocalDocument {
      // kAboutBlank, kDataUrl or kBlobUrl, which says the document's source.
      PageLocalNavigationKind kind = PageLocalNavigationKind::kAboutBlank;
      // The initiator's, which a data: URL's opaque origin is made for.
      url::Origin origin;
      CrossOriginEmbedderPolicy coep;
      DocumentIsolationPolicy dip;
      GURL cookie_url;
      bool response_sandboxed_origin = false;
      // Those that it took, its required policy last.
      std::vector<network::ContentSecurityPolicy> policies;
      network::ClientSecurityState security_state;
      std::optional<network::ContentSecurityPolicy> required_csp;
    };
    std::optional<LocalDocument> local;
  };
  std::map<uint64_t, NavigationRecord> records_;
  // What a traversal to the entry of a frame's error page repeats, as
  // Chrome's FrameNavigationEntry keeps the URL that failed: the navigation
  // that failed, by the frame's document that the error page takes the place
  // of, until a document does or the frame navigates again.
  std::map<uint64_t, NavigationRecord> failed_frame_navigations_;
  // The records that the bound took the place of, whose traversals go
  // nowhere, until the Page releases them, as an entry may still hold them,
  // such as one of a page of more frames than the bound.
  std::set<uint64_t> evicted_records_;
  // The last frame identity that a frame's first document took.
  uint64_t last_frame_ = 0;
  // Whether an entry of the top-level document `context` may be at about:blank:
  // a document of its origin whose record the Page still holds had it.
  bool MayHaveAboutBlankEntry(const Context& context) const;
  // Keeps `record`, if any, as the record of document `document`, which the
  // session history may go back to, until the Page releases it, the oldest
  // first past a bound.
  void KeepRecord(uint64_t document, std::optional<NavigationRecord> record);
  // Lets the oldest records of `window`'s frames' first documents, or the
  // oldest of its others, go past `bound` of them.
  void EvictRecordsPast(uint64_t window, bool first_document, size_t bound);
  // The record of a frame's document under `parent` that `started` commits,
  // an about:blank's, a data: URL's or a blob: URL's, before it takes what
  // `started` holds: none for a top-level document's.
  static std::optional<NavigationRecord> LocalRecordOf(
      const AboutBlankNavigation& started,
      uint64_t parent);
  // Keeps, for the error page that the failure of `request`, the frame's
  // navigation that `frame` stands for, commits, what a traversal to its
  // entry repeats: the request as it went first.
  void KeepFailedFrameNavigation(const Request& request,
                                 const FrameNavigationResponse& frame);
  // Moves what the frame's navigation deferred to the console to the error
  // page that commits in its place.
  void DeferToErrorPage(FrameNavigationResponse& frame);
  // Gives document `to` the record of document `from`, or the bound's
  // eviction of it, as a replacement takes its place, while `from` keeps it
  // for the entries that the replaced document made before, until the Page
  // releases it, one past the bound at most.
  void CopyRecord(uint64_t from, uint64_t to);
  // The documents whose CookieStores listen, by ID: what tells each of each
  // change, and what its cookie calls are made for.
  struct CookieStoreListener {
    CookieStoreListener();
    CookieStoreListener(CookieStoreListener&&);
    CookieStoreListener& operator=(CookieStoreListener&&);
    ~CookieStoreListener();

    std::unique_ptr<net::CookieChangeSubscription> subscription;
    CookieContext context;
  };
  std::map<uint64_t, CookieStoreListener> cookie_store_listeners_;
  // The number of the last subscription that the Page's CookieStores made.
  uint64_t last_cookie_store_subscription_ = 0;
  // The storage areas that the Page has bound, by number, and the largest
  // number it has used. Each window keeps its sessionStorage.
  class StorageArea;
  std::map<uint64_t, std::unique_ptr<StorageArea>> storage_areas_;
  uint64_t last_storage_area_ = 0;
  uint64_t last_storage_observer_ = 0;
  // The faces whose tables the Page has asked for.
  std::set<fonts::FaceFile> asked_faces_;
  // The localStorage and sessionStorage of the frames under a top-level
  // document of an opaque origin, by that document's ID, which stay in memory
  // for as long as the Page.
  std::map<std::pair<uint64_t, PageStorageKind>,
           std::unique_ptr<SessionStorageNamespace>>
      opaque_top_storage_;
  // What stands for the opaque origin of each top-level document whose frames
  // have asked for IndexedDB or the Cache API, by that document's ID.
  std::map<uint64_t, base::UnguessableToken> opaque_top_nonces_;
  // The nonce of each top-level document whose frames are credentialless, by
  // that document's ID, and their localStorage and sessionStorage, by the
  // nonce, which stay in memory for as long as the Page.
  std::map<uint64_t, base::UnguessableToken> credentialless_nonces_;
  std::map<std::pair<base::UnguessableToken, PageStorageKind>,
           std::unique_ptr<SessionStorageNamespace>>
      credentialless_storage_;
  // The requests in progress, by number, and the largest number the Page has
  // used.
  std::map<uint64_t, std::unique_ptr<Request>> requests_;
  // The jobs of gone workers' requests that //net has yet to send, which end
  // once it has, or with the Page.
  std::vector<base::WeakPtr<RunningRequest>> sending_jobs_;
  uint64_t last_request_number_ = kNavigationRequest;
  // The deferred requests that wait, by number.
  std::map<uint64_t, DeferredRequest> deferred_requests_;
  // The bytes that they hold, in all and by the ID of the context that asked.
  size_t deferred_bytes_ = 0;
  std::map<uint64_t, size_t> deferred_bytes_of_context_;
  // Takes a deferred request's bytes off what they hold.
  void ForgetDeferredBytes(const DeferredRequest& deferred);
  // The Page's keepalive requests in flight, with those that have outlived
  // their documents.
  const scoped_refptr<KeepaliveInFlight> keepalive_in_flight_ =
      base::MakeRefCounted<KeepaliveInFlight>();
  bool hello_received_ = false;
  // Why the Page refused what the library sent, if it did.
  std::optional<std::string> refused_by_page_;
  // Why the library refused what the Page sent, if it did.
  std::optional<std::string> refused_by_library_;
  bool waiting_for_exit_ = false;
  bool ended_ = false;
  // Starts a call that an event of `type` ends, INPUT_PLAYED or LOCATED, in the
  // window that the caller knows by the number `window`. Returns what the Page
  // knows it by, or nullopt once the event says that the window or the Page has
  // gone.
  std::optional<uint64_t> BeginInputCall(int32_t type,
                                         uint64_t call,
                                         uint64_t window);
  // A call in progress: the type of the event that ends it, EVALUATED,
  // INPUT_PLAYED or LOCATED, and the number of the window that it is for.
  struct Call {
    int32_t event = 0;
    uint64_t window = 0;
  };
  // The Page answers them in any order.
  std::map<uint64_t, Call> calls_;
  // How many windows a Page without `allow_popups` may still open: one for each
  // sample that PlayInput() sent and that can give a document the user's
  // activation, as only input does, and as a window uses that up.
  uint64_t windows_allowed_ = 0;
  // The Cache API of the Page's contexts, from its first call until the Page
  // goes.
  std::unique_ptr<PageCacheStorage> cache_storage_;
  // The IndexedDB of the Page's contexts, from its first call until the Page
  // goes.
  std::unique_ptr<PageIndexedDb> indexed_db_;
  // The Storage Buckets API of the Page's contexts, from its first call until
  // the Page goes.
  std::unique_ptr<PageStorageBuckets> storage_buckets_;
  base::WeakPtrFactory<PageHost> weak_factory_{this};
};

}  // namespace mitto

#endif  // MITTO_PAGE_HOST_H_
