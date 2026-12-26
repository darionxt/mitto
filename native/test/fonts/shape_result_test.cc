// Copyright 2014 The Chromium Authors
// Copyright 2018 The Chromium Authors
// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The tests of how shaped text is cut and joined, of tabs, and of the space
// that `text-autospace` adds. Blink's join its views.
//
// Upstream: third_party/blink/renderer/platform/fonts/shaping/harfbuzz_shaper_test.cc
// Upstream: third_party/blink/renderer/platform/fonts/shaping/shape_result_test.cc
// Upstream: third_party/blink/renderer/platform/fonts/shaping/shape_result_view_test.cc

#include "mitto/fonts/shape_result.h"

#include <stdint.h>

#include <cmath>
#include <optional>
#include <string_view>
#include <utility>
#include <vector>

#include "base/containers/span.h"
#include "base/memory/raw_ref.h"
#include "base/memory/scoped_refptr.h"
#include "base/numerics/safe_conversions.h"
#include "mitto/fonts/canvas_rotation_in_vertical.h"
#include "mitto/fonts/font.h"
#include "mitto/fonts/font_description.h"
#include "mitto/fonts/font_orientation.h"
#include "mitto/fonts/font_width_variant.h"
#include "mitto/fonts/harfbuzz_shaper.h"
#include "mitto/fonts/run_segmenter.h"
#include "mitto/fonts/shape_result_spacing.h"
#include "mitto/fonts/simple_font_data.h"
#include "mitto/fonts/text_spacing_trim.h"
#include "mitto/test/fonts/font_test_helpers.h"
#include "mitto/test/unit_test.h"
#include "mitto/text/tab_size.h"

