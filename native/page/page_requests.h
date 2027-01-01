// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// A Page's requests to its Session, on the Page program's main thread. It
// numbers them, hands each response to whoever asked for it, and gives the
// Session credit for a body only as its reader takes it, so that a reader that
// waits, such as a parser that waits for a script, slows the server down as a
// slow reader of a request does.

#ifndef MITTO_PAGE_PAGE_REQUESTS_H_
#define MITTO_PAGE_PAGE_REQUESTS_H_

#include <stddef.h>
#include <stdint.h>

#include <deque>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <variant>

#include "base/functional/callback.h"
#include "base/memory/raw_ptr.h"
#include "base/memory/scoped_refptr.h"
#include "base/synchronization/waitable_event.h"
#include "base/time/time.h"
#include "mitto/ip_address_space.h"
#include "mitto/page/page_reporter.h"
#include "mitto/page/session_sender.h"
#include "mitto/page_messages.h"
#include "url/gurl.h"
#include "url/scheme_host_port.h"
#include "v8/include/cppgc/persistent.h"
#include "v8/include/v8-context.h"
#include "v8/include/v8-persistent-handle.h"

namespace mitto {

class ExecutionContext;

class PageRequests {
 public:
  // Hears how one request goes.
  class Client {
   public:
    // The response, after any redirects.
    virtual void OnResponseStarted(const PageResponseStarted& response) = 0;
    // The next bytes of the body. The client calls TookBody() once it has
    // taken them, now or later, which gives the Session room for as many
    // more.
    virtual void OnResponseBody(std::string bytes) = 0;
    // What the request took, which the Session says at its end, just before
    // OnResponseEnded().
    virtual void OnResponseTotals(const PageResponseEnded& ended) {}
    // The end: net::OK when all of the body has come, and otherwise why the
    // request failed, with or without a response. Nothing more comes.
    virtual void OnResponseEnded(int net_error) = 0;
    // For a request whose body streams: the Session has given credit for
    // more of it.
    virtual void OnRequestBodyCredit() {}
    // For an XMLHttpRequest with a body: `position` of its `size` bytes have
    // gone.
    virtual void OnUploadProgress(uint64_t position, uint64_t size) {}
    // For a navigation: whether the document of its response is cross-origin
    // isolated, and its embedder policy, which the Session says just before
    // the response starts.
    virtual void OnIsolation(const PageIsolation& isolation) {}
    // For a navigation: the URL of its final response, after any redirects,
    // and what that response asks of its document's agent cluster, which the
    // Session says first, before anything else of the response, also for one
    // that makes no document or that the Session refuses. The recorder that
    // SetAgentClusterRecorder() gives has heard it already.
    virtual void OnAgentClusterRequest(const GURL& url,
                                       OriginAgentClusterValue requested) {}
    // For a traversal to the entry of a document that the back/forward cache
    // keeps: the Session restores that document, in place of a response.
    // Nothing more comes.
    virtual void OnRestore() {}
    // For a navigation: what its response's headers say of its document's
    // permissions policy and document policy, which the Session says just
    // before the response starts.
    virtual void OnPermissionsPolicy(PagePermissionsPolicy policy) {}
    // For a navigation, as its response, its restore or its end without either
    // comes: whether that waits, as Chrome's browser took something before it
    // that it has yet to answer. The client then has DeliverHeld() called.
    virtual bool ShouldWaitForBrowser();
    // A redirect to `new_url` that the Session would follow, and whether the
    // Session upgraded it from http:, which the client checks as Blink's
    // ResourceLoader::WillFollowRedirect() does: true follows it, and false
    // refuses it, which ends the request with net::ERR_ABORTED, as
    // CancelForRedirectAccessCheckError() fails it. Not for a navigation.
    virtual bool AllowsRedirect(const GURL& new_url,
                                bool insecure_scheme_was_upgraded);

   protected:
    virtual ~Client() = default;
  };

  // `sender` sends frames to the Session, and `refuse` refuses what it sent,
  // saying why. The responses of a dedicated worker's requests reach its
  // thread through `route`; without one they reach the main thread.
  PageRequests(scoped_refptr<SessionSender> sender,
               base::RepeatingCallback<void(std::string why)> refuse,
               SessionSender::ResponseRoute route = {});

