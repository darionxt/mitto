// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
//           (C) 2001 Dirk Mueller (mueller@kde.org)
// Copyright (C) 2004, 2005, 2006, 2007 Apple Inc. All rights reserved.
// Copyright (C) 2006 Alexey Proskuryakov (ap@webkit.org)
//           (C) 2007, 2008 Nikolas Zimmermann <zimmermann@kde.org>
// Copyright (C) 2004, 2005, 2006, 2007, 2008 Apple Inc. All rights reserved.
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

#include "mitto/dom/event_target.h"

#include <optional>
#include <tuple>
#include <variant>

#include "base/check.h"
#include "base/strings/utf_string_conversions.h"
#include "mitto/bindings/exception_state.h"
#include "mitto/bindings/per_context_data.h"
#include "mitto/bindings/per_isolate_data.h"
#include "mitto/bindings/runtime_feature_set.h"
#include "mitto/bindings/runtime_features.h"
#include "mitto/bindings/v8_conversions.h"
#include "mitto/bindings/v8_event_target.h"
#include "mitto/bindings/v8_window.h"
#include "mitto/dom/abort_signal.h"
#include "mitto/dom/before_unload_event.h"
#include "mitto/dom/document.h"
#include "mitto/dom/error_event.h"
#include "mitto/dom/event.h"
#include "mitto/dom/event_handler_attributes.h"
#include "mitto/dom/execution_context.h"
#include "mitto/dom/html_element.h"
#include "mitto/dom/node.h"
#include "mitto/dom/observable.h"
#include "mitto/dom/subscriber.h"
#include "mitto/dom/window.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/persistent.h"
#include "v8/include/v8-context.h"
#include "v8/include/v8-exception.h"
#include "v8/include/v8-function.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-microtask-queue.h"
#include "v8/include/v8-primitive.h"

namespace mitto {

namespace {

bool InvocationTargetInShadowTree(const Event& event) {
  v8::Isolate* const isolate = v8::Isolate::TryGetCurrent();
  const bindings::RuntimeFeatureSet* const features =
      isolate ? bindings::PerIsolateData::FeaturesOf(isolate) : nullptr;
  if (!features ||
      features->IsEnabled(
          bindings::RuntimeFeature::kTargetInShadowDeterminedBeforeListener)) {
    return event.InvocationTargetInShadowTree();
  }
  Node* const target = event.Target() ? event.Target()->ToNode() : nullptr;
  return target && target->IsInShadowTree();
}

// The DOM standard's "flatten" of addEventListener()'s options.
struct FlatOptions {
  bool capture = false;
  std::optional<bool> passive;
  bool once = false;
};

FlatOptions Flatten(
    const std::optional<bindings::AddEventListenerOptionsOrBoolean>& options) {
  FlatOptions flat;
  if (!options) {
    return flat;
  }
  if (const bool* capture = std::get_if<bool>(&*options)) {
    flat.capture = *capture;
    return flat;
  }
  const auto& dictionary =
      std::get<bindings::AddEventListenerOptions>(*options);
  flat.capture = dictionary.capture;
  flat.passive = dictionary.passive;
  flat.once = dictionary.once;
  return flat;
}

// Blink's LegacyType(), or empty.
std::u16string_view LegacyTypeOf(const Event& event) {
  if (!event.IsTrusted()) {
    return {};
  }
  const std::u16string type = event.Type();
  if (type == u"animationstart") {
    return u"webkitAnimationStart";
  }
  if (type == u"animationend") {
    return u"webkitAnimationEnd";
  }
  if (type == u"animationiteration") {
    return u"webkitAnimationIteration";
  }
  if (type == u"transitionend") {
    return u"webkitTransitionEnd";
  }
  if (type == u"wheel") {
    return u"mousewheel";
  }
  return {};
}

bool IsTouchScrollBlockingEvent(std::u16string_view type) {
  return type == u"touchstart" || type == u"touchmove";
}

bool IsWheelScrollBlockingEvent(std::u16string_view type) {
  return type == u"mousewheel" || type == u"wheel";
}

// Blink's EventPassiveMode().
Event::PassiveMode PassiveModeOf(const EventListenerEntry& entry) {
  if (!entry.passive()) {
    return entry.passive_specified() ? Event::PassiveMode::kNotPassive
                                     : Event::PassiveMode::kNotPassiveDefault;
  }
  if (entry.passive_forced_for_document_target()) {
    return Event::PassiveMode::kPassiveForcedDocumentLevel;
  }
  return entry.passive_specified() ? Event::PassiveMode::kPassive
                                   : Event::PassiveMode::kPassiveDefault;
}

// Blink's RegisteredEventListener::ShouldFire(): at the target, the capturing
// listeners while the dispatch captures and the others while it bubbles, and
// elsewhere those of the phase. A target that is not a node runs all of them
// at its target phase.
bool ShouldFire(const EventListenerEntry& entry, const Event& event) {
  if (event.FireOnlyCaptureListenersAtTarget()) {
    return entry.capture();
  }
  if (event.FireOnlyNonCaptureListenersAtTarget()) {
    return !entry.capture();
  }
  switch (static_cast<Event::Phase>(event.EventPhase())) {
    case Event::Phase::kCapturing:
      return entry.capture();
    case Event::Phase::kBubbling:
      return !entry.capture();
    default:
      return true;
  }
}

// The signal of addEventListener()'s options, if they have one.
AbortSignal* SignalOf(
    const std::optional<bindings::AddEventListenerOptionsOrBoolean>& options) {
  if (!options) {
    return nullptr;
  }
  const auto* dictionary =
      std::get_if<bindings::AddEventListenerOptions>(&*options);
  return dictionary && dictionary->signal ? *dictionary->signal : nullptr;
}

// The number that marks `callback` for the abort algorithms of the listeners
// that it is, kept on it in a private property, which a page cannot see, or
// 0 when it has none and `assign` is false. So an algorithm finds the
// listener without holding its function.
double ListenerIdOf(v8::Isolate* isolate,
                    v8::Local<v8::Object> callback,
                    bool assign) {
  const v8::Local<v8::Context> context = isolate->GetCurrentContext();
  const v8::Local<v8::Private> key = v8::Private::ForApi(
      isolate,
      v8::String::NewFromUtf8Literal(isolate, "mitto::EventTarget listener"));
  v8::Local<v8::Value> value;
  if (callback->GetPrivate(context, key).ToLocal(&value) && value->IsNumber()) {
    return value.As<v8::Number>()->Value();
  }
  if (!assign) {
    return 0;
  }
  // Each thread has an isolate of its own, which no function leaves.
  static constinit thread_local double last_id = 0;
  const double id = ++last_id;
  std::ignore =
      callback->SetPrivate(context, key, v8::Number::New(isolate, id));
  return id;
}

// The abort algorithm of a listener added with a signal: it removes the
// listener of its type, function and capture, as Blink's binds
// removeEventListener() with them, whichever registration that is by then,
// such as one that the page removed and added again without the signal.
// Blink holds the listener weakly, and its AbortSignalRegistry keeps the
// algorithm while the listener lives; this holds neither, and finds the
// function by its mark, so that it removes such a registration whenever a
// collection runs in between, and keeps no function alive.
class RemoveListenerAlgorithm final : public AbortSignal::Algorithm {
 public:
  RemoveListenerAlgorithm(EventTarget* target,
                          const std::u16string& type,
                          double listener_id,
                          bool capture)
      : target_(target),
        type_(type),
        listener_id_(listener_id),
        capture_(capture) {}

