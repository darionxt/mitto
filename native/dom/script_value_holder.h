// Copyright 2023 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// A value of script on V8's C++ heap, as Blink's ScriptValueHolder holds one
// for the Observable operators: a list on that heap, a HeapVector or a
// HeapDeque, holds objects of that heap, which a TracedReference is not.
//
// Upstream: third_party/blink/renderer/core/dom/observable.cc

#ifndef MITTO_DOM_SCRIPT_VALUE_HOLDER_H_
#define MITTO_DOM_SCRIPT_VALUE_HOLDER_H_

#include "v8/include/cppgc/garbage-collected.h"
#include "v8/include/cppgc/visitor.h"
#include "v8/include/v8-cppgc.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-local-handle.h"
#include "v8/include/v8-traced-handle.h"
#include "v8/include/v8-value.h"

namespace mitto {

class ScriptValueHolder final
    : public cppgc::GarbageCollected<ScriptValueHolder> {
 public:
  ScriptValueHolder(v8::Isolate* isolate, v8::Local<v8::Value> value);
  v8::Local<v8::Value> Value(v8::Isolate* isolate) const {
    return value_.Get(isolate);
  }
  void Trace(cppgc::Visitor* visitor) const { visitor->Trace(value_); }

 private:
  const v8::TracedReference<v8::Value> value_;
};

}  // namespace mitto

#endif  // MITTO_DOM_SCRIPT_VALUE_HOLDER_H_