  PageRequests(const PageRequests&) = delete;
  PageRequests& operator=(const PageRequests&) = delete;

  ~PageRequests();

  // Has `client` hear of the navigation that the Session makes when the Page
  // opens, if it makes one: its response is the Page's document.
  void SetNavigationClient(Client& client);

  // What hears each navigation's agent cluster request, whether or not its
  // client is there still, as Chrome's browser took the request in when the
  // response reached it: the window whose frame tree navigates, the
  // response's URL and what it asks for.
  using AgentClusterRecorder =
      base::RepeatingCallback<void(uint64_t window,
                                   const GURL& url,
                                   OriginAgentClusterValue requested)>;
  // What hears a frame's response once Chrome's browser would have picked its
  // frame host, whether or not the frame is there still: as the response
  // starts, or as the Session says it refused it after that. The response's
  // URL, what it asked for, and the browsing instance of the frame's page as
  // its navigation started, where the browser picked the frame host.
  using AgentClusterRegistrar =
      base::RepeatingCallback<void(const GURL& url,
                                   OriginAgentClusterValue requested,
                                   uint64_t browsing_instance)>;
  void SetAgentClusterRecorders(AgentClusterRecorder recorder,
                                AgentClusterRegistrar registrar) {
    agent_cluster_recorder_ = std::move(recorder);
    agent_cluster_registrar_ = std::move(registrar);
  }

  // Asks the Session for a request of `kind` for `url`, from the current
  // context, a document or a worker, from which the Session works out its
  // Initiator. `client` hears how it goes, and has to live until its end. The
  // current window's Performance Timeline gets an entry of it once it ends, as
  // Blink's ResourceFetcher adds one, which says that it blocked rendering if
  // `render_blocking`.
  uint64_t Start(PageRequestKind kind,
                 std::string url,
                 Client& client,
                 bool render_blocking = false);
  // The same for `request`, whose number this sets, with the entry's
  // initiator type, or the kind's own if it is empty: "script" for a script,
  // a module or a module of a worker's top-level graph, and "fetch" for
  // anything else.
  uint64_t Start(PageRequest request,
                 Client& client,
                 bool render_blocking = false,
                 std::u16string initiator_type = std::u16string());

  // Gives request `number`, which has just started, no entry.
  void DropResourceTiming(uint64_t number);
  // Gives request `number`, which has just started, an entry only if it fails,
  // as Blink's of a body that no one reads, which never finishes but fails as
  // any load does.
  void DropResourceTimingUnlessFailed(uint64_t number);
  // Has the entry of request `number`, whose response has started, count none
  // of its body, as Blink's of a load that fails as its response comes.
  void CountNoBodyInEntry(uint64_t number);
  // Adds the entry of `request`, of the current context, which its policies
  // refused before it went, as ResourceFetcher::RequestResource() adds that of
  // a blocked resource: for a module of a module worker's top-level graph, to
  // its creator's timeline.
  void AddBlockedResourceTiming(const PageRequest& request,
                                bool render_blocking,
                                std::u16string initiator_type);

  // The same for a dedicated worker's script, which Chrome's browser fetches
  // and its WorkerMainScriptLoader times in the creator's timeline as
  // "other": from when the response started, with none of the request's own
  // steps, nor its redirects, and only for an ok response that ends whole. Its
  // entry is named by `entry_url`.
  uint64_t StartWorkerScript(PageRequest request,
                             Client& client,
                             std::string_view entry_url);
  // The same for a synchronous request, as importScripts() and a synchronous
  // XMLHttpRequest make one, with an entry of `initiator_type` if any:
  // this thread waits for each part of its response and hands it to `client`,
  // which takes each part of the body as it comes, and returns once it has
  // ended, or once the worker of the thread ends, which cancels it, as does
  // `timeout`, if it is not zero, after which `client` hears of
  // ERR_TIMED_OUT.
  void StartSynchronous(
      PageRequest request,
      Client& client,
      base::TimeDelta timeout = base::TimeDelta(),
      std::optional<std::u16string> initiator_type = std::nullopt);
  // What ends a synchronous request early, for a worker's thread: `abort` is
  // signaled once the worker ends. The main thread's Page ends with its
  // process.
  void SetAbortSynchronousRequests(base::WaitableEvent& abort) {
    abort_synchronous_requests_ = &abort;
  }

