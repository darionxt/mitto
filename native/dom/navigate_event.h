// Copyright 2021 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The HTML Standard's NavigateEvent, which the window's navigation fires as a
// navigation that its document starts begins, as Blink's NavigationApi
// dispatches it: canceling it stops the navigation, and intercept() makes one
// to a URL that a history API may give the document a navigation within it,
// which commits at once and ends once its handlers' promises settle.
//
// Upstream: third_party/blink/renderer/core/navigation_api/navigate_event.cc

#ifndef MITTO_DOM_NAVIGATE_EVENT_H_
#define MITTO_DOM_NAVIGATE_EVENT_H_

#include <memory>
#include <optional>
#include <string>

#include "base/memory/raw_ptr_exclusion.h"
#include "mitto/bindings/dictionaries.h"
#include "mitto/dom/event.h"
#include "mitto/dom/frame_loader.h"
#include "mitto/dom/heap_value_vector.h"
#include "mitto/dom/history_item.h"
#include "url/gurl.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/v8-function.h"
#include "v8/include/v8-local-handle.h"
#include "v8/include/v8-traced-handle.h"
#include "v8/include/v8-value.h"

namespace mitto {

namespace bindings {
class ExceptionState;
}  // namespace bindings

class AbortController;
class AbortSignal;
class Element;
class FormData;
class NavigationDestination;
class Window;

class NavigateEvent final : public Event {
 public:
  // What NavigationApi::DispatchNavigateEvent() gives an event.
  struct Fields {
    Fields();
    Fields(const Fields&);
    Fields& operator=(const Fields&);
    ~Fields();

    // On the stack only, as the garbage collector scans it.
    std::u16string navigation_type;
    RAW_PTR_EXCLUSION NavigationDestination* destination = nullptr;
    bool can_intercept = false;
    bool user_initiated = false;
    bool hash_change = false;
    bool cancelable = true;
    std::optional<std::u16string> download_request;
    RAW_PTR_EXCLUSION Element* source_element = nullptr;
    // A POST form's data, for a navigation that its form or one of its
    // controls starts.
    RAW_PTR_EXCLUSION mitto::FormData* form_data = nullptr;
    // Where it goes, whether it is to a fragment, how it loads, the state
    // that pushState() or replaceState() gave, and the entry that a
    // traversal goes to, as Blink's dispatch params keep them.
    GURL url;
    bool fragment = false;
    FrameLoadType load_type = FrameLoadType::kStandard;
    scoped_refptr<const SharedSerializedScriptValue> state_object;
    std::optional<HistoryItem> destination_item;
  };

  // A trusted navigate event of `window`, whose signal `controller` aborts.
  static NavigateEvent* Create(Window* window,
                               const Fields& fields,
                               v8::Local<v8::Value> info,
                               AbortController* controller);
  // `new NavigateEvent(type, init)`: an untrusted event of the current
  // window, as Blink's [CallWith=ExecutionContext] constructor makes it, with
  // each member from `init`, the signal among them, and no controller.
  static NavigateEvent* Create(const std::u16string& type,
                               const bindings::NavigateEventInit& init);
  // One of no window, for a Known Gap that gives one, as a page's own
  // constructor does.
  static bindings::ScriptWrappable* CreateForKnownGap(
      const bindings::WrapperTypeInfo& info);

  NavigateEvent(Window* window,
                const Fields& fields,
                v8::Local<v8::Value> info,
                AbortController* controller);
  NavigateEvent(Window* window,
                const std::u16string& type,
                const bindings::NavigateEventInit& init);
  ~NavigateEvent() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
  void Trace(cppgc::Visitor* visitor) const override;

