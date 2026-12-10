// Copyright 2024 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The Observable standard's internal observer, as Blink's: the next, error
// and complete steps that a Subscriber hands what its producer gives. Those of
// subscribe() call the page's callbacks; an operator's are its own.
//
// Upstream: third_party/blink/renderer/core/dom/observable_internal_observer.h

#ifndef MITTO_DOM_OBSERVABLE_INTERNAL_OBSERVER_H_
#define MITTO_DOM_OBSERVABLE_INTERNAL_OBSERVER_H_

#include "v8/include/cppgc/garbage-collected.h"
#include "v8/include/cppgc/visitor.h"
#include "v8/include/v8-local-handle.h"
#include "v8/include/v8-value.h"

namespace mitto {

class ExecutionContext;

class ObservableInternalObserver
    : public cppgc::GarbageCollected<ObservableInternalObserver> {
 public:
  virtual ~ObservableInternalObserver();

  // The next steps, which take a value.
  virtual void Next(v8::Local<v8::Value> value) = 0;
  // The error steps, which take an error: the default error algorithm reports
  // it in the realm of `script_state`, while that realm's context is valid.
  virtual void Error(ExecutionContext* script_state,
                     v8::Local<v8::Value> error);
  // The complete steps.
  virtual void Complete() = 0;

  virtual void Trace(cppgc::Visitor* visitor) const;
};

// The default error algorithm, which reports `error` in the realm of
// `script_state` as Blink's V8ScriptRunner::ReportException() does, while
// that realm's context is valid, and else does nothing.
void ReportObservableError(ExecutionContext* script_state,
                           v8::Local<v8::Value> error);

}  // namespace mitto

#endif  // MITTO_DOM_OBSERVABLE_INTERNAL_OBSERVER_H_