  // URLLoader's constructor: has `context`, which loads `url`, ask for the
  // permission of Local Network Access that the URL alone says it needs,
  // whatever comes of the load, which does not wait for it. Nothing for
  // another URL. Start(), StartSynchronous() and SendDeferred() do it
  // themselves.
  // Upstream: services/network/url_loader.cc
  void AskForLocalNetworkOf(ExecutionContext& context, const GURL& url);

  // Asks the Session for `request`, a navigation that document `initiator`
  // starts, whose number this sets, and returns it: of a frame of `window`
  // whose page is in browsing instance `frame_browsing_instance`, or of its
  // top-level frame if none. Its response is a document's, which gets no
  // entry in the Performance Timeline of the window that asked.
  // `initiator_window` is the document's, if the Page has it still.
  uint64_t StartNavigation(uint64_t initiator,
                           ExecutionContext* initiator_window,
                           PageRequest request,
                           Client& client,
                           uint64_t window,
                           std::optional<uint64_t> frame_browsing_instance);
  // The same for a traversal of the session history to an entry of another
  // document, which the Session makes from what it kept of the navigation it
  // repeats.
  uint64_t StartTraversal(PageTraversalRequest traversal,
                          Client& client,
                          uint64_t window,
                          std::optional<uint64_t> frame_browsing_instance);
  // The same for a traversal of `document`'s frame to the entry of `record`,
  // a document that the Page made, at `url` (message 72 of kind 7), which the
  // Session answers with an end alone, net::OK or net::ERR_ABORTED, that
  // `client` hears.
  uint64_t StartLocalTraversal(uint64_t document,
                               uint64_t record,
                               std::string_view url,
                               Client& client);

  // Tells the Session that request `number` is no longer wanted. Its client
  // hears nothing more of it.
  void Cancel(uint64_t number);
  // The same for every request that has a client, as when a worker ends.
  void CancelAll();
  // Cancels request `number` as Blink's ThreadableLoader::Cancel() lets a
  // fetch() or an XMLHttpRequest go: its client hears nothing more of it, and
  // its response counts as an error's in its entry. Blink's resource, which
  // has lost its last client, cancels its loader only from a later task
  // (ResourceLoader::ScheduleCancel()), so the entry waits for the Session's
  // end: that of a body that had all come as the cancel reached the Session
  // gives the entry the sizes of the body, and that of one that the cancel cut
  // off gives it none.
  void FailAndCancel(uint64_t number);
  // Cancels request `number` as Cancel() does, as Blink's
  // ImageResource::DecodeError() ends an image's load that still runs: its
  // entry, added now, keeps the response's status and counts the body that
  // has come to its client, as ResourceLoader::DidFinishLoading() gives it.
  void FinishAndCancel(uint64_t number);

  // Lets keepalive request `number` go on without its client, which hears
  // nothing more of it, and without its document, which is going and adds no
  // entry of it. The Session lets it outlive the document, and ends it for
  // the Page, once it hears of the next document.
  void LetGo(uint64_t number);
  // Lets keepalive request `number` go on in the Session without its client,
  // which hears nothing more of it, while its document goes on, as
  // window.stop() fails Blink's loader of it: its entry in the Performance
  // Timeline comes as of now, as ResourceFetcher::HandleLoaderError() adds
  // it, and what of its body comes takes credit at once, so that the Session
  // reads it to its end.
  void Detach(uint64_t number);
  // Has the Session send deferred request `number` now, or forgets one whose
  // document is going, which the Session sends then, or has the Session drop
  // one, of none of which an end comes.
  void SendDeferred(uint64_t number);
  void CancelDeferred(uint64_t number);
  void ForgetDeferred(uint64_t number);
  // Has the Session go on with request `number`, an image's, at `priority`, as
  // PageRequest has it.
  void RaisePriority(uint64_t number, uint8_t priority);

  // Sends the Session a network hint of the current window's document.
  void Hint(const PageNetworkHint& hint);
  // Tells the Session that document `document`'s window has dispatched its
  // load event, unless the Session has forgotten that document, as a frame's
  // whose element a load listener removed.
  void SendLoaded(uint64_t document);

