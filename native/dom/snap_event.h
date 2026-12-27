// Copyright 2023 The Chromium Authors. All rights reserved.
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// SnapEvent: scrollsnapchange and scrollsnapchanging, which tell a scroll
// container that it snaps to another element than before along an axis:
// https://drafts.csswg.org/css-scroll-snap-2/#scrollsnapchange-and-scrollsnapchanging
// Its constructor is behind CSSScrollSnapEventConstructorExposed, which is off
// in Chrome 157, so no page can call it.
//
// Upstream: third_party/blink/renderer/core/scroll/snap_event.cc
// Upstream: third_party/blink/renderer/core/scroll/snap_event.h

#ifndef MITTO_DOM_SNAP_EVENT_H_
#define MITTO_DOM_SNAP_EVENT_H_

#include <string>

#include "mitto/dom/event.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

namespace bindings {
struct SnapEventInit;
}  // namespace bindings

class Node;

class SnapEvent final : public Event {
 public:
  // As in Blink, whatever the init says, it does not bubble.
  static SnapEvent* Create(const std::u16string& type,
                           const bindings::SnapEventInit& init);
  // One that the engine fires. A target is null where the container does not
  // snap along that axis.
  static SnapEvent* CreateTrusted(const std::u16string& type,
                                  bool bubbles,
                                  Node* block_target,
                                  Node* inline_target);

  SnapEvent(const std::u16string& type,
            bool bubbles,
            Node* block_target,
            Node* inline_target);
  ~SnapEvent() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
  void Trace(cppgc::Visitor* visitor) const override;

  // The members of the interface.
  Node* SnapTargetBlock() const;
  Node* SnapTargetInline() const;

 private:
  const cppgc::Member<Node> snap_target_block_;
  const cppgc::Member<Node> snap_target_inline_;
};

}  // namespace mitto

#endif  // MITTO_DOM_SNAP_EVENT_H_
