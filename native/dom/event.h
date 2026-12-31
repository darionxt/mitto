// Copyright (C) 2001 Peter Kelly (pmk@post.com)
// Copyright (C) 2001 Tobias Anton (anton@stud.fbi.fh-darmstadt.de)
// Copyright (C) 2006 Samuel Weinig (sam.weinig@gmail.com)
// Copyright (C) 2003, 2004, 2005, 2006, 2007, 2008 Apple Inc. All rights
// reserved.
// Copyright (C) 2003, 2005, 2006, 2008 Apple Inc. All rights reserved.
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
// The DOM's Event, which an EventTarget dispatches to its listeners.
//
// It follows Blink's Event: a node's dispatch gives it a path through the tree
// to the window (event_path.h), which composedPath() reads, and the dispatch
// (event_dispatcher.h) sets its phase, target and current target as it goes.
//
// Upstream: third_party/blink/renderer/core/dom/events/event.h
// Upstream: third_party/blink/renderer/core/dom/events/event.cc

#ifndef MITTO_DOM_EVENT_H_
#define MITTO_DOM_EVENT_H_

#include <stdint.h>

#include <string>
#include <utility>

#include "base/time/time.h"
#include "mitto/bindings/dictionaries.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/dom/heap_value_vector.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

class CSSPseudoElement;
class EventDispatcher;
class EventPath;
class EventTarget;
class Node;
class PseudoElement;

enum class DispatchEventResult;

class Event : public bindings::ScriptWrappable {
 public:
  // The values of eventPhase.
  enum class Phase : uint16_t {
    kNone = 0,
    kCapturing = 1,
    kAtTarget = 2,
    kBubbling = 3,
  };

  // How the listener that runs treats preventDefault(), as Blink's
  // Event::PassiveMode: a listener that is passive by default, or that Blink
  // made passive for a document's scrolling, cancels nothing without saying
  // so, and one that said `passive: true` cancels nothing with a console error.
  enum class PassiveMode {
    kNotPassive,
    kNotPassiveDefault,
    kPassive,
    kPassiveDefault,
    kPassiveForcedDocumentLevel,
  };

  static Event* Create(const std::u16string& type,
                       const bindings::EventInit& init);

  Event(const std::u16string& type, const bindings::EventInit& init);

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
  void Trace(cppgc::Visitor* visitor) const override;

  // The members of the interface.
  std::u16string Type() const { return type_; }
  EventTarget* Target() const;
  EventTarget* CurrentTarget() const;
  HeapValueVector<cppgc::Member<EventTarget>> ComposedPath() const;
  uint16_t EventPhase() const { return static_cast<uint16_t>(phase_); }
  void StopPropagation() { stop_propagation_ = true; }
  void StopImmediatePropagation();
  bool Bubbles() const { return bubbles_; }
  bool Cancelable() const { return cancelable_; }
  void PreventDefault();
  bool DefaultPrevented() const { return canceled_; }
  bool Composed() const { return composed_; }
  bool IsTrusted() const { return trusted_; }
  double TimeStamp() const;
  // The time that timeStamp counts, which is when the event was made unless
  // this says otherwise, as Blink's Event takes a platform time stamp.
  void SetPlatformTimeStamp(base::TimeTicks time) { created_ = time; }
  base::TimeTicks PlatformTimeStamp() const { return created_; }
  void InitEvent(const std::u16string& type, bool bubbles, bool cancelable);
  EventTarget* SrcElement() const { return Target(); }
  bool LegacyReturnValue() const { return !canceled_; }
  void SetLegacyReturnValue(bool value);
  bool CancelBubble() const { return stop_propagation_; }
  void SetCancelBubble(bool value);

  // Whether its class is UIEvent, KeyboardEvent or PointerEvent, or one that
  // inherits from it.
  virtual bool IsUIEvent() const;
  virtual bool IsKeyboardEvent() const;
  virtual bool IsTextEvent() const;
  virtual bool IsInputEvent() const;
  virtual bool IsPointerEvent() const;
  // Whether it is one that a mouse fires: a MouseEvent, or a PointerEvent that
  // Chrome makes of a click, an auxclick or a contextmenu, but no other
  // PointerEvent and no DragEvent or WheelEvent, though their classes inherit
  // from MouseEvent.
  virtual bool IsMouseEvent() const;
  // Whether its class is DragEvent or CompositionEvent.
  virtual bool IsDragEvent() const;
  virtual bool IsCompositionEvent() const;
  // Whether it is an ErrorEvent, whose error at a window an `onerror`
  // handler takes as five arguments.
  virtual bool IsErrorEvent() const;
  // Whether it is a BeforeUnloadEvent, whose returnValue an `onbeforeunload`
  // handler sets.
  virtual bool IsBeforeUnloadEvent() const;
  // The source of a ToggleEvent, a CommandEvent or an InterestEvent, or the
  // submitter of a SubmitEvent, and null for any other: its related target,
  // which shapes the path with reference targets and which no page sees.
  virtual EventTarget* ReferenceSource() const;

  // Blink's WasInitialized(): false for an event that createEvent() made,
  // whose type initEvent() has not set, which a page cannot dispatch, as
  // Blink's Event() constructor leaves it.
  bool WasInitialized() const { return was_initialized_; }
  void SetUninitialized() { was_initialized_ = false; }

