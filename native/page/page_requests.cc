// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/page/page_requests.h"

#include <algorithm>
#include <deque>
#include <optional>
#include <utility>
#include <variant>
#include <vector>

#include "base/check.h"
#include "base/check_op.h"
#include "base/functional/bind.h"
#include "base/memory/ref_counted.h"
#include "base/memory/stack_allocated.h"
#include "base/notreached.h"
#include "base/numerics/safe_conversions.h"
#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/utf_string_conversions.h"
#include "base/synchronization/lock.h"
#include "base/synchronization/waitable_event.h"
#include "base/thread_annotations.h"
#include "mitto/dom/dedicated_worker_global_scope.h"
#include "mitto/dom/dedicated_worker_messaging.h"
#include "mitto/dom/execution_context.h"
#include "mitto/dom/performance.h"
#include "mitto/dom/window.h"
#include "mitto/header_rules.h"
#include "mitto/page/cors_error_string.h"
#include "mitto/page/resource_timing.h"
#include "v8/include/v8-context.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-local-handle.h"

namespace mitto {

bool PageRequests::Client::ShouldWaitForBrowser() {
  return false;
}

bool PageRequests::Client::AllowsRedirect(const GURL& new_url,
                                          bool insecure_scheme_was_upgraded) {
  return true;
}

namespace {

// BackForwardCacheBufferLimitTracker's kDefaultMaxBufferedBodyBytesPerProcess.
constexpr size_t kMaxHeldBytes = 1024 * 1000;

// Enters the context that a request of the Page's was made in, so that its
// client hears of it there, as Blink's ResourceFetcher runs a resource's
// clients in its ExecutionContext. A navigation has none: its loader enters
// its frame's current window's context.
class RequestContextScope final {
  STACK_ALLOCATED();

 public:
  // `context` is the request's, or null for a navigation.
  RequestContextScope(v8::Isolate* isolate,
                      const v8::Global<v8::Context>* context) {
    if (context && !context->IsEmpty()) {
      context_ = context->Get(isolate);
      context_->Enter();
    }
  }

  RequestContextScope(const RequestContextScope&) = delete;
  RequestContextScope& operator=(const RequestContextScope&) = delete;

  ~RequestContextScope() {
    if (!context_.IsEmpty()) {
      context_->Exit();
    }
  }

