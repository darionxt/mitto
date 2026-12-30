// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// One of the nodes that a layout shift moved.
//
// Upstream: third_party/blink/renderer/core/timing/layout_shift_attribution.h
// Upstream: third_party/blink/renderer/core/timing/layout_shift_attribution.cc

#ifndef MITTO_DOM_LAYOUT_SHIFT_ATTRIBUTION_H_
#define MITTO_DOM_LAYOUT_SHIFT_ATTRIBUTION_H_

#include "mitto/bindings/script_wrappable.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/v8-local-handle.h"

namespace v8 {
class Object;
}  // namespace v8

namespace mitto {

class DOMRectReadOnly;
class Node;

class LayoutShiftAttribution final : public bindings::ScriptWrappable {
 public:
  LayoutShiftAttribution(mitto::Node* node,
                         DOMRectReadOnly* previous_rect,
                         DOMRectReadOnly* current_rect);
  ~LayoutShiftAttribution() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
  void Trace(cppgc::Visitor* visitor) const override;

  // The members of the interface.
  // Null once a script must not see it.
  mitto::Node* Node() const;
  DOMRectReadOnly* PreviousRect() const { return previous_rect_.Get(); }
  DOMRectReadOnly* CurrentRect() const { return current_rect_.Get(); }
  v8::Local<v8::Object> ToJSONForBinding() const;

 private:
  const cppgc::WeakMember<mitto::Node> node_;
  const cppgc::Member<DOMRectReadOnly> previous_rect_;
  const cppgc::Member<DOMRectReadOnly> current_rect_;
};

}  // namespace mitto

#endif  // MITTO_DOM_LAYOUT_SHIFT_ATTRIBUTION_H_
