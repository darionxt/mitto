// Copyright 2015 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/dom/drag_event.h"

#include "mitto/bindings/script_wrappable.h"
#include "mitto/bindings/v8_drag_event.h"
#include "mitto/dom/data_transfer.h"
#include "mitto/dom/event_dispatcher.h"
#include "mitto/dom/event_path.h"
#include "mitto/dom/event_target.h"

namespace mitto {

// static
DragEvent* DragEvent::Create(const std::u16string& type,
                             const bindings::DragEventInit& init) {
  return bindings::MakeGarbageCollected<DragEvent>(type, init);
}

DragEvent::DragEvent(const std::u16string& type,
                     const bindings::DragEventInit& init)
    : MouseEvent(type, init), data_transfer_(init.data_transfer) {}

DragEvent::~DragEvent() = default;

const bindings::WrapperTypeInfo* DragEvent::GetWrapperTypeInfo() const {
  return &bindings::V8DragEvent::kWrapperTypeInfo;
}

void DragEvent::Trace(cppgc::Visitor* visitor) const {
  MouseEvent::Trace(visitor);
  visitor->Trace(data_transfer_);
}

mitto::DataTransfer* DragEvent::DataTransfer() const {
  return data_transfer_.Get();
}

bool DragEvent::IsDragEvent() const {
  return true;
}

bool DragEvent::IsMouseEvent() const {
  return false;
}

DispatchEventResult DragEvent::DispatchEvent(EventDispatcher& dispatcher) {
  GetEventPath()->AdjustForRelatedTarget(dispatcher.GetNode(), RelatedTarget());
  return dispatcher.Dispatch();
}

}  // namespace mitto
