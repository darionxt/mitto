// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
//           (C) 2001 Dirk Mueller (mueller@kde.org)
// Copyright (C) 2004, 2005, 2006, 2007, 2008 Apple Inc. All rights reserved.
// Copyright (C) 2006 Alexey Proskuryakov (ap@webkit.org)
//           (C) 2007, 2008 Nikolas Zimmermann <zimmermann@kde.org>
// Copyright (C) 2004, 2005, 2006, 2007 Apple Inc. All rights reserved.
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
// Copyright 2022 The Chromium Authors
// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The DOM's EventTarget: an object that keeps listeners and dispatches events
// to them.
//
// It follows Blink's EventTarget: a target that is not a node dispatches an
// event to its own listeners alone, every listener of the event's type in the
// order they were added, capturing or not, and a node through the tree, which
// event_dispatcher.h does, running each target's listeners here. The Page
// adds listeners of its own too, a NativeEventListener, as when()'s
// Observable does for each subscription.
//
// Upstream: third_party/blink/renderer/core/dom/events/event_target.h
// Upstream: third_party/blink/renderer/core/dom/events/event_target.cc
// Upstream: third_party/blink/renderer/core/dom/events/native_event_listener.h
// Upstream: third_party/blink/renderer/core/dom/abort_signal_registry.cc

#ifndef MITTO_DOM_EVENT_TARGET_H_
#define MITTO_DOM_EVENT_TARGET_H_

#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "mitto/bindings/dictionaries.h"
#include "mitto/bindings/script_wrappable.h"
#include "v8/include/cppgc/garbage-collected.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"
#include "v8/include/v8-local-handle.h"
#include "v8/include/v8-object.h"
#include "v8/include/v8-traced-handle.h"