  // The members of the interface.
  const std::u16string& NavigationType() const { return navigation_type_; }
  NavigationDestination* Destination() const { return destination_.Get(); }
  bool CanIntercept() const { return can_intercept_; }
  // False for an event that the window fires, as no user activates a Page.
  bool UserInitiated() const { return user_initiated_; }
  bool HashChange() const { return hash_change_; }
  AbortSignal* Signal() const { return signal_.Get(); }
  // A POST form's data, which only a form's navigation has.
  mitto::FormData* FormData() const { return form_data_.Get(); }
  const std::optional<std::u16string>& DownloadRequest() const {
    return download_request_;
  }
  v8::Local<v8::Value> Info() const;
  // False for an event that the window fires, as a Page shows no transition.
  bool HasUAVisualTransition() const { return has_ua_visual_transition_; }
  Element* SourceElement() const { return source_element_.Get(); }
  void Intercept(const bindings::NavigationInterceptOptions& options,
                 bindings::ExceptionState& exception_state);
  void Scroll(bindings::ExceptionState& exception_state);

  // What the window's Navigation uses.
  //
  // Whether intercept() was called.
  bool HasNavigationActions() const {
    return intercept_state_ != InterceptState::kNone;
  }
  // Commits an intercepted navigation, once its precommit handlers' promises
  // have fulfilled, at once for none.
  void MaybeCommitImmediately();
  // Calls the handlers that intercept() was given, once the navigation has
  // committed, and keeps the promises they give.
  void FinalizeNavigationActionPromisesList();
  // Waits for those promises: the navigation ends well once all have
  // fulfilled, and is aborted at the first that is rejected.
  void React();
  // Aborts the navigation with `reason`: its signal aborts, and the window's
  // Navigation says so.
  void Abort(v8::Local<v8::Value> reason);
  // NavigationPrecommitController::addHandler().
  void AddHandler(v8::Local<v8::Function> handler,
                  bindings::ExceptionState& exception_state);
  // What the navigation's handlers and promises are kept until.
  Window* GetWindow() const { return window_.Get(); }

 private:
  enum class InterceptState {
    kNone,
    kIntercepted,
    kCommitted,
    kScrolled,
    kFinished,
  };

  // What intercept() and scroll() check first, Blink's PerformSharedChecks().
  bool PerformSharedChecks(std::string_view function_name,
                           bindings::ExceptionState& exception_state);
  void CommitNow();
  // The scroll of the navigation, after its commit: to the start and then to
  // the fragment or, for a traversal, to where the entry's viewport was.
  void ProcessScrollBehavior();
  // The same as the navigation finishes, unless scroll() has done it or the
  // page scrolls itself.
  void PotentiallyProcessScrollBehavior();
  void ReactDone(bool fulfilled, v8::Local<v8::Value> reason);

  cppgc::Member<Window> window_;
  const std::u16string navigation_type_;
  cppgc::Member<NavigationDestination> destination_;
  const bool can_intercept_;
  const bool user_initiated_;
  const bool hash_change_;
  const bool has_ua_visual_transition_;
  const std::optional<std::u16string> download_request_;
  cppgc::Member<Element> source_element_;
  cppgc::Member<mitto::FormData> form_data_;
  const GURL url_;
  const bool fragment_;
  const FrameLoadType load_type_;
  const scoped_refptr<const SharedSerializedScriptValue> state_object_;
  const std::optional<HistoryItem> destination_item_;
  v8::TracedReference<v8::Value> info_;
  // The controller that aborts the signal of an event that the window fires,
  // and none for a page's own.
  cppgc::Member<AbortController> controller_;
  cppgc::Member<AbortSignal> signal_;
  InterceptState intercept_state_ = InterceptState::kNone;
  std::optional<std::u16string> focus_reset_;
  std::optional<std::u16string> scroll_behavior_;
  HeapValueVector<v8::TracedReference<v8::Function>> handlers_;
  HeapValueVector<v8::TracedReference<v8::Function>> precommit_handlers_;
  HeapValueVector<v8::TracedReference<v8::Value>> handler_results_;
};

}  // namespace mitto

#endif  // MITTO_DOM_NAVIGATE_EVENT_H_
