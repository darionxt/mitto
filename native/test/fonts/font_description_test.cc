// Not one of Blink's tests: the size that a font is made at, with
// `font-size-adjust` and the descriptor `size-adjust`, and what the other
// descriptors add to a style.

#include "mitto/fonts/font_description.h"

#include <optional>
#include <vector>

#include "mitto/fonts/font.h"
#include "mitto/fonts/font_size_adjust.h"
#include "mitto/fonts/simple_font_data.h"
#include "mitto/test/fonts/font_test_helpers.h"
#include "mitto/test/unit_test.h"

namespace mitto::fonts {

namespace {

using Features = std::vector<FontSetting<int>>;
using Variations = std::vector<FontSetting<float>>;

TEST(FontDescriptionTest, EffectiveSize) {
  FontDescription description;
  description.specified_size = 10;
  description.computed_size = 20.129f;
  description.adjusted_size = 30;
  EXPECT_EQ(description.EffectiveFontSize(), 20.12f);
  EXPECT_EQ(description.AdjustedSpecifiedSize(), 10);

  description.computed_size = 20;
  description.size_adjust = FontSizeAdjust{.value = 0.5f};
  EXPECT_EQ(description.EffectiveFontSize(), 30);
  EXPECT_EQ(description.AdjustedSpecifiedSize(), 15);
}

TEST(FontDescriptionTest, SizeAdjustDescriptor) {
  FontDescription description;
  description.specified_size = 10;
  description.computed_size = 20;
  const FontDescription adjusted = description.SizeAdjustedFontDescription(1.5);
  EXPECT_EQ(adjusted.EffectiveFontSize(), 30);
  EXPECT_EQ(adjusted.AdjustedSpecifiedSize(), 15);
  EXPECT_EQ(adjusted.computed_size, 20);

  // The property overrules the descriptor.
  description.size_adjust = FontSizeAdjust{.value = 0.5f};
  description.adjusted_size = 24;
  EXPECT_EQ(description.SizeAdjustedFontDescription(1.5).EffectiveFontSize(),
            24);
}

TEST(FontDescriptionTest, SettingsOfDescriptors) {
  FontDescription description;
  description.feature_settings = {{.tag = "liga", .value = 0}};
  description.MergeFontFeatureSettingsWithDescriptor(
      Features({{.tag = "liga", .value = 1}, {.tag = "kern", .value = 0}}));
  EXPECT_TRUE(description.feature_settings ==
              Features({{.tag = "liga", .value = 0}}));
  EXPECT_TRUE(description.descriptor_feature_settings ==
              Features({{.tag = "kern", .value = 0}}));

  description.variation_settings = {{.tag = "wght", .value = 700}};
  description.MergeFontVariationSettingsWithDescriptor(
      Variations({{.tag = "wght", .value = 300}, {.tag = "opsz", .value = 8}}));
  EXPECT_TRUE(
      description.variation_settings ==
      Variations({{.tag = "opsz", .value = 8}, {.tag = "wght", .value = 700}}));
}

TEST(FontDescriptionTest, CacheKeys) {
  const FontDescription description = TestFontDescription();
  EXPECT_TRUE(description.CacheKey() == description.CacheKey());
  const auto changes_key = [&](auto change) {
    FontDescription changed = description;
    change(changed);
    return changed.CacheKey() != description.CacheKey();
  };
  const auto key_of_size = [&](float size) {
    FontDescription changed = description;
    changed.computed_size = size;
    return changed.CacheKey();
  };
  using Description = FontDescription;
  EXPECT_TRUE(changes_key([](Description& d) { d.computed_size = 13; }));
  EXPECT_TRUE(changes_key([](Description& d) { d.weight = 700; }));
  EXPECT_TRUE(changes_key([](Description& d) { d.stretch = 75; }));
  EXPECT_TRUE(changes_key([](Description& d) { d.style = 14; }));
  EXPECT_TRUE(changes_key([](Description& d) { d.optical_sizing = false; }));
  EXPECT_TRUE(changes_key([](Description& d) { d.is_synthetic_bold = true; }));
  EXPECT_TRUE(changes_key([](Description& d) {
    d.variation_settings = {{.tag = "wght", .value = 700}};
  }));
  // The first is used at 16.38, a hundred times which is less than 1638 as a
  // float.
  EXPECT_TRUE(key_of_size(16.385f) == key_of_size(16.375f));
  EXPECT_FALSE(key_of_size(16.395f) == key_of_size(16.385f));
  // The families are the caller's to add. The rest changes no font.
  EXPECT_FALSE(changes_key([](Description& d) { d.families.clear(); }));
  EXPECT_FALSE(changes_key([](Description& d) { d.letter_spacing = 1; }));
}

TEST(FontSizeAdjustTest, EachFamilyOfTheSettingsByItsOwnMetric) {
  // The x-height is 1062 of 2048 units in Arial and 1004 of them in Consolas.
  FontDescription description = TestFontDescription(u"monospace");
  description.families.front().is_generic = true;
  description.generic_family = FontDescription::GenericFamily::kMonospace;
  description.computed_size = 100;
  description.adjusted_size = 100;
  description.size_adjust = FontSizeAdjust{.value = 1004.0f / 2048 * 2};
  const Font monospace(TestFontCache(), description);
  EXPECT_EQ(FaceNameOf(monospace.PrimaryFont()), "Consolas");
  const float size = monospace.PrimaryFont().platform_data().size();
  EXPECT_TRUE(size > 199.9f && size < 200.1f) << size;

  // A family by its name takes the size that the style has for the first font.
  description.families = {{.name = u"Arial"}};
  const Font arial(TestFontCache(), description);
  EXPECT_EQ(arial.PrimaryFont().platform_data().size(), 100);
  const std::optional<float> adjusted =
      MetricsMultiplierAdjustedFontSize(arial.PrimaryFont(), description);
  ASSERT_TRUE(adjusted.has_value());
  EXPECT_TRUE(*adjusted > 189 && *adjusted < 190);

  description.size_adjust->value = std::nullopt;
  EXPECT_FALSE(
      MetricsMultiplierAdjustedFontSize(arial.PrimaryFont(), description)
          .has_value());
}

}  // namespace

}  // namespace mitto::fonts
