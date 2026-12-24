// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/platform/fonts/shaping/shaping_line_breaker_test.cc

#include "mitto/fonts/shaping_line_breaker.h"

#include <math.h>
#include <stdint.h>

#include <algorithm>
#include <limits>
#include <string_view>
#include <utility>
#include <vector>

#include "base/memory/raw_ref.h"
#include "base/memory/scoped_refptr.h"
#include "base/numerics/safe_conversions.h"
#include "mitto/fonts/font.h"
#include "mitto/fonts/han_kerning.h"
#include "mitto/fonts/harfbuzz_shaper.h"
#include "mitto/fonts/shape_result.h"
#include "mitto/fonts/simple_font_data.h"
#include "mitto/fonts/text_spacing_trim.h"
#include "mitto/test/fonts/font_test_helpers.h"
#include "mitto/test/unit_test.h"
#include "mitto/text/hyphenation.h"
#include "mitto/text/text_break_iterator.h"

namespace mitto::fonts {

// What ShapingLineBreaker shows to its tests.
class ShapingLineBreakerTest {
 public:
  // Compute all break positions by |NextBreakOpportunity|.
  static std::vector<uint32_t> BreakPositionsByNext(
      const ShapingLineBreaker& breaker,
      uint32_t length) {
    std::vector<uint32_t> break_positions;
    for (uint32_t i = 0; i <= length; ++i) {
      const uint32_t next = breaker.NextBreakOpportunity(i, 0, length).offset;
      if (break_positions.empty() || break_positions.back() != next) {
        break_positions.push_back(next);
      }
    }
    return break_positions;
  }

  // Compute all break positions by |PreviousBreakOpportunity|.
  static std::vector<uint32_t> BreakPositionsByPrevious(
      const ShapingLineBreaker& breaker,
      uint32_t length) {
    std::vector<uint32_t> break_positions;
    for (uint32_t i = length; i; --i) {
      const uint32_t previous = breaker.PreviousBreakOpportunity(i, 0).offset;
      if (previous &&
          (break_positions.empty() || break_positions.back() != previous)) {
        break_positions.push_back(previous);
      }
    }
    std::ranges::reverse(break_positions);
    return break_positions;
  }
};

namespace {

// In layout's units.
constexpr int32_t kPixel = 64;

class HarfBuzzShapingLineBreaker : public ShapingLineBreaker {
 public:
  HarfBuzzShapingLineBreaker(const HarfBuzzShaper& shaper,
                             const Font& font,
                             ShapeResult result,
                             const text::LazyLineBreakIterator& break_iterator,
                             const text::Hyphenation* hyphenation = nullptr)
      : ShapingLineBreaker(
            base::MakeRefCounted<base::RefCountedData<ShapeResult>>(
                std::move(result)),
            break_iterator,
            hyphenation),
        shaper_(shaper),
        font_(font) {}

 protected:
  ShapeResult Shape(uint32_t start,
                    uint32_t end,
                    HanKerning::Options options) override {
    return shaper_->Shape(*font_, GetShapeResult().Direction(), start, end,
                          options);
  }
  float TextAutoSpaceInlineSize() const override {
    return font_->PrimaryFont().TextAutoSpaceInlineSize();
  }

 private:
  const raw_ref<const HarfBuzzShaper> shaper_;
  const raw_ref<const Font> font_;
};

// A text, its shape in the page's default font, and its breaker.
struct TestLine {
  explicit TestLine(
      std::u16string_view text,
      text::LineBreakType break_type = text::LineBreakType::kNormal,
      const text::Hyphenation* hyphenation = nullptr)
      : font(TestFontCache(), TestFontDescription()),
        shaper(TestFontCache(), text),
        break_iterator(text, "en-US", break_type),
        length(base::checked_cast<uint32_t>(text.size())),
        result(Shape(0, length)),
        breaker(shaper, font, result, break_iterator, hyphenation) {}

  ShapeResult Shape(uint32_t start, uint32_t end) const {
    return shaper.Shape(font, TextDirection::kLtr, start, end);
  }