  // The client of request `number` has taken `bytes` more of its body.
  void TookBody(uint64_t number, size_t bytes);

  // For request `number`, whose body streams: how many more bytes of the body
  // the Session has given credit for, none until it starts reading it; sends
  // `bytes` of it, at most that many; and ends it, which fails the request if
  // `errored`. Once the request has ended these do nothing.
  size_t BodyCredit(uint64_t number) const;
  void SendBodyPart(uint64_t number, std::string_view bytes);
  void EndBody(uint64_t number, bool errored);

  // What the Session sends of the requests of a window that the back/forward
  // cache keeps frozen (ExecutionContext::IsInBackForwardCache()) waits, in
  // the order it came, as Blink's loaders buffer what comes for a frozen page
  // (LoaderFreezeMode::kBufferIncoming), and the bodies' connections go on
  // meanwhile. The window's page goes once the bodies that wait are more than
  // BackForwardCacheBufferLimitTracker lets a process buffer. What comes of a
  // navigation whose client says ShouldWaitForBrowser() waits the same way.
  //
  // The requests of `context` that something waits for, the oldest first.
  std::vector<uint64_t> HeldRequestsOf(const ExecutionContext& context) const;
  // Hands over what waits for request `number`, in the order it came, unless
  // its window is frozen, as the task in which Blink's loader flushes what it
  // deferred.
  void DeliverHeld(uint64_t number);
  // Whether a request of `context` is still open.
  bool IsLoading(const ExecutionContext& context) const;
  // Whether request `number` is still open: its end has not come, though the
  // Page may have let it go.
  bool IsOpen(uint64_t number) const { return open_.contains(number); }
  // Whether the server of `url` has answered the Page over the network, and
  // only over HTTP/1.
  bool AnswersOverHttp1(const GURL& url) const;
  // Cancels each request of `context`, as when the back/forward cache drops
  // its window, which hears nothing more of them, and lets go of the entries
  // that wait for the Session's ends (FailAndCancel()).
  void CancelAllOf(const ExecutionContext& context);

  // What the Session sends.
  void OnResponseStarted(const PageResponseStarted& response);
  void OnResponseBody(PageResponseBody body);
  void OnResponseEnded(PageResponseEnded ended);
  void OnRequestBodyCredit(const PageCredit& credit);
  void OnUploadProgress(const PageUploadProgress& progress);
  // The address that request `error.number` connected to ends it, just before
  // its end.
  void OnCorsError(const PageCorsError& error);
  void OnIsolation(const PageIsolation& isolation);
  void OnAgentClusterRequest(const PageAgentClusterRequest& request);
  void OnRestore(uint64_t number);
  // The traversal request `number` may no longer be restored: the document
  // that it named has gone, and only its response comes.
  void ForbidRestore(uint64_t number);
  void OnPermissionsPolicy(PagePermissionsPolicy policy);
  // Answers each redirect, as its client's AllowsRedirect() says.
  void OnRedirect(const PageRedirect& redirect);

 private:
  // What the entry of a request of the Page's is made of: ResourceFetcher's
  // PendingResourceTimingInfo, with the response and the size of its body.
  struct Timed {
    Timed();
    Timed(Timed&&);
    Timed& operator=(Timed&&);
    ~Timed();

    base::TimeTicks start_time;
    std::u16string initiator_type;
    std::u16string url;
    bool render_blocking = false;
    // Whether the Session follows its redirects.
    bool follows_redirects = true;
    // Whether it is a module of a module worker's top-level graph, a request
    // of Kind worker in mode cors, whose entry goes to the creator's
    // timeline.
    bool outside_settings = false;
    // Whether it is a dedicated worker's script (StartWorkerScript()).
    bool worker_script = false;
    // Whether it gets no entry after all (DropResourceTiming()), or none
    // unless it fails (DropResourceTimingUnlessFailed()).
    bool no_entry = false;
    bool entry_only_if_failed = false;
    // Whether its entry counts none of the body (CountNoBodyInEntry()).
    bool counts_no_body = false;
    // Whether FinishAndCancel() let it go, whose entry counts the body that
    // had come to its client then.
    bool finished_at_cancel = false;
    // When FailAndCancel() let it go, if it has: its response is an error's
    // then, as ThreadableLoader's DispatchDidFail() makes the type of a
    // resource's response, and its entry waits for the Session's end.
    base::TimeTicks cancelled;
    std::optional<PageResponseStarted> response;
    // The response that came once FailAndCancel() had let it go, which the
    // entry shows only if the Session's end says that the load completed,
    // all of it having come as the cancel reached the Session, as Blink's
    // cancelled loader hears nothing more.
    std::optional<PageResponseStarted> response_after_cancel;
    uint64_t decoded_body_size = 0;
    // The window or worker that asked, whose timeline gets the entry while it
    // runs, and its context, in which the entry is added, whoever ends the
    // request.
    cppgc::WeakPersistent<ExecutionContext> execution_context;
    v8::Global<v8::Context> context;
  };

