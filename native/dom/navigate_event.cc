// Copyright 2021 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/dom/navigate_event.h"

#include <stddef.h>

#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include "base/functional/bind.h"
#include "base/functional/callback.h"
#include "base/numerics/safe_conversions.h"
#include "base/strings/strcat.h"
#include "base/strings/utf_string_conversions.h"
#include "mitto/bindings/exception_state.h"
#include "mitto/bindings/script_promise.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/bindings/v8_conversions.h"
#include "mitto/bindings/v8_navigate_event.h"
#include "mitto/dom/abort_controller.h"
#include "mitto/dom/abort_signal.h"
#include "mitto/dom/document.h"
#include "mitto/dom/element.h"
#include "mitto/dom/form_data.h"
#include "mitto/dom/frame.h"
#include "mitto/dom/heap_value_vector.h"
#include "mitto/dom/navigation.h"
#include "mitto/dom/navigation_destination.h"
#include "mitto/dom/navigation_precommit_controller.h"
#include "mitto/dom/navigation_scroll.h"
#include "mitto/dom/window.h"
#include "url/origin.h"
#include "v8/include/cppgc/persistent.h"
#include "v8/include/cppgc/visitor.h"
#include "v8/include/v8-context.h"
#include "v8/include/v8-exception.h"
#include "v8/include/v8-external.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-microtask-queue.h"
#include "v8/include/v8-primitive.h"
#include "v8/include/v8-promise.h"

namespace mitto {
namespace {

// KURL::ElidedString().
std::string Elided(const std::string& spec) {
  if (spec.size() <= 1024) {
    return spec;
  }
  return base::StrCat({std::string_view(spec).substr(0, 511), "...",
                       std::string_view(spec).substr(spec.size() - 510)});
}

// Takes the handlers out of `list`, as calling one may change it. The caller's
// handle scope holds each until all have been called.
std::vector<v8::Local<v8::Function>> TakeHandlers(
    v8::Isolate* isolate,
    HeapValueVector<v8::TracedReference<v8::Function>>& list) {
  std::vector<v8::Local<v8::Function>> handlers;
  handlers.reserve(list.size());
  for (const v8::TracedReference<v8::Function>& handler : list) {
    handlers.push_back(handler.Get(isolate));
  }
  list.clear();
  return handlers;
}

// What a callback that gives a Promise<undefined> gives: a promise that
// adopts what it returned, or one rejected with what it threw, as Web IDL
// converts a callback's result.
v8::Local<v8::Value> Invoke(v8::Isolate* isolate,
                            v8::Local<v8::Function> function,
                            int argc,
                            v8::Local<v8::Value>* argv) {
  const v8::Local<v8::Context> context = isolate->GetCurrentContext();
  const v8::TryCatch try_catch(isolate);
  v8::Local<v8::Value> result;
  // V8ScriptRunner::CallFunction(), which runs microtasks once the handler
  // returns if nothing that runs them encloses it, and holds back those that
  // a call inside it would run.
  bool returned = false;
  {
    const v8::MicrotasksScope microtasks_scope(
        context, v8::MicrotasksScope::kRunMicrotasks);
    returned = function->Call(context, v8::Undefined(isolate), argc, argv)
                   .ToLocal(&result);
  }
  // Web IDL converts what it returned to a promise there, with Promise
  // Resolve, which keeps a promise as it is and reads a thenable's `then`
  // before another handler runs, so what a later one's microtasks do to it
  // comes too late.
  if (returned) {
    const v8::Local<v8::Promise> promise =
        bindings::PromiseResolve(isolate, result);
    if (promise.IsEmpty()) {
      return v8::Undefined(isolate);
    }
    return promise;
  }
  v8::Local<v8::Promise::Resolver> rejected;
  if (!try_catch.HasCaught() || !try_catch.CanContinue() ||
      !v8::Promise::Resolver::New(context).ToLocal(&rejected)) {
    return v8::Undefined(isolate);
  }
  std::ignore = rejected->Reject(context, try_catch.Exception());
  return rejected->GetPromise();
}

// Blink's PromiseAll::WaitForAll(): `on_fulfilled` runs once every one of
// `values`, as a promise that adopts it, has fulfilled, and `on_rejected`
// with the reason of the first that is rejected, each from a microtask, also
// for none.
class AllPromises {
 public:
  static void Wait(v8::Isolate* isolate,
                   const std::vector<v8::Local<v8::Value>>& values,
                   base::OnceClosure on_fulfilled,
                   base::OnceCallback<void(v8::Local<v8::Value>)> on_rejected) {
    std::vector<v8::Local<v8::Value>> all = values;
    if (all.empty()) {
      all.push_back(v8::Undefined(isolate));
    }
    auto* const waiter = new AllPromises(all.size(), std::move(on_fulfilled),
                                         std::move(on_rejected));
    const v8::Local<v8::Context> context = isolate->GetCurrentContext();
    const v8::Local<v8::External> data =
        v8::External::New(isolate, waiter, v8::kExternalPointerTypeTagDefault);
    for (const v8::Local<v8::Value> value : all) {
      // A promise that a handler gave is reacted to as it is, as Blink's
      // ScriptPromise::FromV8Value() keeps one, and anything else first
      // becomes one.
      const v8::Local<v8::Promise> promise =
          bindings::PromiseResolve(isolate, value);
      v8::Local<v8::Function> fulfilled;
      v8::Local<v8::Function> rejected;
      if (promise.IsEmpty() ||
          !v8::Function::New(context, &AllPromises::OnFulfilled, data)
               .ToLocal(&fulfilled) ||
          !v8::Function::New(context, &AllPromises::OnRejected, data)
               .ToLocal(&rejected) ||
          promise->Then(context, fulfilled, rejected).IsEmpty()) {
        // Only a context that has gone fails these, and nothing settles then.
        waiter->Settled();
      }
    }
  }

