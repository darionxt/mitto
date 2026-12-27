// Copyright 2022 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// What units resolve against for a style, as Blink's own tests have it, with
// the test font of our own for theirs. The sides of its x-height and its
// capitals are 0.5 and 0.7 of its size, and it has neither a 0 nor a CJK
// character, which leaves ch half the size and ic all of it.
//
// Upstream: third_party/blink/renderer/core/css/css_to_length_conversion_data_test.cc

#include "mitto/style/css_to_length_conversion_data.h"

#include <stdint.h>

#include <optional>
#include <string_view>
#include <utility>

#include "base/compiler_specific.h"
#include "base/containers/span.h"
#include "base/memory/raw_ptr.h"
#include "base/memory/ref_counted.h"
#include "base/memory/scoped_refptr.h"
#include "base/strings/string_number_conversions.h"
#include "mitto/css/css_anchor_query.h"
#include "mitto/css/css_custom_ident_value.h"
#include "mitto/css/css_length_resolver.h"
#include "mitto/css/css_primitive_value.h"
#include "mitto/css/css_property_id.h"
#include "mitto/css/css_random_key.h"
#include "mitto/css/css_value.h"
#include "mitto/fonts/font_cache.h"
#include "mitto/fonts/font_description.h"
#include "mitto/fonts/font_orientation.h"
#include "mitto/fonts/font_table.h"
#include "mitto/geometry/layout_unit.h"
#include "mitto/geometry/physical_offset.h"
#include "mitto/style/anchor_evaluator.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/css_length_conversion.h"
#include "mitto/style/font_size_style.h"
#include "mitto/style/length.h"
#include "mitto/style/style_anchor_types.h"
#include "mitto/style/style_font.h"
#include "mitto/style/style_tree_id.h"
#include "mitto/style/writing_direction_mode.h"
#include "mitto/test/css/css_test_helpers.h"
#include "mitto/test/unit_test.h"
#include "mitto/text/text_direction.h"

// The numbers of the test font, as tools/fonts/sample.py makes them.
extern "C" {
extern const uint8_t mitto_fonts_sample[];
extern const uint64_t mitto_fonts_sample_size;
}

namespace mitto {

namespace {

using Data = CssToLengthConversionData;

// An element in a container of 300 by 200 pixels, the second of five siblings.
class TestElement : public Data::ElementContext {
 public:
  std::optional<double> ContainerWidth() const override { return 300; }
  std::optional<double> ContainerHeight() const override { return 200; }
  double SiblingIndex(const Node* value_tree) const override { return 2; }
  double SiblingCount(const Node* value_tree) const override { return 5; }
  StyleTreeId TreeIdOf(const Node* value_tree) const override { return {}; }
  double RandomBaseValue(const CssRandomKey& key) const override { return 0.5; }
};

// Has one anchor, --a, each of whose sides is at 60 of layout's pixels.
class TestAnchorEvaluator final : public AnchorEvaluator {
 public:
  std::optional<LayoutUnit> Evaluate(
      const CssAnchorQuery& query,
      StyleTreeId tree,
      float percentage,
      const DefaultAnchorData& default_anchor,
      const std::optional<PositionAreaOffsets>& area) override {
    const auto* const name =
        DynamicTo<CssCustomIdentValue>(query.anchor_specifier.get());
    return name && name->Value() == u"--a" ? std::optional(LayoutUnit(60))
                                           : std::nullopt;
  }
  std::optional<PositionAreaOffsets> ComputePositionAreaOffsets(
      const DefaultAnchorData& default_anchor) override {
    return std::nullopt;
  }
  WritingDirectionMode ContainerWritingDirection() const override {
    return WritingDirectionMode(WritingMode::kHorizontalTb,
                                TextDirection::kLtr);
  }
  std::optional<PhysicalOffset> ComputeAnchorCenterOffset(
      const DefaultAnchorData& default_anchor,
      const std::optional<PositionAreaOffsets>& area) override {
    return std::nullopt;
  }
};

// The styles of a root with a font of 10px and a line-height of 5, of a body
// in it with a line-height of 10, and of an element in that with a font of
// 20px.
class Styles {
 public:
  struct Options {
    // The zoom that the styles have.
    float css_zoom = 1;
    // The zoom of the conversion, if it is another.
    std::optional<float> data_zoom;
    WritingMode writing_mode = WritingMode::kHorizontalTb;
    // The fonts', which the writing mode leaves as it is here.
    fonts::FontOrientation orientation = fonts::FontOrientation::kHorizontal;
    raw_ptr<const Data::ElementContext> element = nullptr;
  };

