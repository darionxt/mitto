// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// An entry for what changed its place in a frame, unless an input caused it.
//
// Upstream: third_party/blink/renderer/core/timing/layout_shift.h
// Upstream: third_party/blink/renderer/core/timing/layout_shift.cc

#ifndef MITTO_DOM_LAYOUT_SHIFT_H_
#define MITTO_DOM_LAYOUT_SHIFT_H_

#include <stdint.h>

#include <string_view>
#include <vector>

#include "mitto/dom/heap_vector.h"
#include "mitto/dom/performance_entry.h"
#include "v8/include/v8-local-handle.h"
#include "v8/include/v8-traced-handle.h"

namespace v8 {
class Isolate;
class Value;
}  // namespace v8

namespace mitto {

class LayoutShiftAttribution;

class LayoutShift final : public PerformanceEntry {
 public:
  LayoutShift(double start_time,
              double value,
              bool had_recent_input,
              double last_input_time,
              uint64_t navigation_id);
  ~LayoutShift() override;

  // Before a script sees the entry.
  void AddSource(LayoutShiftAttribution& source);

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
  void Trace(cppgc::Visitor* visitor) const override;

  // The members of the interface.
  double Value() const { return value_; }
  bool HadRecentInput() const { return had_recent_input_; }
  double LastInputTime() const { return last_input_time_; }
  // A FrozenArray, the same at each read.
  v8::Local<v8::Value> Sources();

  // PerformanceEntry:
  Kind GetKind() const override;
  std::u16string_view TypeName() const override;

 protected:
  void BuildJSONValue(V8ObjectBuilder& builder) const override;

 private:
  std::vector<v8::Local<v8::Value>> SourcesToV8(v8::Isolate* isolate) const;

  const double value_;
  const bool had_recent_input_;
  const double last_input_time_;
  HeapVector<LayoutShiftAttribution> sources_;
  // Which the first read of `sources` makes.
  v8::TracedReference<v8::Value> sources_array_;
};

}  // namespace mitto

#endif  // MITTO_DOM_LAYOUT_SHIFT_H_
