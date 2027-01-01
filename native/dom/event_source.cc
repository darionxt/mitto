/*
 * Copyright (C) 2009, 2012 Ericsson AB. All rights reserved.
 * Copyright (C) 2010 Apple Inc. All rights reserved.
 * Copyright (C) 2011, Code Aurora Forum. All rights reserved.
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions
 * are met:
 *
 * 1. Redistributions of source code must retain the above copyright
 *    notice, this list of conditions and the following disclaimer.
 * 2. Redistributions in binary form must reproduce the above copyright
 *    notice, this list of conditions and the following disclaimer
 *    in the documentation and/or other materials provided with the
 *    distribution.
 * 3. Neither the name of Ericsson nor the names of its contributors
 *    may be used to endorse or promote products derived from this
 *    software without specific prior written permission.
 *
 * THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS
 * "AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT
 * LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR
 * A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT
 * OWNER OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL,
 * SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT
 * LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE,
 * DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
 * THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
 * (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
 * OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
 */

// Upstream: third_party/blink/renderer/modules/eventsource/event_source.cc

#include "mitto/dom/event_source.h"

#include <optional>
#include <utility>

#include "base/functional/bind.h"
#include "base/functional/function_ref.h"
#include "base/strings/strcat.h"
#include "base/strings/string_util.h"
#include "base/strings/utf_string_conversions.h"
#include "base/time/time.h"
#include "mitto/bindings/dictionaries.h"
#include "mitto/bindings/exception_state.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/bindings/v8_conversions.h"
#include "mitto/bindings/v8_event_source.h"
#include "mitto/dom/blob_url_registry.h"
#include "mitto/dom/event.h"
#include "mitto/dom/event_loop.h"
#include "mitto/dom/execution_context.h"
#include "mitto/dom/fetcher.h"
#include "mitto/dom/frame_navigation.h"
#include "mitto/dom/local_scheme_fetch.h"
#include "mitto/dom/message_event.h"
#include "mitto/dom/mixed_content_checker.h"
#include "mitto/dom/public_url_manager.h"
#include "mitto/dom/window_task.h"
#include "mitto/encoding/content_type.h"
#include "mitto/header_rules.h"
#include "mitto/ip_address_space.h"
#include "url/origin.h"
#include "url/url_constants.h"
#include "v8/include/v8-context.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-local-handle.h"
#include "v8/include/v8-object.h"

namespace mitto {

namespace {

// The net errors that end the request as Blink's ResourceError tells them
// apart: a cancellation, and ERR_FAILED, which the Session gives a request
// that CORS blocks, an access check.
constexpr int kAborted = -3;
constexpr int kFailed = -2;
// What the Session gives a redirect that FetchContext::CanRequest() blocks,
// a URL with a user or a password, as Blink fails its redirect check.
constexpr int kBlockedByClient = -20;

constexpr char kEventStreamMimeType[] = "text/event-stream";

// What WebURLResponse::Create() makes of the MIME type or the charset that
// the network service parsed: its UTF-8, noncharacters included, or nothing
// where its bytes are not, as WTF's String::FromUtf8() gives a null string.
std::string FromUtf8(const std::string& bytes) {
  return base::IsStringUTF8AllowingNoncharacters(bytes) ? bytes : std::string();
}
constexpr char kLastEventIdHeader[] = "Last-Event-ID";

}  // namespace

// What a request of the EventSource's hears, for the EventSource, as long as
// it is the request that runs.
class EventSource::RequestClient final : public FetchClient {
 public:
  RequestClient(EventSource* source, uint64_t number)
      : source_(source), number_(number) {}
  ~RequestClient() override {
    if (IsCurrent()) {
      source_->controller_ = nullptr;
    }
  }

