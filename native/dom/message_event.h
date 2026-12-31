// Copyright (C) 2007 Henry Mason (hmason@mac.com)
// Copyright (C) 2003, 2004, 2005, 2006, 2007, 2008 Apple Inc. All rights
// reserved.
// Copyright (C) 2003, 2005, 2006, 2007, 2008 Apple Inc. All rights reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions
// are met:
// 1. Redistributions of source code must retain the above copyright
//    notice, this list of conditions and the following disclaimer.
// 2. Redistributions in binary form must reproduce the above copyright
//    notice, this list of conditions and the following disclaimer in the
//    documentation and/or other materials provided with the distribution.
//
// THIS SOFTWARE IS PROVIDED BY APPLE COMPUTER, INC. ``AS IS'' AND ANY
// EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
// IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
// PURPOSE ARE DISCLAIMED.  IN NO EVENT SHALL APPLE COMPUTER, INC. OR
// CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL,
// EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO,
// PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR
// PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY
// OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
//
// The HTML Standard's MessageEvent, which window.postMessage(), MessagePort and
// BroadcastChannel fire, and which a page may make of its own. A message's
// data is deserialized the first time a page reads it, and the same value
// comes back after, as Blink's [CachedAttribute] keeps it, and so is its
// frozen array of ports.
//
// Upstream: third_party/blink/renderer/core/events/message_event.h
// Upstream: third_party/blink/renderer/core/events/message_event.cc

#ifndef MITTO_DOM_MESSAGE_EVENT_H_
#define MITTO_DOM_MESSAGE_EVENT_H_

#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "mitto/bindings/dictionaries.h"
#include "mitto/dom/event.h"
#include "mitto/dom/heap_vector.h"
#include "mitto/dom/serialized_script_value.h"
#include "url/origin.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"
#include "v8/include/v8-forward.h"
#include "v8/include/v8-traced-handle.h"

namespace mitto {

namespace bindings {
class ExceptionState;
}  // namespace bindings

class EventTarget;
class MessagePort;
class RemoteWindow;
class UserActivation;

class MessageEvent final : public Event {
 public:
  // `new MessageEvent(type, init)`, or null after throwing a TypeError for a
  // source that is neither a window nor a port.
  static MessageEvent* Create(const std::u16string& type,
                              const bindings::MessageEventInit& init,
                              bindings::ExceptionState& exception_state);
  // The message event of a message, which neither bubbles nor can be
  // canceled: `origin` is the sender's, serialized, none for a port's.
  static MessageEvent* CreateForMessage(SerializedScriptValue data,
                                        std::optional<std::u16string> origin,
                                        EventTarget* source,
                                        const std::vector<MessagePort*>& ports,
                                        mitto::UserActivation* user_activation);
  // The messageerror event of a message that cannot be read where it came.
  static MessageEvent* CreateError(std::optional<std::u16string> origin,
                                   EventTarget* source = nullptr);

  MessageEvent(const std::u16string& type,
               const bindings::MessageEventInit& init);
  MessageEvent(const std::u16string& type,
               std::optional<SerializedScriptValue> data,
               std::optional<std::u16string> origin,
               EventTarget* source,
               const std::vector<MessagePort*>& ports,
               mitto::UserActivation* user_activation);
  ~MessageEvent() override;

  // A source that is a window of another process than the event's: its frame's
  // in the event's.
  void SetRemoteSource(RemoteWindow* window);
  // The sender's origin, which Origin.from() gives, as Blink's
  // GetSecurityOrigin() for an event that a message made: a window's, the
  // receiving context's for a BroadcastChannel's, and the last response's for
  // an EventSource's. None for a port's or a worker's message, or once a
  // script has initialized the event, whose origin is then but a string.
  void SetSenderOrigin(url::Origin origin) {
    sender_origin_ = std::move(origin);
  }
  const std::optional<url::Origin>& SenderOrigin() const {
    return sender_origin_;
  }

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
  void Trace(cppgc::Visitor* visitor) const override;

  // The members of the interface.
  v8::Local<v8::Value> Data();
  std::u16string OriginForBindings() const { return origin_; }
  std::u16string LastEventId() const { return last_event_id_; }
  // Null for a window that its frame has left for another, whose WindowProxy
  // is the other's: for one of another process, once the frame has shown a
  // document of the event's. A removed frame's window stays the source, as in
  // Chrome.
  EventTarget* Source() const;
  v8::Local<v8::Value> Ports();
  mitto::UserActivation* UserActivation() const {
    return user_activation_.Get();
  }
  void InitMessageEvent(const std::u16string& type,
                        bool bubbles,
                        bool cancelable,
                        v8::Local<v8::Value> data,
                        const std::u16string& origin,
                        const std::u16string& last_event_id,
                        EventTarget* source,
                        const std::vector<MessagePort*>& ports);

 private:
  void SetPorts(const std::vector<MessagePort*>& ports);
  // A source that a script gives.
  void SetSource(EventTarget* source);

  // The data a page gave, empty for null, or a message's, which is read the
  // first time into `data_`.
  v8::TracedReference<v8::Value> data_;
  std::optional<SerializedScriptValue> serialized_data_;
  bool data_read_ = false;
  std::u16string origin_;
  std::optional<url::Origin> sender_origin_;
  std::u16string last_event_id_;
  cppgc::Member<EventTarget> source_;
  cppgc::Member<RemoteWindow> remote_source_;
  HeapVector<MessagePort> ports_;
  v8::TracedReference<v8::Array> ports_array_;
  cppgc::Member<mitto::UserActivation> user_activation_;
};

}  // namespace mitto

#endif  // MITTO_DOM_MESSAGE_EVENT_H_
