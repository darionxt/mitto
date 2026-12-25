// Copyright 2024 The Chromium Authors
// Copyright 2021 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// CSSOM View's CaretPosition: the node and offset that a document's
// caretPositionFromPoint() finds, and the rect of a caret there. Blink takes
// a position in a text control's inner editor to the control and an index in
// its value; the Runtime gives a text control no inner editor
// (text_control_element.h), so no position is in one.
//
// Upstream: third_party/blink/renderer/core/css/cssom/caret_position.h
// Upstream: third_party/blink/renderer/core/css/cssom/caret_position.cc

#ifndef MITTO_DOM_CARET_POSITION_H_
#define MITTO_DOM_CARET_POSITION_H_

#include <stdint.h>

#include "mitto/bindings/script_wrappable.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

class DOMRect;
class Node;

class CaretPosition final : public bindings::ScriptWrappable {
 public:
  CaretPosition(Node* node, uint32_t offset);
  ~CaretPosition() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
  void Trace(cppgc::Visitor* visitor) const override;

  // The members of the interface. getClientRect() gives the bounds of a
  // collapsed range at the position, as Range's getBoundingClientRect() does.
  Node* OffsetNode() const { return node_.Get(); }
  uint32_t Offset() const { return offset_; }
  DOMRect* GetClientRect() const;

 private:
  cppgc::Member<Node> node_;
  uint32_t offset_;
};

}  // namespace mitto

#endif  // MITTO_DOM_CARET_POSITION_H_
