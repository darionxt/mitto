// Copyright 2021 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The HTML Standard's CloseWatcher: what a close request, the Escape key, asks
// to close, which a dialog and a popover have one of too. The watchers of a
// window form a stack of groups. A close request closes the topmost group, and
// a new watcher makes a group of its own only if the user has interacted with
// the page since the last one did.
//
// Upstream: third_party/blink/renderer/core/html/closewatcher/close_watcher.h
// Upstream: third_party/blink/renderer/core/html/closewatcher/close_watcher.cc

#ifndef MITTO_DOM_CLOSE_WATCHER_H_
#define MITTO_DOM_CLOSE_WATCHER_H_

#include <stddef.h>

#include <optional>

#include "mitto/dom/abort_signal.h"
#include "mitto/dom/event_target.h"
#include "mitto/dom/heap_vector.h"
#include "v8/include/cppgc/garbage-collected.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

namespace bindings {
struct CloseWatcherOptions;
class ExceptionState;
}  // namespace bindings

class CloseWatcher;
class KeyboardEvent;
class Window;

// Blink's CloseWatcher::WatcherStack.
class CloseWatcherStack final
    : public cppgc::GarbageCollected<CloseWatcherStack> {
 public:
  explicit CloseWatcherStack(Window& window);
  ~CloseWatcherStack();

  void Trace(cppgc::Visitor* visitor) const;

  void Add(CloseWatcher& watcher);
  void Remove(CloseWatcher& watcher);

  // The user interacted with the window's frame, or its activation is reset.
  void SetHadUserInteraction(bool had_user_interaction);
  // Whether the cancel event of a close request may be canceled: once for each
  // interaction of the user.
  bool CancelEventCanBeCancelable() const;

  // The default action of Escape's keydown.
  void EscapeKeyHandler(KeyboardEvent& event);

 private:
  bool AnyEnabledWatchers() const;
  size_t GroupCount() const;
  // A close request.
  void Signal();

  const cppgc::Member<Window> window_;
  // The watchers of all groups, from the bottom up. Those of one group stand
  // together and have its number.
  HeapVector<CloseWatcher> watchers_;
  size_t last_group_ = 0;
  bool next_user_interaction_creates_a_new_allowed_group_ = true;
  size_t allowed_groups_ = 1;
};

class CloseWatcher final : public EventTarget {
 public:
  // `new CloseWatcher(options)`, in the current window.
  static CloseWatcher* Create(const bindings::CloseWatcherOptions& options,
                              bindings::ExceptionState& exception_state);
  // One for `window`, or null once that has lost its context.
  static CloseWatcher* Create(Window& window);

  explicit CloseWatcher(Window& window);
  ~CloseWatcher() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
  void Trace(cppgc::Visitor* visitor) const override;
  std::optional<ExecutionContext*> OwnerContext() override;

  bool IsClosed() const { return state_ == State::kClosed; }
  // One that is not enabled hears no close request and does not close.
  void SetEnabled(bool enabled) { enabled_ = enabled; }

  enum class AllowCancel {
    kAlways,
    kWithUserActivation,
  };
  // Fires cancel, and closes unless a listener canceled that. Returns false if
  // one did.
  bool RequestClose(AllowCancel allow_cancel);

  // The members of the interface.
  void RequestCloseForBinding() { RequestClose(AllowCancel::kAlways); }
  void Close();
  void Destroy();

 private:
  friend class CloseWatcherStack;

  enum class State { kActive, kClosed };

  static CloseWatcher* CreateInternal(Window& window, AbortSignal* signal);
  // Blink's DomWindow(): the window while its context lives, or null.
  Window* DomWindow() const;

  const cppgc::Member<Window> window_;
  State state_ = State::kActive;
  bool dispatching_cancel_ = false;
  bool enabled_ = true;
  // Its group in the stack.
  size_t group_ = 0;
  cppgc::Member<AbortSignal::AlgorithmHandle> abort_handle_;
};

}  // namespace mitto

#endif  // MITTO_DOM_CLOSE_WATCHER_H_
