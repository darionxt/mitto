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
//
// Copyright (C) 2013 Google Inc. All rights reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions are
// met:
//
//     * Redistributions of source code must retain the above copyright
// notice, this list of conditions and the following disclaimer.
//     * Neither the name of Google Inc. nor the names of its
// contributors may be used to endorse or promote products derived from
// this software without specific prior written permission.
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

#include "mitto/dom/event_dispatcher.h"

#include <stdint.h>

#include <algorithm>
#include <vector>

#include "base/no_destructor.h"
#include "mitto/bindings/dictionaries.h"
#include "mitto/bindings/per_isolate_data.h"
#include "mitto/bindings/runtime_feature_set.h"
#include "mitto/bindings/runtime_features.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/dom/display_lock_document_state.h"
#include "mitto/dom/document.h"
#include "mitto/dom/element.h"
#include "mitto/dom/event.h"
#include "mitto/dom/event_handling_util.h"
#include "mitto/dom/event_path.h"
#include "mitto/dom/event_timing.h"
#include "mitto/dom/input_device_capabilities.h"
#include "mitto/dom/layout_shift_tracker.h"
#include "mitto/dom/mouse_event.h"
#include "mitto/dom/node.h"
#include "mitto/dom/pointer_event.h"
#include "mitto/dom/pseudo_element.h"
#include "mitto/dom/ui_event_with_key_state.h"
#include "mitto/dom/web_input_event.h"
#include "mitto/dom/window.h"
#include "mitto/style/computed_style_constants.h"
#include "v8/include/cppgc/persistent.h"
#include "v8/include/v8-isolate.h"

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
// taken out again before its click returns.
std::vector<cppgc::Persistent<const Node>>& NodesDispatchingSimulatedClicks() {
  static base::NoDestructor<std::vector<cppgc::Persistent<const Node>>> nodes;
  return *nodes;
}

// The pointer ID that Blink reserves for an event of no pointer, its
// PointerEventFactory::kReservedNonPointerId.
constexpr int32_t kReservedNonPointerId = -1;

// Blink's SimulatedEventUtil::CreateEvent() for a click: a PointerEvent
// "click" that bubbles, can be canceled and is composed, whose view is the
// window. Script's click() has no underlying event, no button or key down and
// no place, and no person started it. One that the user agent fires for
// `underlying_event`, as a label does at its control, takes from it what
// Blink's PopulateSimulatedMouseEventInit() and CreateMouseOrPointerEvent()
// take: the modifier keys, and a mouse event's buttons, of the nearest event
// of the chain that has them, a mouse event's place, a pointer event's pointer
// and detail, its time stamp, and whether a person started it.
PointerEvent* CreateSimulatedClick(Node& node, const Event* underlying_event) {
  uint32_t modifiers = WebInputEvent::kNoModifiers;
  if (const UIEventWithKeyState* const key_state =
          FindEventWithKeyState(underlying_event)) {
    modifiers = key_state->GetModifiers();
  }

  bindings::PointerEventInit init;
  Window* const window = node.GetDocument().DefaultView();
  const MouseEvent* const mouse_event =
      underlying_event && underlying_event->IsMouseEvent()
          ? static_cast<const MouseEvent*>(underlying_event)
          : nullptr;
  if (mouse_event) {
    init.screen_x = mouse_event->ScreenX();
    init.screen_y = mouse_event->ScreenY();
    init.source_capabilities =
        window ? window->GetInputDeviceCapabilities()->FiresTouchEvents(false)
               : nullptr;
  }
  init.bubbles = true;
  init.cancelable = true;
  init.view = window;
  init.composed = true;
  UIEventWithKeyState::SetFromWebInputEventModifiers(init, modifiers);
  init.buttons = MouseEvent::WebInputEventModifiersToButtons(modifiers);

  init.pointer_id = kReservedNonPointerId;
  if (underlying_event && underlying_event->IsPointerEvent()) {
    const auto& pointer_event =
        static_cast<const PointerEvent&>(*underlying_event);
    init.pointer_id = pointer_event.PointerId();
    init.pointer_type = pointer_event.PointerType();
    init.is_primary = pointer_event.IsPrimary();
    init.detail = pointer_event.Detail();
  }

  PointerEvent* const event = bindings::MakeGarbageCollected<PointerEvent>(
      u"click", init,
      mouse_event ? MouseEvent::kRealOrIndistinguishable
                  : MouseEvent::kPositionless);
  if (underlying_event) {
    event->SetPlatformTimeStamp(underlying_event->PlatformTimeStamp());
    event->SetTrusted(underlying_event->IsTrusted());
    event->SetUnderlyingEvent(underlying_event);
  }
  if (mouse_event) {
    event->InitCoordinates(mouse_event->ClientX(), mouse_event->ClientY());
  }
  return event;
}

}  // namespace

