// Not one of Blink's tests: the fonts of a style's families where the page has
// faces of its own, which are looked for one at a time.

#include "mitto/fonts/font_fallback_list.h"

#include <stddef.h>

#include <initializer_list>
#include <string>
#include <string_view>
#include <utility>

#include "base/memory/ref_counted.h"
#include "base/memory/scoped_refptr.h"
#include "mitto/fonts/font.h"
#include "mitto/fonts/font_data.h"
#include "mitto/fonts/font_description.h"
#include "mitto/fonts/font_selector.h"
#include "mitto/fonts/simple_font_data.h"
#include "mitto/fonts/unicode_range_set.h"
#include "mitto/test/fonts/font_test_helpers.h"
#include "mitto/test/fonts/test_font_selector.h"
#include "mitto/test/unit_test.h"

namespace mitto::fonts {

namespace {

constexpr UnicodeRange kDigits = {.from = '0', .to = '9'};
constexpr UnicodeRange kWater = {.from = 0x6C34, .to = 0x6C34};

FontDescription DescriptionOf(
    std::initializer_list<std::u16string_view> families) {
  FontDescription description;
  description.computed_size = 100;
  for (const std::u16string_view family : families) {
    description.families.push_back({.name = std::u16string(family)});
  }
  return description;
}

scoped_refptr<TestFontSelector> MakeSelector(
    std::initializer_list<TestFace> faces) {
  auto selector = base::MakeRefCounted<TestFontSelector>(TestFontCache());
  for (const TestFace& face : faces) {
    selector->AddFace(face);
  }
  return selector;
}

// The first face of the font at `index` of the list.
std::string FaceNameAt(const Font& font, size_t index) {
  const FontData* const data = font.EnsureFontFallbackList().FontDataAt(index);
  return data ? FaceNameOf(data->FontDataForCharacter(' ')) : "none";
}

TEST(FontFallbackListTest, AsksForAFamilyOnceItIsNeeded) {
  const auto selector = MakeSelector({{.family = u"One", .font = u"Consolas"},
                                      {.family = u"Two", .font = u"Verdana"}});
  const Font font(TestFontCache(),
                  DescriptionOf({u"One", u"mitto-no-such-font", u"Two"}),
                  selector.get());
  EXPECT_EQ(selector->TakeAsked(), TestNames());

  EXPECT_EQ(FaceNameOf(font.PrimaryFont()), "Consolas");
  EXPECT_EQ(selector->TakeAsked(), TestNames({u"One"}));

  // The family that nobody has takes no place in the list.
  EXPECT_EQ(FaceNameAt(font, 1), "Verdana");
  EXPECT_EQ(selector->TakeAsked(), TestNames({u"mitto-no-such-font", u"Two"}));

  // After the families comes Chrome's standard font, which is no page's.
  EXPECT_EQ(FaceNameAt(font, 2), "TimesNewRomanPSMT");
  EXPECT_EQ(FaceNameAt(font, 3), "none");
  EXPECT_EQ(FaceNameAt(font, 0), "Consolas");
  EXPECT_EQ(selector->TakeAsked(), TestNames());
}

TEST(FontFallbackListTest, AsksThePageBeforeTheMachine) {
  const auto selector =
      MakeSelector({{.family = u"Arial", .font = u"Consolas"},
                    {.family = u"serif", .font = u"Consolas"}});
  EXPECT_EQ(FaceNameOf(
                Font(TestFontCache(), DescriptionOf({u"Arial"})).PrimaryFont()),
            "ArialMT");
  const Font arial(TestFontCache(), DescriptionOf({u"Arial"}), selector.get());
  EXPECT_EQ(FaceNameOf(arial.PrimaryFont()), "Consolas");
  const Font verdana(TestFontCache(), DescriptionOf({u"Verdana"}),
                     selector.get());
  EXPECT_EQ(FaceNameOf(verdana.PrimaryFont()), "Verdana");

  // A keyword is the settings', and a name in quotes that reads like one is
  // the page's.
  selector->TakeAsked();
  FontDescription description = DescriptionOf({u"serif"});
  const Font quoted(TestFontCache(), description, selector.get());
  EXPECT_EQ(FaceNameOf(quoted.PrimaryFont()), "Consolas");
  EXPECT_EQ(selector->TakeAsked(), TestNames({u"serif"}));
  description.families.front().is_generic = true;
  description.generic_family = FontDescription::GenericFamily::kSerif;
  const Font serif(TestFontCache(), description, selector.get());
  EXPECT_EQ(FaceNameOf(serif.PrimaryFont()), "TimesNewRomanPSMT");
  EXPECT_EQ(selector->TakeAsked(), TestNames());
}

TEST(FontFallbackListTest, PrimaryFontLeavesOutWhatIsNotThere) {
  const auto selector = MakeSelector(
      {{.family = u"One", .font = u"Consolas", .is_loaded = false},
       {.family = u"Two", .font = u"Verdana", .is_loaded = false}});
  const Font font(TestFontCache(), DescriptionOf({u"One", u"Two", u"Arial"}),
                  selector.get());
  EXPECT_EQ(FaceNameOf(font.PrimaryFont()), "ArialMT");
  // Only the first of them begins to load.
  EXPECT_EQ(selector->loads(), TestNames({u"Consolas"}));

  selector->FinishLoad(u"Verdana");
  EXPECT_EQ(FaceNameOf(font.PrimaryFont()), "Verdana");
  selector->FinishLoad(u"Consolas");
  EXPECT_EQ(FaceNameOf(font.PrimaryFont()), "Consolas");
  EXPECT_EQ(selector->loads(), TestNames({u"Consolas"}));
}

TEST(FontFallbackListTest, PrimaryFontOfAFamilyThatIsThereInPart) {
  // A face of the family that is there comes before the next family, even if
  // it is not for the character, and begins no load.
  const auto selector = MakeSelector(
      {{.family = u"One", .font = u"Consolas", .is_loaded = false},
       {.family = u"One", .font = u"Verdana", .ranges = {kDigits}}});
  const Font font(TestFontCache(), DescriptionOf({u"One", u"Arial"}),
                  selector.get());
  EXPECT_EQ(FaceNameOf(font.PrimaryFont()), "Verdana");
  EXPECT_EQ(selector->loads(), TestNames());
}

TEST(FontFallbackListTest, PrimaryFontGoesByACharacter) {
  const auto selector = MakeSelector(
      {{.family = u"One", .font = u"Consolas", .ranges = {kDigits}},
       {.family = u"Two", .font = u"Malgun Gothic", .ranges = {kWater}}});
  const Font font(TestFontCache(), DescriptionOf({u"One", u"Two", u"Arial"}),
                  selector.get());
  EXPECT_EQ(FaceNameOf(font.PrimaryFont()), "ArialMT");
  EXPECT_EQ(FaceNameOf(font.PrimaryFontForTabSize()), "ArialMT");
  EXPECT_EQ(FaceNameOf(font.PrimaryFontWithDigitZero()), "Consolas");
  EXPECT_EQ(FaceNameOf(font.PrimaryFontWithCjkWater()), "MalgunGothic");

  // So do the units. The ideograph is as wide as the font is large.
  EXPECT_EQ(font.ZeroWidth(), font.PrimaryFontWithDigitZero().ZeroInlineSize());
  EXPECT_NE(font.ZeroWidth(), font.PrimaryFont().ZeroInlineSize());
  EXPECT_EQ(font.IdeographicWidth(), 100);
}

TEST(FontFallbackListTest, LooksAgainAfterAChange) {
  const auto selector = MakeSelector(
      {{.family = u"One", .font = u"Consolas"},
       {.family = u"Two", .font = u"Verdana", .is_loaded = false}});
  const Font one(TestFontCache(), DescriptionOf({u"One"}), selector.get());
  const Font two(TestFontCache(), DescriptionOf({u"Two"}), selector.get());
  const Font arial(TestFontCache(), DescriptionOf({u"Arial"}), selector.get());
  const auto asked = [&] {
    for (const Font* const font : {&one, &two, &arial}) {
      font->PrimaryFont();
    }
    return selector->TakeAsked();
  };
  EXPECT_EQ(asked(), TestNames({u"One", u"Two", u"Arial"}));
  EXPECT_EQ(asked(), TestNames());

  // Only those that a face that came can change.
  selector->Invalidate(FontInvalidationReason::kFontFaceLoaded);
  EXPECT_EQ(asked(), TestNames({u"Two"}));
  selector->Invalidate(FontInvalidationReason::kFontFaceDeleted);
  EXPECT_EQ(asked(), TestNames({u"One", u"Two"}));
  selector->Invalidate(FontInvalidationReason::kGeneralInvalidation);
  EXPECT_EQ(asked(), TestNames({u"One", u"Two", u"Arial"}));
}

TEST(FontFallbackListTest, TellsOfTextForTheFirstFamily) {
  const auto selector = MakeSelector({});
  const auto announce = [&](FontDescription description) {
    Font(TestFontCache(), std::move(description), selector.get())
        .WillUseFontData(u"text");
  };
  announce(DescriptionOf({u"One", u"Two"}));
  EXPECT_EQ(selector->announced(), TestNames({u"One:text"}));
  announce(DescriptionOf({}));
  FontDescription generic = DescriptionOf({u"serif", u"One"});
  generic.families.front().is_generic = true;
  announce(std::move(generic));
  EXPECT_EQ(selector->announced(), TestNames({u"One:text"}));

  // Without a page's faces there is nobody to tell.
  Font(TestFontCache(), DescriptionOf({u"One"})).WillUseFontData(u"text");
}

TEST(FontFallbackListTest, HeightsThatAFaceSays) {
  const auto selector =
      MakeSelector({{.family = u"One",
                     .font = u"Arial",
                     .metrics_override = {.ascent_override = 0.5f,
                                          .descent_override = 0.25f,
                                          .line_gap_override = 0.1f}},
                    {.family = u"Two",
                     .font = u"Arial",
                     .metrics_override = {.descent_override = 0.0f}}});
  const Font one(TestFontCache(), DescriptionOf({u"One"}), selector.get());
  const FontMetrics& metrics = one.PrimaryFont().metrics();
  EXPECT_EQ(metrics.ascent, 50);
  EXPECT_EQ(metrics.descent, 25);
  EXPECT_EQ(metrics.line_gap, 10);
  EXPECT_EQ(metrics.line_spacing, 85);

  // Those that it does not say are the font's.
  const Font two(TestFontCache(), DescriptionOf({u"Two"}), selector.get());
  const Font arial(TestFontCache(), DescriptionOf({u"Arial"}));
  EXPECT_EQ(two.PrimaryFont().metrics().ascent,
            arial.PrimaryFont().metrics().ascent);
  EXPECT_EQ(two.PrimaryFont().metrics().descent, 0);
}

}  // namespace

}  // namespace mitto::fonts
