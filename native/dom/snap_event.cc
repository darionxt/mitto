// Copyright 2023 The Chromium Authors
// Copyright 2023 The Chromium Authors. All rights reserved.
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/dom/snap_event.h"

#include "mitto/bindings/dictionaries.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/bindings/v8_snap_event.h"
#include "mitto/dom/node.h"

namespace mitto {
namespace {

bindings::EventInit InitOf(bool bubbles) {
  bindings::EventInit init;
  init.bubbles = bubbles;
  return init;
}

}  // namespace

// static
SnapEvent* SnapEvent::Create(const std::u16string& type,
                             const bindings::SnapEventInit& init) {
  return bindings::MakeGarbageCollected<SnapEvent>(
      type, /*bubbles=*/false, init.snap_target_block, init.snap_target_inline);
}

// static
SnapEvent* SnapEvent::CreateTrusted(const std::u16string& type,
                                    bool bubbles,
                                    Node* block_target,
                                    Node* inline_target) {
  SnapEvent* const event = bindings::MakeGarbageCollected<SnapEvent>(
      type, bubbles, block_target, inline_target);
  event->SetTrusted(true);
  return event;
}

SnapEvent::SnapEvent(const std::u16string& type,
                     bool bubbles,
                     Node* block_target,
                     Node* inline_target)
    : Event(type, InitOf(bubbles)),
      snap_target_block_(block_target),
      snap_target_inline_(inline_target) {}

SnapEvent::~SnapEvent() = default;

const bindings::WrapperTypeInfo* SnapEvent::GetWrapperTypeInfo() const {
  return &bindings::V8SnapEvent::kWrapperTypeInfo;
}

void SnapEvent::Trace(cppgc::Visitor* visitor) const {
  Event::Trace(visitor);
  visitor->Trace(snap_target_block_);
  visitor->Trace(snap_target_inline_);
}

Node* SnapEvent::SnapTargetBlock() const {
  return Retarget(snap_target_block_.Get());
}

Node* SnapEvent::SnapTargetInline() const {
  return Retarget(snap_target_inline_.Get());
}

}  // namespace mitto
