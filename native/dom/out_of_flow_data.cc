// Copyright 2024 The Chromium Authors
// Copyright 2023 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/css/out_of_flow_data.h
// Upstream: third_party/blink/renderer/core/css/out_of_flow_data.cc
// Upstream: third_party/blink/renderer/core/css/successful_position_fallback.h
// Upstream: third_party/blink/renderer/core/css/successful_position_fallback.cc

#include "mitto/dom/out_of_flow_data.h"

#include <algorithm>
#include <utility>

#include "base/memory/values_equivalent.h"
#include "mitto/dom/element.h"

namespace mitto {

void OutOfFlowData::RememberedScrollOffsets::AnchorOffsets::Trace(
    cppgc::Visitor* visitor) const {
  visitor->Trace(anchor);
}

OutOfFlowData::RememberedScrollOffsets::RememberedScrollOffsets() = default;

OutOfFlowData::RememberedScrollOffsets::~RememberedScrollOffsets() = default;

void OutOfFlowData::RememberedScrollOffsets::Trace(
    cppgc::Visitor* visitor) const {
  visitor->Trace(offsets_);
}

std::optional<OutOfFlowData::ScrollOffsetPair>
OutOfFlowData::RememberedScrollOffsets::GetOffsetsForAnchor(
    const Element* anchor) const {
  if (anchor) {
    for (const AnchorOffsets& entry : offsets_) {
      if (entry.anchor.Get() == anchor) {
        return entry.offsets;
      }
    }
  }
  return std::nullopt;
}

PhysicalOffset OutOfFlowData::RememberedScrollOffsets::GetOffset(
    const Element* anchor,
    RememberedScrollOffsetType type,
    bool needs_x,
    bool needs_y) const {
  const std::optional<ScrollOffsetPair> offsets = GetOffsetsForAnchor(anchor);
  if (!offsets) {
    return PhysicalOffset();
  }
  const PhysicalOffset& offset = type == RememberedScrollOffsetType::kLayout
                                     ? offsets->for_layout
                                     : offsets->for_range_adjustment;
  return {needs_x ? offset.left : LayoutUnit(),
          needs_y ? offset.top : LayoutUnit()};
}

void OutOfFlowData::RememberedScrollOffsets::SetOffsetsForAnchor(
    const Element& anchor,
    const ScrollOffsetPair& offsets) {
  for (AnchorOffsets& entry : offsets_) {
    if (entry.anchor.Get() == &anchor) {
      entry.offsets = offsets;
      return;
    }
  }
  offsets_.push_back({.anchor = &anchor, .offsets = offsets});
}

bool OutOfFlowData::RememberedScrollOffsets::IsSameAs(
    const RememberedScrollOffsets& other) const {
  return IsPartOf(other) && other.IsPartOf(*this);
}

bool OutOfFlowData::RememberedScrollOffsets::IsPartOf(
    const RememberedScrollOffsets& other) const {
  return std::ranges::all_of(offsets_, [&other](const AnchorOffsets& entry) {
    // One that the collector took is no anchor any more.
    return !entry.anchor ||
           other.GetOffsetsForAnchor(entry.anchor.Get()) == entry.offsets;
  });
}

OutOfFlowData::SuccessfulFallback::SuccessfulFallback() = default;

OutOfFlowData::SuccessfulFallback::SuccessfulFallback(
    const SuccessfulFallback&) = default;

OutOfFlowData::SuccessfulFallback& OutOfFlowData::SuccessfulFallback::operator=(
    const SuccessfulFallback&) = default;

OutOfFlowData::SuccessfulFallback::~SuccessfulFallback() = default;

bool OutOfFlowData::SuccessfulFallback::operator==(
    const SuccessfulFallback& other) const {
  return base::ValuesEquivalent(fallbacks, other.fallbacks) &&
         try_sets == other.try_sets && index == other.index;
}

OutOfFlowData::OutOfFlowData() = default;

OutOfFlowData::~OutOfFlowData() = default;

void OutOfFlowData::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(remembered_scroll_offsets_);
  visitor->Trace(pending_remembered_scroll_offsets_);
  visitor->Trace(elements_with_lock_of_anchors_);
}