 private:
  AllPromises(size_t count,
              base::OnceClosure on_fulfilled,
              base::OnceCallback<void(v8::Local<v8::Value>)> on_rejected)
      : pending_(count),
        outstanding_(count),
        on_fulfilled_(std::move(on_fulfilled)),
        on_rejected_(std::move(on_rejected)) {}

  static AllPromises& From(const v8::FunctionCallbackInfo<v8::Value>& info) {
    return *static_cast<AllPromises*>(info.Data().As<v8::External>()->Value(
        v8::kExternalPointerTypeTagDefault));
  }

  static void OnFulfilled(const v8::FunctionCallbackInfo<v8::Value>& info) {
    AllPromises& waiter = From(info);
    if (--waiter.pending_ == 0 && !waiter.done_) {
      waiter.done_ = true;
      std::move(waiter.on_fulfilled_).Run();
    }
    waiter.Settled();
  }

  static void OnRejected(const v8::FunctionCallbackInfo<v8::Value>& info) {
    AllPromises& waiter = From(info);
    if (!waiter.done_) {
      waiter.done_ = true;
      std::move(waiter.on_rejected_).Run(info[0]);
    }
    waiter.Settled();
  }

  // Goes once every promise has settled. One that never settles keeps the
  // waiter, but not what its callbacks hold weakly, for as long as the
  // process runs.
  void Settled() {
    if (--outstanding_ == 0) {
      delete this;
    }
  }

