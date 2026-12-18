// Copyright 2023 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/platform/text/bidi_paragraph.cc

#include "mitto/text/bidi_paragraph.h"

#include <stddef.h>

#include <limits>

#include "base/check.h"
#include "base/numerics/safe_conversions.h"
#include "third_party/icu/source/common/unicode/uchar.h"
#include "third_party/icu/source/common/unicode/utf16.h"

namespace mitto::text {

BidiParagraph::BidiParagraph(std::u16string_view text,
                             std::optional<TextDirection> base_direction)
    : ubidi_(ubidi_open()), length_(base::checked_cast<uint32_t>(text.size())) {
  DCHECK(!text.empty());
  // A workaround for integer overflow in ICU. See crbug.com/504629701.
  // We can remove this after fixing the ICU issue, and rolling out the ICU
  // update.
  constexpr size_t kIcuRunSize = sizeof(int32_t) * 3;
  CHECK_LE(text.size(), std::numeric_limits<int32_t>::max() / kIcuRunSize);

  UBiDiLevel level = UBIDI_DEFAULT_LTR;
  if (base_direction) {
    level = IsLtr(*base_direction) ? UBIDI_LTR : UBIDI_RTL;
  }
  UErrorCode status = U_ZERO_ERROR;
  ubidi_setPara(ubidi_.get(), text.data(), static_cast<int32_t>(length_), level,
                nullptr, &status);
  CHECK(U_SUCCESS(status));
  base_direction_ = base_direction.value_or(
      DirectionFromLevel(ubidi_getParaLevel(ubidi_.get())));
}

BidiParagraph::~BidiParagraph() = default;

// static
std::optional<TextDirection> BidiParagraph::BaseDirectionForString(
    std::u16string_view text,
    bool (*stop_at)(UChar32)) {
  for (size_t i = 0; i < text.size();) {
    UChar32 character = 0;
    U16_NEXT(text, i, text.size(), character);
    switch (u_charDirection(character)) {
      case U_LEFT_TO_RIGHT:
        return TextDirection::kLtr;
      case U_RIGHT_TO_LEFT:
      case U_RIGHT_TO_LEFT_ARABIC:
        return TextDirection::kRtl;
      default:
        break;
    }
    if (stop_at && stop_at(character)) {
      break;
    }
  }
  return std::nullopt;
}

uint32_t BidiParagraph::GetLogicalRun(uint32_t start, UBiDiLevel* level) const {
  int32_t end = 0;
  ubidi_getLogicalRun(ubidi_.get(), base::checked_cast<int32_t>(start), &end,
                      level);
  return base::checked_cast<uint32_t>(end);
}

std::vector<BidiParagraph::Run> BidiParagraph::GetLogicalRuns() const {
  std::vector<Run> runs;
  for (uint32_t start = 0; start < length_;) {
    UBiDiLevel level = 0;
    const uint32_t end = GetLogicalRun(start, &level);
    CHECK_GT(end, start);
    runs.emplace_back(start, end, level);
    start = end;
  }
  return runs;
}

std::vector<BidiParagraph::Run> BidiParagraph::GetVisualRuns() const {
  const std::vector<Run> logical_runs = GetLogicalRuns();
  std::vector<UBiDiLevel> levels;
  levels.reserve(logical_runs.size());
  for (const Run& run : logical_runs) {
    levels.push_back(run.level);
  }
  std::vector<Run> runs;
  runs.reserve(logical_runs.size());
  for (const int32_t index : IndicesInVisualOrder(levels)) {
    runs.push_back(logical_runs[static_cast<size_t>(index)]);
  }
  return runs;
}

// static
std::vector<int32_t> BidiParagraph::IndicesInVisualOrder(
    base::span<const UBiDiLevel> levels) {
  std::vector<int32_t> indices(levels.size());
  ubidi_reorderVisual(levels.data(), base::checked_cast<int32_t>(levels.size()),
                      indices.data());
  return indices;
}

}  // namespace mitto::text