  // What the entry of `request`, of the current context, starts as.
  static Timed TimedFor(const PageRequest& request,
                        bool render_blocking,
                        std::u16string initiator_type);

  struct Open {
    Open();
    Open(Open&&);
    Open& operator=(Open&&);
    ~Open();

    raw_ptr<Client> client;
    // The window or worker that asked, or that started the navigation, for
    // what Chrome's browser asks for in its name. None for a traversal, a
    // Known Gap.
    cppgc::WeakPersistent<ExecutionContext> asker;
    // Bytes the Session has sent that the client has not taken yet, and that
    // it has no credit for: at most kBodyWindow.
    size_t untaken = 0;
    // Those that came while its window was frozen and gave the Session credit
    // then.
    size_t credited = 0;
    bool started = false;
    // For a body that streams: how much of it the Session has given credit
    // for, which it does first when it starts reading it, and how much the
    // Page has sent.
    bool streams_body = false;
    // Whether the Session tells how its body goes.
    bool reports_upload = false;
    bool body_ended = false;
    uint64_t body_credited = 0;
    uint64_t body_sent = 0;
    // For a request of the Page's, not the navigation.
    std::optional<Timed> timed;
    // For one that Blink's ResourceLoader loads: where it started and where it
    // is after its redirects, and what a CORS error calls what it loads.
    GURL initial_url;
    GURL last_url;
    std::string_view resource_type;
    // Why the address that it connected to ends it, which its end says next.
    std::optional<network::CorsErrorStatus> cors_error;
    // A navigation, the Session's or a document's, and whether the Session
    // has said what its final response asks of its agent cluster, whether the
    // Session refuses that response, and whether it has said whether its
    // document is cross-origin isolated.
    bool navigation = false;
    // The window whose frame tree a navigation is of, and for a frame's
    // navigation, not the top-level frame's, the browsing instance of its page
    // as it started.
    uint64_t window = kOwnWindow;
    std::optional<uint64_t> frame_browsing_instance;
    bool agent_cluster_said = false;
    // The URL of the final response that the agent cluster request is of, and
    // what it asks for.
    std::string agent_cluster_url;
    OriginAgentClusterValue agent_cluster_requested =
        OriginAgentClusterValue::kAbsent;
    bool refused_after_frame_host_picked = false;
    bool isolation_said = false;
    bool policy_said = false;
    // Whether its response counts as a script's request's here: the favicon.
    bool script_request = false;
    // Whether it is a traversal that the Session may answer with a restore.
    bool may_restore = false;
    // Whether it is a traversal to the entry of a document that the Page
    // made, which the Session answers with an end alone.
    bool local_traversal = false;
    // Whether its body takes credit as it comes, with no client: a keepalive
    // request that window.stop() let go of.
    bool drains = false;
  };

