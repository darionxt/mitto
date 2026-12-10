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
//
// The HTML standard's PopStateEvent, which a window gets when its history
// moves, with the entry's state, and a page makes with a state of its own.
//
// Upstream: third_party/blink/renderer/core/events/pop_state_event.h
// Upstream: third_party/blink/renderer/core/events/pop_state_event.cc

#ifndef MITTO_DOM_POP_STATE_EVENT_H_
#define MITTO_DOM_POP_STATE_EVENT_H_

#include <memory>
#include <string>

#include "mitto/bindings/dictionaries.h"
#include "mitto/bindings/exception_state.h"
#include "mitto/dom/event.h"
#include "mitto/dom/serialized_script_value.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"
#include "v8/include/v8-local-handle.h"
#include "v8/include/v8-traced-handle.h"
#include "v8/include/v8-value.h"

namespace mitto {

class History;

class PopStateEvent final : public Event {
 public:
  static PopStateEvent* Create(const std::u16string& type,
                               const bindings::PopStateEventInit& init);
  // The trusted popstate of `history`'s window, with `state`, none for null:
  // it does not bubble and cannot be canceled.
  static PopStateEvent* CreateForHistory(
      scoped_refptr<const SharedSerializedScriptValue> state,
      History* history);

  PopStateEvent(const std::u16string& type,
                const bindings::PopStateEventInit& init);
  PopStateEvent(scoped_refptr<const SharedSerializedScriptValue> state,
                History* history);
  ~PopStateEvent() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
  void Trace(cppgc::Visitor* visitor) const override;

  // The members of the interface. The state of an event that history fires
  // is what history.state gives while the entry keeps that state, and its
  // own copy otherwise, read once, as Blink caches it.
  v8::Local<v8::Value> State(bindings::ExceptionState& exception_state);
  bool HasUAVisualTransition() const { return has_ua_visual_transition_; }

 private:
  // A page's own event's state, and then the one that history's has given.
  v8::TracedReference<v8::Value> state_;
  scoped_refptr<const SharedSerializedScriptValue> serialized_state_;
  cppgc::Member<History> history_;
  const bool has_ua_visual_transition_;
};

}  // namespace mitto

#endif  // MITTO_DOM_POP_STATE_EVENT_H_