bool OutOfFlowData::SetPendingFallback(
    scoped_refptr<const PositionTryFallbacks> fallbacks,
    TrySets try_sets,
    std::optional<size_t> index) {
  pending_.fallbacks = std::move(fallbacks);
  pending_.try_sets = std::move(try_sets);
  pending_.index = index;
  return !(pending_ == last_);
}

bool OutOfFlowData::ApplyPendingFallback(const ComputedStyle* style,
                                         const TrySets& try_sets) {
  if (!style) {
    Reset();
    return false;
  }
  if (pending_remembered_scroll_offsets_) {
    remembered_scroll_offsets_ = pending_remembered_scroll_offsets_;
    pending_remembered_scroll_offsets_ = nullptr;
  }
  if (HasLastSuccessfulFallback(*style) && last_.try_sets != try_sets) {
    // The last layout still preferred what was chosen by the old rules.
    Reset();
    return true;
  }
  if (pending_.fallbacks) {
    // The layout that chose it has it already.
    last_ = std::exchange(pending_, {});
    return false;
  }
  if (last_.fallbacks && !HasLastSuccessfulFallback(*style)) {
    Reset();
    return true;
  }
  return false;
}

void OutOfFlowData::Reset() {
  last_ = {};
  pending_ = {};
  ClearRememberedScrollOffsets();
}

const OutOfFlowData::RememberedScrollOffsets*
OutOfFlowData::GetSpeculativeRememberedScrollOffsets() const {
  return pending_remembered_scroll_offsets_
             ? pending_remembered_scroll_offsets_.Get()
             : remembered_scroll_offsets_.Get();
}

bool OutOfFlowData::SetPendingRememberedScrollOffsets(
    const RememberedScrollOffsets* used) {
  if (used && remembered_scroll_offsets_ &&
      remembered_scroll_offsets_->IsSameAs(*used)) {
    return false;
  }
  pending_remembered_scroll_offsets_ = used;
  return used;
}

void OutOfFlowData::ClearRememberedScrollOffsets() {
  remembered_scroll_offsets_ = nullptr;
  pending_remembered_scroll_offsets_ = nullptr;
}

bool OutOfFlowData::HasSameLocksOfAnchors(
    const HeapValueVector<cppgc::Member<Element>>& elements) const {
  if (elements.size() != elements_with_lock_of_anchors_.size()) {
    return false;
  }
  for (size_t i = 0; i < elements.size(); ++i) {
    if (elements[i].Get() != elements_with_lock_of_anchors_[i]) {
      return false;
    }
  }
  return true;
}

void OutOfFlowData::SetElementsWithLockOfAnchors(
    const HeapValueVector<cppgc::Member<Element>>& elements) {
  elements_with_lock_of_anchors_.clear();
  for (const cppgc::Member<Element>& element : elements) {
    elements_with_lock_of_anchors_.push_back(element.Get());
  }
}

void OutOfFlowData::SetAnchoredFallback(
    PositionTryFallback fallback,
    WritingDirectionMode container_writing_direction) {
  anchored_fallback_ = AnchoredFallback{
      .fallback = std::move(fallback),
      .container_writing_direction = container_writing_direction};
}

bool OutOfFlowData::ClearAnchoredFallback() {
  return std::exchange(anchored_fallback_, std::nullopt).has_value();
}

bool OutOfFlowData::HasLastSuccessfulFallback(
    const ComputedStyle& style) const {
  return last_.fallbacks &&
         base::ValuesEquivalent(last_.fallbacks.get(),
                                style.GetPositionTryFallbacks());
}

}  // namespace mitto