  void Run() override {
    if (EventTarget* const target = target_.Get()) {
      target->RemoveMarkedListener(type_, listener_id_, capture_);
    }
  }

  void Trace(cppgc::Visitor* visitor) const override {
    AbortSignal::Algorithm::Trace(visitor);
    visitor->Trace(target_);
  }

 private:
  const cppgc::WeakMember<EventTarget> target_;
  const std::u16string type_;
  const double listener_id_;
  const bool capture_;
};

// The abort algorithm of a listener of the Page's own added with a signal,
// which Blink binds as removeEventListener() with the target and the listener
// held weakly. The target's entry holds the listener while it is added.
class RemoveNativeListenerAlgorithm final : public AbortSignal::Algorithm {
 public:
  RemoveNativeListenerAlgorithm(EventTarget* target,
                                const std::u16string& type,
                                NativeEventListener* listener,
                                bool capture)
      : target_(target), type_(type), listener_(listener), capture_(capture) {}

  void Run() override {
    EventTarget* const target = target_.Get();
    NativeEventListener* const listener = listener_.Get();
    if (target && listener) {
      target->RemoveNativeEventListener(type_, listener, capture_);
    }
  }

  void Trace(cppgc::Visitor* visitor) const override {
    AbortSignal::Algorithm::Trace(visitor);
    visitor->Trace(target_);
    visitor->Trace(listener_);
  }

