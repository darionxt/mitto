// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
//           (C) 2001 Dirk Mueller (mueller@kde.org)
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009, 2010, 2011 Apple Inc. All
// rights reserved.
// Copyright (C) 2008 Nokia Corporation and/or its subsidiary(-ies)
// Copyright (C) 2009 Torch Mobile Inc. All rights reserved.
// (http://www.torchmobile.com/)
// Copyright (C) 2011 Google Inc. All rights reserved.
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009, 2010 Apple Inc. All rights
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
//
// Copyright 2021 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/dom/event_dispatcher.h"

#include <algorithm>
#include <cmath>
#include <vector>

#include "base/check.h"
#include "base/no_destructor.h"
#include "mitto/bindings/interfaces_without_class.h"
#include "mitto/bindings/known_gap.h"
#include "mitto/bindings/per_isolate_data.h"
#include "mitto/bindings/runtime_feature_set.h"
#include "mitto/bindings/runtime_features.h"
#include "mitto/bindings/v8_conversions.h"
#include "mitto/dom/document.h"
#include "mitto/dom/event.h"
#include "mitto/dom/event_path.h"
#include "mitto/dom/node.h"
#include "mitto/dom/objects_behind.h"
#include "mitto/dom/window.h"
#include "v8/include/cppgc/persistent.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-object.h"
#include "v8/include/v8-primitive.h"

