// Copyright 2023 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/dom/observable.cc

#include "mitto/dom/script_value_holder.h"

namespace mitto {

ScriptValueHolder::ScriptValueHolder(v8::Isolate* isolate,
                                     v8::Local<v8::Value> value)
    : value_(isolate, value) {}

}  // namespace mitto