namespace mitto {

namespace bindings {
class ExceptionState;
}  // namespace bindings

class AbortSignal;
class Event;
class ExecutionContext;
class Node;
class Observable;
class RawEventHandler;
class Window;

// What a dispatch did with an event, as Blink's DispatchEventResult says.
enum class DispatchEventResult {
  kNotCanceled,
  // A listener canceled it.
  kCanceledByEventHandler,
  // A default event handler handled it, as DOMActivate that a listener
  // canceled marks its click.
  kCanceledByDefaultEventHandler,
};

// A listener of the Page's own, which no page's function is behind, as
// Blink's NativeEventListener is the counterpart of its JSBasedEventListener.
// Only the Page adds and removes one: removeEventListener() and the event
// handler attributes never reach it.
class NativeEventListener
    : public cppgc::GarbageCollected<NativeEventListener> {
 public:
  virtual ~NativeEventListener();

  // Called for each event that it hears, with the execution context of the
  // target, as Blink's EventTarget::FireEventListeners() calls it.
  virtual void Invoke(ExecutionContext* target_context, Event* event) = 0;

  virtual void Trace(cppgc::Visitor* visitor) const;
};

// One listener of a target: the DOM standard's event listener, which a page
// added, or the Page's own.
class EventListenerEntry final
    : public cppgc::GarbageCollected<EventListenerEntry> {
 public:
  EventListenerEntry(v8::Isolate* isolate,
                     const std::u16string& type,
                     v8::Local<v8::Object> callback,
                     bool capture,
                     bool passive,
                     bool once,
                     bool attribute_handler = false,
                     bool passive_specified = false,
                     bool passive_forced_for_document_target = false);
  // The Page's own, which has no callback.
  EventListenerEntry(const std::u16string& type,
                     NativeEventListener* native_listener,
                     bool capture,
                     bool passive,
                     bool passive_specified,
                     bool passive_forced_for_document_target);
  ~EventListenerEntry();

  void Trace(cppgc::Visitor* visitor) const;

  const std::u16string& type() const { return type_; }
  // The Page's own listener, or null for a page's, which has a callback.
  NativeEventListener* native_listener() const {
    return native_listener_.Get();
  }
  v8::Local<v8::Object> callback(v8::Isolate* isolate) const {
    return callback_.Get(isolate);
  }
  bool capture() const { return capture_; }
  bool passive() const { return passive_; }
  bool once() const { return once_; }
  // Whether the page said `passive`, and whether Blink made the listener
  // passive for a document's scrolling, as it does a touch or wheel listener
  // of a window, a document, its root element or its body.
  bool passive_specified() const { return passive_specified_; }
  bool passive_forced_for_document_target() const {
    return passive_forced_for_document_target_;
  }
  bool removed() const { return removed_; }
  void set_removed() { removed_ = true; }
  // Whether it is the listener of an event handler attribute, such as
  // `onload`, whose callback is the handler that the attribute was set to.
  bool attribute_handler() const { return attribute_handler_; }
  // Whether it is the listener of an event handler content attribute, compiled
  // or not, as Blink's IsEventHandlerForContentAttribute().
  bool from_content_attribute() const { return from_content_attribute_; }
  // Sets an event handler attribute's handler again, keeping its place.
  void set_callback(v8::Isolate* isolate, v8::Local<v8::Object> callback) {
    set_compiled_handler(isolate, callback);
    from_content_attribute_ = false;
  }
  // What the raw handler comes to.
  void set_compiled_handler(v8::Isolate* isolate,
                            v8::Local<v8::Object> callback) {
    callback_.Reset(isolate, callback);
    raw_handler_ = nullptr;
  }
  // The same listener for another target.
  EventListenerEntry* Copy(v8::Isolate* isolate) const;
  // Whether `other`, of another target, has the same listener, of the same type
  // and capture. The listener of an event handler attribute is its target's
  // own, and only a copy of it is the same as long as neither is set again.
  bool IsSameListener(v8::Isolate* isolate,
                      const EventListenerEntry& other) const;
  // The execution context of the incumbent realm of the call that gave the
  // callback, which Blink's CallbackFunctionBase and CallbackInterfaceBase
  // keep, or none for a handler that markup gave.
  ExecutionContext* incumbent() const { return incumbent_.Get(); }
  // And that of the callback's relevant realm as it was given, which a
  // WindowProxy's creation context does not keep once its frame navigates.
  ExecutionContext* relevant() const { return relevant_.Get(); }
  // Whether the incumbent realm could access the relevant one as the callback
  // was given, which Blink's CallbackInterfaceBase keeps the relevant realm
  // for, whatever document.domain changes later.
  bool incumbent_reaches_relevant() const {
    return incumbent_reaches_relevant_;
  }
  // Takes both from the current call, which gave `callback`.
  void TakeRealms(v8::Isolate* isolate, v8::Local<v8::Object> callback);
  // The raw uncompiled handler that an event handler content attribute set,
  // in place of a callback, until it is compiled.
  RawEventHandler* raw_handler() const { return raw_handler_.Get(); }
  void set_raw_handler(RawEventHandler* handler) {
    callback_.Reset();
    raw_handler_ = handler;
    from_content_attribute_ = true;
    incumbent_ = nullptr;
    relevant_ = nullptr;
    incumbent_reaches_relevant_ = true;
  }

  // The next listener of the target, in the order they were added.
  EventListenerEntry* next() const { return next_.Get(); }
  void set_next(EventListenerEntry* next) { next_ = next; }

  // The signal that removes it, which it keeps while the target keeps it, as
  // Blink's AbortSignalRegistry keeps the signal's algorithm while its
  // listener lives, so that a signal that only listeners reach stays.
  void set_signal(AbortSignal* signal);

 private:
  const std::u16string type_;
  v8::TracedReference<v8::Object> callback_;
  const bool capture_;
  const bool passive_;
  const bool once_;
  const bool attribute_handler_;
  const bool passive_specified_;
  const bool passive_forced_for_document_target_;
  bool from_content_attribute_ = false;
  bool removed_ = false;
  cppgc::Member<EventListenerEntry> next_;
  cppgc::Member<NativeEventListener> native_listener_;
  cppgc::Member<AbortSignal> signal_;
  cppgc::Member<RawEventHandler> raw_handler_;
  cppgc::Member<ExecutionContext> incumbent_;
  cppgc::Member<ExecutionContext> relevant_;
  bool incumbent_reaches_relevant_ = true;
};

class EventTarget : public bindings::ScriptWrappable {
 public:
  static EventTarget* Create();