namespace mitto {

namespace {

// Blink's FindActivationTarget(): the target if it has activation behaviour,
// or else, for an event that bubbles, the nearest ancestor on the path that
// has one.
Node* FindActivationTarget(Node& node, const Event& event) {
  if (node.HasActivationBehavior()) {
    return &node;
  }
  if (!event.Bubbles()) {
    return nullptr;
  }
  const EventPath& path = *event.GetEventPath();
  for (size_t i = 1; i < path.size(); ++i) {
    Node& target = path.at(i).GetNode();
    if (target.HasActivationBehavior()) {
      return &target;
    }
  }
  return nullptr;
}

bool IsActivationFeatureOn(bindings::RuntimeFeature feature) {
  return bindings::PerIsolateData::From(v8::Isolate::GetCurrent())
      ->features()
      .IsEnabled(feature);
}

// The nodes in the middle of a simulated click, which get no other. Each is
// taken out again before its click returns, while the caller holds it.
std::vector<const Node*>& NodesDispatchingSimulatedClicks() {
  static base::NoDestructor<std::vector<const Node*>> nodes;
  return *nodes;
}

// Whether `event` is of the interface `info` or one that inherits from it.
bool IsEventOf(const Event& event, const bindings::WrapperTypeInfo& info) {
  for (const bindings::WrapperTypeInfo* type = event.GetWrapperTypeInfo(); type;
       type = type->parent) {
    if (type == &info) {
      return true;
    }
  }
  return false;
}

// Blink's FindEventWithKeyState(): `event` or the nearest event that it stands
// for, as its underlying event, that has the state of the modifier keys, a
// KeyboardEvent or a MouseEvent, or null.
Event* FindEventWithKeyState(Event* event) {
  // The chain keeps its events const, though reading their attributes may
  // make their wrappers.
  for (Event* e = event; e; e = const_cast<Event*>(e->UnderlyingEvent())) {
    if (IsEventOf(*e, bindings::V8KeyboardEvent::kWrapperTypeInfo) ||
        IsEventOf(*e, bindings::V8MouseEvent::kWrapperTypeInfo)) {
      return e;
    }
  }
  return nullptr;
}

// Blink's SimulatedEventUtil::CreateEvent() for a click: a PointerEvent
// "click" that bubbles, can be canceled and is composed, whose view is the
// window, with the pointer ID that Blink reserves for an event of no pointer,
// -1. Script's click() has no underlying event, no button or key down, and no
// person started it. One that the user agent fires for `underlying_event`, as
// a label does at its control, takes from it what Blink's
// PopulateSimulatedMouseEventInit() and CreateMouseOrPointerEvent() take: the
// modifier keys, and a mouse event's buttons, of the nearest event of the chain
// that has them, a mouse event's place, a pointer event's pointer and detail,
// its time stamp, and whether a person started it. Its sourceCapabilities stays
// null, as no InputDeviceCapabilities can be made yet.
Event* CreateSimulatedClick(Node& node, Event* underlying_event) {
  bindings::EventInit init;
  init.bubbles = true;
  init.cancelable = true;
  init.composed = true;
  Event* const event = CreateEventOfInterface(
      bindings::V8PointerEvent::kWrapperTypeInfo, u"click", init);
  v8::Isolate* const isolate = v8::Isolate::GetCurrent();
  const v8::Local<v8::Context> context = isolate->GetCurrentContext();
  // The attributes that PointerEvent's constructor would set from this
  // PointerEventInit, which are its own Known Gaps, read as what it set. Its
  // prototype is null, so that no page's Object.prototype takes part, as none
  // does in Blink's initializer.
  const v8::Local<v8::Object> dictionary =
      v8::Object::New(isolate, v8::Null(isolate), nullptr, nullptr, 0);
  const auto set = [&](const char* name, v8::Local<v8::Value> value) {
    return dictionary
        ->Set(context, v8::String::NewFromUtf8(isolate, name).ToLocalChecked(),
              value)
        .IsJust();
  };
  // What `source` set for its own attribute `name`, as its getter gives it.
  const auto copy = [&](Event& source, const char* name) {
    return set(name,
               bindings::EventOfInterfaceAttribute(isolate, source, name));
  };
  Window* const window = node.GetDocument().DefaultView();
  if (!set("view", window ? window->ToV8(isolate)
                          : v8::Null(isolate).As<v8::Value>()) ||
      !set("pointerId", v8::Integer::New(isolate, -1))) {
    return event;
  }
  if (underlying_event) {
    if (Event* const key_state = FindEventWithKeyState(underlying_event)) {
      for (const char* const name :
           {"ctrlKey", "shiftKey", "altKey", "metaKey"}) {
        if (!copy(*key_state, name)) {
          return event;
        }
      }
      // A MouseEvent keeps the buttons that it names among its modifiers,
      // from which WebInputEventModifiersToButtons() gives the five that it
      // knows.
      if (IsEventOf(*key_state, bindings::V8MouseEvent::kWrapperTypeInfo)) {
        const uint32_t buttons =
            bindings::EventOfInterfaceAttribute(isolate, *key_state, "buttons")
                ->Uint32Value(context)
                .FromMaybe(0);
        if (!set("buttons",
                 v8::Integer::NewFromUnsigned(isolate, buttons & 0x1f))) {
          return event;
        }
      }
    }
    if (IsEventOf(*underlying_event,
                  bindings::V8MouseEvent::kWrapperTypeInfo)) {
      // kRealOrIndistinguishable: the underlying event's client place too,
      // as Blink's MouseEvent getters give them, rounded down.
      for (const char* const name :
           {"screenX", "screenY", "clientX", "clientY"}) {
        const v8::Local<v8::Value> value = bindings::EventOfInterfaceAttribute(
            isolate, *underlying_event, name);
        const double number =
            value->IsNumber() ? value.As<v8::Number>()->Value() : 0;
        if (!set(name, v8::Number::New(isolate, std::floor(number)))) {
          return event;
        }
      }
    }
    if (IsEventOf(*underlying_event,
                  bindings::V8PointerEvent::kWrapperTypeInfo)) {
      for (const char* const name :
           {"pointerId", "pointerType", "isPrimary", "detail"}) {
        if (!copy(*underlying_event, name)) {
          return event;
        }
      }
    }
  }
  const v8::Local<v8::Value> wrapper = event->ToV8(isolate);
  if (wrapper->IsObject()) {
    bindings::InitializeEventOfInterface(
        isolate, wrapper.As<v8::Object>(),
        bindings::V8PointerEvent::kWrapperTypeInfo, dictionary);
  }
  if (underlying_event) {
    event->SetPlatformTimeStamp(underlying_event->PlatformTimeStamp());
    event->SetUnderlyingEvent(underlying_event);
    if (underlying_event->IsTrusted()) {
      event->SetTrusted(true);
      // PointerEvent has no class, so its isTrusted is a Known Gap's, which
      // gives what is stored for it.
      bindings::SetEventOfInterfaceAttribute(isolate, *event, "isTrusted",
                                             v8::True(isolate));
    }
  }
  return event;
}

}  // namespace

// static
DispatchEventResult EventDispatcher::DispatchEvent(Node& node, Event& event) {
  EventDispatcher dispatcher(node, event);
  // What the DispatchEvent() of Blink's event classes do first: each tree
  // sees the related target retargeted.
  switch (event.ShapesPathByRelatedTarget() ? event.GetRelatedTargetKind()
                                            : Event::RelatedTargetKind::kNone) {
    case Event::RelatedTargetKind::kNone:
      break;
    case Event::RelatedTargetKind::kRelatedTarget:
      event.GetEventPath()->AdjustForRelatedTarget(node, event.RelatedTarget());
      break;
    case Event::RelatedTargetKind::kReferenceTarget:
      event.GetEventPath()->AdjustForReferenceTarget(node,
                                                     event.RelatedTarget());
      break;
  }
  return dispatcher.Dispatch();
}

EventDispatcher::EventDispatcher(Node& node, Event& event)
    : node_(&node), event_(&event) {
  event_->InitEventPath(*node_);
}

EventDispatcher::~EventDispatcher() = default;

// static
void EventDispatcher::DispatchSimulatedClick(Node& node,
                                             Event* underlying_event) {
  if (node.IsDisabledFormControl()) {
    return;
  }
  std::vector<const Node*>& nodes = NodesDispatchingSimulatedClicks();
  if (std::find(nodes.begin(), nodes.end(), &node) != nodes.end()) {
    return;
  }
  nodes.push_back(&node);
  const cppgc::Persistent<Event> click(
      CreateSimulatedClick(node, underlying_event));
  EventDispatcher(node, *click).Dispatch();
  nodes.erase(std::find(nodes.begin(), nodes.end(), &node));
}

DispatchEventResult EventDispatcher::Dispatch() {
  // The DOM Standard's dispatch, in Blink's EventDispatcher::Dispatch().
  EventPath& path = *event_->GetEventPath();
  if (path.IsEmpty()) {
    return DispatchEventResult::kNotCanceled;
  }
  path.EnsureWindowEventContext();
  const bool is_click = event_->IsMouseEvent() && event_->Type() == u"click";
  // A click is the activation event, and Blink's textInput, which a Page
  // never fires.
  Node* const activation_target =
      is_click ? FindActivationTarget(*node_, *event_) : nullptr;
  event_->SetTarget(node_.Get());
  EventDispatchHandlingState* pre_dispatch_state = nullptr;
  if (DispatchEventLegacyPreActivationBehavior(
          activation_target, pre_dispatch_state) == Continuation::kContinue) {
    if (DispatchEventAtCapturing() == Continuation::kContinue) {
      DispatchEventAtBubbling();
    }
  }
  DispatchEventPostProcess(activation_target, pre_dispatch_state);
  return EventTarget::GetDispatchEventResult(*event_);
}

EventDispatcher::Continuation
EventDispatcher::DispatchEventLegacyPreActivationBehavior(
    Node* activation_target,
    EventDispatchHandlingState*& pre_dispatch_state) {
  if (activation_target) {
    pre_dispatch_state =
        activation_target->LegacyPreActivationBehavior(*event_);
  }
  return event_->GetEventPath()->IsEmpty() || event_->PropagationStopped()
             ? Continuation::kDone
             : Continuation::kContinue;
}

EventDispatcher::Continuation EventDispatcher::DispatchEventAtCapturing() {
  // The capturing listeners from the top down. At the target, the phase is
  // AT_TARGET and only its capturing listeners run. Blink skips the phase
  // when its document has no capturing listener at all, which changes
  // nothing that a page sees.
  event_->SetPhase(Event::Phase::kCapturing);
  const EventPath& path = *event_->GetEventPath();
  if (path.GetWindowEventContext().HandleLocalEvents(*event_) &&
      event_->PropagationStopped()) {
    return Continuation::kDone;
  }
  for (size_t i = path.size(); i > 0; --i) {
    const NodeEventContext& context = path.at(i - 1);
    if (context.CurrentTargetSameAsTarget()) {
      event_->SetPhase(Event::Phase::kAtTarget);
      event_->SetFireOnlyCaptureListenersAtTarget(true);
      context.HandleLocalEvents(*event_);
      event_->SetFireOnlyCaptureListenersAtTarget(false);
    } else {
      event_->SetPhase(Event::Phase::kCapturing);
      context.HandleLocalEvents(*event_);
    }
    if (event_->PropagationStopped()) {
      return Continuation::kDone;
    }
  }
  return Continuation::kContinue;
}

void EventDispatcher::DispatchEventAtBubbling() {
  // The other listeners from the target up: at the target, its listeners
  // that do not capture, and above it, for an event that bubbles, each
  // node's, then the window's.
  const EventPath& path = *event_->GetEventPath();
  for (size_t i = 0; i < path.size(); ++i) {
    const NodeEventContext& context = path.at(i);
    if (context.CurrentTargetSameAsTarget()) {
      event_->SetPhase(Event::Phase::kAtTarget);
      event_->SetFireOnlyNonCaptureListenersAtTarget(true);
      context.HandleLocalEvents(*event_);
      event_->SetFireOnlyNonCaptureListenersAtTarget(false);
    } else if (event_->Bubbles() && !event_->CancelBubble()) {
      event_->SetPhase(Event::Phase::kBubbling);
      context.HandleLocalEvents(*event_);
    } else {
      continue;
    }
    if (event_->PropagationStopped()) {
      return;
    }
  }
  if (event_->Bubbles() && !event_->CancelBubble()) {
    event_->SetPhase(Event::Phase::kBubbling);
    path.GetWindowEventContext().HandleLocalEvents(*event_);
  }
}

void EventDispatcher::DispatchEventPostProcess(
    Node* activation_target,
    EventDispatchHandlingState* pre_dispatch_state) {
  event_->SetTarget(node_.Get());
  event_->SetPhase(Event::Phase::kNone);
  event_->SetCurrentTarget(nullptr);
  event_->SetStopPropagation(false);
  event_->SetStopImmediatePropagation(false);

  const bool is_click = event_->IsMouseEvent() && event_->Type() == u"click";
  const bool clean_up_activation_behavior = IsActivationFeatureOn(
      bindings::RuntimeFeature::kCleanUpActivationBehavior);
  if (is_click) {
    // Listeners may have changed which nodes have activation behaviour, so
    // the target is found again, unless legacy-pre-activation behaviour ran,
    // whose activation behaviour has to commit or revert it.
    if (clean_up_activation_behavior && !pre_dispatch_state) {
      activation_target = FindActivationTarget(*node_, *event_);
    }
    if (activation_target) {
      activation_target->RunActivationBehaviorBeforeDOMActivate(
          *event_, pre_dispatch_state);
    }
  }

  // The DOM Events spec says that events dispatched by script, other than a
  // click, run no default handlers.
  const bool is_trusted_or_click = event_->IsTrusted() || is_click;
  if (!event_->DefaultPrevented() && !event_->DefaultHandled() &&
      is_trusted_or_click) {
    // Blink's: for each node of the path, in bubbling order, its default
    // event handler, then its activation behaviour if it is the activation
    // target or has activation behaviour, until the click is handled.
    const bool run_activation_behavior =
        clean_up_activation_behavior && is_click;
    auto is_handled = [this]() {
      return event_->DefaultHandled() || event_->DefaultPrevented();
    };
    auto run_activation_behavior_for = [&](Node& node) {
      if (!run_activation_behavior || is_handled()) {
        return;
      }
      if (&node == activation_target) {
        node.RunActivationBehavior(*event_, pre_dispatch_state);
        return;
      }
      if (!node.HasActivationBehavior()) {
        return;
      }
      node.RunActivationBehaviorBeforeDOMActivate(*event_, nullptr);
      if (!is_handled()) {
        node.RunActivationBehavior(*event_, nullptr);
      }
    };
    node_->DefaultEventHandler(*event_);
    run_activation_behavior_for(*node_);
    const EventPath& path = *event_->GetEventPath();
    if (!is_handled() && event_->Bubbles()) {
      for (size_t i = 1; i < path.size(); ++i) {
        Node& node = path.at(i).GetNode();
        node.DefaultEventHandler(*event_);
        run_activation_behavior_for(node);
        if (is_handled()) {
          break;
        }
      }
    }
  }

  // The DOM Standard's step 16: the target the window sees, which is null
  // for load, as Blink's WindowEventContext has none for it, and for a path
  // whose top is in a shadow tree, which also clears the related target.
  event_->SetTarget(event_->GetEventPath()->GetWindowEventContext().Target());
  if (!event_->Target()) {
    event_->SetRelatedTarget(nullptr);
  }
}

}  // namespace mitto