  void OnStarted(FetchController& controller) override {
    if (IsCurrent()) {
      source_->controller_ = &controller;
    }
  }
  void OnResponseStarted(const FetchResponseHead& head) override {
    Call([&] { source_->DidReceiveResponse(head); });
  }
  void OnResponseBody(std::string bytes) override {
    // The bytes are taken as they come, as Blink reads the body without
    // buffering it.
    if (IsCurrent() && source_->controller_) {
      source_->controller_->TookBody(bytes.size());
    }
    Call([&] { source_->DidReceiveData(bytes); });
  }
  void OnResponseEnded(int net_error) override {
    if (!IsCurrent()) {
      return;
    }
    source_->controller_ = nullptr;
    // A request that fails as it starts, such as one too large for a
    // message, fails from a task.
    if (source_->starting_) {
      PostTaskInContext(
          source_->GetExecutionContext(), TaskType::kNetworking,
          base::BindOnce(
              [](cppgc::Persistent<EventSource> source, uint64_t number,
                 int net_error) {
                if (source->loading_ && source->request_number_ == number) {
                  source->EndRequest(net_error);
                }
              },
              source_, number_, net_error));
      return;
    }
    Call([&] { source_->EndRequest(net_error); });
  }

 private:
  bool IsCurrent() const {
    return source_->loading_ && source_->request_number_ == number_;
  }
  void Call(base::FunctionRef<void()> call) {
    if (IsCurrent()) {
      RunInContext(source_->GetExecutionContext(), call);
    }
  }

