// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// CSS Resize Observer's ResizeObserver: tells a page's callback of the elements
// it observes whose box has another size than when it last heard of them, once
// a frame has laid out and before it would paint. Everything in it is Blink's.
//
// Upstream: third_party/blink/renderer/core/resize_observer/resize_observer.h
// Upstream: third_party/blink/renderer/core/resize_observer/resize_observer.cc

#ifndef MITTO_DOM_RESIZE_OBSERVER_H_
#define MITTO_DOM_RESIZE_OBSERVER_H_

#include <stddef.h>

#include "base/functional/callback.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/dom/execution_context.h"
#include "mitto/dom/heap_vector.h"
#include "mitto/dom/resize_observer_utilities.h"
#include "mitto/layout/geometry/logical_size.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"
#include "v8/include/v8-function.h"
#include "v8/include/v8-local-handle.h"
#include "v8/include/v8-traced-handle.h"

namespace mitto {

namespace bindings {
struct ResizeObserverOptions;
}  // namespace bindings

class Element;
class ResizeObservation;
class Window;

class ResizeObserver final : public bindings::ScriptWrappable {
 public:
  // An observer of the current context's window, whose callback a page gave.
  static ResizeObserver* Create(v8::Local<v8::Function> callback);
  // One of `window` that no page made, as Blink's with a Delegate of
  // DeliveryTime::kBeforeOthers: `on_resize` hears of each target, and of the
  // size of its content box in CSS pixels, before a page hears of any, and runs
  // no script.
  using OnResize =
      base::RepeatingCallback<void(Element& target, const LogicalSize& size)>;
  // Delegate::SkipNonAtomicInlineObservations(): whether it hears of an inline
  // box that lines break.
  enum class InlineBoxes : bool { kObserve, kSkip };
  static ResizeObserver* CreateBeforeOthers(
      Window& window,
      OnResize on_resize,
      InlineBoxes inline_boxes = InlineBoxes::kObserve);

  explicit ResizeObserver(v8::Local<v8::Function> callback);
  ResizeObserver(OnResize on_resize, InlineBoxes inline_boxes);
  ~ResizeObserver() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
  void Trace(cppgc::Visitor* visitor) const override;

  // The members of the interface.
  void Observe(Element* target, const bindings::ResizeObserverOptions& options);
  void Observe(Element* target);
  void Unobserve(Element* target);
  void Disconnect();

  bool SkipsInlineBoxes() const { return inline_boxes_ == InlineBoxes::kSkip; }

  // What its window's ResizeObserverController calls.
  //
  // Brings the boxes of every target's document up to date.
  void UpdateLayoutOfTargets();
  // Notes the targets that are deeper than `deeper_than` and whose size the
  // callback has not heard of, and gives the depth of the shallowest of them,
  // or ResizeObserverController::kDepthBottom without any. It goes by the boxes
  // as they are.
  size_t GatherObservations(size_t deeper_than);
  // Whether the last GatherObservations() left out a target that was not deep
  // enough.
  bool SkippedObservations() const { return skipped_observations_; }
  // Tells the callback of what GatherObservations() noted, if anything. It
  // runs script.
  void DeliverObservations();
  void ClearObservations();

 private:
  void ObserveInternal(Element& target, ResizeObserverBoxOptions box_option);

  // Null for one that a page made.
  const OnResize on_resize_;
  const InlineBoxes inline_boxes_ = InlineBoxes::kObserve;
  v8::TracedReference<v8::Function> callback_;
  // It runs only while the callback's realm and the one that gave it have
  // their contexts.
  const CallbackRealms realms_;
  // In the order of observe(), with some that have stopped, which the next
  // UpdateLayoutOfTargets() drops. Weak, as an element holds its observations,
  // and they their observer, which so lasts while it can hear of a target.
  WeakHeapVector<ResizeObservation> observations_;
  // Between GatherObservations() and the end of DeliverObservations().
  HeapVector<ResizeObservation> active_observations_;
  bool skipped_observations_ = false;
};

}  // namespace mitto

#endif  // MITTO_DOM_RESIZE_OBSERVER_H_