 private:
  v8::Local<v8::Context> context_;
};

}  // namespace

PageRequests::Timed::Timed() = default;
PageRequests::Timed::Timed(Timed&&) = default;
PageRequests::Timed& PageRequests::Timed::operator=(Timed&&) = default;
PageRequests::Timed::~Timed() = default;

PageRequests::Open::Open() = default;
PageRequests::Open::Open(Open&&) = default;
PageRequests::Open& PageRequests::Open::operator=(Open&&) = default;
PageRequests::Open::~Open() = default;

PageRequests::PageRequests(
    scoped_refptr<SessionSender> sender,
    base::RepeatingCallback<void(std::string why)> refuse,
    SessionSender::ResponseRoute route)
    : sender_(std::move(sender)),
      refuse_(std::move(refuse)),
      route_(std::move(route)) {}

PageRequests::~PageRequests() = default;

void PageRequests::SetNavigationClient(Client& client) {
  navigation_client_ = &client;
}

uint64_t PageRequests::Start(PageRequestKind kind,
                             std::string url,
                             Client& client,
                             bool render_blocking) {
  PageRequest request;
  request.kind = kind;
  request.url = std::move(url);
  return Start(std::move(request), client, render_blocking);
}

// static
PageRequests::Timed PageRequests::TimedFor(const PageRequest& request,
                                           bool render_blocking,
                                           std::u16string initiator_type) {
  // ResourceFetcher::RecordResourceTimingInfo(), when the page asks.
  Timed timed;
  timed.start_time = base::TimeTicks::Now();
  timed.outside_settings = request.kind == PageRequestKind::kWorker &&
                           request.mode == PageRequestMode::kCors;
  // A module's initiator type is "script" too, as ModuleScriptLoader sets it,
  // and so is that of a module of a worker's top-level graph.
  if (initiator_type.empty()) {
    initiator_type = request.kind == PageRequestKind::kScript ||
                             request.kind == PageRequestKind::kModule ||
                             request.kind == PageRequestKind::kModuleJson ||
                             request.kind == PageRequestKind::kModuleCss ||
                             request.kind == PageRequestKind::kPaintWorklet ||
                             timed.outside_settings
                         ? u"script"
                         : u"fetch";
  }
  timed.initiator_type = std::move(initiator_type);
  timed.url = base::UTF8ToUTF16(request.url);
  timed.render_blocking = render_blocking;
  timed.follows_redirects = request.redirect_mode == PageRedirectMode::kFollow;
  ExecutionContext& context = ExecutionContext::Current();
  timed.execution_context = &context;
  v8::Isolate* const isolate = v8::Isolate::GetCurrent();
  timed.context.Reset(isolate, isolate->GetCurrentContext());
  return timed;
}

void PageRequests::AddBlockedResourceTiming(const PageRequest& request,
                                            bool render_blocking,
                                            std::u16string initiator_type) {
  Timed timed = TimedFor(request, render_blocking, std::move(initiator_type));
  AddResourceTiming(timed, timed.start_time, /*ended=*/nullptr);
}

uint64_t PageRequests::Start(PageRequest request,
                             Client& client,
                             bool render_blocking,
                             std::u16string initiator_type) {
  Timed timed = TimedFor(request, render_blocking, std::move(initiator_type));
  // The Session works out the Initiator from the context that asks.
  const bool deferred = request.deferred;
  const uint64_t number =
      Send(ExecutionContext::Current().ContextId(), request);
  Open& open = open_[number];
  open.client = &client;
  open.asker = &ExecutionContext::Current();
  open.streams_body = request.streams_body;
  open.reports_upload = request.reports_upload;
  // fetchLater()'s request goes around the document's ResourceFetcher, so the
  // Performance Timeline has no entry of it, as in Chrome, and it loads
  // nothing until it is sent.
  if (deferred) {
    open.initial_url = GURL(request.url);
  } else {
    open.timed = std::move(timed);
    SetResource(open, request);
    AskForLocalNetworkAsItStarts(ExecutionContext::Current(), request);
  }
  // The favicon that Chrome's renderer fetches for the browser, which a
  // ThreadableLoader loads as a script's request. A fetch() marks its
  // context itself (FetchLoader), as one that a link preloaded does not.
  open.script_request = request.kind == PageRequestKind::kFavicon;
  return number;
}

void PageRequests::DropResourceTiming(uint64_t number) {
  if (std::optional<Timed>& timed = open_[number].timed) {
    timed->no_entry = true;
  }
}

void PageRequests::DropResourceTimingUnlessFailed(uint64_t number) {
  if (std::optional<Timed>& timed = open_[number].timed) {
    timed->entry_only_if_failed = true;
  }
}

void PageRequests::CountNoBodyInEntry(uint64_t number) {
  const auto found = open_.find(number);
  if (found != open_.end() && found->second.timed) {
    found->second.timed->counts_no_body = true;
  }
}

uint64_t PageRequests::StartWorkerScript(PageRequest request,
                                         Client& client,
                                         std::string_view entry_url) {
  const uint64_t number = Start(std::move(request), client,
                                /*render_blocking=*/false, u"other");
  Open& open = open_[number];
  open.timed->worker_script = true;
  open.timed->url = base::UTF8ToUTF16(entry_url);
  // The browser fetches it, and tells the console of no CORS error.
  open.resource_type = {};
  return number;
}

// static
void PageRequests::SetResource(Open& open, const PageRequest& request) {
  open.initial_url = GURL(request.url);
  open.last_url = open.initial_url;
  open.resource_type =
      ResourceTypeToString(request, open.timed->initiator_type);
}

void PageRequests::AskForLocalNetworkAsItStarts(ExecutionContext& context,
                                                const PageRequest& request) {
  // CorsURLLoader::StartRequest() ends one of mode same-origin to another
  // origin before it makes a URLLoader, and the other one needs no permission.
  if (request.mode != PageRequestMode::kSameOrigin) {
    AskForLocalNetworkOf(context, GURL(request.url));
  }
}

void PageRequests::AskForLocalNetworkOf(ExecutionContext& context,
                                        const GURL& url) {
  const std::optional<network::IPAddressSpace> space =
      network::GetAddressSpaceFromUrl(url);
  // LocalNetworkAccessChecker::CheckAddressSpace() lets a context reach its
  // own origin where that is trustworthy, as that of every context whose ask
  // the Session keeps is.
  if (space && network::IsUrlLocalNetworkRequest(url) && context.HasContext() &&
      !context.GetSecurityOrigin().IsSameOriginWith(url)) {
    AskForLocalNetwork(context, *space);
  }
}

void PageRequests::AskForLocalNetwork(ExecutionContext& context,
                                      network::IPAddressSpace space) {
  if (!context.HasContext() || !context.AllowsLocalNetwork(space)) {
    return;
  }
  const uint64_t id = context.ContextId();
  sender_->SendFromContext(
      id, EncodeGetLocalNetworkPermissions(id, {.asked_for = space}));
}

uint64_t PageRequests::StartNavigation(
    uint64_t initiator,
    ExecutionContext* initiator_window,
    PageRequest request,
    Client& client,
    uint64_t window,
    std::optional<uint64_t> frame_browsing_instance) {
  const uint64_t number = Send(initiator, request);
  open_[number].client = &client;
  open_[number].asker = initiator_window;
  open_[number].navigation = true;
  open_[number].window = window;
  open_[number].frame_browsing_instance = frame_browsing_instance;
  return number;
}

uint64_t PageRequests::StartTraversal(
    PageTraversalRequest traversal,
    Client& client,
    uint64_t window,
    std::optional<uint64_t> frame_browsing_instance) {
  const uint64_t context = Window::Current().DocumentId();
  const uint64_t number = sender_->SendRequest(
      context,
      [&](uint64_t number) {
        traversal.number = number;
        return EncodeTraversalRequest(context, traversal);
      },
      route_);
  // A navigation, whose response the Session says the cross-origin isolation
  // of first, as of any navigation, or which it answers with a restore.
  open_[number].client = &client;
  open_[number].navigation = true;
  open_[number].window = window;
  open_[number].frame_browsing_instance = frame_browsing_instance;
  open_[number].may_restore = traversal.stored_document != kNoDocument;
  return number;
}

uint64_t PageRequests::StartLocalTraversal(uint64_t document,
                                           uint64_t record,
                                           std::string_view url,
                                           Client& client) {
  const uint64_t number = sender_->SendRequest(
      document,
      [&](uint64_t number) {
        return EncodeLocalTraversal(document, record, url, number);
      },
      route_);
  open_[number].client = &client;
  open_[number].local_traversal = true;
  return number;
}

uint64_t PageRequests::Send(uint64_t context, PageRequest& request) {
  // Its response can come only once this thread is done with this task, so
  // it finds the request open.
  return Send(context, request, route_);
}

uint64_t PageRequests::Send(uint64_t context,
                            PageRequest& request,
                            const SessionSender::ResponseRoute& route) {
  return sender_->SendRequest(
      context,
      [&](uint64_t number) {
        request.number = number;
        return EncodeRequest(context, request);
      },
      route);
}

namespace {

// What the I/O thread hands a synchronous request: each frame of its
// response, for the thread that waits for them.
class SynchronousResponse
    : public base::RefCountedThreadSafe<SynchronousResponse> {
 public:
  SynchronousResponse() = default;
  SynchronousResponse(const SynchronousResponse&) = delete;
  SynchronousResponse& operator=(const SynchronousResponse&) = delete;

  void Add(FrameFromSession frame) {
    {
      const base::AutoLock lock(lock_);
      frames_.push_back(std::move(frame));
    }
    arrived_.Signal();
  }

  std::deque<FrameFromSession> Take() {
    const base::AutoLock lock(lock_);
    std::deque<FrameFromSession> frames;
    frames.swap(frames_);
    return frames;
  }

  base::WaitableEvent& arrived() { return arrived_; }

 private:
  friend class base::RefCountedThreadSafe<SynchronousResponse>;
  ~SynchronousResponse() = default;

  base::Lock lock_;
  std::deque<FrameFromSession> frames_ GUARDED_BY(lock_);
  base::WaitableEvent arrived_{base::WaitableEvent::ResetPolicy::AUTOMATIC};
};

// How a wait for a synchronous request's response ends.
enum class SynchronousWait { kArrived, kAborted, kTimedOut };

// net::ERR_TIMED_OUT, which the Page program, with no //net, cannot name.
constexpr int kTimedOut = -7;
// net::ERR_BLOCKED_BY_CLIENT, what a redirect that an access check refuses
// ends with, as ResourceError::CancelledDueToAccessCheckError().
constexpr int kBlockedByClient = -20;
// net::OK and net::ERR_ABORTED, the ends of a local traversal: it commits, or
// goes nowhere.
constexpr int kNetOk = 0;
constexpr int kNetErrorAborted = -3;

// How often a wait that has both an end and a deadline looks at the first.
constexpr base::TimeDelta kAbortCheckInterval = base::Milliseconds(10);

// Waits for more of `response`, until `abort`, if there is one, is signaled or
// `deadline` has passed.
SynchronousWait WaitForSynchronous(SynchronousResponse& response,
                                   base::WaitableEvent* abort,
                                   base::TimeTicks deadline) {
  base::WaitableEvent& arrived = response.arrived();
  if (deadline.is_max()) {
    if (!abort) {
      arrived.Wait();
      return SynchronousWait::kArrived;
    }
    base::WaitableEvent* events[] = {&arrived, abort};
    return base::WaitableEvent::WaitMany(events) == 0
               ? SynchronousWait::kArrived
               : SynchronousWait::kAborted;
  }
  while (true) {
    const base::TimeDelta left = deadline - base::TimeTicks::Now();
    if (!left.is_positive()) {
      return SynchronousWait::kTimedOut;
    }
    if (arrived.TimedWait(abort ? std::min(left, kAbortCheckInterval) : left)) {
      return SynchronousWait::kArrived;
    }
    if (abort && abort->IsSignaled()) {
      return SynchronousWait::kAborted;
    }
  }
}

}  // namespace

void PageRequests::StartSynchronous(
    PageRequest request,
    Client& client,
    base::TimeDelta timeout,
    std::optional<std::u16string> initiator_type) {
  auto response = base::MakeRefCounted<SynchronousResponse>();
  std::optional<Timed> timed;
  if (initiator_type) {
    timed = TimedFor(request, /*render_blocking=*/false,
                     *std::move(initiator_type));
  }
  const uint64_t number =
      Send(ExecutionContext::Current().ContextId(), request,
           base::BindRepeating(&SynchronousResponse::Add, response));
  open_[number].client = &client;
  open_[number].asker = &ExecutionContext::Current();
  AskForLocalNetworkAsItStarts(ExecutionContext::Current(), request);
  if (timed) {
    open_[number].timed = std::move(timed);
    SetResource(open_[number], request);
  }
  const base::TimeTicks deadline = timeout.is_zero()
                                       ? base::TimeTicks::Max()
                                       : base::TimeTicks::Now() + timeout;
  while (open_.contains(number)) {
    switch (
        WaitForSynchronous(*response, abort_synchronous_requests_, deadline)) {
      case SynchronousWait::kArrived:
        break;
      case SynchronousWait::kAborted:
        Cancel(number);
        return;
      case SynchronousWait::kTimedOut:
        Cancel(number);
        // What still comes of it goes to `response`, which nothing reads.
        open_.erase(number);
        client.OnResponseEnded(kTimedOut);
        return;
    }
    for (FrameFromSession& frame : response->Take()) {
      switch (frame.type) {
        case PageMessage::kResponseStarted:
          OnResponseStarted(frame.response);
          break;
        case PageMessage::kResponseBody: {
          // The client takes the body as it comes.
          const size_t size = frame.body.bytes.size();
          OnResponseBody(std::move(frame.body));
          TookBody(number, size);
          break;
        }
        case PageMessage::kResponseEnded:
          OnResponseEnded(std::move(frame.ended));
          break;
        // A synchronous request has neither, so both are refused.
        case PageMessage::kRequestBodyCredit:
          OnRequestBodyCredit(frame.request_body_credit);
          break;
        case PageMessage::kUploadProgress:
          OnUploadProgress(frame.upload_progress);
          break;
        case PageMessage::kCorsError:
          OnCorsError(frame.cors_error);
          break;
        // A redirect waits for this thread's answer.
        case PageMessage::kRedirect:
          OnRedirect(frame.redirect);
          break;
        default:
          NOTREACHED();
      }
    }
  }
}

void PageRequests::Cancel(uint64_t number) {
  const auto found = open_.find(number);
  if (found == open_.end() || !found->second.client) {
    return;
  }
  // ResourceFetcher::HandleLoaderError() adds the entry of a request that the
  // page let go, as of now, but for a worker's script, whose worker never
  // loads it and so gets none, even if the Session has finished the response.
  // FailAndCancel()'s waits for the Session's end.
  if (found->second.timed && found->second.timed->cancelled.is_null()) {
    if (!found->second.timed->worker_script) {
      AddResourceTiming(*found->second.timed, base::TimeTicks::Now(), nullptr);
    }
    found->second.timed.reset();
  }
  // It stays open until the Session ends it, so that what the Session sent
  // meanwhile still counts against its credit.
  found->second.client = nullptr;
  sender_->SendForRequest(number, EncodeCancel(number));
  // What waited of it goes nowhere, but for its end, if that came.
  DeliverHeld(number);
}

void PageRequests::CancelAll() {
  std::vector<uint64_t> numbers;
  for (const auto& [number, open] : open_) {
    if (open.client) {
      numbers.push_back(number);
    }
  }
  for (const uint64_t number : numbers) {
    Cancel(number);
  }
}

void PageRequests::FailAndCancel(uint64_t number) {
  const auto found = open_.find(number);
  if (found == open_.end() || !found->second.client) {
    return;
  }
  if (found->second.timed) {
    found->second.timed->cancelled = base::TimeTicks::Now();
  }
  Cancel(number);
}

void PageRequests::FinishAndCancel(uint64_t number) {
  const auto found = open_.find(number);
  if (found == open_.end() || !found->second.client) {
    return;
  }
  if (found->second.timed) {
    found->second.timed->finished_at_cancel = true;
  }
  Cancel(number);
}

void PageRequests::Hint(const PageNetworkHint& hint) {
  const uint64_t document = Window::Current().DocumentId();
  sender_->SendFromContext(document, EncodeNetworkHint(document, hint));
}

void PageRequests::SendLoaded(uint64_t document) {
  sender_->SendFromContext(document, EncodeLoaded(document));
}

void PageRequests::Detach(uint64_t number) {
  const auto found = open_.find(number);
  if (found == open_.end() || !found->second.client) {
    return;
  }
  Open& open = found->second;
  if (open.timed) {
    if (!open.timed->worker_script) {
      AddResourceTiming(*open.timed, base::TimeTicks::Now(), nullptr);
    }
    open.timed.reset();
  }
  open.client = nullptr;
  open.drains = true;
  // What came that its client had not taken takes credit now.
  if (open.untaken > 0) {
    const size_t untaken = std::exchange(open.untaken, 0);
    SendCredit(number, untaken);
  }
  DeliverHeld(number);
}

void PageRequests::LetGo(uint64_t number) {
  const auto found = open_.find(number);
  if (found == open_.end()) {
    return;
  }
  found->second.client = nullptr;
  found->second.timed.reset();
  DeliverHeld(number);
}

void PageRequests::SendDeferred(uint64_t number) {
  const auto node = open_.extract(number);
  if (node.empty()) {
    return;
  }
  sender_->SendForRequest(number, EncodeSendDeferredRequest(number));
  // The browser's FetchLaterLoader makes its URLLoader only now. The Session
  // tells nothing of its end, and so nothing of an address that only its
  // connection shows.
  const Open& open = node.mapped();
  if (open.asker) {
    AskForLocalNetworkOf(*open.asker, open.initial_url);
  }
}

bool PageRequests::AnswersOverHttp1(const GURL& url) const {
  const auto found = answers_over_http1_.find(url::SchemeHostPort(url));
  return found != answers_over_http1_.end() && found->second;
}

void PageRequests::RaisePriority(uint64_t number, uint8_t priority) {
  if (open_.contains(number)) {
    sender_->SendForRequest(
        number,
        EncodeRequestPriority({.number = number, .priority = priority}));
  }
}

void PageRequests::CancelDeferred(uint64_t number) {
  if (open_.erase(number)) {
    sender_->SendForRequest(number, EncodeCancel(number));
  }
}

void PageRequests::ForgetDeferred(uint64_t number) {
  open_.erase(number);
}

// static
void PageRequests::AddResourceTiming(Timed& timed,
                                     base::TimeTicks response_end,
                                     const PageResponseEnded* ended) {
  ExecutionContext* const execution_context = timed.execution_context.Get();
  if (timed.no_entry || !execution_context ||
      !execution_context->HasContext()) {
    return;
  }
  // A request can end outside any context, as when the garbage collector takes
  // a Response that no script read.
  v8::Isolate* const isolate = v8::Isolate::GetCurrent();
  const v8::HandleScope handle_scope(isolate);
  const v8::Context::Scope context_scope(timed.context.Get(isolate));
  const PageResponseStarted* const response =
      timed.response ? &*timed.response : nullptr;
  ResourceTimingInfo info = CreateResourceTimingInfo(
      timed.start_time, std::move(timed.url), response, response_end);
  // An error's response is not CORS same-origin, so Blink's
  // CreateResourceTimingInfo() gives none of its status, type and coding.
  if (!timed.cancelled.is_null()) {
    info.response_status = 0;
    info.content_type.clear();
    info.content_encoding.clear();
  }
  if (response) {
    if (info.allow_timing_details) {
      info.last_redirect_end_time = TicksOf(response->last_redirect_end);
    }
    // Blink's response has the sizes of its body once the load has finished
    // or failed on its way, and only its head's cache state when the load
    // failed before that, as a cancelled one does, or one that its status
    // failed as the response came.
    if (ended && !timed.counts_no_body) {
      SetResourceTimingSizes(info, *response, ended->encoded_body_size,
                             ended->received_bytes, timed.decoded_body_size);
    } else if (timed.finished_at_cancel) {
      // ImageResource::DecodeError(): what had come of the body is the length
      // of the encoded data too, so its cache state is none, unless the
      // response was validated.
      const auto length = base::checked_cast<int64_t>(timed.decoded_body_size);
      SetResourceTimingSizes(info, *response, length, length,
                             timed.decoded_body_size);
    } else {
      SetResourceTimingSizes(info, *response, /*encoded_body_size=*/0,
                             response->received_bytes,
                             /*decoded_body_size=*/0);
    }
  }
  info.render_blocking_status = timed.render_blocking;
  // The browser hands the renderer none of a worker script's steps.
  if (timed.worker_script) {
    info.has_timing = false;
    info.timing = ResourceLoadTiming();
    info.last_redirect_end_time = base::TimeTicks();
  }
  // Only a dedicated worker fetches through outside settings, whose entries go
  // to its creator's timeline, through its Worker's proxy.
  if (timed.outside_settings && !execution_context->IsWindow()) {
    if (WorkerObjectProxy* const proxy =
            static_cast<DedicatedWorkerGlobalScope*>(execution_context)
                ->GetObjectProxy()) {
      proxy->AddOutsideResourceTiming(std::move(info), timed.initiator_type);
    }
    return;
  }
  execution_context->Performance()->AddResourceTiming(std::move(info),
                                                      timed.initiator_type);
}

// static
bool PageRequests::WorkerScriptLoaded(const Timed& timed,
                                      const PageResponseEnded& ended) {
  // net::OK.
  return ended.net_error == 0 && timed.response &&
         timed.response->status >= 200 && timed.response->status < 300;
}

void PageRequests::TookBody(uint64_t number, size_t bytes) {
  const auto found = open_.find(number);
  // Once a request has ended, the Session needs no more credit for it.
  if (found == open_.end() || bytes == 0) {
    return;
  }
  Open& open = found->second;
  CHECK_LE(bytes, open.untaken + open.credited);
  const size_t credited = std::min(bytes, open.credited);
  open.credited -= credited;
  bytes -= credited;
  open.untaken -= bytes;
  if (bytes > 0) {
    SendCredit(number, bytes);
  }
}

void PageRequests::SendCredit(uint64_t number, size_t bytes) {
  PageCredit credit;
  credit.number = number;
  credit.bytes = base::checked_cast<uint32_t>(bytes);
  sender_->SendForRequest(credit.number, EncodeCredit(credit));
}

size_t PageRequests::BodyCredit(uint64_t number) const {
  const auto found = open_.find(number);
  if (found == open_.end() || found->second.body_ended) {
    return 0;
  }
  return base::checked_cast<size_t>(found->second.body_credited -
                                    found->second.body_sent);
}

void PageRequests::SendBodyPart(uint64_t number, std::string_view bytes) {
  const auto found = open_.find(number);
  if (found == open_.end()) {
    return;
  }
  Open& open = found->second;
  CHECK(open.streams_body);
  CHECK(!open.body_ended);
  CHECK_LE(bytes.size(), open.body_credited - open.body_sent);
  open.body_sent += bytes.size();
  PageRequestBodyPart part;
  part.number = number;
  part.bytes = std::string(bytes);
  sender_->SendForRequest(number, EncodeRequestBodyPart(part));
}

void PageRequests::EndBody(uint64_t number, bool errored) {
  const auto found = open_.find(number);
  if (found == open_.end()) {
    return;
  }
  CHECK(found->second.streams_body);
  CHECK(!found->second.body_ended);
  found->second.body_ended = true;
  PageRequestBodyEnded ended;
  ended.number = number;
  ended.errored = errored;
  sender_->SendForRequest(number, EncodeRequestBodyEnded(ended));
}

std::vector<uint64_t> PageRequests::HeldRequestsOf(
    const ExecutionContext& context) const {
  std::vector<uint64_t> numbers;
  for (const auto& [number, messages] : held_) {
    const auto found = open_.find(number);
    if (found != open_.end() && found->second.timed &&
        found->second.timed->execution_context == &context) {
      numbers.push_back(number);
    }
  }
  return numbers;
}

void PageRequests::DeliverHeld(uint64_t number) {
  // What a client does may hold more, as a nested run loop of a synchronous
  // request takes messages meanwhile, so this goes on until nothing waits.
  while (true) {
    const auto held = held_.find(number);
    if (held == held_.end()) {
      return;
    }
    const auto found = open_.find(number);
    if (found != open_.end() && IsFrozen(found->second)) {
      return;
    }
    Held message = std::move(held->second.front());
    held->second.pop_front();
    if (held->second.empty()) {
      held_.erase(held);
    }
    if (auto* const started = std::get_if<PageResponseStarted>(&message)) {
      ProcessResponseStarted(*started);
    } else if (auto* const body = std::get_if<PageResponseBody>(&message)) {
      if (found == open_.end() || !found->second.navigation) {
        held_bytes_ -= body->bytes.size();
      }
      ProcessResponseBody(std::move(*body), /*held=*/true);
    } else if (auto* const ended = std::get_if<PageResponseEnded>(&message)) {
      ProcessResponseEnded(*ended);
    } else if (auto* const upload = std::get_if<PageUploadProgress>(&message)) {
      ProcessUploadProgress(*upload);
    } else if (auto* const redirect = std::get_if<PageRedirect>(&message)) {
      ProcessRedirect(*redirect);
    } else if (auto* const restore = std::get_if<Restore>(&message)) {
      ProcessRestore(restore->number);
    } else {
      ProcessRequestBodyCredit(std::get<PageCredit>(message));
    }
  }
}

bool PageRequests::IsLoading(const ExecutionContext& context) const {
  return std::ranges::any_of(open_, [&](const auto& entry) {
    const auto& [number, open] = entry;
    if (!open.client || !open.timed ||
        open.timed->execution_context != &context) {
      return false;
    }
    const auto held = held_.find(number);
    return held == held_.end() ||
           !std::holds_alternative<PageResponseEnded>(held->second.back());
  });
}

void PageRequests::CancelAllOf(const ExecutionContext& context) {
  std::vector<uint64_t> numbers;
  std::vector<uint64_t> let_go;
  for (const auto& [number, open] : open_) {
    if (!open.timed || open.timed->execution_context != &context) {
      continue;
    }
    if (open.client) {
      numbers.push_back(number);
    } else if (!open.timed->cancelled.is_null()) {
      let_go.push_back(number);
    }
  }
  for (const uint64_t number : numbers) {
    Cancel(number);
  }
  // FailAndCancel()'s, whose entries wait for the Session's ends, get none,
  // as the window goes with its timeline, and what came of them meanwhile
  // goes nowhere.
  for (const uint64_t number : let_go) {
    if (const auto found = open_.find(number); found != open_.end()) {
      found->second.timed.reset();
    }
    DeliverHeld(number);
  }
}

bool PageRequests::IsFrozen(const Open& open) {
  return open.timed && open.timed->execution_context &&
         open.timed->execution_context->IsInBackForwardCache();
}

bool PageRequests::ShouldHold(uint64_t number) const {
  // What comes after a message that waits waits too, in order.
  if (held_.contains(number)) {
    return true;
  }
  const auto found = open_.find(number);
  if (found == open_.end()) {
    return false;
  }
  const Open& open = found->second;
  return IsFrozen(open) ||
         (open.client && !open.started && open.client->ShouldWaitForBrowser());
}

void PageRequests::HoldMessage(uint64_t number, Held message) {
  held_[number].push_back(std::move(message));
}

void PageRequests::HoldBody(PageResponseBody body) {
  Open* const open = Find(body.number, "a body");
  if (!open) {
    return;
  }
  const uint64_t number = body.number;
  const size_t size = body.bytes.size();
  if (size > kBodyWindow - open->untaken) {
    refuse_.Run(base::StrCat({"more of the body of request ",
                              base::NumberToString(number),
                              " than the Page has given credit for"}));
    return;
  }
  if (!open->client) {
    // One that FailAndCancel() let go counts it in its entry all the same, as
    // ProcessResponseBody() does.
    if (open->timed) {
      open->timed->decoded_body_size += size;
    }
    return;
  }
  if (open->navigation) {
    // A navigation's waits for the browser, and for no longer than what came
    // to it before: its connection waits with it, and the frozen pages' limit
    // does not count it.
    open->untaken += size;
    HoldMessage(number, std::move(body));
    return;
  }
  // ResponseBodyLoader reads on while its page is frozen, so that the
  // connection does not wait for it, up to the limit, past which the page
  // goes: kNetworkExceedsBufferLimit. One that a traversal may restore stays,
  // and its connections wait then.
  held_bytes_ += size;
  HoldMessage(number, std::move(body));
  if (held_bytes_ <= kMaxHeldBytes) {
    open->credited += size;
    SendCredit(number, size);
    return;
  }
  open->untaken += size;
  if (IsFrozen(*open) && open->timed->execution_context->IsWindow()) {
    static_cast<Window*>(open->timed->execution_context.Get())
        ->EvictFromBackForwardCache();
  }
}

PageRequests::Open* PageRequests::Find(uint64_t number,
                                       std::string_view message) {
  if (number == kNavigationRequest && !navigation_seen_ && navigation_client_) {
    // The Session makes the navigation itself, at most once.
    navigation_seen_ = true;
    open_[kNavigationRequest].client = navigation_client_;
    open_[kNavigationRequest].navigation = true;
  }
  const auto found = open_.find(number);
  if (found == open_.end()) {
    refuse_.Run(
        base::StrCat({message, " of request ", base::NumberToString(number),
                      ", which is not in progress"}));
    return nullptr;
  }
  return &found->second;
}

void PageRequests::ForbidRestore(uint64_t number) {
  if (const auto found = open_.find(number); found != open_.end()) {
    found->second.may_restore = false;
  }
}

void PageRequests::OnRestore(uint64_t number) {
  if (ShouldHold(number)) {
    HoldMessage(number, Restore{number});
    return;
  }
  ProcessRestore(number);
}

void PageRequests::ProcessRestore(uint64_t number) {
  Open* const open = Find(number, "a restore");
  if (!open) {
    return;
  }
  if (!open->may_restore || open->started || open->agent_cluster_said ||
      open->isolation_said || open->policy_said) {
    refuse_.Run(base::StrCat(
        {"a restore of request ", base::NumberToString(number),
         ", which is no traversal to a document that the back/forward cache "
         "keeps"}));
    return;
  }
  // Nothing more comes of it, and one that the Page let go hears nothing.
  Client* const client = open->client;
  open_.erase(number);
  if (client) {
    client->OnRestore();
  }
}

void PageRequests::OnAgentClusterRequest(
    const PageAgentClusterRequest& request) {
  Open* const open = Find(request.navigation, "an agent cluster request");
  if (!open) {
    return;
  }
  // It comes first, once, of a final response that has yet to start.
  if (!open->navigation || open->started || open->agent_cluster_said ||
      open->isolation_said || open->policy_said) {
    refuse_.Run(base::StrCat(
        {"an agent cluster request of request ",
         base::NumberToString(request.navigation),
         ", which is not a navigation whose response has yet to start and "
         "has said nothing yet"}));
    return;
  }
  const GURL url(request.url);
  if (!url.is_valid() || !url.SchemeIsHTTPOrHTTPS()) {
    refuse_.Run(base::StrCat({"an agent cluster request of request ",
                              base::NumberToString(request.navigation),
                              " at a URL that is not valid"}));
    return;
  }
  open->agent_cluster_said = true;
  open->agent_cluster_url = request.url;
  open->agent_cluster_requested = request.requested;
  open->refused_after_frame_host_picked =
      request.refused_after_frame_host_picked;
  // Chrome's browser took it in, whatever became of the frame since, and of a
  // frame's response that it refused, it had picked the frame host. The
  // top-level frame keeps its document where Chrome would commit its error
  // page, and so its browsing instance.
  if (agent_cluster_recorder_) {
    agent_cluster_recorder_.Run(open->window, url, request.requested);
  }
  if (request.refused_after_frame_host_picked) {
    RegisterAgentCluster(*open);
  }
  if (open->client) {
    open->client->OnAgentClusterRequest(url, request.requested);
  }
}

void PageRequests::RegisterAgentCluster(const Open& open) {
  if (open.agent_cluster_said && open.frame_browsing_instance &&
      agent_cluster_registrar_) {
    agent_cluster_registrar_.Run(GURL(open.agent_cluster_url),
                                 open.agent_cluster_requested,
                                 *open.frame_browsing_instance);
  }
}

void PageRequests::OnIsolation(const PageIsolation& isolation) {
  Open* const open = Find(isolation.navigation, "a cross-origin isolation");
  if (!open) {
    return;
  }
  if (!open->navigation || open->started || open->isolation_said ||
      !open->agent_cluster_said || open->refused_after_frame_host_picked) {
    refuse_.Run(base::StrCat(
        {"a cross-origin isolation of request ",
         base::NumberToString(isolation.navigation),
         ", which is not a navigation whose response has yet to start, that "
         "the Session has not refused, after its agent cluster request"}));
    return;
  }
  // Only a top-level document has an opener policy, and only its window
  // goes into a browsing context group of its own.
  if (open->frame_browsing_instance &&
      (isolation.opener_policy != PageOpenerPolicy::kUnsafeNone ||
       isolation.flags != 0)) {
    refuse_.Run(base::StrCat({"an opener policy of request ",
                              base::NumberToString(isolation.navigation),
                              ", a frame's navigation"}));
    return;
  }
  open->isolation_said = true;
  if (open->client) {
    open->client->OnIsolation(isolation);
  }
}

void PageRequests::OnPermissionsPolicy(PagePermissionsPolicy policy) {
  Open* const open = Find(policy.navigation, "a permissions policy");
  if (!open) {
    return;
  }
  if (!open->navigation || open->started || open->policy_said ||
      !open->agent_cluster_said || open->refused_after_frame_host_picked) {
    refuse_.Run(base::StrCat(
        {"a permissions policy of request ",
         base::NumberToString(policy.navigation),
         ", which is not a navigation whose response has yet to start, that "
         "the Session has not refused, after its agent cluster request"}));
    return;
  }
  open->policy_said = true;
  if (open->client) {
    open->client->OnPermissionsPolicy(std::move(policy));
  }
}

void PageRequests::OnResponseStarted(const PageResponseStarted& response) {
  if (ShouldHold(response.number)) {
    // Chrome's browser picks the frame host of a frame's response as it comes,
    // though its commit waits, so of two for an origin the one that came first
    // registers, also where the other is refused.
    RegisterAgentCluster(open_.at(response.number));
    HoldMessage(response.number, response);
    return;
  }
  ProcessResponseStarted(response);
}

void PageRequests::ProcessResponseStarted(const PageResponseStarted& response) {
  Open* const open = Find(response.number, "a response");
  if (!open) {
    return;
  }
  if (open->started) {
    refuse_.Run(base::StrCat({"a second response of request ",
                              base::NumberToString(response.number)}));
    return;
  }
  if (open->local_traversal) {
    refuse_.Run(base::StrCat({"a response of local traversal ",
                              base::NumberToString(response.number)}));
    return;
  }
  // A navigation's response comes after its agent cluster request, at its
  // URL, and none comes of one that the Session refused.
  if (open->navigation &&
      (!open->agent_cluster_said || open->refused_after_frame_host_picked ||
       response.url != open->agent_cluster_url)) {
    refuse_.Run(base::StrCat(
        {"a response of navigation ", base::NumberToString(response.number),
         !open->agent_cluster_said ? " before its agent cluster request"
         : open->refused_after_frame_host_picked
             ? ", which the Session said it refused"
             : " at another URL than its agent cluster request's"}));
    return;
  }
  open->started = true;
  // One from the cache says how its server answered back then.
  if (response.received_bytes > 0 && !response.validated) {
    const bool over_http1 = response.connection_info.starts_with("http/1");
    answers_over_http1_
        .try_emplace(url::SchemeHostPort(GURL(response.url)), over_http1)
        .first->second &= over_http1;
  }
  // SelectFrameHostForOnResponseStarted() picked the frame host of a frame's
  // response that the Session passed, whatever became of the frame since.
  RegisterAgentCluster(*open);
  // ThreadableLoader::ResponseReceived(): a script's request that gets a
  // response with Cache-Control: no-store keeps a no-store page of its
  // context out of the back/forward cache.
  if (open->script_request && open->timed && open->timed->execution_context &&
      CacheControlContainsNoStore(
          HeaderField(response.headers, "cache-control"))) {
    open->timed->execution_context->DidReceiveNoStoreForScriptRequest();
  }
  if (open->timed) {
    // A redirect that is not followed ends the load, as Blink's
    // WillFollowRedirect() cancels it, so its entry tells nothing of it. One
    // that FailAndCancel() let go waits for the Session's end.
    if (open->timed->follows_redirects || !IsRedirect(response)) {
      (open->timed->cancelled.is_null() ? open->timed->response
                                        : open->timed->response_after_cancel) =
          response;
    }
    // WorkerMainScriptLoader starts once the browser hands the response over.
    // Chrome's starts once the worker's thread has, which often puts a small
    // script's end before its start: a Known Gap.
    if (open->timed->worker_script) {
      open->timed->start_time = base::TimeTicks::Now();
    }
  }
  if (open->client) {
    v8::Isolate* const isolate = v8::Isolate::GetCurrent();
    const v8::HandleScope handle_scope(isolate);
    const RequestContextScope context_scope(
        isolate, open->timed ? &open->timed->context : nullptr);
    open->client->OnResponseStarted(response);
  }
}

void PageRequests::OnResponseBody(PageResponseBody body) {
  if (ShouldHold(body.number)) {
    HoldBody(std::move(body));
    return;
  }
  ProcessResponseBody(std::move(body), /*held=*/false);
}

bool PageRequests::ProcessResponseBody(PageResponseBody body, bool held) {
  Open* const open = Find(body.number, "a body");
  if (!open) {
    return false;
  }
  if (!open->started ||
      (!held && body.bytes.size() > kBodyWindow - open->untaken)) {
    refuse_.Run(base::StrCat({"more of the body of request ",
                              base::NumberToString(body.number),
                              " than the Page has given credit for"}));
    return false;
  }
  // One that FailAndCancel() let go has kept its entry, whose decoded size
  // counts what comes until its end, as the network service counts it.
  if (open->timed) {
    open->timed->decoded_body_size += body.bytes.size();
  }
  if (!open->client) {
    // Cancelled: the Session needs no credit for what it sent meanwhile,
    // but a request that goes on without its client reads on.
    if (open->drains && !held) {
      SendCredit(body.number, body.bytes.size());
    }
    return true;
  }
  if (!held) {
    open->untaken += body.bytes.size();
  }
  v8::Isolate* const isolate = v8::Isolate::GetCurrent();
  const v8::HandleScope handle_scope(isolate);
  const RequestContextScope context_scope(
      isolate, open->timed ? &open->timed->context : nullptr);
  // The client may take the bytes, and give credit, before this returns.
  open->client->OnResponseBody(std::move(body.bytes));
  return true;
}

void PageRequests::OnRequestBodyCredit(const PageCredit& credit) {
  if (ShouldHold(credit.number)) {
    HoldMessage(credit.number, credit);
    return;
  }
  ProcessRequestBodyCredit(credit);
}

void PageRequests::ProcessRequestBodyCredit(const PageCredit& credit) {
  Open* const open = Find(credit.number, "credit for the body");
  if (!open) {
    return;
  }
  // The Session gives credit for one window at first, and after that for
  // what it has taken.
  if (!open->streams_body ||
      credit.bytes > open->body_sent + kBodyWindow - open->body_credited) {
    refuse_.Run(base::StrCat({"credit for more of the body of request ",
                              base::NumberToString(credit.number),
                              " than the Page sent"}));
    return;
  }
  open->body_credited += credit.bytes;
  if (open->client && !open->body_ended) {
    v8::Isolate* const isolate = v8::Isolate::GetCurrent();
    const v8::HandleScope handle_scope(isolate);
    const RequestContextScope context_scope(
        isolate, open->timed ? &open->timed->context : nullptr);
    open->client->OnRequestBodyCredit();
  }
}

void PageRequests::OnUploadProgress(const PageUploadProgress& progress) {
  Open* const open = Find(progress.number, "upload progress");
  if (!open) {
    return;
  }
  if (!open->reports_upload || open->started) {
    refuse_.Run(base::StrCat({"upload progress of request ",
                              base::NumberToString(progress.number),
                              ", which hears of none"}));
    return;
  }
  // MojoURLLoaderClient::OnUploadProgress() acknowledges it at once, and stores
  // it for a frozen window with what else of the request waits.
  const bool held = ShouldHold(progress.number);
  if (open->client) {
    sender_->SendForRequest(progress.number,
                            EncodeUploadProgressTaken(progress.number));
  }
  if (held) {
    HoldMessage(progress.number, progress);
    return;
  }
  ProcessUploadProgress(progress);
}

void PageRequests::OnCorsError(const PageCorsError& error) {
  Open* const open = Find(error.number, "an error of its address");
  if (!open) {
    return;
  }
  // It waits for the end, which may wait for a frozen window.
  if (open->local_traversal || open->cors_error) {
    refuse_.Run(base::StrCat({"an error of the address of request ",
                              base::NumberToString(error.number),
                              ", which connects to none or had one"}));
    return;
  }
  open->cors_error = error.status;
  if (error.status.cors_error ==
          network::CorsError::kLocalNetworkAccessPermissionDenied &&
      open->asker) {
    AskForLocalNetwork(*open->asker, error.status.resource_address_space);
  }
}

void PageRequests::OnRedirect(const PageRedirect& redirect) {
  Open* const open = Find(redirect.number, "a redirect");
  if (!open) {
    return;
  }
  if (open->navigation || open->local_traversal || open->started) {
    refuse_.Run(base::StrCat({"a redirect of request ",
                              base::NumberToString(redirect.number),
                              ", which follows none"}));
    return;
  }
  // A frozen window's waits with what else of the request waits, as Blink's
  // loader defers it.
  if (ShouldHold(redirect.number)) {
    HoldMessage(redirect.number, redirect);
    return;
  }
  ProcessRedirect(redirect);
}

void PageRequests::ProcessRedirect(const PageRedirect& redirect) {
  const auto found = open_.find(redirect.number);
  if (found == open_.end()) {
    return;
  }
  Open& open = found->second;
  if (!open.client) {
    // A keepalive request that window.stop() let go of goes on in the
    // Session, as Chrome's browser takes it over, and follows its redirect
    // with no check of the document's, a Known Gap. Any other that the Page
    // has let go of ends without an answer: from its cancel, with its worker,
    // or, for a keepalive one whose document has gone, by the Session's
    // following it once it hears that the document went.
    if (open.drains) {
      sender_->SendForRequest(redirect.number,
                              EncodeFollowRedirect(redirect.number));
    }
    return;
  }
  v8::Isolate* const isolate = v8::Isolate::GetCurrent();
  const v8::HandleScope handle_scope(isolate);
  const RequestContextScope context_scope(
      isolate, open.timed ? &open.timed->context : nullptr);
  Client* const client = open.client;
  open.last_url = GURL(redirect.new_url);
  if (client->AllowsRedirect(GURL(redirect.new_url),
                             redirect.insecure_scheme_was_upgraded)) {
    sender_->SendForRequest(redirect.number,
                            EncodeFollowRedirect(redirect.number));
    return;
  }
  // ResourceLoader::CancelForRedirectAccessCheckError(): the request fails
  // now, as an access check fails it, and its entry comes as of now, as
  // ResourceFetcher::HandleLoaderError() adds it.
  Cancel(redirect.number);
  client->OnResponseEnded(kBlockedByClient);
}

void PageRequests::ProcessUploadProgress(const PageUploadProgress& progress) {
  const auto found = open_.find(progress.number);
  if (found == open_.end() || !found->second.client) {
    return;
  }
  Open& open = found->second;
  v8::Isolate* const isolate = v8::Isolate::GetCurrent();
  const v8::HandleScope handle_scope(isolate);
  const RequestContextScope context_scope(
      isolate, open.timed ? &open.timed->context : nullptr);
  open.client->OnUploadProgress(progress.position, progress.size);
}

// static
void PageRequests::LogCorsError(const Open& open) {
  ExecutionContext* const context = open.timed->execution_context;
  if (!context || !context->HasContext()) {
    return;
  }
  // What a worker fetches through outside settings is its creator's request.
  const url::Origin& origin =
      open.timed->outside_settings && !context->IsWindow()
          ? static_cast<WorkerGlobalScope*>(context)->OutsideOrigin()
          : context->GetSecurityOrigin();
  context->AddConsoleMessage(ConsoleLevel::kError,
                             GetErrorStringForConsoleMessage(
                                 *open.cors_error, open.initial_url,
                                 open.last_url, origin, open.resource_type));
}

bool PageRequests::TakeBodyOfEnd(PageResponseBody body) {
  const uint64_t number = body.number;
  const Open* const open = Find(number, "the end");
  if (!open) {
    return false;
  }
  if (!open->navigation) {
    refuse_.Run(base::StrCat({"bytes of the body in the end of request ",
                              base::NumberToString(number),
                              ", which is not a navigation"}));
    return false;
  }
  // Refused bytes refuse the end that brought them.
  if (ShouldHold(number)) {
    HoldBody(std::move(body));
  } else if (!ProcessResponseBody(std::move(body), /*held=*/false)) {
    return false;
  }
  return open_.contains(number);
}

void PageRequests::OnResponseEnded(PageResponseEnded ended) {
  // The last bytes of a navigation's body that came in its end go first, and
  // the end follows in this task, so the end comes before the parser's pump
  // that takes them and before anything that the document's scripts post, as
  // Chrome's commit finds the completion of a body that has all come before
  // the pump runs (NavigationBodyLoader::StartLoadingBody()).
  if (!ended.body.empty()) {
    PageResponseBody body;
    body.number = ended.number;
    body.bytes = std::exchange(ended.body, {});
    if (!TakeBodyOfEnd(std::move(body))) {
      return;
    }
  }
  if (ShouldHold(ended.number)) {
    HoldMessage(ended.number, ended);
    return;
  }
  ProcessResponseEnded(ended);
}

void PageRequests::ProcessResponseEnded(const PageResponseEnded& ended) {
  Open* const open = Find(ended.number, "the end");
  if (!open) {
    return;
  }
  // A local traversal commits, or goes nowhere for a record that the Session
  // let go of.
  if (open->local_traversal && ended.net_error != kNetOk &&
      ended.net_error != kNetErrorAborted) {
    refuse_.Run(base::StrCat(
        {"an end of local traversal ", base::NumberToString(ended.number),
         " with net error ", base::NumberToString(ended.net_error)}));
    return;
  }
  Client* const client = open->client;
  // ResourceLoader::HandleError(), which a load that the page let go never
  // reaches.
  if (client && open->cors_error && !open->resource_type.empty()) {
    LogCorsError(*open);
  }
  std::optional<Timed> timed = std::move(open->timed);
  open_.erase(ended.number);
  // ResourceFetcher adds the entry before the resource's clients hear of the
  // end, so that a script sees its own. A request that the Session refused
  // before it started never loaded, as Blink fails such a fetch first.
  if (timed && !timed->cancelled.is_null()) {
    // FailAndCancel()'s: an end with a completion time came with all of the
    // body, which the Session had as the cancel reached it, as Blink's network
    // service had completed the load before the task that cancels Blink's
    // loader ran. The end of a body that the cancel cut off, ERR_ABORTED with
    // no completion time, ends it as of the cancel, with none of the body and
    // none of a response that came after the cancel, and a refusal before the
    // request started, as another error with no completion time, adds none.
    if (ended.completion_time != 0) {
      if (timed->response_after_cancel) {
        timed->response = std::move(timed->response_after_cancel);
      }
      AddResourceTiming(*timed, TicksOf(ended.completion_time), &ended);
    } else if (ended.net_error == kNetErrorAborted) {
      AddResourceTiming(*timed, timed->cancelled, nullptr);
    }
  } else if (timed && ended.completion_time != 0 &&
             !(timed->entry_only_if_failed && ended.net_error == 0) &&
             (!timed->worker_script || WorkerScriptLoaded(*timed, ended))) {
    AddResourceTiming(*timed, TicksOf(ended.completion_time), &ended);
  }
  if (client) {
    v8::Isolate* const isolate = v8::Isolate::GetCurrent();
    const v8::HandleScope handle_scope(isolate);
    const RequestContextScope context_scope(isolate,
                                            timed ? &timed->context : nullptr);
    client->OnResponseTotals(ended);
    client->OnResponseEnded(ended.net_error);
  }
}

}  // namespace mitto
