// Copyright 2021 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/dom/caret_position.h"

#include "mitto/bindings/exception_state.h"
#include "mitto/bindings/v8_caret_position.h"
#include "mitto/dom/document.h"
#include "mitto/dom/dom_rect.h"
#include "mitto/dom/node.h"
#include "mitto/dom/position.h"
#include "mitto/dom/range.h"
#include "mitto/dom/text_control_element.h"
#include "mitto/dom/text_control_inner_elements.h"
#include "v8/include/v8-exception.h"
#include "v8/include/v8-isolate.h"

namespace mitto {

CaretPosition::CaretPosition(Node* node, uint32_t offset)
    : node_(node), offset_(offset) {}

CaretPosition::~CaretPosition() = default;

const bindings::WrapperTypeInfo* CaretPosition::GetWrapperTypeInfo() const {
  return &bindings::V8CaretPosition::kWrapperTypeInfo;
}

void CaretPosition::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(node_);
  bindings::ScriptWrappable::Trace(visitor);
}

Node* CaretPosition::OffsetNode() const {
  if (TextControlElement* const text_control =
          EnclosingTextControl(node_.Get())) {
    return text_control;
  }
  return node_.Get();
}

uint32_t CaretPosition::Offset() const {
  if (const TextControlElement* const text_control =
          EnclosingTextControl(node_.Get())) {
    return TextControlElement::IndexForPosition(
        text_control->InnerEditorElement(), Position(*node_, offset_));
  }
  return offset_;
}

DOMRect* CaretPosition::GetClientRect() const {
  if (!node_) {
    return nullptr;
  }
  // A Range at the position, which no check of a Range refuses.
  v8::Isolate* const isolate = v8::Isolate::GetCurrent();
  const v8::TryCatch try_catch(isolate);
  bindings::ExceptionState exception_state(isolate);
  Range* const range_object = Range::Create(node_->GetDocument());
  range_object->SetStart(node_.Get(), offset_, exception_state);
  range_object->SetEnd(node_.Get(), offset_, exception_state);
  return range_object->GetBoundingClientRect();
}

}  // namespace mitto