  const cppgc::Persistent<EventSource> source_;
  const uint64_t number_;
};

// static
EventSource* EventSource::Create(const std::u16string& url,
                                 const bindings::EventSourceInit& init,
                                 bindings::ExceptionState& exception_state) {
  ExecutionContext& context = ExecutionContext::Current();
  // A window's resolves the URL as its document does, with the query in the
  // document's encoding.
  const GURL full_url = context.CompleteUrl(url);
  if (!full_url.is_valid()) {
    exception_state.ThrowDOMException(
        "SyntaxError",
        base::StrCat({"Cannot open an EventSource to '", base::UTF16ToUTF8(url),
                      "'. The URL is invalid."}));
    return nullptr;
  }
  EventSource* const source = bindings::MakeGarbageCollected<EventSource>(
      &context, full_url, init.with_credentials);
  source->ScheduleInitialConnect();
  return source;
}

EventSource::EventSource(ExecutionContext* context,
                         const GURL& url,
                         bool with_credentials)
    : context_(context),
      url_(url),
      current_url_(url),
      with_credentials_(with_credentials) {
  if (!context || !context->HasContext()) {
    return;
  }
  keep_alive_ = this;
  context_destroyed_callback_ =
      context->AddContextDestroyedCallback(base::BindOnce(
          [](cppgc::WeakPersistent<EventSource> source) {
            if (source) {
              source->context_destroyed_callback_ = 0;
              source->ContextDestroyed();
            }
          },
          cppgc::WeakPersistent<EventSource>(this)));
}

EventSource::~EventSource() = default;

const bindings::WrapperTypeInfo* EventSource::GetWrapperTypeInfo() const {
  return &bindings::V8EventSource::kWrapperTypeInfo;
}

void EventSource::Trace(cppgc::Visitor* visitor) const {
  EventTarget::Trace(visitor);
  visitor->Trace(context_);
}

std::u16string EventSource::Url() const {
  return base::UTF8ToUTF16(url_.spec());
}

void EventSource::ScheduleInitialConnect() {
  StartConnectTimer(0);
}

void EventSource::Connect() {
  ExecutionContext* const context = GetExecutionContext();
  if (!context) {
    return;
  }
  ++request_number_;
  loading_ = true;
  starting_ = true;
  auto client = std::make_unique<RequestClient>(this, request_number_);
  // ResourceFetcher holds the request to the context's policies, a data: or
  // blob: URL's too: to the report-only ones first, and then, once
  // upgrade-insecure-requests has upgraded it, in
  // FrameFetchContext::CanRequest(), to the enforced ones, before it holds a
  // URL with a user or a password, and then blocks mixed content and a URL
  // that may be dangling markup.
  context->CheckCSPForRequest(
      ContentSecurityPolicy::RequestContext::kEventSource, current_url_);
  GURL url = current_url_;
  const bool upgrade_if_insecure = MixedContentChecker::UpgradeInsecureRequest(
      *context, ContentSecurityPolicy::RequestContext::kEventSource, url);
  // A URL that the context may not show is refused before them.
  const bool refused_by_policy =
      CanDisplaySubresource(context->GetSecurityOrigin(), url) &&
      !context->AllowedByEnforcedCSP(
          ContentSecurityPolicy::RequestContext::kEventSource, url);
  // The end of the request from a later task.
  const auto fail_later = [&] {
    PostTaskInContext(
        context, TaskType::kNetworking,
        base::BindOnce(
            [](cppgc::Persistent<EventSource> source, uint64_t number) {
              if (source->loading_ && source->request_number_ == number) {
                source->EndRequest(kFailed);
              }
            },
            cppgc::Persistent<EventSource>(this), request_number_));
  };
  if (refused_by_policy) {
    // An entry of its own, whatever its scheme, as a URL with a user or a
    // password has below.
    context->AddBlockedResourceTiming(url, u"other",
                                      /*render_blocking=*/false);
    fail_later();
  } else if (current_url_.SchemeIsBlob() &&
             CanDisplaySubresource(context->GetSecurityOrigin(), url) &&
             MixedContentChecker::ShouldBlockFetch(
                 *context, ContentSecurityPolicy::RequestContext::kEventSource,
                 url, url,
                 ContentSecurityPolicy::ReportingDisposition::kReport)) {
    // Mixed content, as a worker's blob: URL of an opaque origin is, which
    // is not potentially trustworthy, with an entry of its own, but not one
    // of another origin, which the context may not show, as CanRequest()
    // refuses that first.
    context->AddBlockedResourceTiming(url, u"other",
                                      /*render_blocking=*/false);
    fail_later();
  } else if (current_url_.SchemeIs(url::kDataScheme)) {
    LocalSchemeFetch::Start(
        LocalSchemeFetch::AnswerDataUrl(current_url_, "GET"), std::move(client),
        *context);
  } else if (current_url_.SchemeIsBlob()) {
    // A blob: URL of another origin fails as CORS refuses it, and one of the
    // context's whose blob has gone, or that another partition made, as the
    // browser's loader fails it, as the request starts.
    const bool readable = BlobUrlRegistry::Get()
                              .OriginOf(current_url_)
                              .IsSameOriginWith(context->GetSecurityOrigin());
    const std::optional<BlobUrlRegistry::Entry> entry =
        readable ? PublicUrlManager::Resolve(*context, current_url_)
                 : std::nullopt;
    LocalSchemeFetch::Start(
        readable ? LocalSchemeFetch::AnswerBlobUrl(
                       current_url_, entry ? entry->blob : nullptr, "GET",
                       std::nullopt)
                 : LocalSchemeFetch::AnswerRefusedBlobUrl(),
        std::move(client), *context);
  } else if (!url.SchemeIsHTTPOrHTTPS() ||
             context->BlocksCredentialedSubresource(url) ||
             MixedContentChecker::ShouldBlockFetch(
                 *context, ContentSecurityPolicy::RequestContext::kEventSource,
                 url, url,
                 ContentSecurityPolicy::ReportingDisposition::kReport) ||
             ExecutionContext::BlocksDanglingMarkup(url)) {
    // CORS refuses any other scheme, as an access check that fails, which
    // the network service tells of from a later task, and so does
    // FrameFetchContext::CanRequest() a URL with a user or a password, mixed
    // content, or a URL that may be dangling markup, with an entry of its
    // own.
    if (url.SchemeIsHTTPOrHTTPS()) {
      context->AddBlockedResourceTiming(url, u"other",
                                        /*render_blocking=*/false);
    }
    fail_later();
  } else if (Fetcher* const fetcher = context->GetFetcher()) {
    // EventSource::Connect(): a GET of text/event-stream, of request context
    // EVENT_SOURCE, in mode cors, with credentials as withCredentials says,
    // of cache mode no-store and with no preflight, which the Request Kind
    // gives, and the last event's ID, which the network service sends among
    // the lines that CORS takes no notice of.
    FetchRequestData request;
    request.method = "GET";
    request.url = url.spec();
    request.upgrade_if_insecure = upgrade_if_insecure;
    if (parser_ && !parser_->LastEventId().empty()) {
      request.headers =
          base::StrCat({kLastEventIdHeader, ": ",
                        base::UTF16ToUTF8(parser_->LastEventId()), "\n"});
    }
    request.credentials = with_credentials_ ? FetchCredentialsMode::kInclude
                                            : FetchCredentialsMode::kSameOrigin;
    request.referrer_policy = context->GetReferrerPolicy();
    request.destination = FetchDestination::kEventSource;
    // Blink's ResourceFetcher names no initiator, which the Performance
    // Timeline gives as "other".
    request.initiator_type = u"other";
    fetcher->Fetch(std::move(request), std::move(client));
  } else {
    // A context with no fetcher sends nothing, as a detached frame's.
    loading_ = false;
  }
  starting_ = false;
}

void EventSource::NetworkRequestEnded() {
  loading_ = false;
  controller_ = nullptr;
  if (state_ != kClosed) {
    ScheduleReconnect();
  }
}

void EventSource::ScheduleReconnect() {
  state_ = kConnecting;
  StartConnectTimer(reconnect_delay_);
  DispatchSimpleEvent(u"error");
}

void EventSource::StartConnectTimer(uint64_t delay_ms) {
  const uint64_t timer = ++timer_number_;
  if (!GetExecutionContext()) {
    return;
  }
  // Blink's HeapTaskRunnerTimer, on the remote event task source, whose time
  // is a TimeDelta of the milliseconds, and which close() stops.
  EventLoop* const event_loop = EventLoop::Get();
  CHECK(event_loop);
  connect_timer_.SetTaskRunner(event_loop->TaskRunner(TaskType::kRemoteEvent));
  const base::TimeDelta delay = base::Milliseconds(delay_ms);
  connect_timer_.Start(
      FROM_HERE, delay,
      base::BindOnce(
          [](cppgc::WeakPersistent<EventSource> source, uint64_t timer,
             bool delayed) {
            if (!source) {
              return;
            }
            base::OnceClosure fire = base::BindOnce(
                [](cppgc::WeakPersistent<EventSource> source, uint64_t timer) {
                  if (source) {
                    source->ConnectTimerFired(timer);
                  }
                },
                source, timer);
            // While the back/forward cache keeps the window, the timer's task
            // waits, as one of Blink's frozen frame does, and runs once the
            // window has come back.
            ExecutionContext* const context = source->GetExecutionContext();
            if (context && context->IsInBackForwardCache()) {
              context->HoldTask(TaskType::kRemoteEvent, std::move(fire),
                                delayed);
              return;
            }
            RunInContext(context, [&] { std::move(fire).Run(); });
          },
          cppgc::WeakPersistent<EventSource>(this), timer,
          /*delayed=*/delay.is_positive()));
}

void EventSource::ConnectTimerFired(uint64_t timer) {
  if (timer != timer_number_ || state_ != kConnecting || loading_) {
    return;
  }
  Connect();
}

void EventSource::Close() {
  if (state_ == kClosed) {
    return;
  }
  if (parser_) {
    parser_->Stop();
  }
  // Stops trying to reconnect, for close() and for the context's end.
  ++timer_number_;
  connect_timer_.Stop();
  state_ = kClosed;
  keep_alive_.Clear();
  StopObservingContext();
  if (loading_) {
    CancelRequest();
  }
}

void EventSource::CancelRequest() {
  FetchController* const controller = controller_;
  controller_ = nullptr;
  // The request's client is let go, and the cancellation is heard of at
  // once, as ThreadableLoader::Cancel() fails the request.
  ++request_number_;
  if (controller) {
    controller->Cancel();
  }
  EndRequest(kAborted);
}

void EventSource::DidReceiveResponse(const FetchResponseHead& head) {
  // ThreadableLoader::ResponseReceived(): a response with Cache-Control:
  // no-store keeps a no-store page of the context out of the back/forward
  // cache.
  if (CacheControlContainsNoStore(HeaderField(head.headers, "cache-control"))) {
    GetExecutionContext()->DidReceiveNoStoreForScriptRequest();
  }
  current_url_ = GURL(head.url);
  event_stream_security_origin_ =
      PublicUrlManager::OriginOf(current_url_, GetExecutionContext());
  event_stream_origin_ =
      base::UTF8ToUTF16(event_stream_security_origin_.Serialize());
  const MimeTypeAndCharset content_type =
      GetMimeTypeAndCharset(HeaderField(head.headers, "content-type"));
  const std::string mime_type = FromUtf8(content_type.mime_type);
  const std::string charset = FromUtf8(content_type.charset);
  const bool mime_type_is_valid = mime_type == kEventStreamMimeType;
  bool response_is_valid = head.status == 200 && mime_type_is_valid;
  if (response_is_valid) {
    // A charset, if any, may be UTF-8 alone, in any case.
    response_is_valid =
        charset.empty() || base::EqualsCaseInsensitiveASCII(charset, "UTF-8");
    if (!response_is_valid) {
      GetExecutionContext()->AddConsoleMessage(
          ConsoleLevel::kError,
          base::StrCat({"EventSource's response has a charset (\"", charset,
                        "\") that is not UTF-8. Aborting the connection."}));
    }
  } else if (head.status == 200 && !mime_type_is_valid) {
    // Only a 200 of another MIME type is worth a message.
    GetExecutionContext()->AddConsoleMessage(
        ConsoleLevel::kError,
        base::StrCat({"EventSource's response has a MIME type (\"", mime_type,
                      "\") that is not \"text/event-stream\". Aborting the "
                      "connection."}));
  }
  if (!response_is_valid) {
    CancelRequest();
    return;
  }
  state_ = kOpen;
  // The new parser takes over the last event ID.
  const std::u16string last_event_id =
      parser_ ? parser_->LastEventId() : std::u16string();
  parser_ = std::make_unique<EventSourceParser>(last_event_id, *this);
  DispatchSimpleEvent(u"open");
}

void EventSource::DidReceiveData(std::string_view bytes) {
  if (parser_ && state_ == kOpen) {
    parser_->AddBytes(bytes);
  }
}

void EventSource::EndRequest(int net_error) {
  if (net_error == 0) {
    NetworkRequestEnded();
    return;
  }
  if (net_error == kAborted && state_ == kClosed) {
    NetworkRequestEnded();
    return;
  }
  // An access check that failed, that of Local Network Access too, a redirect
  // that the document may not make, or a cancellation for a reason of the
  // document's, such as window.stop(), ends it for good.
  if (net_error == kFailed || net_error == kBlockedByClient ||
      net_error == kAborted || network::IsLocalNetworkAccessError(net_error)) {
    AbortConnectionAttempt();
    return;
  }
  NetworkRequestEnded();
}

void EventSource::OnMessageEvent(const std::u16string& type,
                                 const std::u16string& data,
                                 const std::u16string& last_event_id) {
  v8::Isolate* const isolate = v8::Isolate::GetCurrent();
  const v8::HandleScope handle_scope(isolate);
  bindings::MessageEventInit init;
  auto* const event = bindings::MakeGarbageCollected<MessageEvent>(type, init);
  event->InitMessageEvent(type, /*bubbles=*/false, /*cancelable=*/false,
                          bindings::ToV8String(isolate, data),
                          event_stream_origin_, last_event_id,
                          /*source=*/nullptr, /*ports=*/{});
  // Blink's initMessageEvent() of the SecurityOrigin, which keeps it for
  // Origin.from(), where a script's call of it with a string does not.
  event->SetSenderOrigin(event_stream_security_origin_);
  event->SetTrusted(true);
  DispatchInOwnRealm(event);
}

void EventSource::OnReconnectionTimeSet(uint64_t reconnection_time) {
  reconnect_delay_ = reconnection_time;
}

void EventSource::AbortConnectionAttempt() {
  state_ = kClosed;
  keep_alive_.Clear();
  StopObservingContext();
  NetworkRequestEnded();
  DispatchSimpleEvent(u"error");
}

void EventSource::DispatchSimpleEvent(const std::u16string& type) {
  bindings::EventInit init;
  Event* const event = Event::Create(type, init);
  event->SetTrusted(true);
  DispatchInOwnRealm(event);
}

void EventSource::DispatchInOwnRealm(Event* event) {
  // The HTML Standard fires them in the EventSource's relevant realm, where
  // the event gets its wrapper before any listener of another realm runs,
  // which would make it in its own.
  v8::Isolate* const isolate = v8::Isolate::GetCurrent();
  const v8::HandleScope handle_scope(isolate);
  v8::Local<v8::Context> context;
  if (ToV8(isolate)->GetCreationContext(isolate).ToLocal(&context)) {
    const v8::Context::Scope context_scope(context);
    event->ToV8(isolate);
  }
  DispatchEvent(event);
}

void EventSource::ContextDestroyed() {
  Close();
}

void EventSource::StopObservingContext() {
  if (ExecutionContext* const context = GetExecutionContext();
      context && context_destroyed_callback_) {
    context->RemoveContextDestroyedCallback(context_destroyed_callback_);
  }
  context_destroyed_callback_ = 0;
}

}  // namespace mitto
