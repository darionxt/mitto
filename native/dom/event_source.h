// Copyright (C) 2009, 2012 Ericsson AB. All rights reserved.
// Copyright (C) 2010 Apple Inc. All rights reserved.
// Copyright (C) 2011, Code Aurora Forum. All rights reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions
// are met:
//
// 1. Redistributions of source code must retain the above copyright
//    notice, this list of conditions and the following disclaimer.
// 2. Redistributions in binary form must reproduce the above copyright
//    notice, this list of conditions and the following disclaimer
//    in the documentation and/or other materials provided with the
//    distribution.
// 3. Neither the name of Ericsson nor the names of its contributors
//    may be used to endorse or promote products derived from this
//    software without specific prior written permission.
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

// The HTML Standard's EventSource, as Blink's: a GET of an event stream
// through the Session that loaded the document, or the worker's, of the
// Request Kind event_source, in mode cors, whose events it dispatches as the
// stream brings them, and which connects again, after the reconnection time,
// when the stream ends or fails on the network, saying the last event's ID.
// A response that is no event stream, or that CORS blocks, ends it.
//
// Upstream: third_party/blink/renderer/modules/eventsource/event_source.h
// Upstream: third_party/blink/renderer/modules/eventsource/event_source.cc

#ifndef MITTO_DOM_EVENT_SOURCE_H_
#define MITTO_DOM_EVENT_SOURCE_H_

#include <stdint.h>

#include <memory>
#include <string>
#include <string_view>

#include "base/memory/raw_ptr.h"
#include "base/timer/timer.h"
#include "mitto/dom/event_source_parser.h"
#include "mitto/dom/event_target.h"
#include "url/gurl.h"
#include "url/origin.h"
#include "v8/include/cppgc/macros.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/persistent.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

namespace bindings {
class ExceptionState;
struct EventSourceInit;
}  // namespace bindings

class Event;
class ExecutionContext;
class FetchController;
struct FetchResponseHead;

class EventSource final : public EventTarget, public EventSourceParser::Client {
 public:
  enum State : uint16_t {
    kConnecting = 0,
    kOpen = 1,
    kClosed = 2,
  };

  // The reconnection time until the stream sets one, in milliseconds.
  static constexpr uint64_t kDefaultReconnectDelay = 3000;

  // `new EventSource(url, init)`, of the current context, which connects from
  // a task.
  static EventSource* Create(const std::u16string& url,
                             const bindings::EventSourceInit& init,
                             bindings::ExceptionState& exception_state);

  EventSource(ExecutionContext* context,
              const GURL& url,
              bool with_credentials);
  ~EventSource() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
  void Trace(cppgc::Visitor* visitor) const override;

  // The members of the interface.
  std::u16string Url() const;
  bool WithCredentials() const { return with_credentials_; }
  uint16_t ReadyState() const { return state_; }
  void Close();

  // EventSourceParser::Client's.
  void OnMessageEvent(const std::u16string& type,
                      const std::u16string& data,
                      const std::u16string& last_event_id) override;
  void OnReconnectionTimeSet(uint64_t reconnection_time) override;

 private:
  class RequestClient;

  // What the open request hears, as Blink's ThreadableLoaderClient does, in
  // the context: its response, its body, and its end, 0 when all of the body
  // has come, as DidFinishLoading(), or a net error, as DidFail().
  void DidReceiveResponse(const FetchResponseHead& head);
  void DidReceiveData(std::string_view bytes);
  void EndRequest(int net_error);

  void ScheduleInitialConnect();
  void Connect();
  // The request has ended: connects again, unless closed.
  void NetworkRequestEnded();
  void ScheduleReconnect();
  // Ends the attempt for good, with an error event.
  void AbortConnectionAttempt();
  // Cancels the open request, which then fails as cancelled, as Blink's
  // ThreadableLoader::Cancel() makes it.
  void CancelRequest();
  void StartConnectTimer(uint64_t delay_ms);
  void ConnectTimerFired(uint64_t timer);
  void ContextDestroyed();
  // It no longer hears of the context's end, once closed.
  void StopObservingContext();
  // Dispatches a trusted event of `type` that neither bubbles nor can be
  // canceled, as Blink's Event::Create() makes it.
  void DispatchSimpleEvent(const std::u16string& type);
  // Dispatches `event`, whose wrapper is of the EventSource's realm.
  void DispatchInOwnRealm(Event* event);

  ExecutionContext* GetExecutionContext() const { return context_.Get(); }

  cppgc::WeakMember<ExecutionContext> context_;
  const GURL url_;
  // Where the last response came from, after its redirects, which the next
  // connection goes to.
  GURL current_url_;
  const bool with_credentials_;
  State state_ = kConnecting;
  uint64_t reconnect_delay_ = kDefaultReconnectDelay;
  std::unique_ptr<EventSourceParser> parser_;
  // The origin of the last response's URL, its events' origin, as
  // SecurityOrigin::Create() gives it, and serialized.
  url::Origin event_stream_security_origin_;
  std::u16string event_stream_origin_;
  // Whether a request runs, as Blink's loader_ is set, and what it can be
  // told, once it has started.
  bool loading_ = false;
  raw_ptr<FetchController> controller_ = nullptr;
  // Whether the request is being handed to the Fetcher.
  bool starting_ = false;
  // The number of the request that runs, which its client names, so that a
  // request that has been let go is heard of no more.
  uint64_t request_number_ = 0;
  // The number of the connect timer that runs, or of the last one, which a
  // later timer and close() move on, so that it does nothing.
  uint64_t timer_number_ = 0;
  base::OneShotTimer connect_timer_;
  uint64_t context_destroyed_callback_ = 0;
  // HasPendingActivity(): until it is closed.
  CPPGC_PLUGIN_IGNORE("Close() clears it, once the context goes at the latest.")
  cppgc::Persistent<EventSource> keep_alive_;
};

}  // namespace mitto

#endif  // MITTO_DOM_EVENT_SOURCE_H_