  EventTarget();
  ~EventTarget() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
  void Trace(cppgc::Visitor* visitor) const override;

  // The members of the interface.
  void AddEventListener(
      const std::u16string& type,
      v8::Local<v8::Object> listener,
      const std::optional<bindings::AddEventListenerOptionsOrBoolean>& options);
  void RemoveEventListener(
      const std::u16string& type,
      v8::Local<v8::Object> listener,
      const std::optional<bindings::EventListenerOptionsOrBoolean>& options);
  bool DispatchEventForBindings(Event* event,
                                bindings::ExceptionState& exception_state);
  // An Observable that, on each subscription, adds a listener of the Page's
  // own for `type`, which gives the subscriber each event it hears until the
  // subscription closes.
  Observable* When(const std::u16string& type,
                   const bindings::ObservableEventListenerOptions& options);

  // Adds the Page's own `listener`, as Blink's addEventListener() with
  // resolved options does: the same steps as a page's listener, but that
  // nothing else can be the same listener. `signal`, if given, removes it.
  void AddNativeEventListener(const std::u16string& type,
                              NativeEventListener* listener,
                              bool capture,
                              std::optional<bool> passive,
                              AbortSignal* signal);
  // Removes it, as Blink's removeEventListener() with it does.
  void RemoveNativeEventListener(const std::u16string& type,
                                 NativeEventListener* listener,
                                 bool capture);

  // This target as a node or a window, or null.
  virtual Node* ToNode();
  virtual Window* ToWindow();

  // EventTarget::GetExecutionContext(), for its events: a window's is the
  // window itself, a node's that of its document, the document's window or
  // the one that made it, and any other target's that of the realm that made
  // it. A node's or another target's is none once that has been destroyed,
  // as Blink's Document::Shutdown() and ExecutionContextClient leave none.
  ExecutionContext* ContextOfTarget();
  // The execution context that owns this target where that need not be the
  // realm of its wrapper, as for a port that a message moved, which may be
  // null once it has gone, or nullopt to take the wrapper's.
  virtual std::optional<ExecutionContext*> OwnerContext();

  // Dispatches `event`, through the tree for a node, and returns whether
  // nothing canceled it.
  bool DispatchEvent(Event* event);
  // The same, and what canceled it.
  DispatchEventResult DispatchEventWithResult(Event* event);
  // At this target alone, with `target` as the event's target, as Blink's
  // LocalDOMWindow::DispatchEvent() fires an event at a window with the HTML
  // Standard's legacy target override flag, such as load, whose target is the
  // window's document. As there, the event keeps this target as its current
  // target, and its target phase, once it is done.
  bool DispatchEventWithTarget(Event* event, EventTarget* target);

  // Runs this target's listeners for the event, at the event's phase, as
  // Blink's EventTarget::FireEventListeners() does. Returns whether any ran.
  bool FireEventListeners(Event* event);
  // What a dispatch of `event` did, once it is done.
  static DispatchEventResult GetDispatchEventResult(const Event& event);

  // The handler of the event handler attribute for `type`, such as `onload`
  // for load, or null. One that a content attribute set is compiled the first
  // time.
  v8::Local<v8::Value> AttributeEventHandler(v8::Isolate* isolate,
                                             std::u16string_view type);
  // Sets it, as the HTML Standard's event handler attributes do: its listener
  // joins the others the first time, keeps its place when it is set again, and
  // goes when it is set to null, for which `handler` is not an object.
  void SetAttributeEventHandler(v8::Isolate* isolate,
                                const std::u16string& type,
                                v8::Local<v8::Value> handler);
  // The same for an event handler content attribute, whose raw handler takes
  // the place of the handler, and goes when it is null, as Blink's
  // EventTarget::SetAttributeEventListener() does.
  void SetAttributeEventListener(const std::u16string& type,
                                 RawEventHandler* handler);