  // The restore of a traversal.
  struct Restore {
    uint64_t number;
  };
  // What the Session sent of a request that has to wait.
  using Held = std::variant<PageResponseStarted,
                            PageResponseBody,
                            PageResponseEnded,
                            PageCredit,
                            PageUploadProgress,
                            PageRedirect,
                            Restore>;
  // Whether what the Session sends of request `number` waits: its window is
  // frozen, its client says so, or something of it waits already.
  bool ShouldHold(uint64_t number) const;
  void HoldMessage(uint64_t number, Held message);
  // Holds a part of a body, whose bytes give the Session credit now, while the
  // bodies that wait are within the limit, but for a navigation's, which give
  // it once the client takes them.
  void HoldBody(PageResponseBody body);
  void SendCredit(uint64_t number, size_t bytes);
  // Notes what a CORS error says of `request`, which `open` is, with its entry
  // of the Performance Timeline.
  static void SetResource(Open& open, const PageRequest& request);
  // AskForLocalNetworkOf() for `request`, which has just gone to the Session.
  // Upstream: services/network/cors/cors_url_loader.cc
  void AskForLocalNetworkAsItStarts(ExecutionContext& context,
                                    const PageRequest& request);
  // StoragePartitionImpl::OnLocalNetworkAccessPermissionRequired(): a request
  // of `context` needs the permission for `space`, local or loopback, which
  // the Session then refuses its page and remembers, unless the permissions
  // policy of its document withholds it, which leaves nothing behind. Goes
  // before whatever the context does next, so that a query of its finds the
  // refusal.
  void AskForLocalNetwork(ExecutionContext& context,
                          network::IPAddressSpace space);
  // Writes `open`'s CORS error to the console of the context that asked, as
  // ResourceLoader::HandleError() does before the client hears of the end.
  static void LogCorsError(const Open& open);
  // Whether `open` is a request of a window that the back/forward cache keeps
  // frozen.
  static bool IsFrozen(const Open& open);
  // Fixes what the final response of the frame's navigation `open` asks of its
  // origin's agent cluster, if none did before, as SetAgentClusterRecorders()
  // says. Nothing for a request that the Session said nothing of the kind of.
  void RegisterAgentCluster(const Open& open);
  // What the On...() methods do with what they do not hold.
  void ProcessRestore(uint64_t number);
  void ProcessResponseStarted(const PageResponseStarted& response);
  // Whose bytes were counted as it was held, if `held`. Returns false if it
  // refused them, or found no request.
  bool ProcessResponseBody(PageResponseBody body, bool held);
  void ProcessResponseEnded(const PageResponseEnded& ended);
  // Takes the last bytes of a navigation's body that came in its end, and
  // returns whether the request goes on to its end: it is a navigation, the
  // Page did not refuse them, and taking them did not end it.
  bool TakeBodyOfEnd(PageResponseBody body);
  void ProcessRedirect(const PageRedirect& redirect);
  void ProcessRequestBodyCredit(const PageCredit& credit);
  void ProcessUploadProgress(const PageUploadProgress& progress);

  // Returns the request that the Session names, or null after refusing what
  // it sent. The navigation that the Session makes when the Page opens is
  // found once the Session sends something of it.
  Open* Find(uint64_t number, std::string_view message);
  // Numbers `request` and sends it as `context`'s, with its response going
  // to `route`, and returns its number.
  uint64_t Send(uint64_t context,
                PageRequest& request,
                const SessionSender::ResponseRoute& route);
  uint64_t Send(uint64_t context, PageRequest& request);
  // Adds the entry of a request that ended at `response_end`, with `ended`'s
  // totals if the Session said them.
  static void AddResourceTiming(Timed& timed,
                                base::TimeTicks response_end,
                                const PageResponseEnded* ended);
  // Whether a worker's script loaded, as Chrome's WorkerScriptFetcher hands
  // the renderer only an ok response that came whole.
  static bool WorkerScriptLoaded(const Timed& timed,
                                 const PageResponseEnded& ended);

  const scoped_refptr<SessionSender> sender_;
  const base::RepeatingCallback<void(std::string)> refuse_;
  const SessionSender::ResponseRoute route_;
  std::map<uint64_t, Open> open_;
  // What waits of each request, in the order it came, and the bytes of the
  // bodies among it.
  std::map<uint64_t, std::deque<Held>> held_;
  size_t held_bytes_ = 0;
  raw_ptr<base::WaitableEvent> abort_synchronous_requests_ = nullptr;
  raw_ptr<Client> navigation_client_ = nullptr;
  AgentClusterRecorder agent_cluster_recorder_;
  AgentClusterRegistrar agent_cluster_registrar_;
  bool navigation_seen_ = false;
  // AnswersOverHttp1() of each server that has answered.
  std::map<url::SchemeHostPort, bool> answers_over_http1_;
};

}  // namespace mitto

#endif  // MITTO_PAGE_PAGE_REQUESTS_H_
