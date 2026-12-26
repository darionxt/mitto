// Copyright 2026 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/dom/scroll_promise_resolver.h"

#include <tuple>

#include "base/check.h"
#include "base/check_op.h"
#include "base/functional/bind.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/dom/window.h"
#include "mitto/dom/window_tasks.h"
#include "v8/include/v8-context.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-object.h"
#include "v8/include/v8-primitive.h"

namespace mitto {

ScrollPromiseResolver::ActiveScrollTracker::ActiveScrollTracker(
    ScrollPromiseResolver& resolver)
    : resolver_(&resolver) {}

ScrollPromiseResolver::ActiveScrollTracker::~ActiveScrollTracker() {
  // The heap lets go of it as it ends, before what holds this.
  if (resolver_) {
    resolver_->ActiveScrollTrackerRemoved();
  }
}

void ScrollPromiseResolver::ActiveScrollTracker::MarkInterrupted() {
  resolver_->scroll_is_interrupted_ = true;
}

ScrollPromiseResolver::ScrollPromiseResolver()
    : window_(&Window::OfReceiver()),
      resolver_(bindings::MakeGarbageCollected<bindings::ScriptPromiseResolver>(
          v8::Isolate::GetCurrent())) {}

ScrollPromiseResolver::~ScrollPromiseResolver() = default;

void ScrollPromiseResolver::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(window_);
  visitor->Trace(resolver_);
}

std::unique_ptr<ScrollPromiseResolver::ActiveScrollTracker>
ScrollPromiseResolver::CreateActiveScrollTracker() {
  CHECK(!script_promise_is_created_);
  ++num_active_scrolls_;
  return std::make_unique<ActiveScrollTracker>(*this);
}

ScrollableArea::ScrollCallback ScrollPromiseResolver::CreateScrollCallback() {
  return base::BindOnce(
      [](std::unique_ptr<ActiveScrollTracker> tracker,
         ScrollableArea::ScrollCompletionMode mode) {
        if (mode ==
            ScrollableArea::ScrollCompletionMode::kInterruptedByScroll) {
          tracker->MarkInterrupted();
        }
      },
      CreateActiveScrollTracker());
}

v8::Local<v8::Promise> ScrollPromiseResolver::CreateScriptPromise() {
  CHECK(!script_promise_is_created_);
  script_promise_is_created_ = true;
  ResolvePromiseIfIdle();
  return resolver_->Promise(v8::Isolate::GetCurrent());
}

void ScrollPromiseResolver::ActiveScrollTrackerRemoved() {
  CHECK_GT(num_active_scrolls_, 0);
  --num_active_scrolls_;
  if (script_promise_is_created_) {
    ResolvePromiseIfIdle();
  }
}

void ScrollPromiseResolver::ResolvePromiseIfIdle() {
  if (num_active_scrolls_ > 0) {
    // Not idle yet, so defer resolving the promise.
    return;
  }
  WindowTasks* const tasks = window_->GetTasks();
  if (!tasks) {
    // No script can wait for it any more.
    return;
  }
  tasks->PostTask(
      TaskType::kDOMManipulation,
      base::BindOnce(
          [](const cppgc::Persistent<bindings::ScriptPromiseResolver>& resolver,
             bool scroll_is_interrupted) {
            v8::Isolate* const isolate = v8::Isolate::GetCurrent();
            // ScrollResult.
            const v8::Local<v8::Object> result = v8::Object::New(isolate);
            std::ignore = result->CreateDataProperty(
                isolate->GetCurrentContext(),
                v8::String::NewFromUtf8Literal(isolate, "interrupted"),
                v8::Boolean::New(isolate, scroll_is_interrupted));
            resolver->Resolve(isolate, result);
          },
          cppgc::Persistent<bindings::ScriptPromiseResolver>(resolver_.Get()),
          scroll_is_interrupted_));
}

}  // namespace mitto
