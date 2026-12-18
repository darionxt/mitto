// The sides and sizes that logical properties stand for:
// https://drafts.csswg.org/css-writing-modes-4/#logical-to-physical

#include "mitto/style/logical_property.h"

#include <array>
#include <string>
#include <string_view>

#include "mitto/css/css_property.h"
#include "mitto/css/css_property_id.h"
#include "mitto/style/computed_style_constants.h"
#include "mitto/test/unit_test.h"

namespace mitto {

TEST(LogicalPropertyTest, Directions) {
  static constexpr struct {
    WritingMode writing_mode;
    TextDirection direction;
    // Of the block's start and end, and then of the line's.
    CssPropertyId margins[4];
    CssPropertyId inline_size;
  } kCases[] = {
      {WritingMode::kHorizontalTb,
       TextDirection::kLtr,
       {CssPropertyId::kMarginTop, CssPropertyId::kMarginBottom,
        CssPropertyId::kMarginLeft, CssPropertyId::kMarginRight},
       CssPropertyId::kWidth},
      {WritingMode::kHorizontalTb,
       TextDirection::kRtl,
       {CssPropertyId::kMarginTop, CssPropertyId::kMarginBottom,
        CssPropertyId::kMarginRight, CssPropertyId::kMarginLeft},
       CssPropertyId::kWidth},
      {WritingMode::kVerticalRl,
       TextDirection::kLtr,
       {CssPropertyId::kMarginRight, CssPropertyId::kMarginLeft,
        CssPropertyId::kMarginTop, CssPropertyId::kMarginBottom},
       CssPropertyId::kHeight},
      {WritingMode::kVerticalRl,
       TextDirection::kRtl,
       {CssPropertyId::kMarginRight, CssPropertyId::kMarginLeft,
        CssPropertyId::kMarginBottom, CssPropertyId::kMarginTop},
       CssPropertyId::kHeight},
      {WritingMode::kVerticalLr,
       TextDirection::kLtr,
       {CssPropertyId::kMarginLeft, CssPropertyId::kMarginRight,
        CssPropertyId::kMarginTop, CssPropertyId::kMarginBottom},
       CssPropertyId::kHeight},
      {WritingMode::kSidewaysRl,
       TextDirection::kLtr,
       {CssPropertyId::kMarginRight, CssPropertyId::kMarginLeft,
        CssPropertyId::kMarginTop, CssPropertyId::kMarginBottom},
       CssPropertyId::kHeight},
      {WritingMode::kSidewaysLr,
       TextDirection::kLtr,
       {CssPropertyId::kMarginLeft, CssPropertyId::kMarginRight,
        CssPropertyId::kMarginBottom, CssPropertyId::kMarginTop},
       CssPropertyId::kHeight},
  };
  static constexpr std::array kLogicalMargins = {
      CssPropertyId::kMarginBlockStart, CssPropertyId::kMarginBlockEnd,
      CssPropertyId::kMarginInlineStart, CssPropertyId::kMarginInlineEnd};
  for (const auto& test : kCases) {
    const auto resolve = [&test](CssPropertyId id) {
      return ResolveSurrogate(CssProperty::Get(id), test.writing_mode,
                              test.direction);
    };
    size_t index = 0;
    for (const CssPropertyId expected : test.margins) {
      EXPECT_EQ(CssPropertyName(resolve(kLogicalMargins[index++])).ToString(),
                CssPropertyName(expected).ToString());
    }
    EXPECT_TRUE(resolve(CssPropertyId::kInlineSize) == test.inline_size);
    EXPECT_TRUE(resolve(CssPropertyId::kBlockSize) ==
                (test.inline_size == CssPropertyId::kWidth
                     ? CssPropertyId::kHeight
                     : CssPropertyId::kWidth));
  }
}

TEST(LogicalPropertyTest, Corners) {
  const auto resolve = [](CssPropertyId id, TextDirection direction) {
    return ResolveSurrogate(CssProperty::Get(id), WritingMode::kHorizontalTb,
                            direction);
  };
  EXPECT_TRUE(
      resolve(CssPropertyId::kBorderStartStartRadius, TextDirection::kLtr) ==
      CssPropertyId::kBorderTopLeftRadius);
  EXPECT_TRUE(
      resolve(CssPropertyId::kBorderStartStartRadius, TextDirection::kRtl) ==
      CssPropertyId::kBorderTopRightRadius);
  EXPECT_TRUE(
      resolve(CssPropertyId::kBorderEndStartRadius, TextDirection::kLtr) ==
      CssPropertyId::kBorderBottomLeftRadius);
}

TEST(LogicalPropertyTest, OtherNames) {
  EXPECT_TRUE(
      ResolveSurrogate(CssProperty::Get(CssPropertyId::kWebkitWritingMode),
                       WritingMode::kHorizontalTb,
                       TextDirection::kLtr) == CssPropertyId::kWritingMode);
}

}  // namespace mitto
