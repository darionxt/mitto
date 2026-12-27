// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Intersection Observer's IntersectionObserver: tells a page's callback of the
// elements it observes of which more or less shows in another box, or in the
// viewport, than when it last heard of them. The DOM has observers of its own
// too, as lazy loading does. Everything in it is Blink's, but so far for
// whether anything covers an element, which trackVisibility asks.
//
// Upstream: third_party/blink/renderer/core/intersection_observer/intersection_observer.h
// Upstream: third_party/blink/renderer/core/intersection_observer/intersection_observer.cc

#ifndef MITTO_DOM_INTERSECTION_OBSERVER_H_
#define MITTO_DOM_INTERSECTION_OBSERVER_H_

#include <stddef.h>

#include <string>
#include <vector>

#include "base/functional/callback.h"
#include "base/time/time.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/dom/execution_context.h"
#include "mitto/dom/heap_vector.h"
#include "mitto/dom/intersection_observation.h"
#include "mitto/style/length.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"
#include "v8/include/v8-function.h"
#include "v8/include/v8-local-handle.h"
#include "v8/include/v8-traced-handle.h"
#include "v8/include/v8-value.h"

namespace mitto {

namespace bindings {
class ExceptionState;
struct IntersectionObserverInit;
}  // namespace bindings

class ComputeIntersectionsContext;
class Document;
class Element;
class IntersectionObserverController;
class IntersectionObserverEntry;
class Node;
class Window;

class IntersectionObserver final : public bindings::ScriptWrappable {
 public:
  // A margin has one length for each side, from the top on, and may have none
  // if each is 0.
  struct Params {
    Params();
    Params(Params&& other);
    ~Params();

    std::vector<Length> root_margin;
    std::vector<Length> scroll_margin;
    // At least one, in ascending order.
    std::vector<float> thresholds;
    base::TimeDelta delay;
    bool track_visibility = false;
  };

  // What an observer of the DOM's own calls, within the frame that made the
  // entries, which last until it returns. It runs no script.
  using EventCallback = base::RepeatingCallback<void(
      const HeapVector<IntersectionObserverEntry>& entries)>;

  // An observer of the current context's window, whose callback a page gave.
  static IntersectionObserver* Create(
      v8::Local<v8::Function> callback,
      const bindings::IntersectionObserverInit& init,
      bindings::ExceptionState& exception_state);

  // An observer of the DOM's own with the implicit root, which `document` must
  // have a window for.
  static IntersectionObserver* Create(const Document& document,
                                      EventCallback callback,
                                      Params params);

  // `root` is an element, a document, or null for the viewport of the
  // outermost document, which is the implicit root.
  IntersectionObserver(v8::Local<v8::Function> callback,
                       Window& window,
                       Node* root,
                       Params params);
  IntersectionObserver(EventCallback callback, Window& window, Params params);
  ~IntersectionObserver() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
  void Trace(cppgc::Visitor* visitor) const override;

  // The members of the interface.
  Node* Root() const { return root_.Get(); }
  std::u16string RootMargin() const;
  std::u16string ScrollMargin() const;
  // Another array at each read.
  v8::Local<v8::Value> Thresholds() const;
  double Delay() const;
  bool TrackVisibility() const { return track_visibility_; }
  void Observe(Element* target, bindings::ExceptionState& exception_state);
  void Unobserve(Element* target, bindings::ExceptionState& exception_state);
  void Disconnect(bindings::ExceptionState& exception_state);
  std::vector<IntersectionObserverEntry*> TakeRecords(
      bindings::ExceptionState& exception_state);

  // observe(), unobserve() and disconnect() for the DOM.
  void Observe(Element& target);
  void Unobserve(Element& target);
  void Disconnect();

  // What its observations and controllers use.
  //
  // Whether a page made it, which a task tells of its entries.
  bool IsForScript() const { return event_callback_.is_null(); }
  // The window whose script made it, or null once that has no context.
  Window* GetWindow() const;
  bool RootIsImplicit() const { return root_is_implicit_; }
  // False once the collector took its root.
  bool RootIsValid() const { return root_is_implicit_ || root_; }
  const std::vector<Length>& RootMarginLengths() const { return root_margin_; }
  const std::vector<Length>& ScrollMarginLengths() const {
    return scroll_margin_;
  }
  const std::vector<float>& ThresholdValues() const { return thresholds_; }
  base::TimeDelta DelayTime() const { return delay_; }
  // Forgets the observations that have ended first.
  bool HasObservations();
  void ComputeIntersections(IntersectionObservation::ComputeFlags flags,
                            ComputeIntersectionsContext& context);
  // `observation`, which had none before, has an entry for the callback.
  void ReportUpdates(IntersectionObservation& observation);
  // Tells the callback of the entries, if any are left. It runs script.
  void Deliver();
  // The controller that has it in its list for its root, if any does.
  const IntersectionObserverController* Tracker() const {
    return tracker_.Get();
  }
  void SetTracker(const IntersectionObserverController* tracker) {
    tracker_ = tracker;
  }

 private:
  // Moves the entries of all observations to `taken_entries_`, those of each in
  // the order of observe().
  void TakeEntries();

  // A page's callback, or that of the DOM.
  v8::TracedReference<v8::Function> callback_;
  const EventCallback event_callback_;
  // A page's runs only while the callback's realm and the one that gave it have
  // their contexts.
  const CallbackRealms realms_;
  const cppgc::WeakMember<Window> window_;
  // Weak, and once it has gone the observer does nothing any more.
  const cppgc::WeakMember<Node> root_;
  cppgc::WeakMember<const IntersectionObserverController> tracker_;
  const std::vector<Length> root_margin_;
  const std::vector<Length> scroll_margin_;
  const std::vector<float> thresholds_;
  const base::TimeDelta delay_;
  // In the order of observe(), with some that have ended. Weak, as an element
  // holds its observations, and they their observer, which so lasts while it
  // can hear of a target.
  WeakHeapVector<IntersectionObservation> observations_;
  // Those of `observations_` with entries that no one took, which last until
  // then, also without their target.
  HeapVector<IntersectionObservation> active_observations_;
  // How many of `observations_` ended since the list last dropped such.
  size_t ended_observations_ = 0;
  // What TakeEntries() took last, which stays here while its wrappers are made.
  HeapVector<IntersectionObserverEntry> taken_entries_;
  // Whether it waits among those that its window's controller tells.
  bool is_scheduled_ = false;
  const bool root_is_implicit_;
  const bool track_visibility_;
};

}  // namespace mitto

#endif  // MITTO_DOM_INTERSECTION_OBSERVER_H_
