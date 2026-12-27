// Copyright 2026 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The promise that a script's scroll gives, which waits for all that the call
// scrolls.
//
// Upstream: third_party/blink/renderer/core/scroll/scroll_promise_resolver.cc
// Upstream: third_party/blink/renderer/core/scroll/scroll_promise_resolver.h

#ifndef MITTO_DOM_SCROLL_PROMISE_RESOLVER_H_
#define MITTO_DOM_SCROLL_PROMISE_RESOLVER_H_

#include <memory>

#include "mitto/bindings/script_promise.h"
#include "mitto/layout/scrollable_area.h"
#include "v8/include/cppgc/garbage-collected.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/persistent.h"
#include "v8/include/cppgc/visitor.h"
#include "v8/include/v8-local-handle.h"
#include "v8/include/v8-promise.h"

namespace mitto {

class Window;

class ScrollPromiseResolver final
    : public cppgc::GarbageCollected<ScrollPromiseResolver> {
 public:
  // The promise waits while one is there, for each scroller that the call
  // scrolls.
  class ActiveScrollTracker {
   public:
    explicit ActiveScrollTracker(ScrollPromiseResolver& resolver);
    ActiveScrollTracker(const ActiveScrollTracker&) = delete;
    ActiveScrollTracker& operator=(const ActiveScrollTracker&) = delete;
    ~ActiveScrollTracker();

    void MarkInterrupted();

   private:
    const cppgc::Persistent<ScrollPromiseResolver> resolver_;
  };

  // Made in a member's call: the promise, the window whose task resolves it and
  // its result are of the receiver's realm.
  ScrollPromiseResolver();
  ScrollPromiseResolver(const ScrollPromiseResolver&) = delete;
  ScrollPromiseResolver& operator=(const ScrollPromiseResolver&) = delete;
  ~ScrollPromiseResolver();

  void Trace(cppgc::Visitor* visitor) const;

  // Must come before CreateScriptPromise().
  std::unique_ptr<ActiveScrollTracker> CreateActiveScrollTracker();
  // The same, for a scroll to run at its end or drop if it goes nowhere.
  ScrollableArea::ScrollCallback CreateScrollCallback();
  // Called once. If nothing scrolls by then, a task resolves the promise.
  v8::Local<v8::Promise> CreateScriptPromise();

 private:
  void ActiveScrollTrackerRemoved();
  void ResolvePromiseIfIdle();

  const cppgc::Member<Window> window_;
  const cppgc::Member<bindings::ScriptPromiseResolver> resolver_;
  int num_active_scrolls_ = 0;
  bool script_promise_is_created_ = false;
  bool scroll_is_interrupted_ = false;
};

}  // namespace mitto

#endif  // MITTO_DOM_SCROLL_PROMISE_RESOLVER_H_