  const Font font;
  const HarfBuzzShaper shaper;
  text::LazyLineBreakIterator break_iterator;
  const uint32_t length;
  const ShapeResult result;
  HarfBuzzShapingLineBreaker breaker;
};

TEST(ShapingLineBreakerTest, ShapeLineLatin) {
  TestLine test(u"Test run with multiple words and breaking opportunities.");
  const ShapeResult& result = test.result;

  // "Test run with multiple"
  const ShapeResult first4 = test.Shape(0, 22);
  ASSERT_TRUE(first4.LayoutWidth() < result.LayoutWidth());

  // "Test run with"
  const ShapeResult first3 = test.Shape(0, 13);
  ASSERT_TRUE(first3.LayoutWidth() < first4.LayoutWidth());

  // "Test run"
  const ShapeResult first2 = test.Shape(0, 8);
  ASSERT_TRUE(first2.LayoutWidth() < first3.LayoutWidth());

  // "Test"
  const ShapeResult first1 = test.Shape(0, 4);
  ASSERT_TRUE(first1.LayoutWidth() < first2.LayoutWidth());

  const struct {
    int32_t available_space;
    uint32_t break_offset;
    raw_ref<const ShapeResult> line;
    bool is_overflow = false;
  } kCases[] = {
      // Test the case where the entire string fits.
      {result.LayoutWidth(), 56, raw_ref(result)},
      // Test cases where we break between words.
      {first4.LayoutWidth(), 22, raw_ref(first4)},
      {first4.LayoutWidth() + 10 * kPixel, 22, raw_ref(first4)},
      {first4.LayoutWidth() - kPixel, 13, raw_ref(first3)},
      {first3.LayoutWidth(), 13, raw_ref(first3)},
      {first3.LayoutWidth() - kPixel, 8, raw_ref(first2)},
      {first2.LayoutWidth(), 8, raw_ref(first2)},
      {first2.LayoutWidth() - kPixel, 4, raw_ref(first1)},
      {first1.LayoutWidth(), 4, raw_ref(first1)},
      // Test the case where we cannot break earlier.
      {first1.LayoutWidth() - kPixel, 4, raw_ref(first1), true},
  };
  for (const auto& each : kCases) {
    ShapingLineBreaker::Result line_result;
    const SharedShapeResult line =
        test.breaker.ShapeLine(0, each.available_space, &line_result);
    EXPECT_EQ(line_result.break_offset, each.break_offset);
    EXPECT_EQ(line_result.is_overflow, each.is_overflow);
    EXPECT_EQ(line->data.LayoutWidth(), each.line->LayoutWidth());
  }
}

TEST(ShapingLineBreakerTest, ShapeLineLatinMultiLine) {
  TestLine test(u"Line breaking test case.");
  const int32_t first = test.Shape(0, 4).LayoutWidth();
  const int32_t mid_third = test.Shape(0, 16).LayoutWidth();

  ShapingLineBreaker::Result result;
  test.breaker.ShapeLine(0, test.result.LayoutWidth() - kPixel, &result);
  EXPECT_EQ(18u, result.break_offset);

  test.breaker.ShapeLine(0, first, &result);
  EXPECT_EQ(4u, result.break_offset);

  test.breaker.ShapeLine(0, mid_third, &result);
  EXPECT_EQ(13u, result.break_offset);

  test.breaker.ShapeLine(13, mid_third, &result);
  EXPECT_EQ(24u, result.break_offset);
}

TEST(ShapingLineBreakerTest, ShapeLineLatinBreakAll) {
  TestLine test(u"Testing break type-break all.",
                text::LineBreakType::kBreakAll);
  const int32_t midpoint = test.Shape(0, 16).LayoutWidth();

  ShapingLineBreaker::Result result;
  SharedShapeResult line = test.breaker.ShapeLine(0, midpoint, &result);
  EXPECT_EQ(16u, result.break_offset);
  EXPECT_EQ(midpoint, line->data.LayoutWidth());

  line = test.breaker.ShapeLine(16, test.result.LayoutWidth(), &result);
  EXPECT_EQ(29u, result.break_offset);
  EXPECT_TRUE(midpoint >= line->data.LayoutWidth());
}

// Not one of Blink's tests, and not measured in Chrome: where `overflow-wrap:
// anywhere` breaks, LazyLineBreakIterator goes by grapheme clusters for
// `kBreakCharacter`. So a line may end between two flags, and not between the
// two letters that draw one.
TEST(ShapingLineBreakerTest, ShapeLineOfFlags) {
  TestLine test(u"\U0001F1FA\U0001F1F8\U0001F1EF\U0001F1F5\U0001F1EB\U0001F1F7",
                text::LineBreakType::kBreakCharacter);
  EXPECT_EQ(GlyphsOf(test.result).size(), 6u);
  const std::vector<uint32_t> expected = {4, 8, 12};
  EXPECT_EQ(expected,
            ShapingLineBreakerTest::BreakPositionsByNext(test.breaker, 12));

  // Room for the first letter of the second flag, and for none of the first.
  const int32_t flag = test.Shape(0, 4).LayoutWidth();
  for (const int32_t available : {flag + flag / 2, 0}) {
    ShapingLineBreaker::Result result;
    const SharedShapeResult line =
        test.breaker.ShapeLine(0, available, &result);
    EXPECT_EQ(4u, result.break_offset);
    EXPECT_EQ(flag, line->data.LayoutWidth());
    EXPECT_EQ(available == 0, result.is_overflow);
  }
}

TEST(ShapingLineBreakerTest, ShapeLineZeroAvailableWidth) {
  TestLine test(u"Testing overflow line break.");
  static constexpr struct {
    uint32_t start;
    uint32_t break_offset;
  } kCases[] = {{0, 7}, {8, 16}, {17, 21}, {22, 28}};
  for (const auto& [start, break_offset] : kCases) {
    ShapingLineBreaker::Result result;
    test.breaker.ShapeLine(start, 0, &result);
    EXPECT_EQ(break_offset, result.break_offset);
    EXPECT_TRUE(result.is_overflow);
  }
  // Not one of Blink's checks.
  test.breaker.SetNoResultIfOverflow();
  ShapingLineBreaker::Result result;
  EXPECT_TRUE(test.breaker.ShapeLine(0, 0, &result) == nullptr);
  EXPECT_TRUE(result.is_overflow);
}

TEST(ShapingLineBreakerTest, ShapeLineRangeEndMidWord) {
  TestLine test(u"Mid word");
  const ShapeResult part = test.Shape(0, 2);
  HarfBuzzShapingLineBreaker breaker(test.shaper, test.font, part,
                                     test.break_iterator);
  ShapingLineBreaker::Result result;
  const SharedShapeResult line =
      breaker.ShapeLine(0, std::numeric_limits<int32_t>::max(), &result);
  EXPECT_EQ(2u, result.break_offset);
  EXPECT_EQ(part.Width(), line->data.Width());
}

// Blink's test has a font of the Mac's.
TEST(ShapingLineBreakerTest, ShapeLineWithLucidaFont) {
  //             012345678901234567890123456789012345
  TestLine test(u"Lorem ipsum, consexx porttitxx. xxx");
  const ShapeResult segment1 = test.Shape(13, 31);
  const ShapeResult segment2 = test.Shape(13, 32);
  for (const int32_t space : {segment1.LayoutWidth(), segment2.LayoutWidth()}) {
    ShapingLineBreaker::Result result;
    const SharedShapeResult line = test.breaker.ShapeLine(13, space, &result);
    EXPECT_EQ(31u, result.break_offset);
    EXPECT_EQ(segment1.Width(), line->data.Width());
  }
}

TEST(ShapingLineBreakerTest, HanKerningCloseUnsafe) {
  // Create a condition where all of the following are true:
  // 1. `ShouldTrimEnd(text_spacing_trim_)` (default).
  // 2. The candidate break is `MaybeHanKerningClose`; e.g., U+FF09.
  // 3. After the candidate break is breakable.
  TestLine test(u"x）あ");
  // 4. `ShapeResult::StartIndex` isn't 0.
  constexpr uint32_t kStartOffset = 1;
  const ShapeResult part = test.result.SubRange(kStartOffset, test.length);
  // 5. The candidate break isn't safe to break.
  ShapeResultBuilder builder(kStartOffset, part.NumCharacters(),
                             TextDirection::kLtr);
  for (const ShapedRun& run : part.runs()) {
    builder.InsertRun(run, {}, {});
  }
  const uint32_t unsafe_indices[] = {1};
  builder.AddUnsafeToBreak(unsafe_indices);
  const ShapeResult unsafe = std::move(builder).Build();
  const int32_t available_width =
      static_cast<int32_t>(floorf(unsafe.PositionForOffset(1) * kPixel)) -
      kPixel;

  HarfBuzzShapingLineBreaker breaker(test.shaper, test.font, unsafe,
                                     test.break_iterator);
  ShapingLineBreaker::Result result;
  breaker.ShapeLine(kStartOffset, available_width, &result);
  EXPECT_EQ(2u, result.break_offset);
}

struct BreakOpportunityTestData {
  std::u16string_view string;
  std::vector<uint32_t> break_positions;
  std::vector<uint32_t> break_positions_with_soft_hyphen_disabled;
};

TEST(ShapingLineBreakerTest, BreakOpportunity) {
  const BreakOpportunityTestData kCases[] = {
      {u"x y z", {2, 4, 5}, {2, 4, 5}}, {u"y\u00ADz", {2, 3}, {3}},
      {u"\u00ADz", {1, 2}, {2}},        {u"y\u00AD", {2}, {2}},
      {u"\u00AD\u00ADz", {2, 3}, {3}},
  };
  for (const BreakOpportunityTestData& data : kCases) {
    SCOPED_TRACE(data.string);
    TestLine test(data.string);
    EXPECT_EQ(
        ShapingLineBreakerTest::BreakPositionsByNext(test.breaker, test.length),
        data.break_positions);
    EXPECT_EQ(ShapingLineBreakerTest::BreakPositionsByPrevious(test.breaker,
                                                               test.length),
              data.break_positions);

    test.break_iterator.EnableSoftHyphen(false);
    EXPECT_EQ(
        ShapingLineBreakerTest::BreakPositionsByNext(test.breaker, test.length),
        data.break_positions_with_soft_hyphen_disabled);
    EXPECT_EQ(ShapingLineBreakerTest::BreakPositionsByPrevious(test.breaker,
                                                               test.length),
              data.break_positions_with_soft_hyphen_disabled);
  }
}

// The tests below are not Blink's, which has its like among those of its
// LineBreaker.

TEST(ShapingLineBreakerTest, TrailingSpaces) {
  TestLine test(u"one  two");
  ShapingLineBreaker::Result result;
  // The spaces hang, and do not count.
  const SharedShapeResult word =
      test.breaker.ShapeLine(0, test.Shape(0, 3).LayoutWidth(), &result);
  EXPECT_EQ(3u, result.break_offset);
  EXPECT_EQ(3u, word->data.NumCharacters());
  EXPECT_FALSE(result.has_trailing_spaces);

  const SharedShapeResult spaces = test.breaker.ShapeLine(3, 0, &result);
  EXPECT_EQ(5u, result.break_offset);
  EXPECT_EQ(2u, spaces->data.NumCharacters());
  EXPECT_TRUE(result.has_trailing_spaces);
  EXPECT_FALSE(result.is_overflow);
}

TEST(ShapingLineBreakerTest, SoftHyphen) {
  TestLine test(u"hyphen\u00ADation");
  ShapingLineBreaker::Result result;
  test.breaker.ShapeLine(0, test.Shape(0, 8).LayoutWidth(), &result);
  EXPECT_EQ(7u, result.break_offset);
  EXPECT_TRUE(result.is_hyphenated);
}

// Hyphenates every word after its second letter.
class SecondLetterHyphenation : public text::Hyphenation {
 public:
  SecondLetterHyphenation() : Hyphenation("en-us") {}

