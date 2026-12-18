// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/platform/fonts/shaping/shape_result_spacing.cc

#include "mitto/fonts/shape_result_expansion.h"

#include "base/check.h"
#include "base/check_op.h"
#include "base/numerics/safe_conversions.h"
#include "third_party/icu/source/common/unicode/utf16.h"

namespace mitto::fonts {

ShapeResultExpansion::ShapeResultExpansion(std::u16string_view text,
                                           bool allows_leading_expansion)
    : text_(text), allows_leading_expansion_(allows_leading_expansion) {
  justification_context_.SetAfterOpportunity(!allows_leading_expansion_);
}

void ShapeResultExpansion::CountOpportunities(text::TextJustify method,
                                              std::u16string_view text,
                                              text::TextDirection direction) {
  opportunity_count_ +=
      justification_context_.CountOpportunities(method, text, direction);
}

void ShapeResultExpansion::CountOpportunities(text::TextJustify method,
                                              char16_t character) {
  opportunity_count_ +=
      justification_context_.CountOpportunity(method, character);
}

void ShapeResultExpansion::SetExpansion(int64_t expansion,
                                        bool allows_trailing_expansion) {
  DCHECK_GT(expansion, 0);
  DCHECK_EQ(expansion_, 0);
  if (justification_context_.IsAfterOpportunity() &&
      !allows_trailing_expansion && opportunity_count_ > 0) {
    --opportunity_count_;
  }
  expansion_ = expansion;
  if (opportunity_count_) {
    expansion_per_opportunity_ =
        base::saturated_cast<int32_t>(expansion_ / opportunity_count_);
  }
  justification_context_ = JustificationContext();
  justification_context_.SetAfterOpportunity(!allows_leading_expansion_);
}

int32_t ShapeResultExpansion::NextExpansion() {
  CHECK(opportunity_count_);
  justification_context_.SetAfterOpportunity(true);
  if (!--opportunity_count_) [[unlikely]] {
    return base::saturated_cast<int32_t>(std::exchange(expansion_, 0));
  }
  expansion_ -= expansion_per_opportunity_;
  return expansion_per_opportunity_;
}

std::pair<int32_t, int32_t> ShapeResultExpansion::ComputeExpansion(
    text::TextJustify method,
    uint32_t index) {
  if (index >= text_.size()) {
    return {0, 0};
  }
  UChar32 character = 0;
  U16_GET(text_, 0, index, text_.size(), character);
  return ComputeExpansionOf(method, character);
}

std::pair<int32_t, int32_t> ShapeResultExpansion::ComputeExpansion(
    text::TextJustify method,
    char16_t character) {
  return ComputeExpansionOf(method, character);
}

std::pair<int32_t, int32_t> ShapeResultExpansion::ComputeExpansionOf(
    text::TextJustify method,
    UChar32 character) {
  if (!HasExpansion()) {
    return {0, 0};
  }
  const auto [opportunity_before, opportunity_after] =
      justification_context_.CheckOpportunity(method, character);
  int32_t spacing_before = 0;
  int32_t spacing_after = 0;
  if (opportunity_before) {
    // Take the expansion opportunity before this ideograph.
    spacing_before = NextExpansion();
    if (!HasExpansion()) {
      return {spacing_before, spacing_after};
    }
  }
  if (opportunity_after) {
    spacing_after = NextExpansion();
  }
  return {spacing_before, spacing_after};
}

}  // namespace mitto::fonts