  Styles()
      // SAFETY: embed_data.py gives the number of the bytes beside them.
      : table_(UNSAFE_BUFFERS(
            base::span(&mitto_fonts_sample[0],
                       static_cast<size_t>(mitto_fonts_sample_size)))),
        cache_(table_, {"en"}) {}

  Data ConversionData(const Options& options, Data::Flags& flags) {
    const auto make_style = [&](float font_size, float line_height) {
      StyleFontDescription description;
      description.families = {fonts::FontFamily{u"Mitto Sample Static"}};
      description.specified_size = font_size;
      description.computed_size = font_size * options.css_zoom;
      description.orientation = options.orientation;
      ComputedStyleBuilder builder(ComputedStyle::Initial());
      builder.SetEffectiveZoom(options.css_zoom);
      builder.SetFont(base::MakeRefCounted<const StyleFont>(
          std::move(description), cache_));
      builder.SetLineHeight(Length::Percent(line_height * 100));
      builder.SetWritingMode(options.writing_mode);
      return builder.BuildStyle();
    };
    root_ = make_style(10, 5);
    body_ = make_style(10, 10);
    element_ = make_style(20, 10);
    return Data(
        *element_, body_.get(), root_.get(), Data::ViewportSize(800, 600),
        options.data_zoom.value_or(options.css_zoom), flags, options.element);
  }

  const ComputedStyle& root() const { return *root_; }
  const ComputedStyle& element() const { return *element_; }

