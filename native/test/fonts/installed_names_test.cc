// Which names of families Windows 11 has a font for, as Chrome's
// document.fonts.check() says of them. The names and the answers are those of
// the Baseline of a page, tests/baselines/157/script/page.json, where the check
// was made beside a face of the name that had not loaded.
// tests/fonts/test_installed_names.py holds the two lists equal to it.

#include <string>
#include <string_view>

#include "mitto/fonts/font_cache.h"
#include "mitto/fonts/font_description.h"
#include "mitto/fonts/font_table.h"
#include "mitto/test/fonts/font_test_helpers.h"
#include "mitto/test/unit_test.h"

namespace mitto::fonts {

namespace {

constexpr std::u16string_view kInstalled[] = {
    u"Arial",
    u"Arial Black",
    u"Bahnschrift",
    u"Calibri",
    u"Calibri Light",
    u"Cambria",
    u"Cambria Math",
    u"Candara",
    u"Cascadia Code",
    u"Cascadia Mono",
    u"Comic Sans MS",
    u"Consolas",
    u"Constantia",
    u"Corbel",
    u"Courier New",
    u"Ebrima",
    u"Franklin Gothic Medium",
    u"Gabriola",
    u"Gadugi",
    u"Georgia",
    u"Impact",
    u"Ink Free",
    u"Javanese Text",
    u"Leelawadee UI",
    u"Lucida Console",
    u"Lucida Sans Unicode",
    u"Malgun Gothic",
    u"Marlett",
    u"Microsoft Himalaya",
    u"Microsoft JhengHei",
    u"Microsoft New Tai Lue",
    u"Microsoft PhagsPa",
    u"Microsoft Sans Serif",
    u"Microsoft Tai Le",
    u"Microsoft YaHei",
    u"Microsoft YaHei UI",
    u"Microsoft Yi Baiti",
    u"MingLiU-ExtB",
    u"Mongolian Baiti",
    u"MS Gothic",
    u"MS PGothic",
    u"MS UI Gothic",
    u"MV Boli",
    u"Myanmar Text",
    u"Nirmala UI",
    u"NSimSun",
    u"Palatino Linotype",
    u"Segoe Fluent Icons",
    u"Segoe MDL2 Assets",
    u"Segoe Print",
    u"Segoe Script",
    u"Segoe UI",
    u"Segoe UI Black",
    u"Segoe UI Emoji",
    u"Segoe UI Historic",
    u"Segoe UI Light",
    u"Segoe UI Semibold",
    u"Segoe UI Symbol",
    u"Segoe UI Variable Display",
    u"Segoe UI Variable Small",
    u"Segoe UI Variable Text",
    u"SimSun",
    u"Sitka Text",
    u"Sylfaen",
    u"Symbol",
    u"Tahoma",
    u"Times New Roman",
    u"Trebuchet MS",
    u"Verdana",
    u"Webdings",
    u"Wingdings",
    u"Yu Gothic",
    u"Yu Gothic UI",
    u"Helvetica",
    u"Times",
    u"Courier",
    u"Arial Narrow",
};

constexpr std::u16string_view kNotInstalled[] = {
    u"HoloLens MDL2 Assets",
    u"Segoe UI Semilight",
    u"Segoe UI Variable",
    u"Sitka",
    u"Helvetica Neue",
    u"Roboto",
    u"Open Sans",
    u"Noto Sans",
    u"Ubuntu",
    u"DejaVu Sans",
    u"Liberation Sans",
    u"Menlo",
    u"Monaco",
    u"SF Pro Text",
    u"-apple-system",
    u"BlinkMacSystemFont",
    u"Apple Color Emoji",
    u"Aptos",
    u"Century Gothic",
    u"Garamond",
    u"Book Antiqua",
    u"Arial Nova",
    u"mitto-no-such-font",
    u"Aharoni",
    u"Angsana New",
    u"Aparajita",
    u"Arabic Typesetting",
    u"Batang",
    u"BIZ UDGothic",
    u"BIZ UDMincho",
    u"David",
    u"DFKai-SB",
    u"DokChampa",
    u"Dotum",
    u"Estrangelo Edessa",
    u"Euphemia",
    u"Gautami",
    u"Georgia Pro",
    u"Gill Sans Nova",
    u"Gulim",
    u"Gungsuh",
    u"Iskoola Pota",
    u"Kalinga",
    u"Kartika",
    u"Khmer UI",
    u"Kokila",
    u"Lao UI",
    u"Latha",
    u"Leelawadee",
    u"Mangal",
    u"Meiryo",
    u"MingLiU",
    u"Miriam",
    u"MS Mincho",
    u"Neue Haas Grotesk Text Pro",
    u"Nyala",
    u"Plantagenet Cherokee",
    u"PMingLiU",
    u"Raavi",
    u"Rockwell Nova",
    u"Shonar Bangla",
    u"Shruti",
    u"Simplified Arabic",
    u"Traditional Arabic",
    u"Tunga",
    u"Vani",
    u"Verdana Pro",
    u"Vrinda",
    u"Yu Mincho",
};

bool IsInstalled(const FontCache& cache,
                 std::u16string_view name,
                 bool is_generic = false) {
  return cache.IsPlatformFamilyMatchAvailable(
      TestFontDescription(name),
      {.name = std::u16string(name), .is_generic = is_generic});
}

TEST(InstalledNamesTest, AsInTheBaseline) {
  FontCache cache(FontTable::Of(WindowsVersion::k11), {"en-US", "en"});
  // The Baseline's page had measured text in the families, Helvetica among
  // them, before it asked.
  for (const std::u16string_view name : kInstalled) {
    cache.GetFontData(TestFontDescription(name), name);
  }
  for (const std::u16string_view name : kNotInstalled) {
    cache.GetFontData(TestFontDescription(name), name);
  }
  for (const std::u16string_view name : kInstalled) {
    SCOPED_TRACE(name);
    EXPECT_TRUE(IsInstalled(cache, name));
  }
  for (const std::u16string_view name : kNotInstalled) {
    SCOPED_TRACE(name);
    EXPECT_FALSE(IsInstalled(cache, name));
  }
}

TEST(InstalledNamesTest, ANameForAnotherFamilyCountsOnceItIsUsed) {
  FontCache cache(FontTable::Of(WindowsVersion::k11), {"en-US", "en"});
  // Blink takes Arial for Helvetica only if there is no Helvetica, and then
  // keeps it by that name. For Times it looks for Times New Roman at once.
  EXPECT_FALSE(IsInstalled(cache, u"Helvetica"));
  EXPECT_TRUE(IsInstalled(cache, u"Times"));
  EXPECT_TRUE(IsInstalled(cache, u"Courier"));

  const FontDescription description = TestFontDescription(u"Helvetica");
  EXPECT_TRUE(cache.GetFontData(description, u"Helvetica") != nullptr);
  EXPECT_TRUE(IsInstalled(cache, u"Helvetica"));
  EXPECT_TRUE(IsInstalled(cache, u"HELVETICA"));

  // Only for a style that asks for the same.
  FontDescription larger = description;
  larger.computed_size *= 2;
  EXPECT_FALSE(cache.IsPlatformFamilyMatchAvailable(
      larger, description.families.front()));
}

TEST(InstalledNamesTest, GenericFamilies) {
  FontCache cache(FontTable::Of(WindowsVersion::k11), {"en-US", "en"});
  EXPECT_TRUE(IsInstalled(cache, u"cursive", /*is_generic=*/true));
  EXPECT_FALSE(IsInstalled(cache, u"cursive"));
  EXPECT_TRUE(IsInstalled(cache, u"system-ui"));
  // Chrome's settings have no family for it.
  EXPECT_FALSE(IsInstalled(cache, u"ui-serif", /*is_generic=*/true));
}

}  // namespace

}  // namespace mitto::fonts
