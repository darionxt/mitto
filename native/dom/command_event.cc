// Copyright 2022 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/events/command_event.cc

#include "mitto/dom/command_event.h"

#include "mitto/bindings/script_wrappable.h"
#include "mitto/bindings/v8_command_event.h"
#include "mitto/dom/element.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

// static
CommandEvent* CommandEvent::Create(const std::u16string& type,
                                   const bindings::CommandEventInit& init) {
  return bindings::MakeGarbageCollected<CommandEvent>(type, init);
}

CommandEvent::CommandEvent(const std::u16string& type,
                           const bindings::CommandEventInit& init)
    : Event(type, init), source_(init.source), command_(init.command) {}

CommandEvent::~CommandEvent() = default;

const bindings::WrapperTypeInfo* CommandEvent::GetWrapperTypeInfo() const {
  return &bindings::V8CommandEvent::kWrapperTypeInfo;
}

Element* CommandEvent::Source() const {
  // A shadow root's host, or the source itself: an element either way.
  return static_cast<Element*>(Retarget(source_.Get()));
}

EventTarget* CommandEvent::ReferenceSource() const {
  return source_.Get();
}

void CommandEvent::Trace(cppgc::Visitor* visitor) const {
  Event::Trace(visitor);
  visitor->Trace(source_);
}

}  // namespace mitto
