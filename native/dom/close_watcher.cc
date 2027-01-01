// Copyright 2021 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/dom/close_watcher.h"

#include <vector>

#include "base/auto_reset.h"
#include "base/check.h"
#include "mitto/bindings/dictionaries.h"
#include "mitto/bindings/exception_state.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/bindings/v8_close_watcher.h"
#include "mitto/dom/event.h"
#include "mitto/dom/frame.h"
#include "mitto/dom/keyboard_event.h"
#include "mitto/dom/window.h"
#include "v8/include/cppgc/persistent.h"

namespace mitto {
namespace {

// Escape's Windows key code, VKEY_ESCAPE.
constexpr int kEscapeKeyCode = 0x1B;

class DestroyOnAbortAlgorithm final : public AbortSignal::Algorithm {
 public:
  explicit DestroyOnAbortAlgorithm(CloseWatcher* watcher) : watcher_(watcher) {}

  void Run() override { watcher_->Destroy(); }

  void Trace(cppgc::Visitor* visitor) const override {
    visitor->Trace(watcher_);
    Algorithm::Trace(visitor);
  }

 private:
  const cppgc::Member<CloseWatcher> watcher_;
};

}  // namespace

CloseWatcherStack::CloseWatcherStack(Window& window) : window_(&window) {}

CloseWatcherStack::~CloseWatcherStack() = default;

void CloseWatcherStack::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(window_);
  visitor->Trace(watchers_);
}

void CloseWatcherStack::Add(CloseWatcher& watcher) {
  if (group_count_ < allowed_groups_) {
    watcher.group_ = ++last_group_;
    ++group_count_;
  } else {
    // There is a group, as `allowed_groups_` is always at least 1.
    watcher.group_ = watchers_.back()->group_;
  }
  watchers_.push_back(&watcher);
  next_user_interaction_creates_a_new_allowed_group_ = true;
}

void CloseWatcherStack::Remove(CloseWatcher& watcher) {
  const size_t size = watchers_.size();
  watchers_.EraseIf(
      [&watcher](const CloseWatcher* other) { return other == &watcher; });
  if (watchers_.size() == size) {
    return;
  }
  for (size_t i = 0; i < watchers_.size(); ++i) {
    if (watchers_[i]->group_ == watcher.group_) {
      return;
    }
  }
  --group_count_;
}

void CloseWatcherStack::SetHadUserInteraction(bool had_user_interaction) {
  if (had_user_interaction) {
    // We don't quite want to give one new allowed group for every user
    // interaction. That would allow "banking" user interactions in a way that's
    // a bit user-hostile: e.g., if the user clicks 20 times in a row with the
    // page not responding at all, then the page would get 20 allowed groups,
    // which at some later time it could use to create 20 close watchers.
    // Instead, each time the user interacts with the page, the page has an
    // *opportunity* to create a new ungrouped close watcher. But if the page
    // doesn't use it, we don't bank the user interaction for the future. This
    // ties close watcher creation to specific user interactions.
    if (next_user_interaction_creates_a_new_allowed_group_) {
      ++allowed_groups_;
    }
    next_user_interaction_creates_a_new_allowed_group_ = false;
  } else {
    allowed_groups_ = 1;
    next_user_interaction_creates_a_new_allowed_group_ = true;
  }
}

bool CloseWatcherStack::CancelEventCanBeCancelable() const {
  const Frame* const frame = window_->GetFrame();
  return group_count_ < allowed_groups_ && frame &&
         frame->IsHistoryUserActivationActive();
}

void CloseWatcherStack::EscapeKeyHandler(KeyboardEvent& event) {
  if (AnyEnabledWatchers() && !event.DefaultHandled() && event.IsTrusted() &&
      event.KeyCode() == kEscapeKeyCode) {
    Signal();
  }
}

bool CloseWatcherStack::AnyEnabledWatchers() const {
  for (size_t i = 0; i < watchers_.size(); ++i) {
    if (watchers_[i]->enabled_) {
      return true;
    }
  }
  return false;
}

