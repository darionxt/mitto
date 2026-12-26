// Copyright 2022 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The popover state of an HTML element whose popover attribute makes it a
// popover: its type, whether it shows, the element that showed it, and its
// queued toggle event.
//
// Upstream: third_party/blink/renderer/core/dom/popover_data.h

#ifndef MITTO_DOM_POPOVER_DATA_H_
#define MITTO_DOM_POPOVER_DATA_H_

#include <stdint.h>

#include "v8/include/cppgc/garbage-collected.h"
#include "v8/include/cppgc/member.h"

namespace mitto {

class CloseWatcher;
class Element;

// What the popover attribute's value makes an element, as Blink's
// GetPopoverTypeFromAttributeValue() reads it.
enum class PopoverValueType { kNone, kAuto, kHint, kManual };

enum class PopoverVisibilityState { kHidden, kShowing };

class PopoverData final : public cppgc::GarbageCollected<PopoverData> {
 public:
  explicit PopoverData(PopoverValueType type);
  ~PopoverData();
  void Trace(cppgc::Visitor* visitor) const;

  PopoverValueType type() const { return type_; }
  void set_type(PopoverValueType type) { type_ = type; }
  PopoverVisibilityState visibility_state() const { return visibility_state_; }
  void set_visibility_state(PopoverVisibilityState state) {
    visibility_state_ = state;
  }
  // The popover keeps neither the invoker nor the anchor alive: one that has
  // left the document is null once it is collected.
  Element* invoker() const { return invoker_.Get(); }
  void set_invoker(Element* invoker) { invoker_ = invoker; }
  // The invoker that the popover was last shown by, which it keeps as it hides.
  Element* implicit_anchor() const { return implicit_anchor_.Get(); }
  void set_implicit_anchor(Element* anchor) { implicit_anchor_ = anchor; }
  bool hiding_this_popover() const { return hiding_this_popover_; }
  void set_hiding_this_popover(bool hiding) { hiding_this_popover_ = hiding; }
  // The element that had the focus as the popover showed, the first of the
  // stacks, which gets it back as the popover hides.
  Element* previously_focused_element() const {
    return previously_focused_element_.Get();
  }
  void set_previously_focused_element(Element* element) {
    previously_focused_element_ = element;
  }

  // What a close request asks to hide an auto or hint popover while it shows.
  CloseWatcher* close_watcher() const { return close_watcher_.Get(); }
  void set_close_watcher(CloseWatcher* close_watcher) {
    close_watcher_ = close_watcher;
  }

  // The task that dispatches the queued toggle event, as Blink's
  // PostCancellableTask() handle: 0 for none, and another number once a
  // newer event cancels it.
  uint64_t pending_toggle_event_task() const {
    return pending_toggle_event_task_;
  }
  void set_pending_toggle_event_task(uint64_t task) {
    pending_toggle_event_task_ = task;
  }
  bool has_pending_toggle_event_task() const {
    return pending_toggle_event_task_ != 0;
  }
  void cancel_pending_toggle_event_task() { pending_toggle_event_task_ = 0; }
  // Whether the popover was closed when its queued toggle event was first
  // queued, which the old state of a newer one keeps.
  bool pending_toggle_event_started_closed() const {
    return pending_toggle_event_started_closed_;
  }
  void set_pending_toggle_event_started_closed(bool closed) {
    pending_toggle_event_started_closed_ = closed;
  }

 private:
  PopoverValueType type_;
  PopoverVisibilityState visibility_state_ = PopoverVisibilityState::kHidden;
  cppgc::WeakMember<Element> invoker_;
  cppgc::WeakMember<Element> implicit_anchor_;
  cppgc::WeakMember<Element> previously_focused_element_;
  cppgc::Member<CloseWatcher> close_watcher_;
  bool hiding_this_popover_ = false;
  uint64_t pending_toggle_event_task_ = 0;
  bool pending_toggle_event_started_closed_ = false;
};

}  // namespace mitto

#endif  // MITTO_DOM_POPOVER_DATA_H_
