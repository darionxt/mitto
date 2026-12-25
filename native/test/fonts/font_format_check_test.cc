// Which engine Chrome on Windows gives a page's font to. The heights and widths
// that Chrome gave these fonts are its answer: each engine has rules of its own
// for them.

#include "mitto/fonts/font_format_check.h"

#include <hb.h>
#include <stdint.h>

#include <hb-cplusplus.hh>
#include <string_view>
#include <vector>

#include "base/check.h"
#include "base/containers/span.h"
#include "mitto/fonts/font_tables.h"
#include "mitto/test/fonts/loaded_fonts.h"
#include "mitto/test/unit_test.h"

namespace mitto::fonts {

namespace {

FontEngine EngineOf(std::string_view name) {
  return GetFontEngine(*CreateLoadedFace(name));
}

struct Table {
  uint32_t tag;
  // What the table starts with.
  uint16_t version;
};

// The engine of a font that has these tables and no others.
FontEngine EngineOfTables(const std::vector<Table>& tables) {
  const hb::unique_ptr<hb_face_t> face(hb_face_builder_create());
  for (const Table& table : tables) {
    const uint8_t bytes[] = {static_cast<uint8_t>(table.version >> 8),
                             static_cast<uint8_t>(table.version), 0, 0};
    CHECK(hb_face_builder_add_table(face.get(), table.tag,
                                    CreateBlob(bytes).get()));
  }
  return GetFontEngine(*face);
}

}  // namespace

TEST(FontFormatCheckTest, FontsThatChromeMeasured) {
  for (std::string_view name :
       {"plain", "typo", "heights", "zeros", "cff", "hinted", "variable",
        "variable-plain", "colr0", "cjk"}) {
    SCOPED_TRACE(name);
    EXPECT_EQ(FontEngine::kDirectWrite, EngineOf(name));
  }
  for (std::string_view name :
       {"avar2", "avar2-hinted", "cff2", "colr1", "cbdt", "sbix"}) {
    SCOPED_TRACE(name);
    EXPECT_EQ(FontEngine::kFontations, EngineOf(name));
  }
}

TEST(FontFormatCheckTest, TablesThatDecideTogether) {
  constexpr uint32_t kAvar = FontTag("avar");
  constexpr uint32_t kCbdt = FontTag("CBDT");
  constexpr uint32_t kCblc = FontTag("CBLC");
  constexpr uint32_t kColr = FontTag("COLR");
  constexpr uint32_t kFvar = FontTag("fvar");

  // Bitmaps need both of their tables.
  EXPECT_EQ(FontEngine::kDirectWrite, EngineOfTables({{kCbdt, 3}}));
  EXPECT_EQ(FontEngine::kDirectWrite, EngineOfTables({{kCblc, 3}}));
  EXPECT_EQ(FontEngine::kFontations, EngineOfTables({{kCbdt, 3}, {kCblc, 3}}));

  // The version of `avar` counts in a variable font, and in one whose colours
  // are of version 0.
  EXPECT_EQ(FontEngine::kDirectWrite, EngineOfTables({{kAvar, 2}}));
  EXPECT_EQ(FontEngine::kDirectWrite, EngineOfTables({{kAvar, 1}, {kFvar, 1}}));
  EXPECT_EQ(FontEngine::kFontations, EngineOfTables({{kAvar, 2}, {kFvar, 1}}));
  EXPECT_EQ(FontEngine::kFontations, EngineOfTables({{kAvar, 3}, {kFvar, 1}}));
  EXPECT_EQ(FontEngine::kFontations, EngineOfTables({{kAvar, 2}, {kColr, 0}}));

  // DirectWrite takes the colours of version 0, variable or not, and a font
  // whose version Blink does not know has no colours for it.
  EXPECT_EQ(FontEngine::kDirectWrite, EngineOfTables({{kColr, 0}, {kFvar, 1}}));
  EXPECT_EQ(FontEngine::kDirectWrite, EngineOfTables({{kColr, 2}}));
  EXPECT_EQ(FontEngine::kFontations, EngineOfTables({{kColr, 1}, {kFvar, 1}}));
}

}  // namespace mitto::fonts