 private:
  const cppgc::WeakMember<EventTarget> target_;
  const std::u16string type_;
  const cppgc::WeakMember<NativeEventListener> listener_;
  const bool capture_;
};

bool FlattenCapture(
    const std::optional<bindings::EventListenerOptionsOrBoolean>& options) {
  if (!options) {
    return false;
  }
  if (const bool* capture = std::get_if<bool>(&*options)) {
    return *capture;
  }
  return std::get<bindings::EventListenerOptions>(*options).capture;
}

// Calls a listener's callback, as Web IDL calls a user object's operation:
// the callback itself if it is a function, with the current target for
// `this`, and otherwise its handleEvent(), with the callback for `this`. What
// it throws sets the event's legacy flag, as JSBasedEventListener::Invoke()
// does.
void CallListener(v8::Isolate* isolate,
                  v8::Local<v8::Object> callback,
                  v8::Local<v8::Value> current_target,
                  v8::Local<v8::Value> event,
                  Event* event_object) {
  const v8::Local<v8::Context> context = isolate->GetCurrentContext();
  // The HTML Standard's clean up after running a callback: the microtasks that
  // a listener queues run once it returns, if no script is running, as
  // Blink's V8ScriptRunner::CallFunction() runs them. After the TryCatch, so
  // that what they throw is reported on its own.
  const v8::MicrotasksScope microtasks_scope(
      context, v8::MicrotasksScope::kRunMicrotasks);
  const v8::TryCatch try_catch(isolate);
  v8::Local<v8::Function> function;
  v8::Local<v8::Value> receiver = current_target;
  if (callback->IsFunction()) {
    function = callback.As<v8::Function>();
  } else {
    v8::Local<v8::Value> handle_event;
    {
      // Blink looks handleEvent up in the verbose TryCatch of
      // JSBasedEventListener::Invoke(), so V8 hands its message listeners
      // what a script threw, as a getter of handleEvent, which fires the error
      // event of the listener's realm, and nothing that it threw itself
      // without running one, as a get from a revoked proxy.
      v8::TryCatch lookup(isolate);
      lookup.SetVerbose(true);
      if (!callback
               ->Get(context,
                     v8::String::NewFromUtf8Literal(isolate, "handleEvent"))
               .ToLocal(&handle_event)) {
        if (lookup.HasCaught()) {
          event_object->LegacySetDidListenersThrowFlag();
        }
        return;
      }
    }
    if (!handle_event->IsFunction()) {
      // Blink's CallbackInvokeHelper throws this from C++ into the verbose
      // TryCatch of JSBasedEventListener::Invoke(), and V8 hands its message
      // listeners nothing for an exception that no script threw, so the
      // window gets no error event and the console no error, as in Chrome.
      bindings::ThrowTypeError(isolate,
                               "Failed to execute 'handleEvent' on "
                               "'EventListener': The provided callback is not "
                               "callable.");
      event_object->LegacySetDidListenersThrowFlag();
      return;
    }
    function = handle_event.As<v8::Function>();
    receiver = callback;
  }
  v8::Local<v8::Value> arguments[] = {event};
  if (function->Call(context, receiver, 1, arguments).IsEmpty() &&
      try_catch.HasCaught()) {
    event_object->LegacySetDidListenersThrowFlag();
    if (try_catch.CanContinue()) {
      // Where it was thrown, as Blink's verbose TryCatch hands V8's message
      // of it to the window's error event.
      bindings::ReportException(isolate, try_catch.Exception(),
                                try_catch.Message());
    }
  }
}

// Blink's check in EventTarget::AddEventListenerInternal(): an unload listener
// that the permissions policy of the executing window's document does not
// allow, as where the seed deprecates unload, is refused, and the console
// reports the violation each time.
bool AllowsUnloadListener(EventTarget& target, const std::u16string& type) {
  if (type != u"unload" || !ExecutionContext::Current().IsWindow()) {
    return true;
  }
  Window* window = target.ToWindow();
  if (Node* const node = target.ToNode()) {
    window = node->GetDocument().ContextWindow();
  } else if (!window) {
    // Another target's execution context is the one that made it.
    v8::Isolate* const isolate = v8::Isolate::GetCurrent();
    v8::Local<v8::Context> context;
    if (bindings::ToV8(isolate, &target)
            .As<v8::Object>()
            ->GetCreationContext(isolate)
            .ToLocal(&context)) {
      window = Window::From(isolate, context);
    }
  }
  return (window ? *window : Window::Current())
      .GetDocument()
      .IsFeatureEnabledOrReport("unload");
}

// Runs an event handler attribute's handler, as Blink's
// JSEventHandler::InvokeInternal() does: nothing for one that cannot be
// called, which a page can set; the current target for `this`; and for an
// ErrorEvent of type error at a window or a worker's global scope, the HTML
// Standard's special error event handling: five arguments, the event's
// message, filename, lineno, colno and error, and a return value of true
// cancels the event. For any other
// event, the event is its argument, and a return value of false cancels it,
// but for beforeunload, whose handler is an OnBeforeUnloadEventHandler: a
// return value that is not null or undefined, as a string, cancels a
// BeforeUnloadEvent and becomes its returnValue if that is empty.
void CallAttributeHandler(v8::Isolate* isolate,
                          v8::Local<v8::Object> handler,
                          EventTarget& current_target,
                          v8::Local<v8::Value> current_target_wrapper,
                          v8::Local<v8::Value> event_wrapper,
                          Event* event) {
  if (!handler->IsFunction()) {
    return;
  }
  const v8::Local<v8::Context> context = isolate->GetCurrentContext();
  // An OnErrorEventHandler: a window's onerror, or a worker's global scope's.
  ExecutionContext* const execution_context =
      ExecutionContext::From(isolate, context);
  const bool on_error_handler =
      current_target.ToWindow() ||
      (execution_context && !execution_context->IsWindow() &&
       execution_context->ErrorEventTarget() == &current_target);
  const bool special_error_event_handling =
      event->IsErrorEvent() && event->Type() == u"error" && on_error_handler;
  const v8::MicrotasksScope microtasks_scope(
      context, v8::MicrotasksScope::kRunMicrotasks);
  const v8::TryCatch try_catch(isolate);
  v8::Local<v8::Value> result;
  bool called = false;
  if (special_error_event_handling) {
    auto* const error_event = static_cast<ErrorEvent*>(event);
    v8::Local<v8::Value> arguments[] = {
        bindings::ToV8String(isolate, error_event->Message()),
        bindings::ToV8String(isolate, error_event->Filename()),
        v8::Integer::NewFromUnsigned(isolate, error_event->Lineno()),
        v8::Integer::NewFromUnsigned(isolate, error_event->Colno()),
        error_event->Error()};
    called = handler.As<v8::Function>()
                 ->Call(context, current_target_wrapper, 5, arguments)
                 .ToLocal(&result);
  } else {
    v8::Local<v8::Value> arguments[] = {event_wrapper};
    called = handler.As<v8::Function>()
                 ->Call(context, current_target_wrapper, 1, arguments)
                 .ToLocal(&result);
  }
  if (!called) {
    if (try_catch.HasCaught()) {
      event->LegacySetDidListenersThrowFlag();
    }
    if (try_catch.HasCaught() && try_catch.CanContinue()) {
      bindings::ReportException(isolate, try_catch.Exception(),
                                try_catch.Message());
    }
    return;
  }
  if (result->IsNullOrUndefined()) {
    return;
  }
  if (event->Type() == u"beforeunload") {
    // The return value converted to DOMString?, as Web IDL converts a
    // callback's, which reports what the conversion throws.
    const v8::TryCatch conversion(isolate);
    std::u16string text;
    if (!bindings::FromV8String(isolate, result, &text)) {
      if (conversion.HasCaught() && conversion.CanContinue()) {
        bindings::ReportException(isolate, conversion.Exception(),
                                  conversion.Message());
      }
      return;
    }
    if (event->IsBeforeUnloadEvent()) {
      auto* const before_unload = static_cast<BeforeUnloadEvent*>(event);
      event->PreventDefault();
      if (before_unload->ReturnValue().empty()) {
        before_unload->SetReturnValue(text);
      }
    }
    return;
  }
  if (!result->IsBoolean()) {
    return;
  }
  const bool value = result.As<v8::Boolean>()->Value();
  if (special_error_event_handling ? value : !value) {
    event->PreventDefault();
  }
}

// The listener that each subscription to when()'s Observable adds, as
// Blink's ObservableEventListener: it gives the subscriber each event that it
// hears, made in the subscription's realm if it has no wrapper yet.
class ObservableEventListener final : public NativeEventListener {
 public:
  ObservableEventListener(v8::Isolate* isolate,
                          Subscriber* subscriber,
                          v8::Local<v8::Context> context)
      : subscriber_(subscriber), context_(isolate, context) {}

  void Invoke(ExecutionContext* target_context, Event* event) override {
    // Blink enters the subscription's ScriptState, which keeps the realm's
    // context once its frame has gone or navigated, though Blink DCHECKs that
    // it is valid, which its loop only makes sure of where that is the
    // target's: so the observers that can still run, as the page's that
    // joined a subscription that such a frame started, get each event, with
    // a wrapper of that realm if it had none. Blink's CanBeDispatchedInWorld()
    // check has nothing to check here, where the main world is the only one.
    v8::Isolate* const isolate = v8::Isolate::GetCurrent();
    const v8::Local<v8::Context> context = context_.Get(isolate);
    const v8::Context::Scope scope(context);
    v8::Local<v8::Value> value;
    {
      const bindings::ReceiverRealmScope realm(isolate, context);
      value = event->ToV8(isolate);
    }
    subscriber_->Next(value);
  }

  void Trace(cppgc::Visitor* visitor) const override {
    visitor->Trace(subscriber_);
    visitor->Trace(context_);
    NativeEventListener::Trace(visitor);
  }

 private:
  const cppgc::Member<Subscriber> subscriber_;
  // The context of the subscription's realm, as Blink's ScriptState keeps
  // it: a WindowProxy's stays that of the window that it was then.
  v8::TracedReference<v8::Context> context_;
};

// The subscribe steps of when()'s Observable, as Blink's
// ObservableSubscribeDelegate: each subscription adds a listener of its own
// to the target, which the subscription's signal removes.
class WhenSubscribeDelegate final : public Observable::SubscribeDelegate {
 public:
  WhenSubscribeDelegate(EventTarget* target,
                        const std::u16string& type,
                        const bindings::ObservableEventListenerOptions& options)
      : target_(target),
        type_(type),
        capture_(options.capture),
        passive_(options.passive) {}

