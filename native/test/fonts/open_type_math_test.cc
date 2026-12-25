#include "mitto/fonts/open_type_math.h"

#include <hb.h>
#include <stdint.h>

#include <optional>
#include <string_view>
#include <vector>

#include "base/memory/scoped_refptr.h"
#include "mitto/fonts/font_tables.h"
#include "mitto/fonts/loaded_face.h"
#include "mitto/test/fonts/font_test_helpers.h"
#include "mitto/test/fonts/loaded_fonts.h"
#include "mitto/test/unit_test.h"

namespace mitto::fonts {

namespace {

// Our plain font with a `MATH` table that has the two percentages.
scoped_refptr<const LoadedFace> CreateMathFace(uint8_t script,
                                               uint8_t script_script) {
  // The table's version and where its constants are, of which the two are the
  // first and the others 0.
  std::vector<uint8_t> math = {0, 1, 0, 0, 0, 10, 0, 0, 0, 0};
  math.insert(math.end(), {0, script, 0, script_script});
  math.resize(10 + 214);

  const hb::unique_ptr<hb_face_t> plain = CreateLoadedFace("plain");
  const hb::unique_ptr<hb_face_t> builder(hb_face_builder_create());
  for (const char* const name :
       {"OS/2", "cmap", "head", "hhea", "hmtx", "maxp"}) {
    const hb_tag_t tag = hb_tag_from_string(name, 4);
    hb_face_builder_add_table(
        builder.get(), tag,
        hb::unique_ptr<hb_blob_t>(hb_face_reference_table(plain.get(), tag))
            .get());
  }
  hb_face_builder_add_table(builder.get(), FontTag("MATH"),
                            CreateBlob(math).get());
  const hb::unique_ptr<hb_blob_t> file(hb_face_reference_blob(builder.get()));
  return LoadedFace::Create(
      *hb::unique_ptr<hb_face_t>(hb_face_create(file.get(), 0)), {});
}

TEST(OpenTypeMathTest, ScalesOfScripts) {
  const std::optional<MathScriptScale> scale =
      GetMathScriptScale(*CreateMathFace(80, 55));
  ASSERT_TRUE(scale);
  EXPECT_EQ(scale->script, 0.8f);
  EXPECT_EQ(scale->script_script, 0.55f);
  EXPECT_FALSE(
      GetMathScriptScale(*LoadedFace::Create(*CreateLoadedFace("plain"), {})));
}

TEST(OpenTypeMathTest, OfTheMachinesFonts) {
  const auto scale_of = [](std::u16string_view family) {
    return GetMathScriptScale(
        TestFontCache()
            .GetFontData(TestFontDescription(family), family)
            ->platform_data()
            .face());
  };
  const std::optional<MathScriptScale> scale = scale_of(u"Cambria Math");
  ASSERT_TRUE(scale);
  EXPECT_EQ(scale->script, 0.73f);
  EXPECT_EQ(scale->script_script, 0.6f);
  EXPECT_FALSE(scale_of(u"Cambria"));
}

}  // namespace

}  // namespace mitto::fonts