  // What a dispatch reads and sets.
  bool IsBeingDispatched() const { return phase_ != Phase::kNone; }
  bool PropagationStopped() const { return stop_propagation_; }
  bool ImmediatePropagationStopped() const {
    return stop_immediate_propagation_;
  }
  void SetStopPropagation(bool stop) { stop_propagation_ = stop; }
  void SetStopImmediatePropagation(bool stop) {
    stop_immediate_propagation_ = stop;
  }
  void SetTrusted(bool trusted) { trusted_ = trusted; }
  // For the listeners of a prefixed type, which have the event of the other.
  void SetType(std::u16string type) { type_ = std::move(type); }
  void SetComposed(bool composed) { composed_ = composed; }
  void SetHandlingPassive(PassiveMode mode) { handling_passive_ = mode; }
  void SetTarget(EventTarget* target);
  void SetCurrentTarget(EventTarget* target);
  void SetPhase(Phase phase) { phase_ = phase; }
  // The related target, which a dispatch sets to what each tree sees of it:
  // the relatedTarget of a MouseEvent or a FocusEvent, which keep their own,
  // or one that starts as ReferenceSource().
  virtual EventTarget* RelatedTarget() const;
  virtual void SetRelatedTarget(EventTarget* target);
  // Dispatches the event with `dispatcher`, once its path has the shape that
  // the related target gives it, which classes with one of their own override.
  virtual DispatchEventResult DispatchEvent(EventDispatcher& dispatcher);
  // Blink's Event::Retarget(): `node` as the tree of the current target sees
  // it, or the document's while there is none.
  Node* Retarget(Node* node) const;
  // At the target, a dispatch runs its capturing listeners while it captures,
  // and the others while it bubbles, as Blink's EventDispatcher does.
  bool FireOnlyCaptureListenersAtTarget() const {
    return fire_only_capture_listeners_at_target_;
  }
  void SetFireOnlyCaptureListenersAtTarget(bool value) {
    fire_only_capture_listeners_at_target_ = value;
  }
  bool FireOnlyNonCaptureListenersAtTarget() const {
    return fire_only_non_capture_listeners_at_target_;
  }
  void SetFireOnlyNonCaptureListenersAtTarget(bool value) {
    fire_only_non_capture_listeners_at_target_ = value;
  }
  // Whether a default event handler handled it, as DOMActivate that a
  // listener canceled marks its click, which then runs no activation
  // behaviour.
  bool DefaultHandled() const { return default_handled_; }
  void SetDefaultHandled() { default_handled_ = true; }
  // The DOM Standard's "in shadow tree" of the listener that runs, which
  // decides whether window.event is the event. Always false until shadow
  // trees come.
  bool InvocationTargetInShadowTree() const {
    return invocation_target_in_shadow_tree_;
  }
  void SetInvocationTargetInShadowTree(bool value) {
    invocation_target_in_shadow_tree_ = value;
  }
  // The DOM Standard's legacyOutputDidListenersThrowFlag: whether a listener
  // threw while the event was dispatched, which IndexedDB reads to abort the
  // request's transaction, as Blink's JSBasedEventListener::Invoke() sets it.
  bool LegacyDidListenersThrow() const { return legacy_did_listeners_throw_; }
  void LegacySetDidListenersThrowFlag() { legacy_did_listeners_throw_ = true; }

  // The event that this one stands for, as a click's DOMActivate does.
  void SetUnderlyingEvent(const Event* event);
  const Event* UnderlyingEvent() const { return underlying_event_.Get(); }
  // Whether it is trusted, and so is the event that it stands for, and that
  // one's in turn.
  bool IsFullyTrusted() const;
  // Takes the underlying event's path at the next dispatch, as DOMActivate
  // does at a node that its click's listeners took out of the document.
  void SetCopyEventPathFromUnderlyingEvent() {
    copy_event_path_from_underlying_event_ = true;
  }

  // Blink's Event::pseudoTarget(), which the interfaces have that a
  // pseudo-element gets events of: the one that a dispatch went to, for a
  // listener that sees its element, but for events of the mouse's way over it.
  CSSPseudoElement* PseudoTarget() const;
  void SetPseudoElementTarget(PseudoElement& pseudo_element_target);

  // Works out the event's path from `node`, for a dispatch there.
  void InitEventPath(Node& node);
  EventPath* GetEventPath() const { return event_path_.Get(); }

 protected:
  // Runs once the event has another target.
  virtual void ReceivedTarget() {}

 private:
  std::u16string type_;
  bool bubbles_;
  bool cancelable_;
  bool composed_;
  bool was_initialized_ = true;
  bool trusted_ = false;
  bool stop_propagation_ = false;
  bool stop_immediate_propagation_ = false;
  bool canceled_ = false;
  bool default_handled_ = false;
  bool fire_only_capture_listeners_at_target_ = false;
  bool fire_only_non_capture_listeners_at_target_ = false;
  bool invocation_target_in_shadow_tree_ = false;
  bool copy_event_path_from_underlying_event_ = false;
  bool legacy_did_listeners_throw_ = false;
  PassiveMode handling_passive_ = PassiveMode::kNotPassiveDefault;
  Phase phase_ = Phase::kNone;
  base::TimeTicks created_;
  cppgc::Member<EventTarget> target_;
  cppgc::Member<EventTarget> current_target_;
  cppgc::Member<CSSPseudoElement> pseudo_element_target_;
  cppgc::Member<const Event> underlying_event_;
  cppgc::Member<EventPath> event_path_;
  // The related target that started as ReferenceSource(), once a dispatch has
  // set it.
  cppgc::Member<EventTarget> reference_related_target_;
  bool reference_related_target_taken_ = false;
};

}  // namespace mitto

#endif  // MITTO_DOM_EVENT_H_
