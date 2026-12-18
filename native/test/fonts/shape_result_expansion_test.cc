// Copyright 2024 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The tests of the space that justifies a line.
//
// Upstream: third_party/blink/renderer/platform/fonts/shaping/shape_result_spacing_test.cc

#include "mitto/fonts/shape_result_expansion.h"

#include <stdint.h>

#include <string_view>

#include "mitto/fonts/font.h"
#include "mitto/fonts/font_description.h"
#include "mitto/fonts/shape_result.h"
#include "mitto/fonts/shape_result_spacing.h"
#include "mitto/test/fonts/font_test_helpers.h"
#include "mitto/test/unit_test.h"
#include "mitto/text/text_justify.h"

namespace mitto::fonts {

namespace {

using text::TextJustify;

constexpr int64_t kPixel = 1 << 16;

uint32_t ExpansionOpportunityCount(std::u16string_view text,
                                   TextJustify method,
                                   int64_t expansion) {
  ShapeResultExpansion spacing(text);
  spacing.CountOpportunities(method, text, TextDirection::kLtr);
  spacing.SetExpansion(expansion);
  return spacing.OpportunityCount();
}

TEST(ShapeResultSpacingTest, ExpansionOpportunityCountZws) {
  // ZERO WIDTH SPACE, one of Default Ignorable Code Point.
  EXPECT_EQ(0u, ExpansionOpportunityCount(u"\u200B", TextJustify::kAuto,
                                          42 * kPixel));
}

TEST(ShapeResultSpacingTest, ExpansionOpportunityCountBidiControlAndCjk) {
  // A hiragana, LEFT-TO-RIGHT ISOLATE (a Default Ignorable Code Point), and
  // another hiragana.
  EXPECT_EQ(1u, ExpansionOpportunityCount(u"あ\u2066ぃ", TextJustify::kAuto,
                                          42 * kPixel));
}

// Not one of Blink's tests: what a justified line's glyphs get.
TEST(ShapeResultExpansionTest, Apply) {
  static constexpr struct {
    std::u16string_view text;
    TextJustify method;
    uint32_t opportunities;
  } kCases[] = {
      {u"one two three", TextJustify::kAuto, 2},
      {u"one two three", TextJustify::kInterWord, 2},
      {u"one two three", TextJustify::kInterCharacter, 12},
      {u"one two three", TextJustify::kNone, 0},
      // Between each two ideographs, but not after the last.
      {u"字体字", TextJustify::kAuto, 2},
      {u"字体字", TextJustify::kInterWord, 0},
  };
  const Font font(TestFontCache(), TestFontDescription());
  for (const auto& each : kCases) {
    SCOPED_TRACE(each.text);
    ShapeResult result = font.Shape(each.text, TextDirection::kLtr);
    const float width = result.Width();
    ShapeResultExpansion expansion(each.text);
    expansion.CountOpportunities(each.method, each.text, TextDirection::kLtr);
    expansion.SetExpansion(12 * kPixel);
    EXPECT_EQ(expansion.OpportunityCount(), each.opportunities);
    EXPECT_EQ(expansion.HasExpansion(), each.opportunities != 0);
    if (!each.opportunities) {
      continue;
    }
    EXPECT_EQ(result.ApplyExpansion(each.method, expansion,
                                    /*text_start_offset=*/0),
              0);
    EXPECT_EQ(result.Width(), width + 12);
    EXPECT_EQ(expansion.OpportunityCount(), 0u);
  }
}

// Not one of Blink's tests: a line can be justified and have `letter-spacing`.
TEST(ShapeResultExpansionTest, ApplyAfterSpacing) {
  constexpr std::u16string_view kText = u"one two";
  FontDescription description = TestFontDescription();
  const Font font(TestFontCache(), description);
  ShapeResult spaced = font.Shape(kText, TextDirection::kLtr);
  const float width = spaced.Width();
  description.letter_spacing = 2;
  spaced.ApplySpacing(ShapeResultSpacing(kText, description));
  EXPECT_EQ(spaced.Width(), width + 14);

  ShapeResult line = spaced;
  ShapeResultExpansion expansion(kText);
  expansion.CountOpportunities(TextJustify::kAuto, kText, TextDirection::kLtr);
  expansion.SetExpansion(12 * kPixel);
  EXPECT_EQ(line.ApplyExpansion(TextJustify::kAuto, expansion,
                                /*text_start_offset=*/0),
            0);
  EXPECT_EQ(line.Width(), width + 26);
  EXPECT_EQ(spaced.Width(), width + 14);
}

}  // namespace

}  // namespace mitto::fonts
