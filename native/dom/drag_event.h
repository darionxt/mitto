// Copyright 2015 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The HTML Standard's DragEvent, a MouseEvent with the data that is dragged.
//
// Upstream: third_party/blink/renderer/core/events/drag_event.h
// Upstream: third_party/blink/renderer/core/events/drag_event.cc

#ifndef MITTO_DOM_DRAG_EVENT_H_
#define MITTO_DOM_DRAG_EVENT_H_

#include <string>

#include "mitto/bindings/dictionaries.h"
#include "mitto/dom/mouse_event.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

class DataTransfer;

class DragEvent final : public MouseEvent {
 public:
  static DragEvent* Create(const std::u16string& type,
                           const bindings::DragEventInit& init);

  DragEvent(const std::u16string& type, const bindings::DragEventInit& init);
  ~DragEvent() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
  void Trace(cppgc::Visitor* visitor) const override;

  // The member of the interface.
  mitto::DataTransfer* DataTransfer() const;

  // Event:
  bool IsMouseEvent() const override;
  bool IsDragEvent() const override;
  DispatchEventResult DispatchEvent(EventDispatcher& dispatcher) override;

 private:
  const cppgc::Member<mitto::DataTransfer> data_transfer_;
};

}  // namespace mitto

#endif  // MITTO_DOM_DRAG_EVENT_H_