  void OnSubscribe(Subscriber* subscriber,
                   ExecutionContext* script_state) override {
    // "If event target is null, abort these steps": the target may have been
    // collected by the time a page subscribes.
    EventTarget* const target = target_.Get();
    if (!target) {
      return;
    }
    // A listener that a signal which has aborted would never remove, as
    // subscribe() with one gives, is not added.
    if (subscriber->Signal()->Aborted()) {
      return;
    }
    CHECK(subscriber->Active());
    // Observable::subscribe() has made sure that the realm's context is
    // valid, as Blink CHECKs here.
    v8::Isolate* const isolate = v8::Isolate::GetCurrent();
    v8::Local<v8::Context> context;
    if (!ExecutionContext::V8ContextOf(isolate, script_state)
             .ToLocal(&context)) {
      return;
    }
    target->AddNativeEventListener(
        type_,
        bindings::MakeGarbageCollected<ObservableEventListener>(
            isolate, subscriber, context),
        capture_, passive_, subscriber->Signal());
  }

  void Trace(cppgc::Visitor* visitor) const override {
    visitor->Trace(target_);
    Observable::SubscribeDelegate::Trace(visitor);
  }

 private:
  const cppgc::WeakMember<EventTarget> target_;
  const std::u16string type_;
  const bool capture_;
  const std::optional<bool> passive_;
};

}  // namespace

EventListenerEntry::EventListenerEntry(v8::Isolate* isolate,
                                       const std::u16string& type,
                                       v8::Local<v8::Object> callback,
                                       bool capture,
                                       bool passive,
                                       bool once,
                                       bool attribute_handler,
                                       bool passive_specified,
                                       bool passive_forced_for_document_target)
    : type_(type),
      callback_(isolate, callback),
      capture_(capture),
      passive_(passive),
      once_(once),
      attribute_handler_(attribute_handler),
      passive_specified_(passive_specified),
      passive_forced_for_document_target_(passive_forced_for_document_target) {}

EventListenerEntry::EventListenerEntry(const std::u16string& type,
                                       NativeEventListener* native_listener,
                                       bool capture,
                                       bool passive,
                                       bool passive_specified,
                                       bool passive_forced_for_document_target)
    : type_(type),
      capture_(capture),
      passive_(passive),
      once_(false),
      attribute_handler_(false),
      passive_specified_(passive_specified),
      passive_forced_for_document_target_(passive_forced_for_document_target),
      native_listener_(native_listener) {}

EventListenerEntry::~EventListenerEntry() = default;

void EventListenerEntry::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(callback_);
  visitor->Trace(next_);
  visitor->Trace(native_listener_);
  visitor->Trace(signal_);
  visitor->Trace(raw_handler_);
  visitor->Trace(incumbent_);
  visitor->Trace(relevant_);
}

EventListenerEntry* EventListenerEntry::Copy(v8::Isolate* isolate) const {
  const v8::HandleScope handle_scope(isolate);
  EventListenerEntry* const copy =
      native_listener_
          ? bindings::MakeGarbageCollected<EventListenerEntry>(
                type_, native_listener_.Get(), capture_, passive_,
                passive_specified_, passive_forced_for_document_target_)
          : bindings::MakeGarbageCollected<EventListenerEntry>(
                isolate, type_, callback_.Get(isolate), capture_, passive_,
                once_, attribute_handler_, passive_specified_,
                passive_forced_for_document_target_);
  copy->from_content_attribute_ = from_content_attribute_;
  copy->raw_handler_ = raw_handler_;
  copy->incumbent_ = incumbent_;
  copy->relevant_ = relevant_;
  copy->incumbent_reaches_relevant_ = incumbent_reaches_relevant_;
  return copy;
}

bool EventListenerEntry::IsSameListener(v8::Isolate* isolate,
                                        const EventListenerEntry& other) const {
  if (type_ != other.type_ || capture_ != other.capture_ ||
      native_listener_ != other.native_listener_ ||
      attribute_handler_ != other.attribute_handler_ ||
      from_content_attribute_ || other.from_content_attribute_) {
    return false;
  }
  if (native_listener_) {
    return true;
  }
  const v8::HandleScope handle_scope(isolate);
  return callback_.Get(isolate)->StrictEquals(other.callback_.Get(isolate));
}

void EventListenerEntry::TakeRealms(v8::Isolate* isolate,
                                    v8::Local<v8::Object> callback) {
  incumbent_ = ExecutionContext::Incumbent(isolate);
  v8::Local<v8::Context> creation_context;
  relevant_ = callback->GetCreationContext(isolate).ToLocal(&creation_context)
                  ? ExecutionContext::From(isolate, creation_context)
                  : nullptr;
  // BindingSecurity's check of the two windows, by their origin-domains.
  incumbent_reaches_relevant_ = true;
  if (incumbent_ && incumbent_->IsWindow() && relevant_ &&
      relevant_->IsWindow()) {
    const Window& incumbent = static_cast<const Window&>(*incumbent_);
    const Window& relevant = static_cast<const Window&>(*relevant_);
    incumbent_reaches_relevant_ = incumbent.HasDocument() &&
                                  relevant.HasDocument() &&
                                  Window::CanAccess(incumbent, relevant);
  }
}

void EventListenerEntry::set_signal(AbortSignal* signal) {
  signal_ = signal;
}

NativeEventListener::~NativeEventListener() = default;

void NativeEventListener::Trace(cppgc::Visitor* visitor) const {}

// static
EventTarget* EventTarget::Create() {
  return bindings::MakeGarbageCollected<EventTarget>();
}

EventTarget::EventTarget() = default;
EventTarget::~EventTarget() = default;

const bindings::WrapperTypeInfo* EventTarget::GetWrapperTypeInfo() const {
  return &bindings::V8EventTarget::kWrapperTypeInfo;
}

void EventTarget::Trace(cppgc::Visitor* visitor) const {
  bindings::ScriptWrappable::Trace(visitor);
  visitor->Trace(first_listener_);
  visitor->Trace(last_listener_);
}

void EventTarget::AddEventListener(
    const std::u16string& type,
    v8::Local<v8::Object> listener,
    const std::optional<bindings::AddEventListenerOptionsOrBoolean>& options) {
  const FlatOptions flat = Flatten(options);
  if (listener.IsEmpty()) {
    return;
  }
  AddListener(type, listener, /*native_listener=*/nullptr, flat.capture,
              flat.passive, flat.once, SignalOf(options));
}