  // Whether a listener of `type` is there, an event handler's among them.
  bool HasEventListeners(std::u16string_view type) const;
  // EventHandlerRegistry's kWheelEventBlocking: whether a listener for the
  // mouse's wheel can cancel its event.
  bool HasBlockingWheelListeners() const;
  // Whether a listener of any type is there.
  bool HasEventListeners() const { return first_listener_ != nullptr; }
  // Whether one of them listens in the capture phase.
  bool HasCapturingEventListeners(std::u16string_view type) const;
  // Removes the listener of `type` with `callback` and `capture`, if there is
  // one, as removeEventListener() does. A listener of the Page's own is none.
  void RemoveListener(const std::u16string& type,
                      v8::Local<v8::Object> callback,
                      bool capture);
  // The same, for the function that an abort algorithm marked `listener_id`.
  void RemoveMarkedListener(const std::u16string& type,
                            double listener_id,
                            bool capture);
  // Removes every listener, its event handlers' among them, as Blink's
  // EventTarget::RemoveAllEventListeners() does for document.open().
  void RemoveAllEventListeners();

  // What an element of SVG shares with its copies in the shadow trees of <use>
  // elements. Blink's CopyEventListenersNotCreatedFromMarkupToTarget(): those
  // of markup came with the copy's attributes.
  void CopyListenersNotFromMarkupTo(EventTarget& target) const;
  // Adds the listener of another target, unless it is there already, and
  // removes the one that is the same as another target's.
  void AddCopyOfListener(const EventListenerEntry& entry);
  void RemoveCopyOfListener(const EventListenerEntry& entry);

 protected:
  // Called once a listener of `type` has joined or left, as Blink's
  // AddedEventListener() and RemovedEventListener() are.
  virtual void ListenersChanged(std::u16string_view type) {}
  // The same with the listener, after that, for a target that shares it.
  virtual void DidAddListener(const EventListenerEntry& entry) {}
  virtual void DidRemoveListener(const EventListenerEntry& entry) {}
  // Dispatches `event`: at this target alone, as Blink's
  // EventTarget::DispatchEventInternal() does. A node goes through the tree.
  virtual DispatchEventResult DispatchEventInternal(Event* event);

 private:
  // Blink's IsTopLevelNode(): a window, a document, its root element or its
  // body, whose touch and wheel listeners are passive by default.
  bool IsTopLevelNode();
  // Blink's SetDefaultAddEventListenerOptions() and AddEventListenerInternal():
  // the steps of adding a page's `callback` or the Page's `native_listener`,
  // exactly one of which is given, in Blink's order.
  void AddListener(const std::u16string& type,
                   v8::Local<v8::Object> callback,
                   NativeEventListener* native_listener,
                   bool capture,
                   std::optional<bool> passive,
                   bool once,
                   AbortSignal* signal);
  void RemoveEntry(EventListenerEntry* entry);
  // The part of FireEventListeners() that runs those of the event's type.
  bool FireListenersOfType(Event* event);
  // What an event handler attribute's listener calls: its handler, compiling
  // the raw handler of a content attribute the first time, or null.
  v8::Local<v8::Value> HandlerOf(v8::Isolate* isolate,
                                 EventListenerEntry& entry);

  // The listeners, in the order they were added, as a list of objects on the
  // C++ heap. V8's collector traces objects on threads of its own while
  // scripts run, which is safe for a Member in an object on the heap, but not
  // for one in a std::vector's buffer, which the main thread can reallocate
  // meanwhile. Blink has HeapVector, whose buffer is on the heap; cppgc alone
  // has no such vector.
  cppgc::Member<EventListenerEntry> first_listener_;
  cppgc::Member<EventListenerEntry> last_listener_;
  // Whether Blink would have made this target's EventTargetData, which it does
  // when a page first adds a listener.
  bool has_event_target_data_ = false;
};

}  // namespace mitto

#endif  // MITTO_DOM_EVENT_TARGET_H_
