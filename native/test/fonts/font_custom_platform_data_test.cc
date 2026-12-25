// Not one of Blink's tests: the fonts that `local()` finds, for a style. A
// variable font of Windows' takes the style's weight, width and optical size.
// The tests tell where it is by its face, as each of its named instances is one
// of its own in the table, which the font's family has too.

#include "mitto/fonts/font_custom_platform_data.h"

#include <stdint.h>

#include <optional>
#include <string_view>

#include "base/check.h"
#include "base/memory/ref_counted.h"
#include "base/memory/scoped_refptr.h"
#include "base/strings/utf_string_conversions.h"
#include "mitto/fonts/custom_font_data.h"
#include "mitto/fonts/font_cache.h"
#include "mitto/fonts/font_description.h"
#include "mitto/fonts/font_selection_types.h"
#include "mitto/fonts/font_table.h"
#include "mitto/fonts/simple_font_data.h"
#include "mitto/test/fonts/font_test_helpers.h"
#include "mitto/test/unit_test.h"

namespace mitto::fonts {

namespace {

FontSelectionRange RangeOf(double minimum, double maximum) {
  return {.minimum = FontSelectionValue(minimum),
          .maximum = FontSelectionValue(maximum),
          .is_set_from_auto = false};
}

scoped_refptr<const SimpleFontData> FontOf(
    std::u16string_view name,
    const FontDescription& description,
    const FontSelectionCapabilities& capabilities = {}) {
  const auto local = TestFontCache().GetLocalFont(name);
  CHECK(local) << base::UTF16ToUTF8(name);
  return local->GetFontData(description, capabilities);
}

uint32_t FaceOf(std::u16string_view name,
                const FontDescription& description,
                const FontSelectionCapabilities& capabilities = {}) {
  return FontOf(name, description, capabilities)->platform_data().key().face;
}

// The face that the Machine's family has for a weight and a width.
uint32_t FaceOfFamily(std::u16string_view family,
                      float weight = 400,
                      float stretch = 100) {
  FontDescription description = TestFontDescription(family);
  description.weight = weight;
  description.stretch = stretch;
  return TestFontCache()
      .GetFontData(description, family)
      ->platform_data()
      .key()
      .face;
}

// The named instance of a variable font whose full name, with its case folded,
// is `name`.
uint32_t InstanceOf(std::string_view name) {
  const FontTable& table = FontTable::Of(WindowsVersion::k11);
  const std::optional<uint32_t> font = table.FindUniqueFont(name);
  CHECK(font) << name;
  return table.Font(*font).face;
}

TEST(FontCustomPlatformDataTest, ByAnyOfItsNames) {
  const FontDescription description = TestFontDescription();
  const uint32_t bold = FaceOfFamily(u"Arial", 700);
  EXPECT_EQ(FaceOf(u"Arial Bold", description), bold);
  EXPECT_EQ(FaceOf(u"arial-boldmt", description), bold);
  EXPECT_FALSE(TestFontCache().GetLocalFont(u"mitto-no-such-font"));
  // A name that stands for another family is none of a font's.
  EXPECT_FALSE(TestFontCache().GetLocalFont(u"Helvetica"));
}

TEST(FontCustomPlatformDataTest, WeightAndWidthOfTheStyle) {
  FontDescription description = TestFontDescription();
  // Where the axes start, the font is as its file has it, not an instance.
  const uint32_t start = FaceOf(u"Bahnschrift", description);
  EXPECT_EQ(FontTable::Of(WindowsVersion::k11).Face(start).of_face, start);
  EXPECT_NE(start, InstanceOf("bahnschrift"));

  description.weight = 700;
  EXPECT_EQ(FaceOf(u"Bahnschrift", description),
            InstanceOf("bahnschrift bold"));
  description.stretch = 75;
  EXPECT_EQ(FaceOf(u"Bahnschrift", description),
            InstanceOf("bahnschrift bold condensed"));
  // Of a family of the system, Blink asks for no font narrower than 87.5%.
  EXPECT_EQ(FaceOfFamily(u"Bahnschrift", 700, 75),
            InstanceOf("bahnschrift bold semicondensed"));
  // The axes end at 700 and at 75.
  description.weight = 900;
  description.stretch = 50;
  EXPECT_EQ(FaceOf(u"Bahnschrift", description),
            InstanceOf("bahnschrift bold condensed"));

  // Chrome opens the font's file, whichever of its instances has the name.
  EXPECT_EQ(FaceOf(u"Bahnschrift Light", TestFontDescription()), start);

  // The numbers have nothing between two instances: the nearer one it is.
  description.weight = 620;
  description.stretch = 90;
  EXPECT_EQ(FaceOf(u"Bahnschrift", description),
            InstanceOf("bahnschrift semibold semicondensed"));
}

TEST(FontCustomPlatformDataTest, WhatTheDescriptorsSay) {
  FontDescription description = TestFontDescription();
  const uint32_t start = FaceOf(u"Bahnschrift", description);
  description.weight = 700;
  FontSelectionCapabilities capabilities;
  capabilities.weight = RangeOf(300, 350);
  EXPECT_EQ(FaceOf(u"Bahnschrift", description, capabilities),
            InstanceOf("bahnschrift semilight"));
  capabilities.weight = RangeOf(400, 400);
  EXPECT_EQ(FaceOf(u"Bahnschrift", description, capabilities), start);
  capabilities.width = RangeOf(75, 87.5);
  EXPECT_EQ(FaceOf(u"Bahnschrift", description, capabilities),
            InstanceOf("bahnschrift semicondensed"));
}

TEST(FontCustomPlatformDataTest, VariationSettings) {
  FontDescription description = TestFontDescription();
  description.weight = 300;
  description.variation_settings = {{.tag = "wght", .value = 700}};
  EXPECT_EQ(FaceOf(u"Bahnschrift", description),
            InstanceOf("bahnschrift bold"));
  // The last one of an axis counts, and one of an axis that the font does not
  // have does nothing.
  description.variation_settings = {{.tag = "wght", .value = 700},
                                    {.tag = "slnt", .value = 10},
                                    {.tag = "wdth", .value = 75},
                                    {.tag = "wght", .value = 600}};
  EXPECT_EQ(FaceOf(u"Bahnschrift", description),
            InstanceOf("bahnschrift semibold condensed"));
  EXPECT_EQ(FaceOf(u"Arial", description), FaceOfFamily(u"Arial"));
}

TEST(FontCustomPlatformDataTest, OpticalSize) {
  // Segoe UI Variable has instances at 8, at 10.5, where the axis starts, and
  // at 36. The size is that of the style, before any zoom.
  FontDescription description = TestFontDescription();
  description.computed_size = 72;
  const auto face_at = [&](float specified_size) {
    description.specified_size = specified_size;
    return FaceOf(u"Segoe UI Variable Text", description);
  };
  const uint32_t small = FaceOfFamily(u"Segoe UI Variable Small");
  const uint32_t display = FaceOfFamily(u"Segoe UI Variable Display");
  EXPECT_EQ(face_at(8), small);
  EXPECT_EQ(face_at(2), small);
  EXPECT_EQ(face_at(36), display);
  EXPECT_EQ(face_at(100), display);

  // `font-optical-sizing: none` leaves the axis where it starts, and the
  // settings overrule the size.
  const uint32_t start = face_at(10.5f);
  description.optical_sizing = false;
  EXPECT_EQ(face_at(36), start);
  description.optical_sizing = true;
  description.variation_settings = {{.tag = "opsz", .value = 8}};
  EXPECT_EQ(face_at(36), small);

  // Text of no size, with `size-adjust`.
  description.variation_settings.clear();
  description.has_size_adjust_descriptor = true;
  description.computed_size = description.adjusted_size = 0;
  EXPECT_EQ(face_at(0), start);
}

TEST(FontCustomPlatformDataTest, MadeUpStyles) {
  FontDescription description = TestFontDescription();
  description.weight = 700;
  description.style = kItalicSlopeValue;
  const auto key_of = [&](std::u16string_view name) {
    return FontOf(name, description)->platform_data().key();
  };
  // Nobody makes anything up of itself.
  EXPECT_FALSE(key_of(u"Arial").synthetic_bold);
  EXPECT_FALSE(key_of(u"Arial").synthetic_italic);

  description.is_synthetic_bold = true;
  description.is_synthetic_italic = true;
  EXPECT_TRUE(key_of(u"Arial").synthetic_bold);
  EXPECT_TRUE(key_of(u"Arial").synthetic_italic);
  // Not of a font that is bold or slanted, or whose axis makes it bold.
  EXPECT_FALSE(key_of(u"Arial Bold").synthetic_bold);
  EXPECT_FALSE(key_of(u"Arial Italic").synthetic_italic);
  EXPECT_FALSE(key_of(u"Bahnschrift").synthetic_bold);
  // Its descriptor can keep the axis from that.
  EXPECT_TRUE(FontOf(u"Bahnschrift", description, {.weight = RangeOf(400, 400)})
                  ->platform_data()
                  .key()
                  .synthetic_bold);

  description.synthetic_bold_allowed = false;
  description.synthetic_italic_allowed = false;
  EXPECT_FALSE(key_of(u"Arial").synthetic_bold);
  EXPECT_FALSE(key_of(u"Arial").synthetic_italic);
}

TEST(FontCustomPlatformDataTest, WhatStandsInForALoadingFace) {
  FontDescription description = TestFontDescription(u"Consolas");
  const auto custom_font_data = base::MakeRefCounted<CustomFontData>();
  const scoped_refptr<const SimpleFontData> font =
      TestFontCache().GetLoadingFallbackFontData(description, custom_font_data);
  // The last resort, whatever the family.
  EXPECT_EQ(FaceNameOf(*font), "ArialMT");
  EXPECT_TRUE(font->IsCustomFont());
  EXPECT_TRUE(font->GetCustomFontData() == custom_font_data.get());
  EXPECT_FALSE(
      TestFontCache().GetLastResortFallbackFont(description)->IsCustomFont());
}

}  // namespace

}  // namespace mitto::fonts