void EventTarget::AddNativeEventListener(const std::u16string& type,
                                         NativeEventListener* listener,
                                         bool capture,
                                         std::optional<bool> passive,
                                         AbortSignal* signal) {
  CHECK(listener);
  AddListener(type, v8::Local<v8::Object>(), listener, capture, passive,
              /*once=*/false, signal);
}

void EventTarget::AddListener(const std::u16string& type,
                              v8::Local<v8::Object> callback,
                              NativeEventListener* native_listener,
                              bool capture,
                              std::optional<bool> passive_option,
                              bool once,
                              AbortSignal* signal) {
  CHECK_NE(callback.IsEmpty(), !native_listener);
  v8::Isolate* const isolate = v8::Isolate::GetCurrent();
  // Blink's SetDefaultAddEventListenerOptions(): a touch or wheel listener of
  // a window, a document, its root element or its body that does not say
  // `passive` is passive, so that it cannot block scrolling.
  bool passive = passive_option.value_or(false);
  bool passive_forced = false;
  if (!passive_option &&
      (IsTouchScrollBlockingEvent(type) || IsWheelScrollBlockingEvent(type)) &&
      IsTopLevelNode()) {
    passive = true;
    passive_forced = true;
  }
  // A signal that has aborted adds nothing, as in Blink before anything else.
  if (signal && signal->Aborted()) {
    return;
  }
  // Nor does a target without an execution context, as a node of a document
  // whose frame went, which adopting the node later does not bring back.
  if (!ContextOfTarget()) {
    return;
  }
  if (!AllowsUnloadListener(*this, type)) {
    return;
  }
  // Blink makes a target's EventTargetData here, before it checks for the same
  // listener, and keeps it after its listeners are removed.
  has_event_target_data_ = true;
  // Blink's EventListenerMap::Add() adds nothing for the same listener of the
  // type and capture: a NativeEventListener is the same only as itself, and a
  // page's function never one of the Page's own, nor an event handler
  // attribute's listener, which is the handler's own, as Blink wraps the
  // handler in a JSEventHandler.
  for (EventListenerEntry* entry = first_listener_.Get(); entry;
       entry = entry->next()) {
    if (entry->type() != type || entry->capture() != capture) {
      continue;
    }
    if (native_listener
            ? entry->native_listener() == native_listener
            : !entry->native_listener() && !entry->attribute_handler() &&
                  entry->callback(isolate)->StrictEquals(callback)) {
      return;
    }
  }
  EventListenerEntry* entry = nullptr;
  if (native_listener) {
    entry = bindings::MakeGarbageCollected<EventListenerEntry>(
        type, native_listener, capture, passive,
        /*passive_specified=*/passive_option.has_value(), passive_forced);
  } else {
    entry = bindings::MakeGarbageCollected<EventListenerEntry>(
        isolate, type, callback, capture, passive, once,
        /*attribute_handler=*/false,
        /*passive_specified=*/passive_option.has_value(), passive_forced);
    entry->TakeRealms(isolate, callback);
  }
  if (last_listener_) {
    last_listener_->set_next(entry);
  } else {
    first_listener_ = entry;
  }
  last_listener_ = entry;
  if (signal) {
    entry->set_signal(signal);
    if (native_listener) {
      signal->AddAlgorithm(
          bindings::MakeGarbageCollected<RemoveNativeListenerAlgorithm>(
              this, type, native_listener, capture));
    } else {
      signal->AddAlgorithm(
          bindings::MakeGarbageCollected<RemoveListenerAlgorithm>(
              this, type, ListenerIdOf(isolate, callback, true), capture));
    }
  }
  ListenersChanged(type);
  DidAddListener(*entry);
}

void EventTarget::RemoveNativeEventListener(const std::u16string& type,
                                            NativeEventListener* listener,
                                            bool capture) {
  for (EventListenerEntry* entry = first_listener_.Get(); entry;
       entry = entry->next()) {
    if (entry->native_listener() == listener && entry->type() == type &&
        entry->capture() == capture) {
      RemoveEntry(entry);
      return;
    }
  }
}

Observable* EventTarget::When(
    const std::u16string& type,
    const bindings::ObservableEventListenerOptions& options) {
  return bindings::MakeGarbageCollected<Observable>(
      /*subscribe_callback=*/nullptr,
      bindings::MakeGarbageCollected<WhenSubscribeDelegate>(this, type,
                                                            options));
}

void EventTarget::RemoveEventListener(
    const std::u16string& type,
    v8::Local<v8::Object> listener,
    const std::optional<bindings::EventListenerOptionsOrBoolean>& options) {
  const bool capture = FlattenCapture(options);
  if (listener.IsEmpty()) {
    return;
  }
  RemoveListener(type, listener, capture);
}

void EventTarget::RemoveListener(const std::u16string& type,
                                 v8::Local<v8::Object> callback,
                                 bool capture) {
  for (EventListenerEntry* entry = first_listener_.Get(); entry;
       entry = entry->next()) {
    if (!entry->native_listener() && !entry->attribute_handler() &&
        entry->type() == type && entry->capture() == capture &&
        entry->callback(v8::Isolate::GetCurrent())->StrictEquals(callback)) {
      RemoveEntry(entry);
      return;
    }
  }
}

void EventTarget::RemoveMarkedListener(const std::u16string& type,
                                       double listener_id,
                                       bool capture) {
  v8::Isolate* const isolate = v8::Isolate::GetCurrent();
  const v8::HandleScope handle_scope(isolate);
  for (EventListenerEntry* entry = first_listener_.Get(); entry;
       entry = entry->next()) {
    if (!entry->native_listener() && !entry->attribute_handler() &&
        entry->type() == type && entry->capture() == capture &&
        ListenerIdOf(isolate, entry->callback(isolate), false) == listener_id) {
      RemoveEntry(entry);
      return;
    }
  }
}

bool EventTarget::HasBlockingWheelListeners() const {
  for (const EventListenerEntry* entry = first_listener_.Get(); entry;
       entry = entry->next()) {
    if (!entry->passive() && IsWheelScrollBlockingEvent(entry->type())) {
      return true;
    }
  }
  return false;
}

bool EventTarget::HasEventListeners(std::u16string_view type) const {
  for (EventListenerEntry* entry = first_listener_.Get(); entry;
       entry = entry->next()) {
    if (entry->type() == type) {
      return true;
    }
  }
  return false;
}

