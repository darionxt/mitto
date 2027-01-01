// Copyright (C) 2001 Peter Kelly (pmk@post.com)
// Copyright (C) 2001 Tobias Anton (anton@stud.fbi.fh-darmstadt.de)
// Copyright (C) 2006 Samuel Weinig (sam.weinig@gmail.com)
// Copyright (C) 2003, 2005, 2006, 2008 Apple Inc. All rights reserved.
// Copyright (C) 2003, 2004, 2005, 2006, 2007, 2008 Apple Inc. All rights
// reserved.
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

#include "mitto/dom/event.h"

#include "mitto/bindings/per_isolate_data.h"
#include "mitto/bindings/runtime_feature_set.h"
#include "mitto/bindings/runtime_features.h"
#include "mitto/bindings/v8_event.h"
#include "mitto/dom/css_pseudo_element.h"
#include "mitto/dom/document.h"
#include "mitto/dom/element.h"
#include "mitto/dom/event_dispatcher.h"
#include "mitto/dom/event_path.h"
#include "mitto/dom/event_target.h"
#include "mitto/dom/execution_context.h"
#include "mitto/dom/node.h"
#include "mitto/dom/performance.h"
#include "mitto/dom/pseudo_element.h"
#include "mitto/dom/svg_element.h"
#include "mitto/dom/window.h"
#include "v8/include/v8-isolate.h"