  uint32_t LastHyphenLocation(std::u16string_view text,
                              uint32_t before_index) const override {
    return ShouldHyphenateWord(text) && before_index > 2 ? 2 : 0;
  }
};

TEST(ShapingLineBreakerTest, Hyphenation) {
  const SecondLetterHyphenation hyphenation;
  TestLine test(u"first second third", text::LineBreakType::kNormal,
                &hyphenation);
  static constexpr struct {
    uint32_t start;
    // The text that fits.
    uint32_t end;
    uint32_t break_offset;
    bool is_hyphenated;
    bool is_overflow = false;
  } kCases[] = {
      {0, 10, 8, true},
      // Where no hyphen fits, the line ends after the space before the word,
      // as the break iterator breaks after a run of spaces.
      {0, 7, 6, false},
      {0, 4, 2, true},
      {0, 1, 2, true, true},
      // A paragraph's last word is not hyphenated unless it starts a line.
      {6, 17, 13, false},
      {13, 17, 15, true},
  };
  for (const auto& each : kCases) {
    ShapingLineBreaker::Result result;
    test.breaker.ShapeLine(
        each.start, test.Shape(each.start, each.end).LayoutWidth(), &result);
    EXPECT_EQ(each.break_offset, result.break_offset);
    EXPECT_EQ(each.is_hyphenated, result.is_hyphenated);
    EXPECT_EQ(each.is_overflow, result.is_overflow);
  }
}

TEST(ShapingLineBreakerTest, RightToLeft) {
  // Two words of Arabic, whose letters join.
  constexpr std::u16string_view kText = u"مرحبا عالم";
  const Font font(TestFontCache(), TestFontDescription());
  const HarfBuzzShaper shaper(TestFontCache(), kText);
  const text::LazyLineBreakIterator break_iterator(kText, "ar");
  const ShapeResult whole = shaper.Shape(font, TextDirection::kRtl, 0, 10);
  const ShapeResult word = shaper.Shape(font, TextDirection::kRtl, 0, 5);
  HarfBuzzShapingLineBreaker breaker(shaper, font, whole, break_iterator);

  ShapingLineBreaker::Result result;
  const SharedShapeResult first =
      breaker.ShapeLine(0, word.LayoutWidth() + kPixel, &result);
  EXPECT_EQ(5u, result.break_offset);
  EXPECT_EQ(word.Width(), first->data.Width());
  EXPECT_TRUE(AreSameGlyphs(GlyphsOf(word), GlyphsOf(first->data)));

  // From the middle of a word on, whose letter is shaped again.
  breaker.SetLineStart(2);
  const SharedShapeResult rest =
      breaker.ShapeLine(2, whole.LayoutWidth(), &result);
  EXPECT_EQ(10u, result.break_offset);
  EXPECT_EQ(2u, rest->data.StartIndex());
  EXPECT_EQ(8u, rest->data.NumCharacters());
  EXPECT_TRUE(
      AreSameGlyphs(GlyphsOf(shaper.Shape(font, TextDirection::kRtl, 2, 10)),
                    GlyphsOf(rest->data)));
}

TEST(ShapingLineBreakerTest, TextSpacingTrim) {
  // A, an opening and a closing bracket around B, and C.
  constexpr std::u16string_view kText = u"あ（い）う";
  FontDescription description = TestFontDescription(u"Yu Gothic");
  description.computed_size = 20;
  const Font font(TestFontCache(), description);
  const HarfBuzzShaper shaper(TestFontCache(), kText);
  const text::LazyLineBreakIterator break_iterator(kText, "ja");
  const ShapeResult whole = shaper.Shape(font, TextDirection::kLtr, 0, 5);
  ASSERT_EQ(whole.Width(), 100.0f);

  static constexpr struct {
    TextSpacingTrim trim;
    uint32_t start;
    int32_t available_width;
    uint32_t break_offset;
    float width;
  } kCases[] = {
      // An opening bracket at a wrapped line's start.
      {TextSpacingTrim::kNormal, 1, 80, 5, 80},
      {TextSpacingTrim::kSpaceAll, 1, 80, 5, 80},
      {TextSpacingTrim::kSpaceFirst, 1, 80, 5, 70},
      {TextSpacingTrim::kTrimStart, 1, 80, 5, 70},
      {TextSpacingTrim::kTrimStart, 1, 70, 5, 70},
      {TextSpacingTrim::kTrimStart, 1, 69, 4, 50},
      // A closing one that fits the line only without half of its width.
      {TextSpacingTrim::kNormal, 0, 80, 4, 80},
      {TextSpacingTrim::kNormal, 0, 79, 4, 70},
      {TextSpacingTrim::kNormal, 0, 70, 4, 70},
      {TextSpacingTrim::kNormal, 0, 69, 1, 20},
      {TextSpacingTrim::kSpaceAll, 0, 79, 1, 20},
  };
  for (const auto& each : kCases) {
    HarfBuzzShapingLineBreaker breaker(shaper, font, whole, break_iterator);
    breaker.SetTextSpacingTrim(each.trim);
    breaker.SetLineStart(each.start);
    ShapingLineBreaker::Result result;
    const SharedShapeResult line =
        breaker.ShapeLine(each.start, each.available_width * kPixel, &result);
    EXPECT_EQ(each.break_offset, result.break_offset) << each.available_width;
    EXPECT_EQ(each.width, line->data.Width()) << each.available_width;
  }
}

TEST(ShapingLineBreakerTest, ShapeLineAt) {
  TestLine test(u"Test run with multiple words and breaking opportunities.");
  static constexpr struct {
    uint32_t start;
    uint32_t end;
  } kCases[] = {{0, 56}, {0, 22}, {9, 22}, {23, 56}, {10, 12}};
  for (const auto& [start, end] : kCases) {
    test.breaker.SetLineStart(start);
    const SharedShapeResult line = test.breaker.ShapeLineAt(start, end);
    EXPECT_EQ(line->data.NumCharacters(), end - start);
    EXPECT_TRUE(
        AreSameGlyphs(GlyphsOf(line->data), GlyphsOf(test.Shape(start, end))));
  }
}

}  // namespace

}  // namespace mitto::fonts