bool EventTarget::HasCapturingEventListeners(std::u16string_view type) const {
  for (EventListenerEntry* entry = first_listener_.Get(); entry;
       entry = entry->next()) {
    if (entry->type() == type && entry->capture()) {
      return true;
    }
  }
  return false;
}

void EventTarget::RemoveAllEventListeners() {
  // A dispatch that runs skips them from now on.
  while (EventListenerEntry* const entry = first_listener_.Get()) {
    RemoveEntry(entry);
  }
}

void EventTarget::CopyListenersNotFromMarkupTo(EventTarget& target) const {
  for (const EventListenerEntry* entry = first_listener_.Get(); entry;
       entry = entry->next()) {
    if (!entry->from_content_attribute()) {
      target.AddCopyOfListener(*entry);
    }
  }
}

void EventTarget::AddCopyOfListener(const EventListenerEntry& entry) {
  v8::Isolate* const isolate = v8::Isolate::GetCurrent();
  for (const EventListenerEntry* current = first_listener_.Get(); current;
       current = current->next()) {
    if (current->IsSameListener(isolate, entry)) {
      return;
    }
  }
  has_event_target_data_ = true;
  EventListenerEntry* const copy = entry.Copy(isolate);
  if (last_listener_) {
    last_listener_->set_next(copy);
  } else {
    first_listener_ = copy;
  }
  last_listener_ = copy;
  ListenersChanged(copy->type());
  DidAddListener(*copy);
}

void EventTarget::RemoveCopyOfListener(const EventListenerEntry& entry) {
  v8::Isolate* const isolate = v8::Isolate::GetCurrent();
  for (EventListenerEntry* current = first_listener_.Get(); current;
       current = current->next()) {
    if (current->IsSameListener(isolate, entry)) {
      RemoveEntry(current);
      return;
    }
  }
}

void EventTarget::RemoveEntry(EventListenerEntry* entry) {
  entry->set_removed();
  EventListenerEntry* previous = nullptr;
  for (EventListenerEntry* current = first_listener_.Get(); current;
       current = current->next()) {
    if (current != entry) {
      previous = current;
      continue;
    }
    if (previous) {
      previous->set_next(entry->next());
    } else {
      first_listener_ = entry->next();
    }
    if (last_listener_ == entry) {
      last_listener_ = previous;
    }
    entry->set_next(nullptr);
    ListenersChanged(entry->type());
    DidRemoveListener(*entry);
    return;
  }
}

v8::Local<v8::Value> EventTarget::AttributeEventHandler(
    v8::Isolate* isolate,
    std::u16string_view type) {
  for (EventListenerEntry* entry = first_listener_.Get(); entry;
       entry = entry->next()) {
    if (entry->attribute_handler() && entry->type() == type) {
      return HandlerOf(isolate, *entry);
    }
  }
  return v8::Null(isolate);
}

v8::Local<v8::Value> EventTarget::HandlerOf(v8::Isolate* isolate,
                                            EventListenerEntry& entry) {
  // Blink's JSEventHandlerForContentAttribute::GetListenerObject(): a raw
  // handler is compiled once, and one that failed to stays null.
  RawEventHandler* const raw_handler = entry.raw_handler();
  if (!raw_handler) {
    return entry.callback(isolate);
  }
  if (raw_handler->did_compile()) {
    return v8::Null(isolate);
  }
  // Compiling reports a body that does not parse, which runs the window's
  // error listeners, so the entry stays as long as this does.
  const cppgc::Persistent<EventListenerEntry> kept(&entry);
  const cppgc::Persistent<RawEventHandler> kept_handler(raw_handler);
  const v8::Local<v8::Value> compiled = raw_handler->Compile(isolate, *this);
  if (compiled->IsFunction() && entry.raw_handler() == raw_handler) {
    entry.set_compiled_handler(isolate, compiled.As<v8::Object>());
  }
  return compiled;
}

void EventTarget::SetAttributeEventHandler(v8::Isolate* isolate,
                                           const std::u16string& type,
                                           v8::Local<v8::Value> handler) {
  EventListenerEntry* existing = nullptr;
  for (EventListenerEntry* entry = first_listener_.Get(); entry;
       entry = entry->next()) {
    if (entry->attribute_handler() && entry->type() == type) {
      existing = entry;
      break;
    }
  }
  if (!handler->IsObject()) {
    if (existing) {
      RemoveEntry(existing);
    }
    return;
  }
  if (existing) {
    existing->set_callback(isolate, handler.As<v8::Object>());
    existing->TakeRealms(isolate, handler.As<v8::Object>());
    return;
  }
  // Blink's EventTarget::SetAttributeEventListener() adds it as any listener,
  // which makes the target's EventTargetData.
  if (!AllowsUnloadListener(*this, type)) {
    return;
  }
  has_event_target_data_ = true;
  EventListenerEntry* const entry =
      bindings::MakeGarbageCollected<EventListenerEntry>(
          isolate, type, handler.As<v8::Object>(), /*capture=*/false,
          /*passive=*/false, /*once=*/false, /*attribute_handler=*/true);
  entry->TakeRealms(isolate, handler.As<v8::Object>());
  if (last_listener_) {
    last_listener_->set_next(entry);
  } else {
    first_listener_ = entry;
  }
  last_listener_ = entry;
  ListenersChanged(type);
  DidAddListener(*entry);
}

void EventTarget::SetAttributeEventListener(const std::u16string& type,
                                            RawEventHandler* handler) {
  EventListenerEntry* existing = nullptr;
  for (EventListenerEntry* entry = first_listener_.Get(); entry;
       entry = entry->next()) {
    if (entry->attribute_handler() && entry->type() == type) {
      existing = entry;
      break;
    }
  }
  if (!handler) {
    if (existing) {
      RemoveEntry(existing);
    }
    return;
  }
  if (existing) {
    existing->set_raw_handler(handler);
    return;
  }
  if (!AllowsUnloadListener(*this, type)) {
    return;
  }
  has_event_target_data_ = true;
  v8::Isolate* const isolate = v8::Isolate::GetCurrent();
  EventListenerEntry* const entry =
      bindings::MakeGarbageCollected<EventListenerEntry>(
          isolate, type, v8::Local<v8::Object>(), /*capture=*/false,
          /*passive=*/false, /*once=*/false, /*attribute_handler=*/true);
  entry->set_raw_handler(handler);
  if (last_listener_) {
    last_listener_->set_next(entry);
  } else {
    first_listener_ = entry;
  }
  last_listener_ = entry;
  ListenersChanged(type);
  DidAddListener(*entry);
}