namespace mitto {

EventTarget* Event::ReferenceSource() const {
  return nullptr;
}

EventTarget* Event::RelatedTarget() const {
  return reference_related_target_taken_ ? reference_related_target_.Get()
                                         : ReferenceSource();
}

void Event::SetRelatedTarget(EventTarget* target) {
  reference_related_target_taken_ = true;
  reference_related_target_ = target;
}

DispatchEventResult Event::DispatchEvent(EventDispatcher& dispatcher) {
  if (EventTarget* const related_target = RelatedTarget()) {
    GetEventPath()->AdjustForReferenceTarget(dispatcher.GetNode(),
                                             related_target);
  }
  return dispatcher.Dispatch();
}

Node* Event::Retarget(Node* node) const {
  if (!node) {
    return nullptr;
  }
  if (current_target_) {
    if (Node* const current = current_target_->ToNode()) {
      return &EventPath::Retarget(EventPath::TreeScopeRootOf(*current), *node);
    }
  }
  return &EventPath::Retarget(node->GetDocument(), *node);
}

// static
Event* Event::Create(const std::u16string& type,
                     const bindings::EventInit& init) {
  return bindings::MakeGarbageCollected<Event>(type, init);
}

Event::Event(const std::u16string& type, const bindings::EventInit& init)
    : type_(type),
      bubbles_(init.bubbles),
      cancelable_(init.cancelable),
      composed_(init.composed),
      created_(base::TimeTicks::Now()) {}

const bindings::WrapperTypeInfo* Event::GetWrapperTypeInfo() const {
  return &bindings::V8Event::kWrapperTypeInfo;
}

void Event::Trace(cppgc::Visitor* visitor) const {
  bindings::ScriptWrappable::Trace(visitor);
  visitor->Trace(target_);
  visitor->Trace(current_target_);
  visitor->Trace(pseudo_element_target_);
  visitor->Trace(underlying_event_);
  visitor->Trace(event_path_);
  visitor->Trace(reference_related_target_);
}

EventTarget* Event::Target() const {
  return target_.Get();
}

EventTarget* Event::CurrentTarget() const {
  // A listener at an element that a <use> shows runs at the copy in its shadow
  // tree too, and hears of the element itself.
  Node* const node = current_target_ ? current_target_->ToNode() : nullptr;
  if (IsSVGElement(node)) {
    if (SVGElement* const element =
            static_cast<const SVGElement*>(node)->CorrespondingElement()) {
      return element;
    }
  }
  return current_target_.Get();
}

HeapValueVector<cppgc::Member<EventTarget>> Event::ComposedPath() const {
  // Blink's Event::composedPath(): nothing before or after a dispatch.
  if (!current_target_) {
    return {};
  }
  // At a node, the path as the node's tree sees it.
  if (Node* const node = current_target_->ToNode()) {
    if (event_path_) {
      for (size_t i = 0; i < event_path_->size(); ++i) {
        const NodeEventContext& context = event_path_->at(i);
        if (&context.GetNode() == node) {
          return context.GetTreeScopeEventContext().ComposedPath(*event_path_);
        }
      }
    }
    return {};
  }
  // At the window, the path of the tree of the path's topmost node.
  Window* const window = current_target_->ToWindow();
  if (window && event_path_ && !event_path_->IsEmpty()) {
    return event_path_->TopNodeEventContext()
        .GetTreeScopeEventContext()
        .ComposedPath(*event_path_);
  }
  // At a target that is neither a node nor a window, the target while it
  // dispatches the event. Without ComposedPathReturnTargetBeingDispatched,
  // which is on for stable, Blink gives one only to a window.
  const bool return_target =
      bindings::PerIsolateData::From(v8::Isolate::GetCurrent())
              ->features()
              .IsEnabled(bindings::RuntimeFeature::
                             kComposedPathReturnTargetBeingDispatched)
          ? IsBeingDispatched()
          : window != nullptr;
  if (!return_target) {
    return {};
  }
  HeapValueVector<cppgc::Member<EventTarget>> path;
  path.push_back(current_target_);
  return path;
}

void Event::StopImmediatePropagation() {
  stop_propagation_ = true;
  stop_immediate_propagation_ = true;
}

void Event::PreventDefault() {
  if (handling_passive_ != PassiveMode::kNotPassive &&
      handling_passive_ != PassiveMode::kNotPassiveDefault) {
    // Blink says so only for a listener that a page made passive, and only
    // where the dispatch has a window, which one through a document has.
    Window* const window =
        event_path_ && event_path_->HasWindowEventContext()
            ? event_path_->GetWindowEventContext().GetWindow()
            : nullptr;
    if (window && handling_passive_ == PassiveMode::kPassive) {
      window->AddConsoleMessage(
          ConsoleLevel::kError,
          "Unable to preventDefault inside passive event listener "
          "invocation.");
    }
    return;
  }
  if (cancelable_) {
    canceled_ = true;
  }
}

double Event::TimeStamp() const {
  // Blink's Event::timeStamp(): the time it was made, from the time origin of
  // the event's relevant realm, whose ScriptState the getter is called with,
  // through that realm's performance timeline's clamp, so that it falls
  // between two calls of performance.now() around its making. A frame's event
  // read with another frame's getter counts from its own frame's time origin.
  const ExecutionContext& context = ExecutionContext::OfReceiver();
  return Performance::MonotonicTimeToDOMHighResTimeStamp(
      context.TimeOrigin(), created_, context.CrossOriginIsolatedCapability());
}

void Event::InitEvent(const std::u16string& type,
                      bool bubbles,
                      bool cancelable) {
  if (IsBeingDispatched()) {
    return;
  }
  was_initialized_ = true;
  stop_propagation_ = false;
  stop_immediate_propagation_ = false;
  canceled_ = false;
  trusted_ = false;
  type_ = type;
  bubbles_ = bubbles;
  cancelable_ = cancelable;
}

void Event::SetLegacyReturnValue(bool value) {
  if (!value) {
    PreventDefault();
  }
}

void Event::SetCancelBubble(bool value) {
  if (value) {
    stop_propagation_ = true;
  }
}

bool Event::IsUIEvent() const {
  return false;
}

bool Event::IsKeyboardEvent() const {
  return false;
}

bool Event::IsTextEvent() const {
  return false;
}

bool Event::IsInputEvent() const {
  return false;
}

bool Event::IsPointerEvent() const {
  return false;
}

bool Event::IsMouseEvent() const {
  return false;
}

bool Event::IsDragEvent() const {
  return false;
}

bool Event::IsCompositionEvent() const {
  return false;
}

bool Event::IsErrorEvent() const {
  return false;
}

bool Event::IsBeforeUnloadEvent() const {
  return false;
}

void Event::SetTarget(EventTarget* target) {
  if (target_ == target) {
    return;
  }
  target_ = target;
  if (target_) {
    ReceivedTarget();
  }
}

void Event::SetCurrentTarget(EventTarget* target) {
  current_target_ = target;
}

CSSPseudoElement* Event::PseudoTarget() const {
  if (!pseudo_element_target_ || !current_target_) {
    return nullptr;
  }

  // Boundary events like mouseover/mouseout/pointerover/pointerout and
  // related enter/leave events do not currently define a pseudoTarget.
  // Return null for those event types.
  if (IsMouseEvent() || IsPointerEvent()) {
    if (type_ == u"mouseover" || type_ == u"mouseout" ||
        type_ == u"mouseenter" || type_ == u"mouseleave" ||
        type_ == u"pointerover" || type_ == u"pointerout" ||
        type_ == u"pointerenter" || type_ == u"pointerleave") {
      return nullptr;
    }
  }

  Element* const originating_element = pseudo_element_target_->Element();
  return Retarget(originating_element) == originating_element
             ? pseudo_element_target_.Get()
             : nullptr;
}

void Event::SetPseudoElementTarget(PseudoElement& pseudo_element_target) {
  pseudo_element_target_ = CSSPseudoElement::From(pseudo_element_target);
}

bool Event::IsFullyTrusted() const {
  for (const Event* event = this; event; event = event->UnderlyingEvent()) {
    if (!event->IsTrusted()) {
      return false;
    }
  }
  return true;
}

void Event::SetUnderlyingEvent(const Event* event) {
  // No cycle, as in Blink.
  for (const Event* underlying = event; underlying;
       underlying = underlying->UnderlyingEvent()) {
    if (underlying == this) {
      return;
    }
  }
  underlying_event_ = event;
}

void Event::InitEventPath(Node& node) {
  if (copy_event_path_from_underlying_event_ && underlying_event_ &&
      underlying_event_->GetEventPath()) {
    event_path_ = underlying_event_->GetEventPath();
    return;
  }
  event_path_ = bindings::MakeGarbageCollected<EventPath>(node, this);
}

}  // namespace mitto
