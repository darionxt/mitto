// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/platform/fonts/shaping/shape_result_spacing.h

#ifndef MITTO_FONTS_SHAPE_RESULT_EXPANSION_H_
#define MITTO_FONTS_SHAPE_RESULT_EXPANSION_H_

#include <stdint.h>

#include <string_view>
#include <utility>

#include "mitto/fonts/justification_context.h"
#include "mitto/text/text_direction.h"
#include "mitto/text/text_justify.h"

namespace mitto::fonts {

// The space that justifies a line, as the places in its text that take it share
// it out. Blink has it in the class that also adds `letter-spacing`.
//
// The places of the whole line are counted first, then SetExpansion() tells the
// space, and then the line's characters take theirs in the same order.
class ShapeResultExpansion {
 public:
  // `text` is the line's, and outlives this.
  explicit ShapeResultExpansion(std::u16string_view text,
                                bool allows_leading_expansion = false);

  ShapeResultExpansion(const ShapeResultExpansion&) = delete;
  ShapeResultExpansion& operator=(const ShapeResultExpansion&) = delete;

  void CountOpportunities(text::TextJustify method,
                          std::u16string_view text,
                          text::TextDirection direction);
  void CountOpportunities(text::TextJustify method, char16_t character);

  // Shares `expansion`, which is above 0 and in 1/65536 px. A line's last
  // character has no space after it, if `allows_trailing_expansion` does not
  // say otherwise.
  void SetExpansion(int64_t expansion, bool allows_trailing_expansion = false);

  // How many places are left to take space.
  uint32_t OpportunityCount() const { return opportunity_count_; }
  bool HasExpansion() const { return opportunity_count_ != 0; }

  // The space before and after the glyph of the character at an index of the
  // text, or of one that stands for something else, in 1/65536 px. Each call
  // takes it from what is left for the next ones.
  std::pair<int32_t, int32_t> ComputeExpansion(text::TextJustify method,
                                               uint32_t index);
  std::pair<int32_t, int32_t> ComputeExpansion(text::TextJustify method,
                                               char16_t character);

 private:
  std::pair<int32_t, int32_t> ComputeExpansionOf(text::TextJustify method,
                                                 UChar32 character);
  int32_t NextExpansion();

  const std::u16string_view text_;
  const bool allows_leading_expansion_;
  int64_t expansion_ = 0;
  int32_t expansion_per_opportunity_ = 0;
  uint32_t opportunity_count_ = 0;
  JustificationContext justification_context_;
};

}  // namespace mitto::fonts

#endif  // MITTO_FONTS_SHAPE_RESULT_EXPANSION_H_