Node* EventTarget::ToNode() {
  return nullptr;
}

Window* EventTarget::ToWindow() {
  return nullptr;
}

bool EventTarget::IsTopLevelNode() {
  if (ToWindow()) {
    return true;
  }
  Node* const node = ToNode();
  if (!node) {
    return false;
  }
  Document& document = node->GetDocument();
  return node->IsDocumentNode() || document.DocumentElement() == node ||
         document.Body() == node;
}

ExecutionContext* EventTarget::ContextOfTarget() {
  if (Window* const window = ToWindow()) {
    return window;
  }
  ExecutionContext* context = nullptr;
  if (Node* const node = ToNode()) {
    // A document that a reused window left has none, as Window::SetDocument()
    // takes the old document's window, as Document::Shutdown() leaves none.
    context = node->GetDocument().ContextWindow();
  } else if (const std::optional<ExecutionContext*> owner = OwnerContext()) {
    context = *owner;
  } else if (HasWrapper()) {
    v8::Isolate* const isolate = v8::Isolate::GetCurrent();
    v8::Local<v8::Context> creation_context;
    if (bindings::ToV8(isolate, this)
            .As<v8::Object>()
            ->GetCreationContext(isolate)
            .ToLocal(&creation_context)) {
      context = ExecutionContext::From(isolate, creation_context);
    }
  } else {
    // One that no script has seen yet, which only the library fires at, is
    // of the context it fires in.
    return &ExecutionContext::Current();
  }
  return context && context->HasContext() ? context : nullptr;
}

std::optional<ExecutionContext*> EventTarget::OwnerContext() {
  return std::nullopt;
}

bool EventTarget::DispatchEventForBindings(
    Event* event,
    bindings::ExceptionState& exception_state) {
  if (!event->WasInitialized()) {
    exception_state.ThrowDOMException("InvalidStateError",
                                      "The event provided is uninitialized.");
    return false;
  }
  if (event->IsBeingDispatched()) {
    exception_state.ThrowDOMException("InvalidStateError",
                                      "The event is already being dispatched.");
    return false;
  }
  // A target whose execution context is gone dispatches nothing, and the
  // event keeps no target.
  if (!ContextOfTarget()) {
    return false;
  }
  event->SetTrusted(false);
  // Whether a listener canceled it, not whether a default event handler
  // handled it.
  return DispatchEventInternal(event) !=
         DispatchEventResult::kCanceledByEventHandler;
}

bool EventTarget::DispatchEvent(Event* event) {
  return DispatchEventWithResult(event) == DispatchEventResult::kNotCanceled;
}

DispatchEventResult EventTarget::DispatchEventWithResult(Event* event) {
  return DispatchEventInternal(event);
}

DispatchEventResult EventTarget::DispatchEventInternal(Event* event) {
  // Blink's EventTarget::DispatchEventInternal().
  event->SetTarget(this);
  event->SetCurrentTarget(this);
  event->SetPhase(Event::Phase::kAtTarget);
  // A target that never had a listener has no EventTargetData in Blink, and
  // its dispatch counts as not canceled, even for an event canceled before.
  const DispatchEventResult result =
      has_event_target_data_
          ? (FireEventListeners(event), GetDispatchEventResult(*event))
          : DispatchEventResult::kNotCanceled;
  if (bindings::PerIsolateData::From(v8::Isolate::GetCurrent())
          ->features()
          .IsEnabled(
              bindings::RuntimeFeature::kClearCurrentTargetAfterDispatch)) {
    event->SetCurrentTarget(nullptr);
  }
  event->SetPhase(Event::Phase::kNone);
  return result;
}

bool EventTarget::DispatchEventWithTarget(Event* event, EventTarget* target) {
  // Blink's LocalDOMWindow::DispatchEvent(), which leaves the current target
  // and the phase as they are.
  event->SetTarget(target);
  event->SetCurrentTarget(this);
  event->SetPhase(Event::Phase::kAtTarget);
  if (!has_event_target_data_) {
    return true;
  }
  FireEventListeners(event);
  return GetDispatchEventResult(*event) == DispatchEventResult::kNotCanceled;
}

// static
DispatchEventResult EventTarget::GetDispatchEventResult(const Event& event) {
  if (event.DefaultPrevented()) {
    return DispatchEventResult::kCanceledByEventHandler;
  }
  if (event.DefaultHandled()) {
    return DispatchEventResult::kCanceledByDefaultEventHandler;
  }
  return DispatchEventResult::kNotCanceled;
}

bool EventTarget::FireEventListeners(Event* event) {
  if (!has_event_target_data_) {
    return false;
  }
  // The listeners of the prefixed type run only where none is of the event's
  // own, and see the event with theirs.
  const std::u16string_view legacy_type = LegacyTypeOf(*event);
  if (legacy_type.empty() || HasEventListeners(event->Type())) {
    return FireListenersOfType(event);
  }
  const std::u16string type = event->Type();
  event->SetType(std::u16string(legacy_type));
  const bool fired = FireListenersOfType(event);
  event->SetType(type);
  return fired;
}

