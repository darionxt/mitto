// The tests of the numbers that ruby takes from a font.

#include "mitto/fonts/simple_font_data.h"

#include <string_view>

#include "mitto/fonts/font.h"
#include "mitto/fonts/font_baseline.h"
#include "mitto/fonts/font_face.h"
#include "mitto/fonts/font_height.h"
#include "mitto/geometry/layout_unit.h"
#include "mitto/test/fonts/font_test_helpers.h"
#include "mitto/test/unit_test.h"

namespace mitto::fonts {

namespace {

// The typographic ascent and descent keep their ratio, and add up to the 12
// pixels of the font.
TEST(SimpleFontDataTest, NormalizedTypoAscentAndDescent) {
  static constexpr struct {
    std::u16string_view family;
    int ascent;
    int descent;
    // In 1/64 px.
    int normalized_ascent;
  } kCases[] = {
      {u"Arial", 1491, -431, 596},
      {u"MS Gothic", 220, -36, 660},
      {u"Yu Gothic", 1802, -246, 676},
  };
  for (const auto& each : kCases) {
    SCOPED_TRACE(each.family);
    const Font font(TestFontCache(), TestFontDescription(each.family));
    const SimpleFontData& data = font.PrimaryFont();
    ASSERT_EQ(data.platform_data().face().numbers().typo_ascent, each.ascent);
    ASSERT_EQ(data.platform_data().face().numbers().typo_descent, each.descent);
    const FontHeight height = data.NormalizedTypoAscentAndDescent();
    EXPECT_EQ(height.ascent, LayoutUnit::FromRawValue(each.normalized_ascent));
    EXPECT_EQ(height.LineHeight(), LayoutUnit(12));
    // Along any other baseline, it is as much on either side.
    EXPECT_TRUE(data.NormalizedTypoAscentAndDescent(kCentralBaseline) ==
                FontHeight(LayoutUnit(6), LayoutUnit(6)));
  }
}

// Of a face whose typographic descent is above the baseline, it takes the
// ascent and descent that the font has in lines.
TEST(SimpleFontDataTest, NormalizedAscentAndDescentOfTheFont) {
  const Font font(TestFontCache(), TestFontDescription(u"Wingdings"));
  const SimpleFontData& data = font.PrimaryFont();
  ASSERT_TRUE(data.platform_data().face().numbers().typo_descent > 0);
  const float ascent = data.metrics().FloatAscent();
  const float descent = data.metrics().FloatDescent();
  ASSERT_TRUE(ascent > 0 && descent > 0);
  const FontHeight height = data.NormalizedTypoAscentAndDescent();
  EXPECT_EQ(height.ascent,
            LayoutUnit::FromFloatRound(ascent * 12 / (ascent + descent)));
  EXPECT_EQ(height.LineHeight(), LayoutUnit(12));
}

}  // namespace

}  // namespace mitto::fonts