void CloseWatcherStack::Signal() {
  CHECK(!watchers_.empty());
  // The topmost group, from the top down, as it is before a listener runs.
  const size_t group = watchers_.back()->group_;
  std::vector<cppgc::Persistent<CloseWatcher>> watchers;
  for (size_t i = watchers_.size(); i > 0 && watchers_[i - 1]->group_ == group;
       --i) {
    watchers.emplace_back(watchers_[i - 1]);
  }
  for (const cppgc::Persistent<CloseWatcher>& watcher : watchers) {
    if (!watcher->RequestClose(
            CloseWatcher::AllowCancel::kWithUserActivation)) {
      break;
    }
  }
  if (allowed_groups_ > 1) {
    --allowed_groups_;
  }
}

// static
CloseWatcher* CloseWatcher::Create(const bindings::CloseWatcherOptions& options,
                                   bindings::ExceptionState& exception_state) {
  Window& window = Window::Current();
  if (!window.HasContext()) {
    exception_state.ThrowDOMException(
        "InvalidStateError",
        "CloseWatchers cannot be created in detached Windows.");
    return nullptr;
  }
  return CreateInternal(window, options.signal.value_or(nullptr));
}

// static
CloseWatcher* CloseWatcher::Create(Window& window) {
  if (!window.HasContext()) {
    return nullptr;
  }
  return CreateInternal(window, /*signal=*/nullptr);
}

// static
CloseWatcher* CloseWatcher::CreateInternal(Window& window,
                                           AbortSignal* signal) {
  CloseWatcher* const watcher =
      bindings::MakeGarbageCollected<CloseWatcher>(window);
  if (signal) {
    if (signal->Aborted()) {
      watcher->state_ = State::kClosed;
      return watcher;
    }
    watcher->abort_handle_ = signal->AddWeakAlgorithm(
        bindings::MakeGarbageCollected<DestroyOnAbortAlgorithm>(watcher));
  }
  window.GetCloseWatcherStack().Add(*watcher);
  return watcher;
}

CloseWatcher::CloseWatcher(Window& window) : window_(&window) {}

CloseWatcher::~CloseWatcher() = default;

const bindings::WrapperTypeInfo* CloseWatcher::GetWrapperTypeInfo() const {
  return &bindings::V8CloseWatcher::kWrapperTypeInfo;
}

void CloseWatcher::Trace(cppgc::Visitor* visitor) const {
  EventTarget::Trace(visitor);
  visitor->Trace(window_);
  visitor->Trace(abort_handle_);
}

std::optional<ExecutionContext*> CloseWatcher::OwnerContext() {
  return DomWindow();
}

Window* CloseWatcher::DomWindow() const {
  return window_->HasContext() ? window_.Get() : nullptr;
}

bool CloseWatcher::RequestClose(AllowCancel allow_cancel) {
  if (IsClosed() || dispatching_cancel_ || !DomWindow()) {
    return true;
  }
  if (!enabled_) {
    return true;
  }

  bindings::EventInit init;
  init.cancelable =
      allow_cancel == AllowCancel::kAlways ||
      window_->GetCloseWatcherStack().CancelEventCanBeCancelable();
  Event* const cancel_event = Event::Create(u"cancel", init);
  cancel_event->SetTrusted(true);
  {
    const base::AutoReset<bool> dispatching(&dispatching_cancel_, true);
    DispatchEvent(cancel_event);
  }

  if (cancel_event->DefaultPrevented()) {
    // The window of a page that runs on its own has no frame.
    if (Frame* const frame = DomWindow() ? window_->GetFrame() : nullptr) {
      frame->ConsumeHistoryUserActivation();
    }
    return false;
  }

  Close();
  return true;
}

void CloseWatcher::Close() {
  if (IsClosed() || !DomWindow()) {
    return;
  }
  if (!enabled_) {
    return;
  }

  Destroy();

  Event* const event = Event::Create(u"close", bindings::EventInit());
  event->SetTrusted(true);
  DispatchEvent(event);
}

void CloseWatcher::Destroy() {
  if (IsClosed()) {
    return;
  }
  if (DomWindow()) {
    window_->GetCloseWatcherStack().Remove(*this);
  }
  state_ = State::kClosed;
  abort_handle_.Clear();
}

}  // namespace mitto
