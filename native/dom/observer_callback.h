// Copyright 2017 The Chromium Authors
// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// How the observers of a frame, such as a ResizeObserver, call back.
//
// Upstream: third_party/blink/renderer/platform/bindings/callback_function_base.h
// Upstream: third_party/blink/renderer/bindings/core/v8/callback_invoke_helper.cc
// Upstream: third_party/blink/renderer/bindings/scripts/bind_gen/callback_function.py

#ifndef MITTO_DOM_OBSERVER_CALLBACK_H_
#define MITTO_DOM_OBSERVER_CALLBACK_H_

#include <vector>

#include "mitto/bindings/script_wrappable.h"
#include "mitto/dom/execution_context.h"
#include "v8/include/v8-function.h"
#include "v8/include/v8-traced-handle.h"

namespace mitto {

// InvokeAndReportException() of a callback that takes a sequence of entries and
// its observer, which is its `this` too. It runs script, unless one of `realms`
// has lost its context. The caller holds the entries until it returns.
void InvokeObserverCallback(
    const v8::TracedReference<v8::Function>& callback,
    const CallbackRealms& realms,
    const std::vector<bindings::ScriptWrappable*>& entries,
    bindings::ScriptWrappable& observer);

}  // namespace mitto

#endif  // MITTO_DOM_OBSERVER_CALLBACK_H_
