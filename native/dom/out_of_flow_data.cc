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

#include <utility>

#include "base/memory/values_equivalent.h"

namespace mitto {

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
    last_ = {};
    pending_ = {};
    return false;
  }
  if (HasLastSuccessfulFallback(*style) && last_.try_sets != try_sets) {
    // The last layout still preferred what was chosen by the old rules.
    last_ = {};
    pending_ = {};
    return true;
  }
  if (pending_.fallbacks) {
    // The layout that chose it has it already.
    last_ = std::exchange(pending_, {});
    return false;
  }
  if (last_.fallbacks && !HasLastSuccessfulFallback(*style)) {
    last_ = {};
    return true;
  }
  return false;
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
