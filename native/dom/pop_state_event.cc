// Copyright (C) 2009 Apple Inc. All Rights Reserved.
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
// THIS SOFTWARE IS PROVIDED BY APPLE, INC. ``AS IS'' AND ANY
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

#include "mitto/dom/pop_state_event.h"

#include <utility>

#include "mitto/bindings/v8_pop_state_event.h"
#include "mitto/dom/history.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-primitive.h"

namespace mitto {

// static
PopStateEvent* PopStateEvent::Create(const std::u16string& type,
                                     const bindings::PopStateEventInit& init) {
  return bindings::MakeGarbageCollected<PopStateEvent>(type, init);
}

// static
PopStateEvent* PopStateEvent::CreateForHistory(
    scoped_refptr<const SharedSerializedScriptValue> state,
    History* history) {
  PopStateEvent* const event =
      bindings::MakeGarbageCollected<PopStateEvent>(std::move(state), history);
  event->SetTrusted(true);
  return event;
}

PopStateEvent::PopStateEvent(const std::u16string& type,
                             const bindings::PopStateEventInit& init)
    : Event(type, init),
      state_(v8::Isolate::GetCurrent(), init.state),
      has_ua_visual_transition_(init.has_ua_visual_transition) {}

PopStateEvent::PopStateEvent(
    scoped_refptr<const SharedSerializedScriptValue> state,
    History* history)
    : Event(u"popstate", bindings::EventInit()),
      serialized_state_(std::move(state)),
      history_(history),
      has_ua_visual_transition_(false) {}

PopStateEvent::~PopStateEvent() = default;

const bindings::WrapperTypeInfo* PopStateEvent::GetWrapperTypeInfo() const {
  return &bindings::V8PopStateEvent::kWrapperTypeInfo;
}

void PopStateEvent::Trace(cppgc::Visitor* visitor) const {
  Event::Trace(visitor);
  visitor->Trace(state_);
  visitor->Trace(history_);
}

v8::Local<v8::Value> PopStateEvent::State(
    bindings::ExceptionState& exception_state) {
  v8::Isolate* const isolate = v8::Isolate::GetCurrent();
  if (!state_.IsEmpty()) {
    return state_.Get(isolate);
  }
  v8::Local<v8::Value> state;
  if (history_ && history_->IsSameAsCurrentState(serialized_state_.get())) {
    state = history_->StateHelper(exception_state);
  } else if (serialized_state_) {
    state = serialized_state_->data.Deserialize(isolate);
  } else {
    state = v8::Null(isolate);
  }
  state_.Reset(isolate, state);
  return state;
}

}  // namespace mitto