 private:
  const fonts::FontTable table_;
  fonts::FontCache cache_;
  scoped_refptr<const ComputedStyle> root_;
  scoped_refptr<const ComputedStyle> body_;
  scoped_refptr<const ComputedStyle> element_;
};

Length ConvertLength(const Data& data,
                     std::u16string_view text,
                     CssPropertyId property = CssPropertyId::kLeft) {
  const scoped_refptr<const CssValue> value =
      ParseTestValue(property, text, *MakeTestParserContext());
  if (!value) {
    EXPECT_EQ(text, u"a value that parses");
    return Length();
  }
  return ConvertToLength(To<CssPrimitiveValue>(*value), data);
}

float ConvertPx(const Data& data,
                std::u16string_view text,
                CssPropertyId property = CssPropertyId::kLeft) {
  return ConvertLength(data, text, property).Pixels();
}

// Every unit of a font and a line, at `zoom`.
void ExpectUnits(const Data& data, float zoom) {
  EXPECT_EQ(ConvertPx(data, u"1px"), 1 * zoom);
  EXPECT_EQ(ConvertPx(data, u"1em"), 20 * zoom);
  EXPECT_EQ(ConvertPx(data, u"1ex"), 10 * zoom);
  EXPECT_EQ(ConvertPx(data, u"1ch"), 10 * zoom);
  EXPECT_EQ(ConvertPx(data, u"1rem"), 10 * zoom);
  EXPECT_EQ(ConvertPx(data, u"1rex"), 5 * zoom);
  EXPECT_EQ(ConvertPx(data, u"1rch"), 5 * zoom);
  EXPECT_EQ(ConvertPx(data, u"1ic"), 20 * zoom);
  EXPECT_EQ(ConvertPx(data, u"1ric"), 10 * zoom);
  EXPECT_EQ(ConvertPx(data, u"calc(1em + 1ex)"), 30 * zoom);
  EXPECT_EQ(ConvertPx(data, u"1lh"), 100 * zoom);
  EXPECT_EQ(ConvertPx(data, u"1rlh"), 50 * zoom);
  EXPECT_EQ(ConvertPx(data, u"1cap"), 14 * zoom);
  EXPECT_EQ(ConvertPx(data, u"1rcap"), 7 * zoom);
}

TEST(CssToLengthConversionDataTest, Normal) {
  Styles styles;
  Data::Flags flags = 0;
  ExpectUnits(styles.ConversionData({}, flags), 1);
}

// Not one of Blink's tests: in upright vertical text, ch and ic take their
// glyphs' advances from top to bottom. MS Gothic of Windows 11 has 1em for
// both, where its "0" is half as wide. 24px is a size without its bitmaps.
TEST(CssToLengthConversionDataTest, VerticalUpright) {
  fonts::FontCache cache(fonts::FontTable::Of(fonts::WindowsVersion::k11),
                         /*accept_languages=*/{});
  static constexpr struct {
    fonts::FontOrientation orientation;
    float ch;
    float ic;
  } kCases[] = {
      {fonts::FontOrientation::kHorizontal, 12, 24},
      {fonts::FontOrientation::kVerticalMixed, 12, 24},
      {fonts::FontOrientation::kVerticalRotated, 12, 24},
      {fonts::FontOrientation::kVerticalUpright, 24, 24},
  };
  for (const auto& test_case : kCases) {
    SCOPED_TRACE(base::NumberToString(static_cast<int>(test_case.orientation)));
    StyleFontDescription description;
    description.families = {fonts::FontFamily{u"MS Gothic"}};
    description.specified_size = 24;
    description.computed_size = 24;
    description.orientation = test_case.orientation;
    ComputedStyleBuilder builder(ComputedStyle::Initial());
    builder.SetFont(
        base::MakeRefCounted<const StyleFont>(std::move(description), cache));
    builder.SetWritingMode(WritingMode::kVerticalRl);
    const scoped_refptr<const ComputedStyle> style = builder.BuildStyle();
    Data::Flags flags = 0;
    const Data data(*style, style.get(), style.get(),
                    Data::ViewportSize(800, 600), /*zoom=*/1, flags,
                    /*element=*/nullptr);
    EXPECT_EQ(ConvertPx(data, u"1ch"), test_case.ch);
    EXPECT_EQ(ConvertPx(data, u"1rch"), test_case.ch);
    EXPECT_EQ(ConvertPx(data, u"1ic"), test_case.ic);
    EXPECT_EQ(ConvertPx(data, u"1ric"), test_case.ic);
  }
}

// Not one of Blink's tests: the test font has no "0", which leaves ch 1em in
// upright vertical text, and no CJK character, which leaves ic 1em in any.
TEST(CssToLengthConversionDataTest, VerticalUprightWithoutGlyphs) {
  Styles styles;
  Data::Flags flags = 0;
  const Data data = styles.ConversionData(
      {.writing_mode = WritingMode::kVerticalRl,
       .orientation = fonts::FontOrientation::kVerticalUpright},
      flags);
  EXPECT_EQ(ConvertPx(data, u"1ch"), 20);
  EXPECT_EQ(ConvertPx(data, u"1rch"), 10);
  EXPECT_EQ(ConvertPx(data, u"1ic"), 20);
  EXPECT_EQ(ConvertPx(data, u"1ric"), 10);
}

TEST(CssToLengthConversionDataTest, Zoomed) {
  Styles styles;
  Data::Flags flags = 0;
  ExpectUnits(styles.ConversionData({.css_zoom = 2}, flags), 2);
}

TEST(CssToLengthConversionDataTest, AdjustedZoom) {
  Styles styles;
  Data::Flags flags = 0;
  ExpectUnits(styles.ConversionData({}, flags).CopyWithAdjustedZoom(2), 2);
}

TEST(CssToLengthConversionDataTest, DifferentZoom) {
  // The zoom that the fonts have is another than the one asked for.
  Styles styles;
  Data::Flags flags = 0;
  ExpectUnits(styles.ConversionData({.css_zoom = 1, .data_zoom = 2}, flags), 2);
}

TEST(CssToLengthConversionDataTest, Unzoomed) {
  Styles styles;
  Data::Flags flags = 0;
  ExpectUnits(styles.ConversionData({.css_zoom = 2}, flags).Unzoomed(), 1);
}

TEST(CssToLengthConversionDataTest, NoZoomIsTheLeastZoom) {
  Styles styles;
  Data::Flags flags = 0;
  EXPECT_TRUE(styles.ConversionData({.data_zoom = 0}, flags).zoom() > 0);
}

TEST(CssToLengthConversionDataTest, SetLineHeights) {
  Styles styles;
  Data::Flags flags = 0;
  Data data = styles.ConversionData({}, flags);
  EXPECT_EQ(ConvertPx(data, u"1lh"), 100.0f);
  data.SetLineHeights(
      Data::FontSizes(styles.element().GetFontSizeStyle(), &styles.root()));
  EXPECT_EQ(ConvertPx(data, u"1lh"), 200.0f);

  FontSizeStyle line = styles.element().GetFontSizeStyle();
  line.line_height = Length::Fixed(33);
  data.SetLineHeights(Data::FontSizes(line, /*root_style=*/nullptr));
  EXPECT_EQ(ConvertPx(data, u"1lh"), 33.0f);
  EXPECT_EQ(ConvertPx(data, u"1rlh"), 33.0f);
  // The font's own spacing, of its ascent and its descent.
  line.line_height = Length::Auto();
  data.SetLineHeights(Data::FontSizes(line, line));
  EXPECT_EQ(ConvertPx(data, u"1lh"), 20.0f);
  data.SetLineHeights(Data::FontSizes(FontSizeStyle(), FontSizeStyle()));
  EXPECT_EQ(ConvertPx(data, u"1lh"), 0.0f);
  EXPECT_EQ(ConvertPx(data, u"1rlh"), 0.0f);
}

TEST(CssToLengthConversionDataTest, NoFont) {
  Data::Flags flags = 0;
  const Data::FontSizes no_fonts{FontSizeStyle(), FontSizeStyle()};
  const Data data(WritingMode::kHorizontalTb, no_fonts, no_fonts,
                  Data::ViewportSize(), /*zoom=*/1, flags,
                  /*element=*/nullptr);
  for (const std::u16string_view length :
       {u"1em", u"1ex", u"1ch", u"1ic", u"1cap", u"1lh", u"1rem", u"1rex",
        u"1rch", u"1ric", u"1rcap", u"1rlh"}) {
    EXPECT_EQ(ConvertPx(data, length), 0.0f);
  }
}

TEST(CssToLengthConversionDataTest, RootElementHasItsOwnUnits) {
  Styles styles;
  Data::Flags flags = 0;
  styles.ConversionData({}, flags);
  const Data data(styles.element(), /*parent_style=*/nullptr,
                  /*root_style=*/nullptr, Data::ViewportSize(), /*zoom=*/1,
                  flags, /*element=*/nullptr);
  EXPECT_EQ(ConvertPx(data, u"1rem"), 20.0f);
  EXPECT_EQ(ConvertPx(data, u"1rcap"), 14.0f);
  EXPECT_EQ(ConvertPx(data, u"1lh"), 200.0f);
  EXPECT_EQ(ConvertPx(data, u"1rlh"), 200.0f);
}

TEST(CssToLengthConversionDataTest, Viewport) {
  Styles styles;
  Data::Flags flags = 0;
  const Data horizontal = styles.ConversionData({}, flags);
  EXPECT_EQ(ConvertPx(horizontal, u"10vw"), 80.0f);
  EXPECT_EQ(ConvertPx(horizontal, u"10vh"), 60.0f);
  EXPECT_EQ(ConvertPx(horizontal, u"10vi"), 80.0f);
  EXPECT_EQ(ConvertPx(horizontal, u"10vb"), 60.0f);
  EXPECT_EQ(ConvertPx(horizontal, u"10vmin"), 60.0f);
  EXPECT_EQ(ConvertPx(horizontal, u"10vmax"), 80.0f);
  const Data vertical = styles.ConversionData(
      {.css_zoom = 2, .writing_mode = WritingMode::kVerticalRl}, flags);
  EXPECT_EQ(ConvertPx(vertical, u"10vw"), 160.0f);
  EXPECT_EQ(ConvertPx(vertical, u"10svi"), 120.0f);
  EXPECT_EQ(ConvertPx(vertical, u"10lvb"), 160.0f);
  EXPECT_EQ(ConvertPx(vertical, u"10dvmin"), 120.0f);
}

TEST(CssToLengthConversionDataTest, Container) {
  Styles styles;
  const TestElement element;
  Data::Flags flags = 0;
  const Data data = styles.ConversionData({.element = &element}, flags);
  EXPECT_EQ(ConvertPx(data, u"10cqw"), 30.0f);
  EXPECT_EQ(ConvertPx(data, u"10cqh"), 20.0f);
  EXPECT_EQ(ConvertPx(data, u"10cqi"), 30.0f);
  EXPECT_EQ(ConvertPx(data, u"10cqb"), 20.0f);
  EXPECT_EQ(ConvertPx(data, u"10cqmin"), 20.0f);
  EXPECT_EQ(ConvertPx(data, u"10cqmax"), 30.0f);
  // The small viewport stands for a container that is not there.
  const Data without = styles.ConversionData({}, flags);
  EXPECT_EQ(ConvertPx(without, u"10cqw"), 80.0f);
  EXPECT_EQ(ConvertPx(without, u"10cqh"), 60.0f);
}

TEST(CssToLengthConversionDataTest, Element) {
  Styles styles;
  const TestElement element;
  Data::Flags flags = 0;
  const Data data = styles.ConversionData({.element = &element}, flags);
  EXPECT_EQ(ConvertPx(data, u"calc(10px * sibling-index())"), 20.0f);
  EXPECT_EQ(ConvertPx(data, u"calc(10px * sibling-count())"), 50.0f);
  EXPECT_EQ(flags, Data::Flags{Data::kSiblingRelative});

  flags = 0;
  EXPECT_EQ(ConvertPx(data, u"random(fixed 0.25, 0px, 100px)"), 25.0f);
  EXPECT_EQ(ConvertPx(data, u"random(--a, 0px, 100px)"), 50.0f);
  EXPECT_EQ(flags, 0u);
  EXPECT_EQ(ConvertPx(data, u"random(0px, 100px)"), 50.0f);
  EXPECT_EQ(flags, Data::Flags{Data::kElementDependentRandom});
}

TEST(CssToLengthConversionDataTest, Flags) {
  constexpr Data::Flags kRex =
      Data::kRootFontRelative | Data::kGlyphRelative | Data::kRexRelative;
  constexpr Data::Flags kCh = Data::kGlyphRelative | Data::kChRelative;
  constexpr Data::Flags kRch =
      Data::kRootFontRelative | Data::kGlyphRelative | Data::kRchRelative;
  constexpr Data::Flags kIc = Data::kGlyphRelative | Data::kIcRelative;
  constexpr Data::Flags kRic =
      Data::kRootFontRelative | Data::kGlyphRelative | Data::kRicRelative;
  constexpr Data::Flags kCap = Data::kGlyphRelative | Data::kCapRelative;
  constexpr Data::Flags kRcap =
      Data::kRootFontRelative | Data::kGlyphRelative | Data::kRcapRelative;
  constexpr Data::Flags kLh = Data::kGlyphRelative | Data::kLhRelative;
  constexpr Data::Flags kRlh =
      Data::kRootFontRelative | Data::kGlyphRelative | Data::kRlhRelative;
  constexpr Data::Flags kLogical = Data::kLogicalDirectionRelative;
  constexpr Data::Flags kSmallLarge = Data::kSmallLargeViewport;
  // With no container, these units fall back to the small viewport.
  constexpr Data::Flags kContainer = Data::kContainerRelative | kSmallLarge;
  constexpr struct {
    std::u16string_view text;
    Data::Flags flags;
  } kCases[] = {
      {u"1px", 0},
      {u"1em", Data::kEm},
      {u"1cap", kCap},
      {u"1rem", Data::kRootFontRelative},
      {u"1rex", kRex},
      {u"1rch", kRch},
      {u"1ric", kRic},
      {u"1rcap", kRcap},
      {u"1ex", Data::kGlyphRelative},
      {u"1ch", kCh},
      {u"1ic", kIc},
      {u"1lh", kLh},
      {u"1rlh", kRlh},
      {u"1svw", kSmallLarge},
      {u"1svh", kSmallLarge},
      {u"1svi", kSmallLarge | kLogical},
      {u"1svb", kSmallLarge | kLogical},
      {u"1svmin", kSmallLarge},
      {u"1svmax", kSmallLarge},
      {u"1lvw", kSmallLarge},
      {u"1lvh", kSmallLarge},
      {u"1lvi", kSmallLarge | kLogical},
      {u"1lvb", kSmallLarge | kLogical},
      {u"1lvmin", kSmallLarge},
      {u"1lvmax", kSmallLarge},
      {u"1vw", Data::kViewport},
      {u"1vh", Data::kViewport},
      {u"1vi", Data::kViewport | kLogical},
      {u"1vb", Data::kViewport | kLogical},
      {u"1vmin", Data::kViewport},
      {u"1vmax", Data::kViewport},
      {u"1dvw", Data::kDynamicViewport},
      {u"1dvh", Data::kDynamicViewport},
      {u"1dvi", Data::kDynamicViewport | kLogical},
      {u"1dvb", Data::kDynamicViewport | kLogical},
      {u"1dvmin", Data::kDynamicViewport},
      {u"1dvmax", Data::kDynamicViewport},
      {u"1cqh", kContainer},
      {u"1cqw", kContainer},
      {u"1cqi", kContainer | kLogical},
      {u"1cqb", kContainer | kLogical},
      {u"1cqmin", kContainer},
      {u"1cqmax", kContainer},
      {u"calc(1em + 1ex)", Data::kEm | Data::kGlyphRelative},
  };
  Styles styles;
  for (const auto& each : kCases) {
    SCOPED_TRACE(each.text);
    Data::Flags flags = 0;
    ConvertPx(styles.ConversionData({}, flags), each.text);
    EXPECT_EQ(flags, each.flags);
  }
}

// What a fallback stands for, as only layout knows where an anchor is.

TEST(CssToLengthConversionDataTest, AnchorFunctionFallback) {
  Styles styles;
  Data::Flags flags = 0;
  const Data data = styles.ConversionData({}, flags);
  constexpr CssPropertyId kRight = CssPropertyId::kRight;
  EXPECT_EQ(ConvertPx(data, u"anchor(--a left, 42px)", kRight), 42.0f);
  EXPECT_EQ(ConvertPx(data, u"anchor(--a left, calc(42px + 10px))", kRight),
            52.0f);
  EXPECT_EQ(ConvertPx(data, u"anchor(--a left, min(42px, 10px))", kRight),
            10.0f);
}

TEST(CssToLengthConversionDataTest, AnchorSizeFunctionFallback) {
  Styles styles;
  Data::Flags flags = 0;
  const Data data = styles.ConversionData({}, flags);
  constexpr CssPropertyId kWidth = CssPropertyId::kWidth;
  EXPECT_EQ(ConvertPx(data, u"anchor-size(--a width, 42px)", kWidth), 42.0f);
  EXPECT_EQ(
      ConvertPx(data, u"anchor-size(--a width, calc(42px + 10px))", kWidth),
      52.0f);
  EXPECT_EQ(ConvertPx(data, u"anchor-size(--a width, min(42px, 10px))", kWidth),
            10.0f);
}

TEST(CssToLengthConversionDataTest, AnchorWithinOtherFunction) {
  Styles styles;
  Data::Flags flags = 0;
  const Data data = styles.ConversionData({}, flags);
  constexpr CssPropertyId kRight = CssPropertyId::kRight;
  EXPECT_EQ(ConvertPx(data, u"calc(anchor(--a left, 10px) + 32px)", kRight),
            42.0f);
  EXPECT_TRUE(
      ConvertLength(data, u"calc(10px + 42%)", kRight) ==
      ConvertLength(data, u"calc(anchor(--a left, 10px) + 42%)", kRight));
  EXPECT_TRUE(
      ConvertLength(data, u"calc(0px + 42%)", kRight) ==
      ConvertLength(data, u"calc(anchor(--a left, 0px) + 42%)", kRight));
  EXPECT_TRUE(ConvertLength(data, u"min(10px, 42%)", kRight) ==
              ConvertLength(data, u"min(anchor(--a left, 10px), 42%)", kRight));
  EXPECT_EQ(ConvertPx(data, u"min(anchor(--a left, 10px), 42px)", kRight),
            10.0f);
}

TEST(CssToLengthConversionDataTest, FlagsOfAnchorFunctions) {
  constexpr Data::Flags kNamed =
      Data::kAnchorRelative | Data::kTreeScopedReference;
  constexpr Data::Flags kDefault =
      Data::kAnchorRelative | Data::kDefaultAnchorRelative;
  constexpr struct {
    std::u16string_view text;
    Data::Flags flags;
  } kCases[] = {
      {u"anchor(left, 10px)", kDefault},
      {u"anchor(--a left, 10px)", kNamed},
      {u"anchor(--a left, 1em)", kNamed | Data::kEm},
      {u"anchor(--a left, anchor(left, 10px))", kNamed | kDefault},
      {u"calc(anchor(left, 10px) + 1px)", kDefault},
      {u"calc(2 * sign(anchor(left, 10px)) * 1px)", kDefault},
      {u"anchor(calc(10% * sibling-index()), 10px)",
       kDefault | Data::kSiblingRelative},
      {u"anchor(calc(10% * sibling-index()), 10%)",
       kDefault | Data::kSiblingRelative},
  };
  Styles styles;
  for (const auto& each : kCases) {
    SCOPED_TRACE(each.text);
    Data::Flags flags = 0;
    ConvertLength(styles.ConversionData({}, flags), each.text,
                  CssPropertyId::kRight);
    EXPECT_EQ(flags, each.flags);
  }
}

TEST(CssToLengthConversionDataTest, AnchorFunctionPercentageFallback) {
  Styles styles;
  Data::Flags flags = 0;
  const Data data = styles.ConversionData({}, flags);
  constexpr CssPropertyId kRight = CssPropertyId::kRight;
  constexpr struct {
    std::u16string_view text;
    std::u16string_view same_as;
  } kCases[] = {
      {u"anchor(--a left, 42%)", u"42%"},
      {u"anchor(--a left, calc(42% + 10%))", u"52%"},
      {u"anchor(--a left, min(42%, 10%))", u"10%"},
      {u"anchor(--a left, calc(10px + 42%))", u"calc(10px + 42%)"},
      {u"anchor(--a left, min(10px, 42%))", u"min(10px, 42%)"},
  };
  for (const auto& each : kCases) {
    SCOPED_TRACE(each.text);
    const Length fallback = ConvertLength(data, each.text, kRight);
    EXPECT_TRUE(fallback.IsCalculated());
    EXPECT_TRUE(
        *fallback.AsCalculationValue() ==
        *ConvertLength(data, each.same_as, kRight).AsCalculationValue());
  }
}

TEST(CssToLengthConversionDataTest, InvalidAnchorFunctions) {
  Styles styles;
  constexpr struct {
    std::u16string_view text;
    bool is_invalid;
  } kCases[] = {
      {u"10px", false},
      {u"calc(10px + 5%)", false},
      {u"anchor(--a left)", true},
      {u"anchor(--a left, 10px)", false},
      {u"anchor(--a left, anchor(--b left))", true},
      {u"anchor(--a left, anchor(--b left, 10px))", false},
      {u"calc(10px + anchor(--a left))", true},
      {u"min(10px, anchor(--a left, 1%))", false},
  };
  for (const auto& each : kCases) {
    SCOPED_TRACE(each.text);
    const scoped_refptr<const CssValue> value = ParseTestValue(
        CssPropertyId::kRight, each.text, *MakeTestParserContext());
    ASSERT_TRUE(value);
    Data::Flags flags = 0;
    EXPECT_EQ(HasInvalidAnchorFunctions(To<CssPrimitiveValue>(*value),
                                        styles.ConversionData({}, flags)),
              each.is_invalid);
    // Also the style without the value goes by the anchor.
    EXPECT_EQ((flags & Data::kAnchorRelative) != 0,
              each.text.contains(u"anchor("));
  }
}

// A length that an animation applies is converted with another zoom.
TEST(CssToLengthConversionDataTest, AnchorsWithAnotherZoom) {
  Styles styles;
  TestAnchorEvaluator evaluator;
  Data::Flags flags = 0;
  Data data = styles.ConversionData({}, flags);
  data.SetAnchorData({evaluator, styles.element().GetDefaultAnchorData(),
                      /*area=*/std::nullopt});
  const Data copy = data.CopyWithAdjustedZoom(2);
  constexpr CssPropertyId kRight = CssPropertyId::kRight;
  EXPECT_EQ(ConvertPx(copy, u"anchor(--a left)", kRight), 60.0f);
  EXPECT_EQ(ConvertPx(copy, u"anchor(--b left, 5px)", kRight), 10.0f);
  EXPECT_TRUE(ConvertLength(copy, u"calc(anchor(--a left) + 10%)", kRight) ==
              ConvertLength(copy, u"calc(30px + 10%)", kRight));
}

TEST(CssToLengthConversionDataTest, ResolveTreeFunctions) {
  Styles styles;
  TestAnchorEvaluator evaluator;
  Data::Flags flags = 0;
  const TestElement element;
  Data data =
      styles.ConversionData({.css_zoom = 2, .element = &element}, flags);
  const Data without_anchors = data;
  data.SetAnchorData({evaluator, styles.element().GetDefaultAnchorData(),
                      /*area=*/std::nullopt});
  constexpr struct {
    std::u16string_view text;
    std::u16string_view expected;
  } kCases[] = {
      {u"anchor(--a left)", u"30px"},
      {u"anchor(--b left, 5px)", u"5px"},
      {u"anchor(--b left, 5%)", u"5%"},
      {u"anchor(--b left, anchor(--a right))", u"30px"},
      {u"calc(anchor(--a left) + 10%)", u"calc(30px + 10%)"},
      {u"calc(anchor(--b left, min(5px, 1%)) * 2)", u"calc(min(5px, 1%) * 2)"},
      {u"max(1em, anchor(--a left, 1px), 10%)", u"max(1em, 30px, 10%)"},
      {u"calc(sibling-index() * 4px + sibling-count() * 1%)",
       u"calc(8px + 5%)"},
      {u"anchor(--b left, calc(sibling-count() * 1px))", u"5px"},
  };
  for (const auto& each : kCases) {
    SCOPED_TRACE(each.text);
    const scoped_refptr<const CssValue> value = ParseTestValue(
        CssPropertyId::kRight, each.text, *MakeTestParserContext());
    ASSERT_TRUE(value);
    const scoped_refptr<const CssMathFunctionValue> resolved =
        ResolveTreeFunctions(To<CssMathFunctionValue>(*value), data);
    EXPECT_TRUE(HasTreeFunctions(To<CssMathFunctionValue>(*value)));
    EXPECT_FALSE(HasTreeFunctions(*resolved));
    EXPECT_TRUE(
        ConvertToLength(*resolved, without_anchors) ==
        ConvertLength(without_anchors, each.expected, CssPropertyId::kRight));
  }
}

}  // namespace

}  // namespace mitto