// static
DispatchEventResult EventDispatcher::DispatchEvent(Node& node, Event& event) {
  EventDispatcher dispatcher(node, event);
  return event.DispatchEvent(dispatcher);
}

EventDispatcher::EventDispatcher(Node& node, Event& event)
    // EventPath::CalculatePath(): no pseudo-element is on the path. An event at
    // one goes to the element that it comes from, whose activation behaviour
    // Blink's FindActivationTarget() looks for first then.
    : node_(&event_handling_util::OriginatingNodeOf(node)), event_(&event) {
  if (node_.Get() != &node) {
    event_->SetPseudoElementTarget(static_cast<PseudoElement&>(node));
  }
  event_->InitEventPath(*node_);
}

EventDispatcher::~EventDispatcher() = default;

// static
void EventDispatcher::DispatchSimulatedClick(Node& node,
                                             const Event* underlying_event) {
  DispatchSimulatedClickInternal(node, underlying_event,
                                 /*is_from_user_agent=*/false);
}

// static
void EventDispatcher::DispatchSimulatedClickFromUserAgent(Node& node) {
  DispatchSimulatedClickInternal(node, /*underlying_event=*/nullptr,
                                 /*is_from_user_agent=*/true);
}

// static
void EventDispatcher::DispatchSimulatedClickInternal(
    Node& node,
    const Event* underlying_event,
    bool is_from_user_agent) {
  // Node::DispatchSimulatedClick().
  Element* const element = node.IsElementNode() ? static_cast<Element*>(&node)
                                                : node.ParentElement();
  DisplayLockDocumentState* const locks =
      node.GetDocument().GetDisplayLockDocumentState();
  if (element && locks) {
    locks->ActivateDisplayLocksAround(*element);
  }
  if (node.IsDisabledFormControl()) {
    return;
  }
  std::vector<cppgc::Persistent<const Node>>& nodes =
      NodesDispatchingSimulatedClicks();
  const auto is_node = [&node](const cppgc::Persistent<const Node>& other) {
    return other.Get() == &node;
  };
  if (std::ranges::any_of(nodes, is_node)) {
    return;
  }
  nodes.emplace_back(&node);
  // What a key held down is let go, before the click.
  if (node.IsElementNode()) {
    static_cast<Element&>(node).SetActive(false);
  }
  const cppgc::Persistent<Event> click(
      CreateSimulatedClick(node, underlying_event));
  if (is_from_user_agent) {
    click->SetTrusted(true);
  }
  EventDispatcher(node, *click).Dispatch();
  std::erase_if(nodes, is_node);
}

DispatchEventResult EventDispatcher::Dispatch() {
  // The DOM Standard's dispatch, in Blink's EventDispatcher::Dispatch().
  EventPath& path = *event_->GetEventPath();
  if (path.IsEmpty()) {
    return DispatchEventResult::kNotCanceled;
  }
  const Document& document = node_->GetDocument();
  const EventTiming event_timing(document.GetFrame(), *event_);
  if (LayoutShiftTracker* const tracker =
          event_->Type() == u"change" && event_->IsTrusted()
              ? document.GetLayoutShiftTracker()
              : nullptr) {
    tracker->NotifyChangeEvent();
  }
  path.EnsureWindowEventContext();
  const bool is_click = event_->IsMouseEvent() && event_->Type() == u"click";
  // A click is the activation event, and Blink's textInput, for the line break
  // that a user types into an input.
  const bool is_activation_event = is_click || event_->Type() == u"textInput";
  Node* const activation_target =
      is_activation_event ? FindActivationTarget(*node_, *event_) : nullptr;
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
