// Text in a page's own fonts, beside what Chrome made of the same fonts on
// Windows, in CSS pixels at a scale of 1. loaded_face_test.cc has the glyphs
// one by one.

#include <math.h>
#include <stddef.h>

#include <array>
#include <iterator>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "base/containers/span.h"
#include "base/memory/ref_counted_memory.h"
#include "base/memory/scoped_refptr.h"
#include "base/strings/utf_string_conversions.h"
#include "mitto/fonts/font.h"
#include "mitto/fonts/font_custom_platform_data.h"
#include "mitto/fonts/font_description.h"
#include "mitto/fonts/font_metrics_override.h"
#include "mitto/fonts/font_orientation.h"
#include "mitto/fonts/font_selection_types.h"
#include "mitto/fonts/han_kerning.h"
#include "mitto/fonts/layout_locale.h"
#include "mitto/fonts/simple_font_data.h"
#include "mitto/test/fonts/font_test_helpers.h"
#include "mitto/test/fonts/loaded_fonts.h"
#include "mitto/test/fonts/test_font_selector.h"
#include "mitto/test/unit_test.h"

namespace mitto::fonts {

namespace {

FontDescription DescriptionOf(float size) {
  FontDescription description = TestFontDescription(u"Mine");
  description.specified_size = size;
  description.computed_size = size;
  return description;
}

// How long a text is in the font of a file.
float LengthIn(std::string_view file,
               const FontDescription& description,
               std::u16string_view text) {
  const auto selector = base::MakeRefCounted<TestFontSelector>(TestFontCache());
  selector->AddFace(
      {.family = u"Mine", .font = base::ASCIIToUTF16(file), .is_file = true});
  return LengthOf(Font(TestFontCache(), description, selector.get())
                      .Shape(text, TextDirection::kLtr));
}

TEST(LoadedFontTest, LengthsOfText) {
  struct Case {
    std::string_view file;
    float size;
    float length;
  };
  static constexpr Case kCases[] = {
      {"plain", 13.1f, 48.328125f},
      {"plain", 33.3f, 122.84375f},
      {"typo", 13.1f, 52.0f},
      {"typo", 33.3f, 132.171875f},
      {"heights", 13.1f, 48.328125f},
      {"heights", 33.3f, 122.84375f},
      {"zeros", 13.1f, 48.328125f},
      {"zeros", 33.3f, 122.84375f},
      {"cff", 13.1f, 48.328125f},
      {"cff", 33.3f, 122.84375f},
      {"hinted", 13.1f, 48.328125f},
      {"hinted", 33.3f, 122.84375f},
      {"variable", 13.1f, 48.328125f},
      {"variable", 33.3f, 122.84375f},
      {"variable-plain", 13.1f, 48.328125f},
      {"variable-plain", 33.3f, 122.84375f},
      {"avar2-hinted", 13.1f, 48.0f},
      {"avar2-hinted", 33.3f, 122.0f},
      {"cff2", 13.1f, 48.3125f},
      {"cff2", 33.3f, 122.84375f},
      {"colr0", 13.1f, 48.328125f},
      {"colr0", 33.3f, 122.84375f},
      {"cbdt", 13.1f, 50.453125f},
      {"cbdt", 33.3f, 121.609375f},
  };
  for (const Case& each : kCases) {
    EXPECT_WITHIN(kWidthSlack,
                  LengthIn(each.file, DescriptionOf(each.size), u"Hx0 aOo"),
                  each.length);
  }
}

// Upright glyphs of a font without `vmtx` are as high as a line without its
// gap.
TEST(LoadedFontTest, LengthsOfVerticalText) {
  struct Case {
    std::string_view file;
    float size;
    FontOrientation orientation;
    float length;
  };
  static constexpr Case kCases[] = {
      {"plain", 16.0f, FontOrientation::kVerticalMixed, 50.546875f},
      {"plain", 16.0f, FontOrientation::kVerticalUpright, 68.0f},
      {"plain", 33.3f, FontOrientation::kVerticalMixed, 108.4375f},
      {"plain", 33.3f, FontOrientation::kVerticalUpright, 148.0f},
      {"cff", 16.0f, FontOrientation::kVerticalMixed, 50.546875f},
      {"cff", 16.0f, FontOrientation::kVerticalUpright, 68.0f},
      {"cff", 33.3f, FontOrientation::kVerticalMixed, 108.4375f},
      {"cff", 33.3f, FontOrientation::kVerticalUpright, 148.0f},
      {"colr0", 16.0f, FontOrientation::kVerticalMixed, 50.546875f},
      {"colr0", 16.0f, FontOrientation::kVerticalUpright, 68.0f},
      {"colr0", 33.3f, FontOrientation::kVerticalMixed, 108.4375f},
      {"colr0", 33.3f, FontOrientation::kVerticalUpright, 148.0f},
      {"cff2", 16.0f, FontOrientation::kVerticalMixed, 52.546875f},
      {"cff2", 16.0f, FontOrientation::kVerticalUpright, 72.0f},
      {"cff2", 33.3f, FontOrientation::kVerticalMixed, 110.4375f},
      {"cff2", 33.3f, FontOrientation::kVerticalUpright, 152.0f},
      {"cjk", 16.0f, FontOrientation::kVerticalMixed, 48.546875f},
      {"cjk", 16.0f, FontOrientation::kVerticalUpright, 60.8125f},
      {"cjk", 33.3f, FontOrientation::kVerticalMixed, 101.046875f},
      {"cjk", 33.3f, FontOrientation::kVerticalUpright, 126.546875f},
  };
  for (const Case& each : kCases) {
    FontDescription description = DescriptionOf(each.size);
    description.orientation = each.orientation;
    EXPECT_WITHIN(kWidthSlack,
                  LengthIn(each.file, description, u"\u6C34Ha\u6C34"),
                  each.length);
  }
}

// Full-width punctuation next to other punctuation gives up a half of itself
// where its ink leaves room for that, which goes by the pixels that Chrome
// smooths the ink over. So a text can lose a half at one size and none at the
// next. Each number says how many halves Chrome took from a text.
TEST(LoadedFontTest, TrimmedPunctuation) {
  static constexpr auto kTexts = std::to_array<std::u16string_view>({
      u"\u6C34\uFF09\uFF08\u6C34",
      u"\u6C34\u3002\uFF08\u6C34",
      u"\u6C34\u3001\uFF09\u6C34",
      u"\u6C34\uFF0C\uFF08\u6C34",
      u"\u6C34\uFF0E\uFF09\u6C34",
      u"\u6C34\uFF1A\uFF08\u6C34",
      u"\u6C34\uFF1B\uFF08\u6C34",
      u"\u6C34\uFF09\uFF1A\u6C34",
      u"\u6C34\u201D\uFF08\u6C34",
      u"\u6C34\uFF08\u201C\u6C34",
      u"\u6C34\u2018\u201C\u6C34",
  });
  struct Case {
    float size;
    std::string_view horizontal;
    std::string_view upright;
  };
  static constexpr Case kCases[] = {
      {6, "10000010000", "10000000000"},
      {7, "10000000000", "10000000000"},
      {7.5f, "10000000000", "10000000000"},
      {8, "10000010000", "10000000000"},
      {8.75f, "10000000000", "10000000000"},
      {9, "10000000000", "10000000000"},
      {10, "10000010000", "10000000000"},
      {10.5f, "10000010000", "10000000000"},
      {11, "10000000000", "10000000000"},
      {11.25f, "10000000000", "10000000000"},
      {12, "10000010000", "10000000000"},
      {12.5f, "10000010000", "10000000000"},
      {13, "10000000000", "11111000000"},
      {13.5f, "10000000000", "10000000000"},
      {13.75f, "10000000000", "10000000000"},
      {14, "10000010000", "10000000000"},
      {15, "10000000000", "11111000000"},
      {16, "10000010000", "10000000000"},
      {16.25f, "10000010000", "10000000000"},
      {16.5f, "10000010000", "10000000000"},
      {17, "10000010000", "10000000000"},
      {17.5f, "10000000000", "11111000000"},
      {18, "10000010000", "10000000000"},
      {18.75f, "10000010000", "10000000000"},
      {19, "10000010000", "10000000000"},
      {19.5f, "10000000000", "10000000000"},
      {20, "10000111000", "11111000000"},
      {21, "10000010000", "10000000000"},
      {21.25f, "10000010000", "10000000000"},
      {22, "10000010000", "10000000000"},
      {22.5f, "10000010000", "10000000000"},
      {23, "10000010000", "10000000000"},
      {23.75f, "10000010000", "10000000000"},
      {24, "10000111000", "10000000000"},
      {25, "10000010000", "10000000000"},
      {25.5f, "10000010000", "10000000000"},
      {26, "10000010000", "11111000000"},
      {26.25f, "10000010000", "10000000000"},
      {27, "10000010000", "10000000000"},
      {27.5f, "10000010000", "10000000000"},
      {28, "10000111000", "11111000000"},
      {28.5f, "10000010000", "10000000000"},
      {28.75f, "10000010000", "10000000000"},
      {29, "10000010000", "10000000000"},
      {30, "10000010000", "11111000000"},
      {31, "10000010000", "10000000000"},
      {31.25f, "10000010000", "10000000000"},
      {31.5f, "10000010000", "10000000000"},
      {32, "10000111000", "10000000000"},
      {32.5f, "10000010000", "11111000000"},
      {33, "10000010000", "11111000000"},
      {33.75f, "10000010000", "10000000000"},
      {34, "10000010000", "10000000000"},
      {34.5f, "10000010000", "11111000000"},
      {35, "10000010000", "11111000000"},
      {36, "10000111000", "10000000000"},
      {36.25f, "10000010000", "11111000000"},
      {37.5f, "10000010000", "11111000000"},
      {38, "10000010111", "10000000000"},
      {38.75f, "10000010000", "11111000000"},
      {39, "10000010000", "10000000000"},
      {40, "10000111111", "11111000000"},
      {40.5f, "10000010000", "11111000000"},
      {42, "10000010111", "11111000000"},
      {43.5f, "10000010000", "11111000000"},
      {44, "10000111111", "10000000000"},
      {45, "10000010000", "11111000000"},
      {46, "10000010111", "11111000000"},
      {46.5f, "10000010000", "10000000000"},
      {48, "10000111111", "11111000000"},
      {50, "10000010111", "11111000000"},
      {52, "10000111111", "11111000000"},
      {54, "10000010111", "11111000000"},
      {56, "10000111111", "11111000000"},
      {58, "10000010111", "11111000000"},
      {60, "10000111111", "11111000000"},
      {62, "10000111111", "11111000000"},
      {64, "10000111111", "11111000000"},
      {72, "10000111111", "11111000000"},
      {80, "10000111111", "11111000000"},
      {96, "11111111111", "11111000000"},
      {100, "11111111111", "11111000000"},
      {125, "10000111111", "11111000000"},
      {128, "11111111111", "11111000000"},
      {150, "11111111111", "11111000000"},
      {200, "11111111111", "11111000000"},
  };
  for (const Case& each : kCases) {
    SCOPED_TRACE(std::to_string(each.size));
    FontDescription description = DescriptionOf(each.size);
    description.locale = LayoutLocale("ja");
    FontDescription upright = description;
    upright.orientation = FontOrientation::kVerticalUpright;
    for (size_t i = 0; i < std::size(kTexts); ++i) {
      const auto length_without = [&](char halves) {
        const size_t left = 2 * kTexts[i].size() - (halves - '0');
        return static_cast<float>(left) / 2 * each.size;
      };
      EXPECT_WITHIN(kWidthSlack, LengthIn("cjk", description, kTexts[i]),
                    length_without(each.horizontal[i]));
      EXPECT_WITHIN(kWidthSlack, LengthIn("cjk", upright, kTexts[i]),
                    length_without(each.upright[i]));
    }
  }
}

TEST(LoadedFontTest, TypesOfPunctuation) {
  const scoped_refptr<const SimpleFontData> font =
      CreateLoadedFont("cjk")->GetFontData(DescriptionOf(20),
                                           FontSelectionCapabilities());
  // The font keeps the answers for two of these at a time.
  for (const char* const language : {"ja", "en-US", "zh-Hant", "ja"}) {
    const LayoutLocale locale(language);
    const HanKerning::FontData horizontal = font->HanKerningData(locale, true);
    EXPECT_TRUE(horizontal.has_alternate_spacing);
    EXPECT_FALSE(horizontal.has_contextual_spacing);
    EXPECT_FALSE(horizontal.is_quote_fullwidth);
    EXPECT_EQ(horizontal.type_for_dot, HanKerningCharType::kOther);
    EXPECT_EQ(horizontal.type_for_colon, HanKerningCharType::kMiddle);
    const HanKerning::FontData upright = font->HanKerningData(locale, false);
    EXPECT_TRUE(upright.has_alternate_spacing);
    EXPECT_FALSE(upright.is_quote_fullwidth);
    EXPECT_EQ(upright.type_for_dot, HanKerningCharType::kClose);
    EXPECT_EQ(upright.type_for_colon, HanKerningCharType::kOther);
  }
  // This one has no half widths.
  EXPECT_FALSE(CreateLoadedFont("plain")
                   ->GetFontData(DescriptionOf(20), FontSelectionCapabilities())
                   ->HanKerningData(LayoutLocale("ja"), true)
                   .has_alternate_spacing);
}

// Blink's own slant takes the ink of closing punctuation over the middle, and
// none of it upwards or downwards. Skia's bold takes it further to every side.
TEST(LoadedFontTest, TypesOfPunctuationInSyntheticStyles) {
  struct Case {
    bool is_bold;
    bool is_slanted;
    HanKerningCharType horizontal;
    HanKerningCharType upright;
  };
  static constexpr Case kCases[] = {
      {false, false, HanKerningCharType::kClose, HanKerningCharType::kClose},
      {false, true, HanKerningCharType::kOther, HanKerningCharType::kClose},
      {true, false, HanKerningCharType::kOther, HanKerningCharType::kOther},
  };
  for (const Case& each : kCases) {
    SCOPED_TRACE(std::to_string(each.is_bold));
    SCOPED_TRACE(std::to_string(each.is_slanted));
    FontDescription description = DescriptionOf(100);
    description.is_synthetic_bold = each.is_bold;
    description.is_synthetic_italic = each.is_slanted;
    const scoped_refptr<const SimpleFontData> font =
        CreateLoadedFont("cjk")->GetFontData(description,
                                             FontSelectionCapabilities());
    EXPECT_EQ(font->platform_data().key().synthetic_bold, each.is_bold);
    EXPECT_EQ(font->platform_data().key().synthetic_italic, each.is_slanted);
    const LayoutLocale locale("ja");
    const HanKerning::FontData horizontal = font->HanKerningData(locale, true);
    EXPECT_EQ(horizontal.type_for_dot, each.horizontal);
    EXPECT_EQ(horizontal.is_quote_fullwidth, !each.is_bold && !each.is_slanted);
    const HanKerning::FontData upright = font->HanKerningData(locale, false);
    EXPECT_EQ(upright.type_for_dot, each.upright);
    EXPECT_FALSE(upright.is_quote_fullwidth);
  }
}

// The font has a glyph for each axis, which is 1000 units wider at the axis'
// other end.
TEST(LoadedFontTest, PlacesOnAxes) {
  struct Case {
    float weight = kNormalWeightValue;
    float stretch = kNormalWidthValue;
    float style = kNormalSlopeValue;
    bool is_italic_keyword = false;
    std::vector<FontSetting<float>> settings = {};
    bool optical_sizing = true;
    // Of the weight, the width, the italic, the slant and the optical size.
    std::array<float, 5> widths;
  };
  const Case cases[] = {
      {.widths = {333, 347, 367, 379, 1359}},
      {.weight = 100, .widths = {333, 347, 367, 379, 1359}},
      {.weight = 399, .widths = {333, 347, 367, 379, 1359}},
      {.weight = 400, .widths = {333, 347, 367, 379, 1359}},
      {.weight = 475, .widths = {583, 347, 367, 379, 1359}},
      {.weight = 550, .widths = {833, 347, 367, 379, 1359}},
      {.weight = 625, .widths = {1083, 347, 367, 379, 1359}},
      {.weight = 700, .widths = {1333, 347, 367, 379, 1359}},
      {.weight = 900, .widths = {1333, 347, 367, 379, 1359}},
      {.stretch = 50, .widths = {333, 1347, 367, 379, 1359}},
      {.stretch = 75, .widths = {333, 1347, 367, 379, 1359}},
      {.stretch = 80, .widths = {333, 1147, 367, 379, 1359}},
      {.stretch = 87.5, .widths = {333, 847, 367, 379, 1359}},
      {.stretch = 100, .widths = {333, 347, 367, 379, 1359}},
      {.stretch = 125, .widths = {333, 347, 367, 379, 1359}},
      {.style = kItalicSlopeValue,
       .is_italic_keyword = true,
       .widths = {333, 347, 1367, 379, 1359}},
      {.style = 5, .widths = {333, 347, 367, 796, 1359}},
      {.style = 12, .widths = {333, 347, 367, 1379, 1359}},
      {.style = 20, .widths = {333, 347, 367, 1379, 1359}},
      {.style = -10, .widths = {333, 347, 367, 379, 1359}},
      {.settings = {{"wght", 500}}, .widths = {666, 347, 367, 379, 1359}},
      {.settings = {{"wght", 500}, {"wght", 650}},
       .widths = {1166, 347, 367, 379, 1359}},
      {.settings = {{"wght", 650}, {"wght", 500}},
       .widths = {666, 347, 367, 379, 1359}},
      {.settings = {{"wght", 1}}, .widths = {333, 347, 367, 379, 1359}},
      {.settings = {{"wght", 5000}}, .widths = {1333, 347, 367, 379, 1359}},
      {.settings = {{"ital", 1}}, .widths = {333, 347, 1367, 379, 1359}},
      {.settings = {{"ital", 0.3f}}, .widths = {333, 347, 667, 379, 1359}},
      {.settings = {{"slnt", -6}}, .widths = {333, 347, 367, 879, 1359}},
      {.settings = {{"slnt", 6}}, .widths = {333, 347, 367, 379, 1359}},
      {.settings = {{"opsz", 20}}, .widths = {333, 347, 367, 379, 547}},
      {.settings = {{"opsz", 1}}, .widths = {333, 347, 367, 379, 359}},
      {.settings = {{"opsz", 100}}, .widths = {333, 347, 367, 379, 1359}},
      {.settings = {{"wdth", 80}}, .widths = {333, 1147, 367, 379, 1359}},
      {.settings = {{"WGHT", 500}}, .widths = {333, 347, 367, 379, 1359}},
      {.weight = 700,
       .stretch = 80,
       .settings = {{"wght", 500}, {"wdth", 90}},
       .widths = {666, 747, 367, 379, 1359}},
      {.optical_sizing = false, .widths = {333, 347, 367, 379, 359}},
  };
  const scoped_refptr<const FontCustomPlatformData> font =
      CreateLoadedFont("variable");
  for (const Case& each : cases) {
    FontDescription description = DescriptionOf(1000);
    description.weight = each.weight;
    description.stretch = each.stretch;
    description.style = each.style;
    description.is_italic_keyword = each.is_italic_keyword;
    description.variation_settings = each.settings;
    description.optical_sizing = each.optical_sizing;
    const scoped_refptr<const SimpleFontData> data =
        font->GetFontData(description, FontSelectionCapabilities());
    for (size_t i = 0; i < each.widths.size(); ++i) {
      constexpr std::string_view kGlyphs = "abisc";
      EXPECT_EQ(data->WidthForCharacter(kGlyphs[i]).value_or(-1),
                each.widths[i]);
    }
  }
}

// Chrome keeps the fonts of a page's face by their CacheKey(), which `italic`
// shares with a bare `oblique`. So on the page that asked for both, the second
// got the first one's font.
TEST(LoadedFontTest, ItalicThenOblique) {
  const scoped_refptr<const FontCustomPlatformData> face =
      CreateLoadedFont("variable");
  FontDescription italic = DescriptionOf(1000);
  italic.style = kItalicSlopeValue;
  italic.is_italic_keyword = true;
  FontDescription oblique = italic;
  oblique.is_italic_keyword = false;

  std::map<FontCacheKey, scoped_refptr<const SimpleFontData>> fonts;
  // The widths of the glyphs for the axes of the italic and of the slant.
  const auto check = [&](const FontDescription& description, float italic_width,
                         float slant_width) {
    const auto [found, is_new] = fonts.try_emplace(description.CacheKey());
    if (is_new) {
      found->second =
          face->GetFontData(description, FontSelectionCapabilities());
    }
    EXPECT_EQ(found->second->WidthForCharacter('i').value_or(-1), italic_width);
    EXPECT_EQ(found->second->WidthForCharacter('s').value_or(-1), slant_width);
  };
  check(italic, 1367, 379);
  check(oblique, 1367, 379);

  // What Chrome's code makes of an `oblique` that comes first, which it was not
  // asked for.
  fonts.clear();
  check(oblique, 367, 1379);
}

TEST(LoadedFontTest, OpticalSizes) {
  struct Case {
    float size;
    float length;
  };
  static constexpr Case kCases[] = {
      {6.0f, 8.625f},      {8.0f, 11.5f},       {11.0f, 17.875f},
      {16.0f, 30.984375f}, {24.0f, 58.46875f},  {33.3f, 100.4375f},
      {48.0f, 188.9375f},  {72.0f, 391.40625f}, {80.0f, 434.890625f},
  };
  for (const Case& each : kCases) {
    EXPECT_WITHIN(kWidthSlack,
                  LengthIn("variable", DescriptionOf(each.size), u"cccc"),
                  each.length);
  }
}

TEST(LoadedFontTest, LinesThatDescriptorsSay) {
  struct Case {
    std::string_view file;
    std::optional<float> size_adjust;
    FontMetricsOverride metrics_override;
    float line;
    float baseline;
  };
  static constexpr Case kCases[] = {
      {"plain", std::nullopt, {.ascent_override = 0.8f}, 35, 27},
      {"plain", std::nullopt, {.descent_override = 0.313f}, 41, 30},
      {"plain", std::nullopt, {.line_gap_override = 0.147f}, 42, 32},
      {"plain",
       std::nullopt,
       {.ascent_override = 0.8f,
        .descent_override = 0.313f,
        .line_gap_override = 0.147f},
       42,
       29},
      {"plain", 0.877f, {}, 33, 26},
      {"plain",
       0.877f,
       {.ascent_override = 0.8f,
        .descent_override = 0.313f,
        .line_gap_override = 0.147f},
       36,
       25},
      {"cff2",
       0.877f,
       {.ascent_override = 0.8f,
        .descent_override = 0.313f,
        .line_gap_override = 0.147f},
       36,
       25},
  };
  for (const Case& each : kCases) {
    FontDescription description = DescriptionOf(33.3f);
    if (each.size_adjust) {
      description = description.SizeAdjustedFontDescription(*each.size_adjust);
    }
    const scoped_refptr<const SimpleFontData> data =
        CreateLoadedFont(each.file)
            ->GetFontData(description, FontSelectionCapabilities())
            ->MetricsOverriddenFontData(each.metrics_override);
    const FontMetrics& metrics = data->metrics();
    EXPECT_EQ(metrics.line_spacing, each.line);
    // Half of the gap is above the text.
    EXPECT_EQ(metrics.ascent + floorf(roundf(metrics.line_gap) / 2),
              each.baseline);
  }
}

// The widths of text that Blink makes bold or slants itself, which Chrome was
// asked for at the scales 1, 1.25, 1.5 and 2. Skia hints none of the slanted
// text.
TEST(LoadedFontTest, WidthsInMadeUpStyles) {
  struct Case {
    float size;
    float h_width;
    float a_width;
  };
  // Of "plain" and "cff", whose glyphs are the same in each style.
  static constexpr Case kOneWeight[] = {
      {16, 11.21875f, 5.328125f},
      {20, 14.03125f, 6.671875f},
      {24, 16.828125f, 8},
      {32, 22.4375f, 10.65625f},
      {33.3f, 23.34375f, 11.09375f},
      {41.625f, 29.1875f, 13.875f},
      {49.95f, 35.015625f, 16.640625f},
      {66.6f, 46.6875f, 22.1875f},
      {1000, 701, 333},
      {1250, 876.25f, 416.25f},
      {1500, 1051.5f, 499.5f},
      {2000, 1402, 666},
  };
  // Of "cff2" and "avar2", whose axis makes them bold.
  static constexpr Case kRegular[] = {
      {16, 11.21875f, 5.328125f},
      {20, 14.03125f, 6.671875f},
      {24, 16.828125f, 8},
      {32, 22.4375f, 10.65625f},
      {33.3f, 23.34375f, 11.09375f},
      {41.625f, 29.171875f, 13.859375f},
      {49.95f, 35.015625f, 16.640625f},
      {66.6f, 46.6875f, 22.1875f},
      {1000, 701, 333},
      {1250, 876.25f, 416.25f},
      {1500, 1051.5f, 499.5f},
      {2000, 1402, 666},
  };
  // The same at the weight 700.
  static constexpr Case kBold[] = {
      {16, 12.046875f, 21.328125f},
      {20, 15.046875f, 26.671875f},
      {24, 18.0625f, 32},
      {32, 24.078125f, 42.65625f},
      {33.3f, 25.046875f, 44.390625f},
      {41.625f, 31.296875f, 55.46875f},
      {49.95f, 37.5625f, 66.578125f},
      {66.6f, 50.09375f, 88.78125f},
      {1000, 752, 1333},
      {1250, 940, 1666.25f},
      {1500, 1128, 1999.5f},
      {2000, 1504, 2666},
  };
  const auto check = [](std::string_view file, bool is_bold, bool is_slanted,
                        base::span<const Case> cases) {
    SCOPED_TRACE(file);
    for (const Case& each : cases) {
      FontDescription description = DescriptionOf(each.size);
      description.weight = is_bold ? kBoldWeightValue : kNormalWeightValue;
      description.is_synthetic_bold = is_bold;
      description.style = is_slanted ? kItalicSlopeValue : kNormalSlopeValue;
      description.is_italic_keyword = is_slanted;
      description.is_synthetic_italic = is_slanted;
      EXPECT_WITHIN(kWidthSlack, LengthIn(file, description, u"H"),
                    each.h_width);
      // The accent and the character for private use have no width.
      for (std::u16string_view text : {u"a", u"a\u0301", u"a\uE000"}) {
        EXPECT_WITHIN(kWidthSlack, LengthIn(file, description, text),
                      each.a_width);
      }
    }
  };
  for (const bool is_bold : {false, true}) {
    for (const bool is_slanted : {false, true}) {
      check("plain", is_bold, is_slanted, kOneWeight);
      check("cff", is_bold, is_slanted, kOneWeight);
      check("cff2", is_bold, is_slanted, is_bold ? kBold : kRegular);
    }
    check("avar2", is_bold, /*is_slanted=*/true, is_bold ? kBold : kRegular);
    // Upright, Skia's automatic hinter has a say in the smaller ones, which is
    // not known here.
    check("avar2", is_bold, /*is_slanted=*/false,
          base::span(is_bold ? kBold : kRegular).last(4u));
  }
}

TEST(LoadedFontTest, MadeUpStyles) {
  FontDescription description = DescriptionOf(16);
  description.weight = 700;
  description.style = kItalicSlopeValue;
  description.is_synthetic_bold = true;
  description.is_synthetic_italic = true;
  const auto key_of = [&](std::string_view name) {
    return CreateLoadedFont(name)
        ->GetFontData(description, FontSelectionCapabilities())
        ->platform_data()
        .key();
  };
  EXPECT_TRUE(key_of("plain").synthetic_bold);
  EXPECT_TRUE(key_of("plain").synthetic_italic);
  // The axes of the font make both.
  EXPECT_FALSE(key_of("variable").synthetic_bold);
  EXPECT_FALSE(key_of("variable").synthetic_italic);
  // This one has no slant.
  EXPECT_FALSE(key_of("variable-plain").synthetic_bold);
  EXPECT_TRUE(key_of("variable-plain").synthetic_italic);
}

TEST(LoadedFontTest, SharesTheFaceOfAPlace) {
  const scoped_refptr<const FontCustomPlatformData> font =
      CreateLoadedFont("variable-plain");
  const auto face_at = [&](float size, float weight) {
    FontDescription description = DescriptionOf(size);
    description.weight = weight;
    return font->GetFontData(description, FontSelectionCapabilities())
        ->platform_data()
        .key()
        .face;
  };
  EXPECT_EQ(face_at(16, 500), face_at(20, 500));
  EXPECT_NE(face_at(16, 500), face_at(16, 600));
  // A second font of the same file is another one, as in Chrome.
  EXPECT_NE(face_at(16, 500),
            CreateLoadedFont("variable-plain")
                ->GetFontData(DescriptionOf(16), FontSelectionCapabilities())
                ->platform_data()
                .key()
                .face);
}

TEST(LoadedFontTest, NoFontWithoutItsUnits) {
  const auto bytes = base::MakeRefCounted<base::RefCountedBytes>();
  EXPECT_FALSE(FontCustomPlatformData::Create(bytes));
  bytes->as_vector() = {0, 1, 0, 0, 0, 1};
  EXPECT_FALSE(FontCustomPlatformData::Create(bytes));
}

}  // namespace

}  // namespace mitto::fonts