namespace mitto::fonts {

namespace {

constexpr std::u16string_view kLatin =
    u"Test run with multiple words and breaking opportunities.";

ShapeResult View(const ShapeResult& result, uint32_t start, uint32_t end) {
  const ShapeResultSegment segment{raw_ref(result), start, end};
  return ShapeResult::Concatenate(base::span_from_ref(segment));
}

uint32_t NumGlyphs(const ShapeResult& result) {
  return base::checked_cast<uint32_t>(GlyphsOf(result).size());
}

TEST(ShapeResultViewTest, LatinSingleView) {
  const Font font(TestFontCache(), TestFontDescription());
  const ShapeResult result = font.Shape(kLatin, TextDirection::kLtr);
  const std::vector<TestGlyph> glyphs = GlyphsOf(result);

  static constexpr struct {
    uint32_t start;
    uint32_t end;
  } kCases[] = {
      // "Test run with multiple"
      {0, 22},
      // "multiple words and breaking"
      {14, 41},
      // "breaking opportunities."
      {33, 56},
  };
  for (const auto& [start, end] : kCases) {
    const ShapeResult view = View(result, start, end);
    EXPECT_EQ(view.StartIndex(), start);
    EXPECT_EQ(view.NumCharacters(), end - start);
    const std::vector<TestGlyph> view_glyphs = GlyphsOf(view);
    ASSERT_EQ(view_glyphs.size(), end - start);
    EXPECT_TRUE(AreSameGlyphs(view_glyphs,
                              base::span(glyphs).subspan(start, end - start)));
    for (uint32_t i = 0; i < view_glyphs.size(); ++i) {
      EXPECT_EQ(view_glyphs[i].index, start + i);
    }
  }
}

TEST(ShapeResultViewTest, ArabicSingleView) {
  const Font font(TestFontCache(), TestFontDescription());
  const ShapeResult result = font.Shape(u"عربى نص", TextDirection::kRtl);
  const std::vector<TestGlyph> glyphs = GlyphsOf(result);
  ASSERT_EQ(glyphs.size(), 7u);

  // Test view at the start of the result.
  const ShapeResult first_word = View(result, 0, 4);
  EXPECT_EQ(first_word.StartIndex(), 0u);
  EXPECT_EQ(first_word.NumCharacters(), 4u);
  const std::vector<TestGlyph> first_glyphs = GlyphsOf(first_word);
  EXPECT_EQ(first_glyphs.size(), 4u);
  EXPECT_TRUE(AreSameGlyphs(first_glyphs, base::span(glyphs).last(4u)));

  const ShapeResult first_reference = font.Shape(u"عربى", TextDirection::kRtl);
  EXPECT_TRUE(AreSameGlyphs(first_glyphs, GlyphsOf(first_reference)));

  // Test view at the end of the result.
  const ShapeResult last_word = View(result, 4, 7);
  EXPECT_EQ(last_word.StartIndex(), 4u);
  EXPECT_EQ(last_word.NumCharacters(), 3u);
  EXPECT_TRUE(AreSameGlyphs(GlyphsOf(last_word), base::span(glyphs).first(3u)));
}

TEST(ShapeResultViewTest, PreviousSafeToBreak) {
  const Font font(TestFontCache(), TestFontDescription());
  constexpr std::u16string_view kText =
      u"(ב) הבל אמר"
      u" על "
      u"דברי הבלי ה"
      u"עולם,"
      u" וסמך הֲבֵל"
      u" אל ה"
      u"בלים ואם לא"
      u" ימצא"
      u" מהשמות שהם"
      u" על מ"
      u"שקל ארץ שיש"
      u"תנה ח"
      u"וץ מֵחֲדַר "
      u"מִשְׁ"
      u"כָבְךָ (שמו"
      u"ת ז׳:"
      u"כ״ח)";
  const HarfBuzzShaper shaper(TestFontCache(), kText);
  const ShapeResult shape_result =
      shaper.Shape(font, TextDirection::kRtl, 51, 131);

  constexpr uint32_t kStartOffset = 59;
  constexpr uint32_t kEndOffset = 118;
  const ShapeResult view = View(shape_result, kStartOffset, kEndOffset);
  view.EnsurePositionData();
  for (uint32_t offset = kEndOffset; offset > kStartOffset; --offset) {
    EXPECT_EQ(view.PreviousSafeToBreakOffset(offset),
              view.CachedPreviousSafeToBreakOffset(offset));
  }
}

// https://crbug.com/1304876
// In a text containing only Latin characters and without ligatures (or where
// ligatures are not close to the end of the view), PreviousSafeToBreakOffset in
// some cases used to return the length of the view, rather than a position into
// the view.
TEST(ShapeResultViewTest, PreviousSafeOffsetInsideView) {
  const Font font(TestFontCache(), TestFontDescription());
  const ShapeResult result =
      font.Shape(u"Blah bla test something. ", TextDirection::kLtr);

  // Used to be 14 - 9 = 5, which is before the start of the view.
  EXPECT_EQ(View(result, 9, 14).PreviousSafeToBreakOffset(14), 14u);

  // Used to be 25 - 9 = 16, which is inside the view's range, but not the last
  // safe offset.
  EXPECT_EQ(View(result, 9, 25).PreviousSafeToBreakOffset(24), 24u);
}

TEST(ShapeResultViewTest, LatinMultiRun) {
  const Font font(TestFontCache(), TestFontDescription());
  // Combine four separate results into a single one to ensure we have a result
  // with multiple runs: "hello world!"
  ShapeResult result(0, 0, TextDirection::kLtr);
  for (const std::u16string_view part : {u"hello", u" w", u"orld", u"!"}) {
    font.Shape(part, TextDirection::kLtr)
        .CopyRange(0, base::checked_cast<uint32_t>(part.size()), result);
  }
  EXPECT_TRUE(AreSameGlyphs(
      GlyphsOf(result),
      GlyphsOf(font.Shape(u"hello world!", TextDirection::kLtr))));

  // Create composite view out of multiple segments where at least some of the
  // segments have multiple runs: "hello wood wold!"
  const ShapeResultSegment segments[] = {
      {raw_ref(result), 0, 8},    // "hello wo"
      {raw_ref(result), 7, 8},    // "o"
      {raw_ref(result), 10, 11},  // "d"
      {raw_ref(result), 5, 8},    // " wo"
      {raw_ref(result), 9, 12},   // "ld!"
  };
  const ShapeResult composite_view = ShapeResult::Concatenate(segments);
  EXPECT_EQ(composite_view.StartIndex(), 0u);
  EXPECT_EQ(composite_view.NumCharacters(), 16u);
  const std::vector<TestGlyph> view_glyphs = GlyphsOf(composite_view);
  ASSERT_EQ(view_glyphs.size(), 16u);
  for (uint32_t i = 0; i < view_glyphs.size(); ++i) {
    EXPECT_EQ(view_glyphs[i].index, i);
  }

  ShapeResult composite_copy(0, 0, TextDirection::kLtr);
  for (const ShapeResultSegment& segment : segments) {
    result.CopyRange(segment.start_index, segment.end_index, composite_copy);
  }
  const std::vector<TestGlyph> reference_glyphs =
      GlyphsOf(font.Shape(u"hello wood wold!", TextDirection::kLtr));
  EXPECT_TRUE(AreSameGlyphs(view_glyphs, reference_glyphs));
  EXPECT_TRUE(AreSameGlyphs(GlyphsOf(composite_copy), reference_glyphs));
  EXPECT_EQ(composite_view.Width(), composite_copy.Width());
}

TEST(ShapeResultViewTest, LatinCompositeView) {
  const Font font(TestFontCache(), TestFontDescription());
  const ShapeResult result = font.Shape(kLatin, TextDirection::kLtr);
  const ShapeResult reference_result =
      font.Shape(u"multiple breaking opportunities Test", TextDirection::kLtr);

  // Create composite view out of multiple segments:
  const ShapeResultSegment segments[] = {
      {raw_ref(result), 14, 23},  // "multiple "
      {raw_ref(result), 33, 55},  // "breaking opportunities"
      {raw_ref(result), 4, 5},    // " "
      {raw_ref(result), 0, 4}     // "Test"
  };
  // Match the character index logic of ShapeResult::CopyRange where the the
  // character index of the first result is preserved and all subsequent ones
  // are adjusted to be sequential.
  ShapeResult composite_copy(14, 0, TextDirection::kLtr);
  for (const ShapeResultSegment& segment : segments) {
    result.CopyRange(segment.start_index, segment.end_index, composite_copy);
  }
  const ShapeResult composite_view = ShapeResult::Concatenate(segments);
  EXPECT_EQ(composite_view.StartIndex(), 14u);
  EXPECT_EQ(composite_view.NumCharacters(), reference_result.NumCharacters());
  EXPECT_EQ(NumGlyphs(composite_view), NumGlyphs(reference_result));
  EXPECT_TRUE(
      AreSameGlyphs(GlyphsOf(composite_view), GlyphsOf(composite_copy)));
  EXPECT_EQ(composite_view.Width(), composite_copy.Width());
}

TEST(ShapeResultViewTest, MixedScriptsCompositeView) {
  const Font font(TestFontCache(), TestFontDescription());
  const ShapeResult result_a =
      font.Shape(u"Test with multiple 字体 ", TextDirection::kLtr);
  const ShapeResult result_b = font.Shape(u"and 本書.", TextDirection::kLtr);

  // Create a copy using CopyRange and compare with that to ensure that the same
  // fonts are used for both the composite and the reference.
  ShapeResult composite_copy(0, 0, TextDirection::kLtr);
  result_a.CopyRange(0, 22, composite_copy);
  result_b.CopyRange(0, 7, composite_copy);

  const ShapeResultSegment segments[] = {{raw_ref(result_a), 0, 22},
                                         {raw_ref(result_b), 0, 7}};
  const ShapeResult composite_view = ShapeResult::Concatenate(segments);
  EXPECT_EQ(composite_view.StartIndex(), 0u);
  EXPECT_EQ(composite_view.NumCharacters(), 29u);
  EXPECT_EQ(NumGlyphs(composite_view), 29u);
  EXPECT_TRUE(
      AreSameGlyphs(GlyphsOf(composite_view), GlyphsOf(composite_copy)));
  EXPECT_EQ(composite_view.Width(), composite_copy.Width());
}

TEST(ShapeResultViewTest, TrimEndOfView) {
  const Font font(TestFontCache(), TestFontDescription());
  const ShapeResult result =
      font.Shape(u"12345678901234567890", TextDirection::kLtr);

  // Create a view from 5 to 20.
  const ShapeResult view1 = View(result, 5, 20);
  EXPECT_EQ(view1.NumCharacters(), 15u);
  EXPECT_EQ(NumGlyphs(view1), 15u);

  // Trim the last character from the view.
  const ShapeResult view2 = View(view1, 5, 19);
  EXPECT_EQ(view2.NumCharacters(), 14u);
  EXPECT_EQ(NumGlyphs(view2), 14u);
}

// With http://crbug.com/1255310, which is of right-to-left text.
TEST(ShapeResultViewTest, TabulationCharacters) {
  const Font font(TestFontCache(), TestFontDescription());
  for (const TextDirection direction :
       {TextDirection::kLtr, TextDirection::kRtl}) {
    const ShapeResult result = ShapeResult::CreateForTabulationCharacters(
        font, direction, text::TabSize(8), /*position=*/0, /*start_index=*/0,
        /*length=*/2);
    static constexpr struct {
      uint32_t start;
      uint32_t end;
    } kCases[] = {{0, 2}, {0, 1}, {1, 2}};
    for (const auto& [start, end] : kCases) {
      const ShapeResult view = View(result, start, end);
      EXPECT_EQ(view.NumCharacters(), end - start);
      EXPECT_EQ(NumGlyphs(view), end - start);
    }
  }
}

// https://issues.chromium.org/issues/531062336
// A ShapeResultView part can cover characters that map to no glyphs (e.g. the
// trailing characters of a ligature). The run must be preserved even when the
// range of its glyphs is empty.
TEST(ShapeResultViewTest, EmptyGlyphRangePreservesRun) {
  const Font font(TestFontCache(), TestFontDescription());
  // "ffi" as a single ligature glyph at character index 0, so the trailing
  // characters 1 and 2 have no glyph of their own.
  ShapeResultBuilder builder(0, 3, TextDirection::kLtr);
  builder.InsertRun({.font = base::WrapRefCounted(&font.PrimaryFont()),
                     .length = 3,
                     .glyphs = {{.glyph = 1, .advance = 1 << 16}}},
                    {}, {});
  const ShapeResult result = std::move(builder).Build();
  EXPECT_EQ(result.Width(), 1.0f);

  // A view over the trailing characters [1, 3) therefore contains no glyphs,
  // but still spans those two characters.
  const ShapeResult view = View(result, 1, 3);
  EXPECT_EQ(view.NumCharacters(), 2u);
  EXPECT_EQ(NumGlyphs(view), 0u);
  EXPECT_EQ(view.Width(), 0.0f);
  EXPECT_FALSE(view.IsStartSafeToBreak());
  ASSERT_EQ(view.runs().size(), 1u);
  EXPECT_EQ(view.runs()[0].font.get(), &font.PrimaryFont());
}

// Not one of Blink's tests: the character at a place is a ligature's first one,
// also once a caret was asked for, which goes between the letters.
TEST(ShapeResultTest, CharacterOfLigature) {
  const Font font(TestFontCache(), TestFontDescription());
  ShapeResultBuilder builder(0, 3, TextDirection::kLtr);
  builder.InsertRun({.font = base::WrapRefCounted(&font.PrimaryFont()),
                     .length = 3,
                     .glyphs = {{.glyph = 1, .advance = 3 << 16}}},
                    {}, {});
  const ShapeResult result = std::move(builder).Build();
  EXPECT_EQ(result.OffsetForPosition(2.5f), 0u);
  EXPECT_EQ(result.CaretPositionForOffset(1, u"ffi"), 1.0f);
  EXPECT_EQ(result.CaretOffsetForHitTest(2.25f, u"ffi"), 2u);
  EXPECT_EQ(result.OffsetForPosition(2.5f), 0u);
  EXPECT_EQ(result.OffsetForPosition(3.0f), 3u);
}

TEST(HarfBuzzShaperTest, ShapeTabulationCharacters) {
  const Font font(TestFontCache(), TestFontDescription());
  // More than one of Blink's runs can hold.
  constexpr uint32_t kLength = 0x7FFF * 2 + 1;
  const ShapeResult result = ShapeResult::CreateForTabulationCharacters(
      font, TextDirection::kLtr, text::TabSize(8), 0.f, 0, kLength);
  EXPECT_EQ(result.NumCharacters(), kLength);
  EXPECT_EQ(NumGlyphs(result), kLength);
}

// Not one of Blink's tests.
TEST(ShapeResultTest, TabWidths) {
  const Font font(TestFontCache(), TestFontDescription());
  const float space = font.PrimaryFont().space_width();
  ASSERT_TRUE(space > 0);
  EXPECT_EQ(font.TabWidth(text::TabSize(8)), 8 * space);
  EXPECT_EQ(font.TabWidth(text::TabSize(8), 0), 8 * space);
  EXPECT_EQ(font.TabWidth(text::TabSize(8), 3 * space), 5 * space);
  EXPECT_EQ(font.TabWidth(text::TabSize(8), -space), space);
  // A tab is no narrower than half of a space.
  EXPECT_EQ(font.TabWidth(text::TabSize(8), 7.75f * space), 8.25f * space);
  const text::TabSize pixels(40, text::TabSizeValueType::kLength);
  EXPECT_EQ(font.TabWidth(pixels), 40.0f);
  EXPECT_EQ(font.TabWidth(pixels, 50), 30.0f);

  FontDescription description = TestFontDescription();
  description.letter_spacing = 2;
  const Font spaced(TestFontCache(), description);
  EXPECT_EQ(spaced.TabWidth(text::TabSize(4)), 4 * (space + 2));
  // With no tab size, the stops are letter-spacing apart, as in Blink. From 5
  // the next one is 1 away, less than half a space, so the tab goes on to the
  // one after it.
  ASSERT_TRUE(space / 2 > 1);
  EXPECT_EQ(spaced.TabWidth(text::TabSize(0)), 2.0f);
  EXPECT_EQ(spaced.TabWidth(text::TabSize(0), 5), 3.0f);

  const ShapeResult tabs = ShapeResult::CreateForTabulationCharacters(
      font, TextDirection::kRtl, pixels, /*position=*/50, /*start_index=*/3,
      /*length=*/2);
  EXPECT_EQ(tabs.StartIndex(), 3u);
  EXPECT_EQ(tabs.Width(), 70.0f);
  EXPECT_EQ(tabs.LayoutWidth(), 70 * 64);
}

// Not one of Blink's tests.
TEST(ShapeResultTest, StartSafeToBreak) {
  const Font font(TestFontCache(), TestFontDescription());
  EXPECT_FALSE(ShapeResult(0, 0, TextDirection::kLtr).IsStartSafeToBreak());
  const ShapeResult arabic = font.Shape(u"عرب نص", TextDirection::kRtl);
  EXPECT_TRUE(arabic.IsStartSafeToBreak());
  // Between two letters that are joined, and after the space.
  EXPECT_FALSE(arabic.SubRange(1, 6).IsStartSafeToBreak());
  EXPECT_TRUE(arabic.SubRange(4, 6).IsStartSafeToBreak());
}

// The two that follow are not Blink's tests, as only those of ruby's lines
// there see what these functions do.
TEST(ShapeResultTest, ApplyLeadingExpansion) {
  constexpr int32_t kExpansion = 3 << 16;
  const Font font(TestFontCache(), TestFontDescription());
  // The first glyph from the left gets it, which in right-to-left text is that
  // of the last character.
  for (const TextDirection direction :
       {TextDirection::kLtr, TextDirection::kRtl}) {
    ShapeResult result = font.Shape(
        direction == TextDirection::kLtr ? u"abc" : u"אבג", direction);
    const std::vector<TestGlyph> before = GlyphsOf(result);
    ASSERT_EQ(before.size(), 3u);
    const float width = result.Width();
    result.EnsurePositionData();
    const int32_t position = result.CachedPositionForOffset(1);

    result.ApplyLeadingExpansion(0);
    result.ApplyLeadingExpansion(-kExpansion);
    EXPECT_TRUE(AreSameGlyphs(GlyphsOf(result), before));
    EXPECT_EQ(result.Width(), width);

    result.ApplyLeadingExpansion(kExpansion);
    const std::vector<TestGlyph> after = GlyphsOf(result);
    ASSERT_EQ(after.size(), 3u);
    EXPECT_EQ(after[0].advance, before[0].advance + kExpansion);
    EXPECT_EQ(after[1].advance, before[1].advance);
    EXPECT_EQ(after[2].advance, before[2].advance);
    EXPECT_EQ(result.Width(), width + 3);
    // The places are found again after it.
    result.EnsurePositionData();
    EXPECT_EQ(result.CachedPositionForOffset(1), position + 3 * 64);
  }

  // The letter and the mark on it are not taken apart.
  ShapeResult result = font.Shape(u"x\u0301y", TextDirection::kLtr);
  const std::vector<TestGlyph> before = GlyphsOf(result);
  ASSERT_EQ(before.size(), 3u);
  ASSERT_EQ(before[0].index, before[1].index);
  result.ApplyLeadingExpansion(kExpansion);
  const std::vector<TestGlyph> after = GlyphsOf(result);
  EXPECT_EQ(after[0].advance, before[0].advance);
  EXPECT_EQ(after[1].advance, before[1].advance + kExpansion);
  EXPECT_EQ(after[2].advance, before[2].advance);
}

TEST(ShapeResultTest, ApplyTrailingExpansion) {
  constexpr int32_t kExpansion = 3 << 16;
  const Font font(TestFontCache(), TestFontDescription());
  for (const TextDirection direction :
       {TextDirection::kLtr, TextDirection::kRtl}) {
    ShapeResult result = font.Shape(
        direction == TextDirection::kLtr ? u"abc" : u"אבג", direction);
    const std::vector<TestGlyph> before = GlyphsOf(result);
    ASSERT_EQ(before.size(), 3u);
    const float width = result.Width();

    result.ApplyTrailingExpansion(0);
    result.ApplyTrailingExpansion(-kExpansion);
    EXPECT_TRUE(AreSameGlyphs(GlyphsOf(result), before));
    EXPECT_EQ(result.Width(), width);

    result.ApplyTrailingExpansion(kExpansion);
    const std::vector<TestGlyph> after = GlyphsOf(result);
    ASSERT_EQ(after.size(), 3u);
    EXPECT_EQ(after[0].advance, before[0].advance);
    EXPECT_EQ(after[1].advance, before[1].advance);
    EXPECT_EQ(after[2].advance, before[2].advance + kExpansion);
    EXPECT_EQ(result.Width(), width + 3);
  }
}

struct TextAutoSpaceTextData {
  // The string that should be processed.
  std::u16string_view string;
  // Precalculated insertion points' offsets.
  std::vector<uint32_t> offsets;
};

// Tests the spacing should be appended at the correct positions.
TEST(ShapeResultTest, AddAutoSpacingToIdeograph) {
  const Font font(TestFontCache(), TestFontDescription());
  const TextAutoSpaceTextData kTextAutoSpaceTestData[] = {
      {u"Abcあああ", {3}},
      {u"ああ123あああ", {2, 5}},
      {u"ああ123ああ", {2, 5}},
      {u"ああ123ああ", {1, 2, 3, 4, 5, 6, 7}},
  };
  for (const TextAutoSpaceTextData& test_data : kTextAutoSpaceTestData) {
    SCOPED_TRACE(test_data.string);
    ShapeResult result = font.Shape(test_data.string, TextDirection::kLtr);
    const uint32_t length =
        base::checked_cast<uint32_t>(test_data.string.size());

    // Record the position before applying text-autospace, and fill the spacing
    // widths with different values.
    std::vector<float> before_adding_spacing;
    for (uint32_t i = 0; i < length; ++i) {
      before_adding_spacing.push_back(result.PositionForOffset(i));
    }
    std::vector<OffsetWithSpacing> offsets;
    for (size_t i = 0; i < test_data.offsets.size(); ++i) {
      offsets.push_back({.offset = test_data.offsets[i],
                         .spacing = static_cast<float>(0.1 * (i + 1))});
    }
    result.ApplyTextAutoSpacing(offsets);
    float accumulated_spacing = 0.0;
    for (uint32_t i = 0, j = 0; i < length; i++) {
      if (j < offsets.size() && offsets[j].offset == i) {
        accumulated_spacing += offsets[j].spacing;
        j++;
      }
      const float added =
          result.PositionForOffset(i) - before_adding_spacing[i];
      EXPECT_TRUE(std::abs(accumulated_spacing - added) <= 1e-5)
          << i << accumulated_spacing << added;
    }
  }
}

// A line that ends where `text-autospace` added space gives the space up. Only
// the result that the space was added to knows where it is, as in Blink, and
// not a copy.
TEST(ShapeResultTest, UnapplyAutoSpacing) {
  const Font font(TestFontCache(), TestFontDescription());
  ShapeResult result = font.Shape(u"ああ123", TextDirection::kLtr);
  const float width = result.Width();
  const OffsetWithSpacing offset{.offset = 2, .spacing = 2};
  result.ApplyTextAutoSpacing(base::span_from_ref(offset));
  EXPECT_TRUE(std::abs(result.Width() - (width + 2)) <= 1e-4);
  EXPECT_TRUE(result.HasAutoSpacingAfter(1));
  EXPECT_TRUE(result.HasAutoSpacingBefore(2));
  EXPECT_FALSE(result.HasAutoSpacingAfter(2));
  EXPECT_FALSE(result.SubRange(0, 5).HasAutoSpacingAfter(1));
  EXPECT_FALSE(ShapeResult(result).HasAutoSpacingAfter(1));

  const ShapeResult line = result.UnapplyAutoSpacing(2, 0, 2);
  EXPECT_TRUE(std::abs(line.Width() - (result.SubRange(0, 2).Width() - 2)) <=
              1e-4);
}

// The runs of a text's scripts can be found once for all of its shapers.
TEST(HarfBuzzShaperTest, GivenSegments) {
  const Font font(TestFontCache(), TestFontDescription());
  constexpr std::u16string_view kText = u"AV \u05D0\u05D1 \u3042";
  const std::vector<RunSegmenter::Range> segments =
      RunSegmenter::Segment(kText);
  EXPECT_EQ(segments.size(), 3u);
  const HarfBuzzShaper own(TestFontCache(), kText);
  const HarfBuzzShaper given(TestFontCache(), kText, segments);
  const uint32_t length = static_cast<uint32_t>(kText.size());
  for (uint32_t start = 0; start < length; ++start) {
    EXPECT_TRUE(AreSameGlyphs(
        GlyphsOf(own.Shape(font, TextDirection::kLtr, start, length)),
        GlyphsOf(given.Shape(font, TextDirection::kLtr, start, length))));
  }
  EXPECT_TRUE(RunSegmenter::Segment({}).empty());
}

FontDescription VerticalDescription(FontOrientation orientation,
                                    std::u16string_view family = {}) {
  FontDescription description = TestFontDescription(family);
  description.orientation = orientation;
  return description;
}

// Shapes a text whole and in two parts, which CopyRange() joins.
void ExpectSameWidthInParts(const Font& font,
                            std::u16string_view string,
                            uint32_t split,
                            float tolerance = 0) {
  const TextDirection direction = TextDirection::kLtr;
  const HarfBuzzShaper shaper(TestFontCache(), string);
  const uint32_t length = static_cast<uint32_t>(string.size());
  const ShapeResult result = shaper.Shape(font, direction, 0, length);

  // Shape each run and merge them using CopyRange. Width() should match.
  const ShapeResult result1 = shaper.Shape(font, direction, 0, split);
  const ShapeResult result2 = shaper.Shape(font, direction, split, length);

  ShapeResult composite_result(0, 0, direction);
  result1.CopyRange(0, split, composite_result);
  result2.CopyRange(split, length, composite_result);

  EXPECT_TRUE(std::abs(result.Width() - composite_result.Width()) <= tolerance)
      << result.Width() << composite_result.Width();
}

TEST(HarfBuzzShaperTest, ShapeVerticalUpright) {
  const Font font(TestFontCache(),
                  VerticalDescription(FontOrientation::kVerticalUpright));

  // This string should create 2 runs, ideographic and Latin, both in upright.
  ExpectSameWidthInParts(font, u"\u65E5\u65E5\u65E5lllll", 3);
}

TEST(HarfBuzzShaperTest, ShapeVerticalUprightIdeograph) {
  const Font font(TestFontCache(),
                  VerticalDescription(FontOrientation::kVerticalUpright));

  // This string should create one ideograph run.
  // Rounding of x and width may be off by ~0.1 on Mac.
  ExpectSameWidthInParts(font, u"\u65E5\u65E6\u65E0\u65D3\u65D0", 3, 0.1f);
}

TEST(HarfBuzzShaperTest, ShapeVerticalMixed) {
  const Font font(TestFontCache(),
                  VerticalDescription(FontOrientation::kVerticalMixed));

  // This string should create 2 runs, ideographic in upright and Latin in
  // rotated horizontal.
  ExpectSameWidthInParts(font, u"\u65E5\u65E5\u65E5lllll", 3);
}

// Not one of Blink's tests: as in Blink, a width variant's `hwid` excludes
// `halt`, so `text-spacing-trim` trims no punctuation. Of two opening brackets
// in Yu Gothic, `normal` trims the second.
TEST(HarfBuzzShaperTest, WidthVariantTrimsNoPunctuation) {
  constexpr std::u16string_view kText = u"\u3042\uFF08\uFF08\u3044";
  const auto width = [&](TextSpacingTrim trim, FontWidthVariant variant) {
    FontDescription description = TestFontDescription(u"Yu Gothic");
    description.computed_size = 20;
    description.text_spacing_trim = trim;
    description.width_variant = variant;
    const Font font(TestFontCache(), description);
    const HarfBuzzShaper shaper(TestFontCache(), kText);
    return shaper.Shape(font, TextDirection::kLtr, 0, 4).Width();
  };
  EXPECT_EQ(width(TextSpacingTrim::kSpaceAll, kRegularWidth), 80);
  EXPECT_EQ(width(TextSpacingTrim::kNormal, kRegularWidth), 70);
  EXPECT_EQ(width(TextSpacingTrim::kNormal, kHalfWidth),
            width(TextSpacingTrim::kSpaceAll, kHalfWidth));
}

// Not one of Blink's tests: in upright text it is `vhal` that trims, of the
// glyphs that `vert` draws. What is turned on its side is trimmed by `halt`.
TEST(HarfBuzzShaperTest, TrimsUprightPunctuation) {
  constexpr std::u16string_view kText = u"\u3042\uFF08\uFF08\u3044";
  for (const FontOrientation orientation :
       {FontOrientation::kVerticalUpright, FontOrientation::kVerticalMixed,
        FontOrientation::kVerticalRotated}) {
    const auto height = [&](TextSpacingTrim trim) {
      FontDescription description =
          VerticalDescription(orientation, u"Yu Gothic");
      description.computed_size = 20;
      description.text_spacing_trim = trim;
      return Font(TestFontCache(), description)
          .Shape(kText, TextDirection::kLtr)
          .Width();
    };
    EXPECT_EQ(height(TextSpacingTrim::kSpaceAll), 80);
    EXPECT_EQ(height(TextSpacingTrim::kNormal), 70);
  }
}

// Not one of Blink's tests: `text-combine-upright` asks for a font's narrower
// glyphs, which Yu Gothic has for digits: 1024, 682 and 512 of its 2048 units
// wide.
TEST(HarfBuzzShaperTest, WidthVariantsAreNarrower) {
  const auto width = [](std::u16string_view text, FontWidthVariant variant) {
    FontDescription description = TestFontDescription(u"Yu Gothic");
    description.computed_size = 64;
    description.width_variant = variant;
    return Font(TestFontCache(), description)
        .Shape(text, TextDirection::kLtr)
        .Width();
  };
  EXPECT_EQ(width(u"12", kHalfWidth), 64);
  EXPECT_EQ(width(u"123", kThirdWidth), 63.9375f);
  EXPECT_EQ(width(u"1234", kQuarterWidth), 64);
}

// Not one of Blink's tests: upright glyphs take their advances from top to
// bottom, which MS Gothic has as 1em for U+6C34 and for "0".
TEST(HarfBuzzShaperTest, UprightAdvances) {
  const Font upright(
      TestFontCache(),
      VerticalDescription(FontOrientation::kVerticalUpright, u"MS Gothic"));
  const ShapeResult result =
      upright.Shape(u"\u6C34\u6C34\u6C34", TextDirection::kLtr);
  ASSERT_EQ(result.runs().size(), 1u);
  EXPECT_FALSE(result.runs()[0].IsHorizontal());
  EXPECT_EQ(result.runs()[0].CanvasRotation(),
            CanvasRotationInVertical::kRotateCanvasUpright);
  EXPECT_EQ(result.Width(), 36.0f);

  const SimpleFontData& data = upright.PrimaryFont();
  EXPECT_EQ(data.IdeographicAdvanceHeight(), 12.0f);
  EXPECT_EQ(data.IdeographicInlineSize(), 12.0f);
  EXPECT_EQ(data.ZeroInlineSize(), 12.0f);
  EXPECT_EQ(data.TextAutoSpaceInlineSize(), 1.5f);
  // What `ch` and `ic` take.
  EXPECT_EQ(upright.ZeroWidth(), 12.0f);
  EXPECT_EQ(upright.IdeographicWidth(), 12.0f);

  // Across the line, "0" is half as wide.
  const Font horizontal(TestFontCache(), TestFontDescription(u"MS Gothic"));
  const SimpleFontData& across = horizontal.PrimaryFont();
  EXPECT_EQ(across.ZeroInlineSize(), across.WidthForCharacter('0'));
  EXPECT_EQ(across.IdeographicInlineSize(), across.IdeographicAdvanceWidth());
  EXPECT_EQ(across.IdeographicAdvanceHeight(), 12.0f);
  EXPECT_NE(&across, &data);
}

// Not one of Blink's tests: a face without vertical metrics gives each upright
// glyph its rounded ascent and descent, which `ch` takes of its "0" too.
TEST(HarfBuzzShaperTest, UprightWithoutVerticalMetrics) {
  const Font font(
      TestFontCache(),
      VerticalDescription(FontOrientation::kVerticalUpright, u"Arial"));
  const SimpleFontData& data = font.PrimaryFont();
  const float height = static_cast<float>(lroundf(data.metrics().ascent) +
                                          lroundf(data.metrics().descent));
  ASSERT_TRUE(height > 0);
  const ShapeResult result = font.Shape(u"lll", TextDirection::kLtr);
  EXPECT_EQ(result.Width(), 3 * height);
  EXPECT_EQ(data.ZeroInlineSize(), height);
}

// Not one of Blink's tests: Windows' emoji font draws a flag as its two
// letters, and each of them is as tall as any other emoji.
TEST(HarfBuzzShaperTest, UprightFlagIsTwoGlyphs) {
  const Font font(TestFontCache(),
                  VerticalDescription(FontOrientation::kVerticalUpright,
                                      u"Segoe UI Emoji"));
  const float height = font.Shape(u"\U0001F600", TextDirection::kLtr).Width();
  ASSERT_TRUE(height > 0);
  EXPECT_EQ(font.Shape(u"\U0001F1FA\U0001F1F8", TextDirection::kLtr).Width(),
            2 * height);
}

// Not one of Blink's tests, and not measured in Chrome: the two letters of a
// flag are one cluster in HarfBuzz's hb_set_unicode_props(), and one grapheme
// in GraphemesClusterList(), by which Blink's
// ShapeResultRun::XPositionForOffset() divides a cluster. So nothing comes
// between their glyphs.
TEST(HarfBuzzShaperTest, FlagIsOneCluster) {
  constexpr std::u16string_view kFlags =
      u"\U0001F1FA\U0001F1F8\U0001F1EF\U0001F1F5";
  constexpr uint32_t kLength = 4;
  for (const FontOrientation orientation :
       {FontOrientation::kHorizontal, FontOrientation::kVerticalUpright}) {
    FontDescription description =
        VerticalDescription(orientation, u"Segoe UI Emoji");
    const Font font(TestFontCache(), description);
    const ShapeResult result = font.Shape(kFlags, TextDirection::kLtr);
    EXPECT_EQ(GlyphsOf(result).size(), 4u);
    const float first =
        font.Shape(kFlags.substr(0, kLength), TextDirection::kLtr).Width();
    const std::vector<float> ends = {0, first, result.Width()};

    result.EnsurePositionData();
    for (uint32_t i = 0; i < 2 * kLength; ++i) {
      const uint32_t flag = i / kLength;
      const bool is_inside = i % kLength != 0;
      // Where a Range that ends there would.
      EXPECT_EQ(result.PositionForOffset(i, AdjustMidCluster::kToStart),
                ends[flag]);
      EXPECT_EQ(result.PositionForOffset(i), ends[flag + is_inside]);
      EXPECT_EQ(result.CaretPositionForOffset(i, kFlags),
                ends[flag + is_inside]);
      EXPECT_EQ(result.PreviousSafeToBreakOffset(i), flag * kLength);
      EXPECT_EQ(result.CachedPreviousSafeToBreakOffset(i), flag * kLength);
      EXPECT_EQ(result.NextSafeToBreakOffset(i), (flag + is_inside) * kLength);
    }
    for (float x = 0; x < result.Width(); x += 0.5f) {
      EXPECT_EQ(result.OffsetForPosition(x), x < first ? 0 : kLength);
      EXPECT_EQ(result.CaretOffsetForHitTest(x, kFlags) % kLength, 0u);
    }

    description.letter_spacing = 2;
    ShapeResult spaced =
        Font(TestFontCache(), description).Shape(kFlags, TextDirection::kLtr);
    spaced.ApplySpacing(
        ShapeResultSpacing(kFlags, description,
                           /*allow_word_spacing_anywhere=*/true));
    EXPECT_EQ(spaced.Width(), result.Width() + 4);
  }
}

// Not one of Blink's tests: in mixed text, what is turned on its side keeps
// its horizontal advances, and ideographs stand upright.
TEST(HarfBuzzShaperTest, MixedRotatesLatin) {
  const Font mixed(
      TestFontCache(),
      VerticalDescription(FontOrientation::kVerticalMixed, u"MS Gothic"));
  const Font horizontal(TestFontCache(), TestFontDescription(u"MS Gothic"));
  constexpr std::u16string_view kText = u"\u6C34\u6C34ll";
  const ShapeResult result = mixed.Shape(kText, TextDirection::kLtr);
  ASSERT_EQ(result.runs().size(), 2u);
  EXPECT_FALSE(result.runs()[0].IsHorizontal());
  EXPECT_TRUE(result.runs()[1].IsHorizontal());
  EXPECT_EQ(result.runs()[0].width, 24.0f);
  EXPECT_EQ(result.runs()[1].width,
            horizontal.Shape(u"ll", TextDirection::kLtr).Width());

  // In mixed text, `ic` and `ch` take the advances across, as Blink's do.
  EXPECT_EQ(mixed.PrimaryFont().IdeographicInlineSize(),
            horizontal.PrimaryFont().IdeographicAdvanceWidth());
  EXPECT_EQ(mixed.PrimaryFont().ZeroInlineSize(),
            horizontal.PrimaryFont().ZeroInlineSize());

  // Segments that the owner keeps say the same, if they are cut for mixed
  // text.
  const std::vector<RunSegmenter::Range> segments =
      RunSegmenter::Segment(kText, FontOrientation::kVerticalMixed);
  const HarfBuzzShaper given(TestFontCache(), kText, segments);
  EXPECT_TRUE(AreSameGlyphs(
      GlyphsOf(result),
      GlyphsOf(given.Shape(mixed, TextDirection::kLtr, 0,
                           static_cast<uint32_t>(kText.size())))));
}

// Not one of Blink's tests: a shaper's own segments of text of Latin-1 alone
// are one run that stands upright in mixed text, as in Blink, which keeps such
// text in one byte each. Layout gives the shaper segments cut by orientation.
TEST(HarfBuzzShaperTest, MixedLatin1StaysUpright) {
  const Font mixed(
      TestFontCache(),
      VerticalDescription(FontOrientation::kVerticalMixed, u"Arial"));
  const ShapeResult result = mixed.Shape(u"lll", TextDirection::kLtr);
  ASSERT_EQ(result.runs().size(), 1u);
  EXPECT_FALSE(result.runs()[0].IsHorizontal());
}

}  // namespace

}  // namespace mitto::fonts
