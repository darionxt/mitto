// Copyright 2025 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/dom/opaque_range.cc

#include "mitto/dom/opaque_range.h"

#include <algorithm>

#include "mitto/bindings/script_wrappable.h"
#include "mitto/bindings/v8_opaque_range.h"
#include "mitto/dom/document.h"
#include "mitto/dom/position.h"
#include "mitto/dom/selection_template.h"
#include "mitto/dom/text.h"
#include "mitto/dom/text_control_element.h"

namespace mitto {

// static
OpaqueRange* OpaqueRange::Create(Document& document,
                                 TextControlElement* element,
                                 uint32_t start_offset,
                                 uint32_t end_offset) {
  return bindings::MakeGarbageCollected<OpaqueRange>(document, element,
                                                     start_offset, end_offset);
}

OpaqueRange::OpaqueRange(Document& document,
                         TextControlElement* element,
                         uint32_t start_offset,
                         uint32_t end_offset)
    : AbstractRange(nullptr, 0, nullptr, 0),
      owner_document_(&document),
      element_(element),
      start_offset_in_value_(start_offset),
      end_offset_in_value_(end_offset) {
  element->RegisterOpaqueRange(this);
}

const bindings::WrapperTypeInfo* OpaqueRange::GetWrapperTypeInfo() const {
  return &bindings::V8OpaqueRange::kWrapperTypeInfo;
}

void OpaqueRange::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(owner_document_);
  visitor->Trace(element_);
  AbstractRange::Trace(visitor);
}

uint32_t OpaqueRange::StartOffset() const {
  return start_offset_in_value_;
}

uint32_t OpaqueRange::EndOffset() const {
  return end_offset_in_value_;
}

bool OpaqueRange::Collapsed() const {
  return start_offset_in_value_ == end_offset_in_value_;
}

void OpaqueRange::UpdateOffsetsForTextChange(uint32_t change_offset,
                                             uint32_t deleted_count,
                                             uint32_t inserted_count,
                                             uint32_t value_length) {
  if (!element_ || (deleted_count == 0 && inserted_count == 0)) {
    return;
  }

  // State before the change.
  const uint32_t pre_start = start_offset_in_value_;
  const uint32_t pre_end = end_offset_in_value_;

  // Special case: pure insertion handling (no deletions) to match DOM Range
  // behavior.
  // A collapsed caret stays before inserted text, insertion at the range start
  // extends it, and insertion at the end leaves it unchanged.
  if (deleted_count == 0 && inserted_count > 0) {
    // Collapsed insertion: caret remains before new text.
    if (pre_start == pre_end && change_offset == pre_start) {
      return;
    }
    // Insertion at range start: extend the end to include the new text.
    if (pre_start != pre_end && change_offset == pre_start) {
      end_offset_in_value_ = pre_end + inserted_count;
      return;
    }
    // Insertion at range end: leave the range unchanged.
    if (pre_start != pre_end && change_offset == pre_end) {
      return;
    }
  }

  // Special case: deletion of the entire old value collapses to [0,0].
  if (deleted_count > 0 && change_offset == 0 && pre_end <= deleted_count) {
    start_offset_in_value_ = 0;
    end_offset_in_value_ = 0;
    return;
  }

  const uint32_t change_end = change_offset + deleted_count;
  auto calculate_new_offset = [&](uint32_t pos) -> uint32_t {
    // Case 1: Position is before the change, so it remains unchanged.
    if (pos < change_offset) {
      return pos;
    }

    // Case 2: Position is inside the deleted region, so move it to the start of
    // the change.
    if (pos < change_end) {
      return change_offset;
    }

    // Case 3: Position is after the change, so shift it by the net difference.
    return pos - deleted_count + inserted_count;
  };

  // Clamp to the current value length and ensure start does not exceed end.
  const uint32_t new_start =
      std::min(calculate_new_offset(pre_start), value_length);
  uint32_t new_end = std::min(calculate_new_offset(pre_end), value_length);

  // Auto-collapse to higher index if needed.
  if (new_start > new_end) {
    new_end = new_start;
  }

  start_offset_in_value_ = new_start;
  end_offset_in_value_ = new_end;
}

void OpaqueRange::Disconnect() {
  if (element_) {
    element_->UnregisterOpaqueRange(this);
    element_ = nullptr;
  }
  start_offset_in_value_ = 0;
  end_offset_in_value_ = 0;
}

EphemeralRange OpaqueRange::GetRangeForValue() const {
  if (!element_ || !element_->IsConnected()) {
    return EphemeralRange();
  }

  element_->GetDocument().UpdateStyleAndLayout();
  return GetRangeForValueInLayout();
}

EphemeralRange OpaqueRange::GetRangeForValueInLayout() const {
  if (!element_ || !element_->IsConnected() || !element_->GetLayoutObject()) {
    return EphemeralRange();
  }

  const auto [start_node, start_local] =
      element_->ResolveValueOffset(start_offset_in_value_);
  const auto [end_node, end_local] =
      element_->ResolveValueOffset(end_offset_in_value_);
  if (!start_node || !end_node) {
    return EphemeralRange();
  }

  // As Position::ComputeOffsetInContainerNode() clamps Blink's offset of what
  // is before the first text.
  Position start(start_node, start_local.value_or(start_node->Length()));
  const Position end(end_node, end_local.value_or(end_node->Length()));
  // Such a start can be behind the end, to which a Range then collapses.
  if (start_node == end_node &&
      start.OffsetInContainerNode() > end.OffsetInContainerNode()) {
    start = end;
  }
  return EphemeralRange(start, end);
}

bool OpaqueRange::IsCollapsedInText(const EphemeralRange& range) const {
  if (Collapsed()) {
    return true;
  }
  return range.IsCollapsed() &&
         element_->ResolveValueOffset(start_offset_in_value_).second;
}

}  // namespace mitto
