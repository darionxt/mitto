// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/timing/layout_shift_attribution.cc

#include "mitto/dom/layout_shift_attribution.h"

#include "mitto/bindings/v8_layout_shift_attribution.h"
#include "mitto/dom/dom_rect_read_only.h"
#include "mitto/dom/node.h"
#include "mitto/dom/performance.h"
#include "mitto/dom/performance_entry.h"
#include "v8/include/cppgc/visitor.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-object.h"

namespace mitto {

LayoutShiftAttribution::LayoutShiftAttribution(mitto::Node* node,
                                               DOMRectReadOnly* previous_rect,
                                               DOMRectReadOnly* current_rect)
    : node_(node), previous_rect_(previous_rect), current_rect_(current_rect) {}

LayoutShiftAttribution::~LayoutShiftAttribution() = default;

const bindings::WrapperTypeInfo* LayoutShiftAttribution::GetWrapperTypeInfo()
    const {
  return &bindings::V8LayoutShiftAttribution::kWrapperTypeInfo;
}

void LayoutShiftAttribution::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(node_);
  visitor->Trace(previous_rect_);
  visitor->Trace(current_rect_);
  bindings::ScriptWrappable::Trace(visitor);
}

mitto::Node* LayoutShiftAttribution::Node() const {
  mitto::Node* const node = node_.Get();
  return node && Performance::CanExposeNode(*node) ? node : nullptr;
}

v8::Local<v8::Object> LayoutShiftAttribution::ToJSONForBinding() const {
  v8::Isolate* const isolate = v8::Isolate::GetCurrent();
  V8ObjectBuilder builder(isolate);
  builder.Add("previousRect", previous_rect_->ToV8(isolate));
  builder.Add("currentRect", current_rect_->ToV8(isolate));
  return builder.Result();
}

}  // namespace mitto