bool EventTarget::FireListenersOfType(Event* event) {
  v8::Isolate* const isolate = v8::Isolate::GetCurrent();
  // Don't reenter V8 once its execution is terminating.
  if (isolate->IsExecutionTerminating()) {
    return false;
  }
  // A copy, so that listeners that a listener adds wait for the next event,
  // and Persistent, so that the collector keeps them while scripts run.
  std::vector<cppgc::Persistent<EventListenerEntry>> entries;
  for (EventListenerEntry* entry = first_listener_.Get(); entry;
       entry = entry->next()) {
    if (entry->type() == event->Type()) {
      entries.emplace_back(entry);
    }
  }
  if (entries.empty()) {
    return false;
  }
  // Blink's EventTarget::FireEventListeners() fires nothing at a target whose
  // execution context is gone, and JSBasedEventListener::Invoke() nothing
  // once the target's has been destroyed, so that a listener that removes the
  // target's frame leaves the rest unrun.
  ExecutionContext* const target_context = ContextOfTarget();
  if (!target_context) {
    return false;
  }
  const cppgc::Persistent<ExecutionContext> kept_target_context(target_context);
  bool fired = false;
  for (const cppgc::Persistent<EventListenerEntry>& entry : entries) {
    if (event->ImmediatePropagationStopped()) {
      break;
    }
    if (entry->removed() || !ShouldFire(*entry, *event)) {
      continue;
    }
    if (entry->once()) {
      RemoveEntry(entry.Get());
    }
    // Blink's loop calls a NativeEventListener's Invoke() and none of
    // JSBasedEventListener::Invoke()'s steps below: no realm is checked, and
    // window.event stays what it was. Nor is the target's context checked
    // again, which only the start of the loop does.
    if (NativeEventListener* const native_listener = entry->native_listener()) {
      event->SetHandlingPassive(PassiveModeOf(*entry));
      native_listener->Invoke(target_context, event);
      fired = true;
      event->SetHandlingPassive(Event::PassiveMode::kNotPassive);
      if (isolate->IsExecutionTerminating()) {
        break;
      }
      continue;
    }
    // JSBasedEventListener::Invoke(): the listener runs in its own realm, whose
    // window's current event is the event while it runs, which window.event
    // gives, unless the listener is in a shadow tree, and then what it was
    // before. The event gets its wrapper in the target's realm if it has none
    // yet.
    const v8::Local<v8::Value> listener = entry->attribute_handler()
                                              ? HandlerOf(isolate, *entry)
                                              : entry->callback(isolate);
    v8::Local<v8::Context> listener_context;
    if (!listener->IsObject() ||
        !listener.As<v8::Object>()->GetCreationContext(isolate).ToLocal(
            &listener_context)) {
      listener_context = isolate->GetCurrentContext();
      // CallbackInterfaceBase: an object that cannot be called and has no
      // creation context, as a revoked proxy of an object, has no relevant
      // realm, and GetScriptStateOrReportError() throws Blink's SecurityError
      // from C++, which no one hears, so that it runs nothing.
      if (listener->IsObject() && !entry->attribute_handler() &&
          !listener.As<v8::Object>()->IsCallable()) {
        fired = true;
        continue;
      }
    } else if (!entry->attribute_handler() &&
               !listener.As<v8::Object>()->IsCallable() &&
               !entry->incumbent_reaches_relevant()) {
      // Nor one that the incumbent realm that added it could not reach then,
      // as one of another origin.
      fired = true;
      continue;
    }
    const v8::Context::Scope listener_scope(listener_context);
    Window* const window = Window::From(isolate, listener_context);
    // A listener of a realm whose context has gone, as a window that its
    // frame left, or a removed frame's, runs nothing (ContextIsValid()), and
    // neither does one at a target whose context has gone since.
    const ExecutionContext* const listener_execution_context =
        ExecutionContext::From(isolate, listener_context);
    if ((listener_execution_context &&
         !listener_execution_context->HasContext()) ||
        (entry->relevant() && !entry->relevant()->HasContext()) ||
        !target_context->HasContext()) {
      fired = true;
      continue;
    }
    // Nor one of another window than the target's that may no longer access
    // it, as document.domain may have parted them since it was added, which
    // BindingSecurity checks before the event gets its wrapper there, with a
    // console message of the listener's window of why.
    if (window && listener_execution_context != target_context &&
        target_context->IsWindow()) {
      const Window& target_window = static_cast<const Window&>(*target_context);
      if (window->HasDocument() && target_window.HasDocument() &&
          !Window::CanAccess(*window, target_window)) {
        // None of a window whose document has no URL, as
        // LocalDOMWindow::PrintErrorMessage() prints no empty one.
        const std::u16string message =
            target_window.CrossDomainAccessErrorMessage(
                window, Window::CrossDocumentAccessPolicy::kDisallowed);
        if (!message.empty()) {
          window->AddConsoleMessage(ConsoleLevel::kError,
                                    base::UTF16ToUTF8(message));
        }
        fired = true;
        continue;
      }
    }
    // At a copy that a <use> shows, the element that it is a copy of.
    const v8::Local<v8::Value> current_target =
        event->CurrentTarget()->ToV8(isolate);
    v8::Local<v8::Context> event_context;
    if (!ExecutionContext::V8ContextOf(isolate, target_context)
             .ToLocal(&event_context)) {
      event_context = listener_context;
    }
    v8::Local<v8::Value> event_wrapper;
    {
      const bindings::ReceiverRealmScope event_scope(isolate, event_context);
      event_wrapper = event->ToV8(isolate);
    }
    event->SetHandlingPassive(PassiveModeOf(*entry));
    const cppgc::Persistent<Event> previous_event(
        window ? window->CurrentEvent() : nullptr);
    // Not for a listener whose event comes from a shadow tree: the path's
    // node at its invocation was in one, with
    // TargetInShadowDeterminedBeforeListener, on for stable, or else the
    // target is in one now, as Blink's JSBasedEventListener reads it.
    if (window && !InvocationTargetInShadowTree(*event)) {
      window->SetCurrentEvent(event);
    }
    // CallbackInvokeHelper backs up the incumbent realm that gave the
    // listener, around the microtasks that it runs once it returns, so that a
    // promise job with no script of a page's on the stack, such as a bound
    // native function, takes it: the listener's own realm for a handler that
    // markup gave, which Blink compiles in its document's window.
    std::optional<v8::Context::BackupIncumbentScope> incumbent_scope;
    {
      v8::Local<v8::Context> incumbent_context;
      if (!ExecutionContext::V8ContextOf(isolate, entry->incumbent())
               .ToLocal(&incumbent_context)) {
        incumbent_context = listener_context;
      }
      incumbent_scope.emplace(incumbent_context);
    }
    if (!ExecutionContext::IsCallbackRunnable(isolate, listener_context,
                                              entry->incumbent())) {
      // IsRunnableOrThrowException(): a listener that a script of a realm
      // whose context has gone since added throws an Error that no script
      // threw, which V8 gives no message listener, so that it only sets the
      // event's legacy flag.
      event->LegacySetDidListenersThrowFlag();
    } else if (entry->attribute_handler()) {
      if (listener->IsObject()) {
        CallAttributeHandler(isolate, listener.As<v8::Object>(), *this,
                             current_target, event_wrapper, event);
      }
    } else {
      CallListener(isolate, listener.As<v8::Object>(), current_target,
                   event_wrapper, event);
    }
    fired = true;
    if (window) {
      window->SetCurrentEvent(previous_event.Get());
    }
    event->SetHandlingPassive(Event::PassiveMode::kNotPassive);
    if (isolate->IsExecutionTerminating()) {
      break;
    }
  }
  return fired;
}

}  // namespace mitto