  size_t pending_;
  size_t outstanding_;
  bool done_ = false;
  base::OnceClosure on_fulfilled_;
  base::OnceCallback<void(v8::Local<v8::Value>)> on_rejected_;
};

}  // namespace

NavigateEvent::Fields::Fields() = default;
NavigateEvent::Fields::Fields(const Fields&) = default;
NavigateEvent::Fields& NavigateEvent::Fields::operator=(const Fields&) =
    default;
NavigateEvent::Fields::~Fields() = default;

// static
NavigateEvent* NavigateEvent::Create(Window* window,
                                     const Fields& fields,
                                     v8::Local<v8::Value> info,
                                     AbortController* controller) {
  NavigateEvent* const event = bindings::MakeGarbageCollected<NavigateEvent>(
      window, fields, info, controller);
  event->SetTrusted(true);
  return event;
}

// static
NavigateEvent* NavigateEvent::Create(const std::u16string& type,
                                     const bindings::NavigateEventInit& init) {
  return bindings::MakeGarbageCollected<NavigateEvent>(&Window::Current(), type,
                                                       init);
}

// static
bindings::ScriptWrappable* NavigateEvent::CreateForKnownGap(
    const bindings::WrapperTypeInfo& info) {
  Fields fields;
  fields.navigation_type = u"push";
  fields.cancelable = false;
  return bindings::MakeForKnownGap<NavigateEvent>(
      info, bindings::V8NavigateEvent::kWrapperTypeInfo, nullptr, fields,
      v8::Local<v8::Value>(), AbortController::Create());
}

NavigateEvent::NavigateEvent(Window* window,
                             const Fields& fields,
                             v8::Local<v8::Value> info,
                             AbortController* controller)
    : Event(u"navigate",
            [&fields] {
              bindings::EventInit init;
              init.cancelable = fields.cancelable;
              return init;
            }()),
      window_(window),
      navigation_type_(fields.navigation_type),
      destination_(fields.destination),
      can_intercept_(fields.can_intercept),
      user_initiated_(fields.user_initiated),
      hash_change_(fields.hash_change),
      has_ua_visual_transition_(false),
      download_request_(fields.download_request),
      source_element_(fields.source_element),
      form_data_(fields.form_data),
      url_(fields.url),
      fragment_(fields.fragment),
      load_type_(fields.load_type),
      state_object_(fields.state_object),
      destination_item_(fields.destination_item),
      controller_(controller),
      signal_(controller->Signal()) {
  if (!info.IsEmpty()) {
    info_.Reset(v8::Isolate::GetCurrent(), info);
  }
}

NavigateEvent::NavigateEvent(Window* window,
                             const std::u16string& type,
                             const bindings::NavigateEventInit& init)
    : Event(type, init),
      window_(window),
      navigation_type_(init.navigation_type),
      // Required, so the bindings have checked that each is there.
      destination_(*init.destination),
      can_intercept_(init.can_intercept),
      user_initiated_(init.user_initiated),
      hash_change_(init.hash_change),
      has_ua_visual_transition_(init.has_ua_visual_transition),
      download_request_(init.download_request),
      source_element_(init.source_element),
      form_data_(init.form_data),
      url_(),
      fragment_(false),
      load_type_(FrameLoadType::kStandard),
      state_object_(),
      destination_item_(),
      signal_(*init.signal) {
  if (init.info) {
    info_.Reset(v8::Isolate::GetCurrent(), *init.info);
  }
}

NavigateEvent::~NavigateEvent() = default;

const bindings::WrapperTypeInfo* NavigateEvent::GetWrapperTypeInfo() const {
  return &bindings::V8NavigateEvent::kWrapperTypeInfo;
}

void NavigateEvent::Trace(cppgc::Visitor* visitor) const {
  Event::Trace(visitor);
  visitor->Trace(window_);
  visitor->Trace(destination_);
  visitor->Trace(source_element_);
  visitor->Trace(form_data_);
  visitor->Trace(info_);
  visitor->Trace(controller_);
  visitor->Trace(signal_);
  visitor->Trace(handlers_);
  visitor->Trace(precommit_handlers_);
  visitor->Trace(handler_results_);
}

v8::Local<v8::Value> NavigateEvent::Info() const {
  v8::Isolate* const isolate = v8::Isolate::GetCurrent();
  if (info_.IsEmpty()) {
    return v8::Undefined(isolate);
  }
  return info_.Get(isolate);
}

bool NavigateEvent::PerformSharedChecks(
    std::string_view function_name,
    bindings::ExceptionState& exception_state) {
  if (!window_ || !window_->HasContext()) {
    exception_state.ThrowDOMException(
        "InvalidStateError",
        base::StrCat(
            {function_name, "() may not be called in a detached window."}));
    return false;
  }
  if (!IsTrusted()) {
    exception_state.ThrowDOMException(
        "SecurityError",
        base::StrCat(
            {function_name, "() may only be called on a trusted event."}));
    return false;
  }
  if (DefaultPrevented()) {
    exception_state.ThrowDOMException(
        "InvalidStateError",
        base::StrCat({function_name,
                      "() may not be called if the event has been canceled."}));
    return false;
  }
  return true;
}

void NavigateEvent::Intercept(
    const bindings::NavigationInterceptOptions& options,
    bindings::ExceptionState& exception_state) {
  if (!PerformSharedChecks("intercept", exception_state)) {
    return;
  }
  if (!can_intercept_) {
    const GURL document_url(window_->GetDocument().UrlForBinding());
    exception_state.ThrowDOMException(
        "SecurityError",
        base::StrCat({"A navigation with URL '", Elided(url_.spec()),
                      "' cannot be intercepted by in a window with origin '",
                      url::Origin::Create(document_url).Serialize(),
                      "' and URL '", Elided(document_url.spec()), "'."}));
    return;
  }
  if (!IsBeingDispatched()) {
    exception_state.ThrowDOMException(
        "InvalidStateError",
        "intercept() may only be called while the navigate event is being "
        "dispatched.");
    return;
  }
  v8::Isolate* const isolate = v8::Isolate::GetCurrent();
  if (options.precommit_handler) {
    if (!Cancelable()) {
      // Blink's message, which lacks a space.
      exception_state.ThrowDOMException(
          "InvalidStateError",
          "intercept() may only be called with a precommitHandler when the"
          "navigate event is cancelable.");
      return;
    }
    precommit_handlers_.emplace_back(isolate, *options.precommit_handler);
  }
  // A value that another call gave already changes, with the console's
  // warning.
  const auto set_option = [this](std::optional<std::u16string>& kept,
                                 const std::optional<std::u16string>& value,
                                 std::string_view option) {
    if (!value) {
      return;
    }
    if (kept && *kept != *value) {
      window_->AddConsoleMessage(
          ConsoleLevel::kWarning,
          base::StrCat({"The \"", base::UTF16ToUTF8(*value),
                        "\" value for intercept()'s ", option,
                        " will override the previously-passed value of \"",
                        base::UTF16ToUTF8(*kept), "\"."}));
    }
    kept = value;
  };
  set_option(focus_reset_, options.focus_reset, "focusReset option");
  set_option(scroll_behavior_, options.scroll, "scroll option");
  intercept_state_ = InterceptState::kIntercepted;
  if (options.handler) {
    handlers_.emplace_back(isolate, *options.handler);
  }
}

void NavigateEvent::AddHandler(v8::Local<v8::Function> handler,
                               bindings::ExceptionState& exception_state) {
  // NavigationPrecommitController::addHandler(): only before the commit.
  if (intercept_state_ != InterceptState::kIntercepted) {
    exception_state.ThrowDOMException("InvalidStateError",
                                      "navigation has already committed.");
    return;
  }
  handlers_.emplace_back(v8::Isolate::GetCurrent(), handler);
}

void NavigateEvent::Scroll(bindings::ExceptionState& exception_state) {
  if (!PerformSharedChecks("scroll", exception_state)) {
    return;
  }
  const auto refuse = [&exception_state](const char* message) {
    exception_state.ThrowDOMException("InvalidStateError", message);
  };
  switch (intercept_state_) {
    case InterceptState::kFinished:
      refuse("scroll() may not be called after transition completes");
      return;
    case InterceptState::kScrolled:
      refuse("scroll() already called");
      return;
    case InterceptState::kNone:
      refuse("intercept() must be called before scroll()");
      return;
    case InterceptState::kIntercepted:
      refuse("scroll() may not be called before commit.");
      return;
    case InterceptState::kCommitted:
      ProcessScrollBehavior();
      return;
  }
}

void NavigateEvent::ProcessScrollBehavior() {
  CHECK(intercept_state_ == InterceptState::kCommitted);
  intercept_state_ = InterceptState::kScrolled;
  NavigationScroll& navigation_scroll =
      window_->GetDocument().EnsureNavigationScroll();
  // Blink asks FragmentAnchor::TryCreate() for an anchor that does not scroll
  // first, which only a text fragment has.
  navigation_scroll.ScrollToStart();
  // `auto` whatever the entry says, since the scroll is what was asked for.
  navigation_scroll.ProcessScrollForSameDocumentNavigation(
      url_, load_type_,
      destination_item_ ? destination_item_->scroll_offset : std::nullopt,
      ScrollRestorationType::kAuto);
}

void NavigateEvent::PotentiallyProcessScrollBehavior() {
  if (intercept_state_ == InterceptState::kCommitted &&
      scroll_behavior_ != u"manual") {
    ProcessScrollBehavior();
  }
}

void NavigateEvent::MaybeCommitImmediately() {
  if (precommit_handlers_.empty()) {
    CommitNow();
    return;
  }
  // The frame's progress starts for the precommit handlers.
  window_->Navigation()->StartProgress();
  v8::Isolate* const isolate = v8::Isolate::GetCurrent();
  const std::vector<v8::Local<v8::Function>> handlers =
      TakeHandlers(isolate, precommit_handlers_);
  NavigationPrecommitController* const controller =
      NavigationPrecommitController::Create(this);
  v8::Local<v8::Value> argument = bindings::ToV8(isolate, controller);
  std::vector<v8::Local<v8::Value>> results;
  for (const v8::Local<v8::Function> handler : handlers) {
    results.push_back(Invoke(isolate, handler, 1, &argument));
  }
  // Weak, as a promise that never settles would keep the event, and its
  // window, alive: the window's Navigation keeps the event while the
  // navigation is ongoing, which is all the time the event needs.
  const cppgc::WeakPersistent<NavigateEvent> self(this);
  AllPromises::Wait(isolate, results,
                    base::BindOnce(
                        [](const cppgc::WeakPersistent<NavigateEvent>& event) {
                          if (event) {
                            event->CommitNow();
                          }
                        },
                        self),
                    base::BindOnce(
                        [](const cppgc::WeakPersistent<NavigateEvent>& event,
                           v8::Local<v8::Value> reason) {
                          if (event) {
                            event->ReactDone(/*fulfilled=*/false, reason);
                          }
                        },
                        self));
}

void NavigateEvent::CommitNow() {
  if (Signal()->Aborted() || !window_ || !window_->HasContext()) {
    return;
  }
  intercept_state_ = InterceptState::kCommitted;
  Navigation* const navigation = window_->Navigation();
  // DocumentLoader::UpdateForSameDocumentNavigation() starts it otherwise.
  navigation->StartProgress();
  // popstate for a traversal, and for a navigation to a fragment that no
  // navigate() asked for.
  const bool traverse = load_type_ == FrameLoadType::kBackForward;
  const bool fire_popstate =
      traverse || (fragment_ && !navigation->HasOngoingTracker());
  navigation->RunUrlAndHistoryUpdateSteps(
      url_, destination_item_ ? &*destination_item_ : nullptr, state_object_,
      load_type_, fire_popstate);
}

void NavigateEvent::FinalizeNavigationActionPromisesList() {
  v8::Isolate* const isolate = v8::Isolate::GetCurrent();
  for (const v8::Local<v8::Function> handler :
       TakeHandlers(isolate, handlers_)) {
    handler_results_.emplace_back(isolate,
                                  Invoke(isolate, handler, 0, nullptr));
  }
}

void NavigateEvent::React() {
  v8::Isolate* const isolate = v8::Isolate::GetCurrent();
  std::vector<v8::Local<v8::Value>> results;
  for (const v8::TracedReference<v8::Value>& result : handler_results_) {
    results.push_back(result.Get(isolate));
  }
  // Weak, as in MaybeCommitImmediately().
  const cppgc::WeakPersistent<NavigateEvent> self(this);
  AllPromises::Wait(isolate, results,
                    base::BindOnce(
                        [](const cppgc::WeakPersistent<NavigateEvent>& event) {
                          if (event) {
                            event->ReactDone(
                                /*fulfilled=*/true,
                                v8::Undefined(v8::Isolate::GetCurrent()));
                          }
                        },
                        self),
                    base::BindOnce(
                        [](const cppgc::WeakPersistent<NavigateEvent>& event,
                           v8::Local<v8::Value> reason) {
                          if (event) {
                            event->ReactDone(/*fulfilled=*/false, reason);
                          }
                        },
                        self));
}

void NavigateEvent::ReactDone(bool fulfilled, v8::Local<v8::Value> reason) {
  if (!window_ || !window_->HasContext() || Signal()->Aborted()) {
    return;
  }
  Navigation* const navigation = window_->Navigation();
  navigation->ClearOngoingNavigateEvent(this);
  // Blink resets the focus first, which a Page does not.
  if (intercept_state_ >= InterceptState::kCommitted) {
    if (fulfilled) {
      PotentiallyProcessScrollBehavior();
    }
    intercept_state_ = InterceptState::kFinished;
    // The focus that a fragment gives may have run a script, which may have
    // taken the frame away.
    if (!window_ || !window_->HasContext()) {
      return;
    }
  }
  if (fulfilled) {
    navigation->DidFinishOngoingNavigation();
  } else {
    Abort(reason);
  }
  // FrameLoader::DidFinishNavigation(), which completes the frame's progress.
  if (window_ && window_->HasContext()) {
    window_->Navigation()->DidFinishNavigation();
  }
}

void NavigateEvent::Abort(v8::Local<v8::Value> reason) {
  if (IsBeingDispatched()) {
    PreventDefault();
  }
  Navigation* const navigation = window_->Navigation();
  NavigateEvent* const previous = navigation->OngoingNavigateEvent();
  controller_->Abort(reason);
  if (navigation->OngoingNavigateEvent() == previous) {
    navigation->ClearOngoingNavigateEvent(previous);
  }
  // The frame's progress completes for a navigation that committed, or that
  // its precommit handlers hold, unless a listener canceled it; a scrolled
  // one leaves it to the frame.
  if (!DefaultPrevented() && window_->HasContext()) {
    const Frame* const frame = window_->GetFrame();
    if (intercept_state_ == InterceptState::kCommitted ||
        (intercept_state_ == InterceptState::kIntercepted &&
         (navigation->HoldsProgress() || (frame && frame->IsLoading())))) {
      navigation->CompleteProgress();
    }
  }
  navigation->DidAbort(reason);
}

}  // namespace mitto
