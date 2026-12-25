// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Blink's own tests of how a style gets its font, and the sizes of its
// keywords.
//
// Upstream: third_party/blink/renderer/core/css/resolver/font_builder_test.cc

#include "mitto/style/font_builder.h"

#include <string>
#include <utility>

#include "base/memory/scoped_refptr.h"
#include "mitto/fonts/font.h"
#include "mitto/fonts/font_cache.h"
#include "mitto/fonts/font_description.h"
#include "mitto/fonts/font_orientation.h"
#include "mitto/fonts/font_size_adjust.h"
#include "mitto/fonts/font_table.h"
#include "mitto/fonts/simple_font_data.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/font_size_functions.h"
#include "mitto/style/length.h"
#include "mitto/style/style_font.h"
#include "mitto/test/style/test_cascade.h"
#include "mitto/test/unit_test.h"

namespace mitto {

namespace {

using Description = StyleFontDescription;

scoped_refptr<const ComputedStyle> StyleWithFont(Description description) {
  ComputedStyleBuilder builder(TestInitialStyle());
  builder.SetFont(base::MakeRefCounted<const StyleFont>(std::move(description),
                                                        TestFontCache()));
  return builder.BuildStyle();
}

}  // namespace

TEST(FontBuilderTest, InitialFontSizeNotScaled) {
  ComputedStyleBuilder builder(TestInitialStyle());
  FontBuilder font_builder(builder, TestFontCache(), /*quirks_mode=*/false);
  font_builder.SetSize(FontBuilder::InitialSize());
  font_builder.CreateFont(TestInitialStyle());
  EXPECT_EQ(builder.GetFontDescription().computed_size, 16);
}

TEST(FontBuilderTest, KeepsTheFontThatNothingChanges) {
  ComputedStyleBuilder builder(TestInitialStyle());
  FontBuilder font_builder(builder, TestFontCache(), /*quirks_mode=*/false);
  const StyleFont* const font = builder.GetFont();
  font_builder.CreateFont(TestInitialStyle());
  EXPECT_TRUE(builder.GetFont() == font);
  font_builder.Description().weight = builder.GetFontDescription().weight;
  font_builder.CreateFont(TestInitialStyle());
  EXPECT_TRUE(builder.GetFont() == font);
}

// A field that is set changes, and no other.
TEST(FontBuilderTest, OnlySetValueIsModified) {
  static constexpr struct {
    const char* name;
    void (*set_base)(Description&);
    void (*set)(FontBuilder&);
  } kCases[] = {
      {"weight", [](Description& d) { d.weight = FontSelectionValue(900); },
       [](FontBuilder& b) {
         b.Description().weight = FontSelectionValue(400);
       }},
      {"stretch", [](Description& d) { d.stretch = FontSelectionValue(200); },
       [](FontBuilder& b) {
         b.Description().stretch = FontSelectionValue(62.5);
       }},
      {"family",
       [](Description& d) {
         d.families = {{.name = u"fantasy", .is_generic = true}};
         d.generic_family = Description::GenericFamily::kFantasy;
       },
       [](FontBuilder& b) {
         FontBuilder::Family family;
         family.families = {{.name = u"cursive", .is_generic = true}};
         family.generic_family = Description::GenericFamily::kCursive;
         b.SetFamily(std::move(family));
       }},
      {"feature settings", [](Description& d) { d.feature_settings.clear(); },
       [](FontBuilder& b) {
         b.Description().feature_settings = {{.tag = "liga", .value = 1}};
       }},
      {"style",
       [](Description& d) {
         d.style = FontSelectionValue(fonts::kItalicSlopeValue);
       },
       [](FontBuilder& b) {
         b.Description().style = FontSelectionValue(fonts::kNormalSlopeValue);
       }},
      {"caps",
       [](Description& d) {
         d.variant_caps = Description::VariantCaps::kSmallCaps;
       },
       [](FontBuilder& b) {
         b.Description().variant_caps = Description::VariantCaps::kNormal;
       }},
      {"ligatures",
       [](Description& d) {
         d.variant_ligatures.common = Description::LigaturesState::kEnabled;
       },
       [](FontBuilder& b) {
         b.Description().variant_ligatures.common =
             Description::LigaturesState::kDisabled;
       }},
      {"numeric", [](Description& d) { d.variant_numeric = {}; },
       [](FontBuilder& b) {
         b.Description().variant_numeric.fraction =
             Description::VariantNumeric::Fraction::kStacked;
       }},
      {"synthesis", [](Description& d) { d.synthesis_weight = true; },
       [](FontBuilder& b) { b.Description().synthesis_weight = false; }},
      {"text rendering",
       [](Description& d) {
         d.text_rendering = Description::TextRendering::kGeometricPrecision;
       },
       [](FontBuilder& b) {
         b.Description().text_rendering =
             Description::TextRendering::kOptimizeLegibility;
       }},
      {"kerning",
       [](Description& d) { d.kerning = Description::Kerning::kNormal; },
       [](FontBuilder& b) {
         b.Description().kerning = Description::Kerning::kNone;
       }},
      {"optical sizing", [](Description& d) { d.optical_sizing = true; },
       [](FontBuilder& b) { b.Description().optical_sizing = false; }},
      {"smoothing",
       [](Description& d) {
         d.smoothing = Description::Smoothing::kAntialiased;
       },
       [](FontBuilder& b) {
         b.Description().smoothing =
             Description::Smoothing::kSubpixelAntialiased;
       }},
      {"size",
       [](Description& d) {
         d.specified_size = 37;
         d.computed_size = 37;
         d.is_absolute_size = true;
         d.keyword_size = 7;
       },
       [](FontBuilder& b) { b.SetSize({.value = 20}); }},
      {"locale", [](Description& d) { d.locale = u"no"; },
       [](FontBuilder& b) { b.Description().locale = u"se"; }},
  };
  for (const auto& test : kCases) {
    SCOPED_TRACE(test.name);
    Description base = TestInitialStyle().GetFontDescription();
    test.set_base(base);
    const scoped_refptr<const ComputedStyle> parent = StyleWithFont(base);

    ComputedStyleBuilder builder(TestInitialStyle(), *parent);
    FontBuilder font_builder(builder, TestFontCache(), /*quirks_mode=*/false);
    test.set(font_builder);
    font_builder.CreateFont(*parent);

    Description result = builder.GetFontDescription();
    EXPECT_FALSE(result == base);
    test.set_base(result);
    EXPECT_TRUE(result == base);
  }
}

TEST(FontBuilderTest, KeywordSizes) {
  static constexpr struct {
    const char* keyword;
    float size;
    float monospace_size;
    float quirks_monospace_size;
  } kCases[] = {
      {"xx-small", 9, 9, 9},    {"x-small", 10, 10, 9},
      {"small", 13, 12, 10},    {"medium", 16, 13, 13},
      {"large", 18, 16, 16},    {"x-large", 24, 20, 20},
      {"xx-large", 32, 26, 26}, {"xxx-large", 48, 39, 40},
  };
  const auto size_of = [](std::string_view declarations, bool quirks_mode) {
    TestCascade cascade({.quirks_mode = quirks_mode});
    cascade.Add(declarations);
    cascade.Apply();
    return cascade.Style()->GetFontDescription().computed_size;
  };
  for (const auto& test : kCases) {
    SCOPED_TRACE(test.keyword);
    const std::string size = std::string("font-size:") + test.keyword;
    EXPECT_EQ(size_of(size, false), test.size);
    EXPECT_EQ(size_of(size, true), test.size);
    const std::string monospace = size + "; font-family:monospace";
    EXPECT_EQ(size_of(monospace, false), test.monospace_size);
    EXPECT_EQ(size_of(monospace, true), test.quirks_monospace_size);
    // Another family before it makes the size the usual one.
    EXPECT_EQ(size_of(size + "; font-family:Arial, monospace", false),
              test.size);
  }
}

// Chrome's default size of `monospace` is another, which a size that is no
// absolute one follows.
TEST(FontBuilderTest, SizesFollowMonospace) {
  static constexpr struct {
    const char* parent;
    const char* child;
    float size;
  } kCases[] = {
      {"", "font-family:monospace", 13},
      {"font-family:monospace", "font-family:serif", 16},
      {"font-size:2em", "font-family:monospace", 26},
      {"font-size:2em; font-family:monospace", "font-family:serif", 32},
      {"font-size:20px", "font-family:monospace", 20},
      {"font-size:20px", "font-family:monospace; font-size:1em", 20},
      {"font-family:monospace", "font-size:1em", 13},
  };
  for (const auto& test : kCases) {
    SCOPED_TRACE(std::string(test.parent) + " / " + test.child);
    TestCascade cascade({.parent_style = TestStyle(test.parent).get()});
    cascade.Add(test.child);
    cascade.Apply();
    EXPECT_EQ(cascade.Style()->GetFontDescription().computed_size, test.size);
  }
}

TEST(FontBuilderTest, SmallestSizes) {
  // One that is a multiple of another has at least 6 pixels, and one of 0 none.
  EXPECT_EQ(TestStyle("font-size:0.1em")->GetFontDescription().computed_size,
            6);
  EXPECT_EQ(TestStyle("font-size:1px")->GetFontDescription().computed_size, 1);
  EXPECT_EQ(TestStyle("font-size:0")->GetFontDescription().computed_size, 0);
  EXPECT_EQ(TestStyle("font-size:99999px")->GetFontDescription().computed_size,
            10000);
}

TEST(FontBuilderTest, SpacingsChangeTheFontAlone) {
  const scoped_refptr<const ComputedStyle> style =
      TestStyle("font-size:20px; letter-spacing:0.5em; word-spacing:25%");
  const Description& description = style->GetFontDescription();
  EXPECT_EQ(description.computed_size, 20);
  EXPECT_EQ(description.LetterSpacing(), 10);
  EXPECT_EQ(description.WordSpacing(), 5);
}

TEST(FontBuilderTest, AdjustedSizes) {
  // The x-height of the test font is half of its size, and its capitals have
  // 0.7 of it.
  const auto adjusted = [](std::string declarations) {
    return TestStyle("font-family:'Mitto Sample Static'; font-size:20px; " +
                     declarations)
        ->GetFontDescription()
        .adjusted_size;
  };
  EXPECT_EQ(adjusted("font-size-adjust:1"), 40);
  EXPECT_EQ(adjusted("font-size-adjust:from-font"), 20);
  EXPECT_EQ(adjusted("font-size-adjust:cap-height 0.35"), 10);
  // Without a "0", ch-width is 0.5, and without a CJK character, ic-height
  // is 1.
  EXPECT_EQ(adjusted("font-size-adjust:ch-width 0.25"), 10);
  EXPECT_EQ(adjusted("font-size-adjust:ic-height 0.5"), 10);
}

// Not one of Blink's tests: the aspects of ch and ic. In Malgun Gothic of
// Windows 11, of 2048 units to the em, "0" is 1128 wide and 1601 high, and
// U+6C34 is 2048 wide and 2176 high. At 32px no width is rounded.
TEST(FontBuilderTest, AspectValues) {
  using Metric = Description::SizeAdjust::Metric;
  using fonts::FontOrientation;
  fonts::FontCache cache(fonts::FontTable::Of(fonts::WindowsVersion::k11),
                         /*accept_languages=*/{});
  const auto aspect = [&](Metric metric, FontOrientation orientation) {
    Description description;
    description.families = {fonts::FontFamily{u"Malgun Gothic"}};
    description.specified_size = 32;
    description.computed_size = 32;
    description.orientation = orientation;
    const fonts::Font font(cache, description.ToFontDescription());
    return fonts::FontAspectValue(font.PrimaryFont(), metric);
  };
  EXPECT_EQ(aspect(Metric::kChWidth, FontOrientation::kHorizontal),
            1128.0f / 2048);
  EXPECT_EQ(aspect(Metric::kChWidth, FontOrientation::kVerticalMixed),
            1128.0f / 2048);
  EXPECT_EQ(aspect(Metric::kChWidth, FontOrientation::kVerticalUpright),
            1601.0f / 2048);
  for (const FontOrientation orientation :
       {FontOrientation::kHorizontal, FontOrientation::kVerticalUpright}) {
    EXPECT_EQ(aspect(Metric::kIcWidth, orientation), 1);
    EXPECT_EQ(aspect(Metric::kIcHeight, orientation), 2176.0f / 2048);
  }
}

// Not one of Blink's tests: the font takes the orientation that the writing
// mode and text-orientation give it, once the builder is told of a change to
// either, as Blink's FontBuilder is.
TEST(FontBuilderTest, Orientation) {
  using fonts::FontOrientation;
  ComputedStyleBuilder builder(TestInitialStyle());
  FontBuilder font_builder(builder, TestFontCache(), /*quirks_mode=*/false);
  builder.SetWritingMode(WritingMode::kVerticalRl);
  font_builder.CreateFont(TestInitialStyle());
  EXPECT_EQ(builder.GetFontDescription().orientation,
            FontOrientation::kHorizontal);

  font_builder.DidChangeWritingMode();
  font_builder.CreateFont(TestInitialStyle());
  EXPECT_EQ(builder.GetFontDescription().orientation,
            FontOrientation::kVerticalMixed);

  builder.SetTextOrientation(ETextOrientation::kUpright);
  font_builder.DidChangeTextOrientation();
  font_builder.CreateFont(TestInitialStyle());
  EXPECT_EQ(builder.GetFontDescription().orientation,
            FontOrientation::kVerticalUpright);
  EXPECT_EQ(
      builder.GetFont()->GetFont().PrimaryFont().platform_data().Orientation(),
      FontOrientation::kVerticalUpright);

  // A change that leaves the orientation as it is keeps the font.
  const StyleFont* const font = builder.GetFont();
  font_builder.DidChangeTextOrientation();
  font_builder.CreateFont(TestInitialStyle());
  EXPECT_TRUE(builder.GetFont() == font);

  builder.SetWritingMode(WritingMode::kSidewaysRl);
  font_builder.DidChangeWritingMode();
  font_builder.CreateFont(TestInitialStyle());
  EXPECT_EQ(builder.GetFontDescription().orientation,
            FontOrientation::kHorizontal);
}

// Not one of Blink's tests.
TEST(FontBuilderTest, InitialFontOrientation) {
  ComputedStyleBuilder builder(TestInitialStyle());
  builder.SetWritingMode(WritingMode::kVerticalLr);
  builder.SetTextOrientation(ETextOrientation::kSideways);
  FontBuilder(builder, TestFontCache(), /*quirks_mode=*/false)
      .CreateInitialFont();
  EXPECT_EQ(builder.GetFontDescription().orientation,
            fonts::FontOrientation::kVerticalRotated);
}

}  // namespace mitto
