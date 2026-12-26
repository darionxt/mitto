// Feeds any file to the code that makes the font of a face that a page loads,
// and shapes text in what comes of it. The sanitizer, which each such file goes
// through first, lets a font's rules, axes, colours and bitmaps through as they
// are, so what reads them here meets any bytes.
//
// The first byte says how. Its two low bits pick the text's orientation and the
// next two its size. The next one asks for a place on a variable font's axes,
// the one after for features that fonts have off, and the next lays the text
// from right to left.
//
// Every length must be a number, and a second font of the file must give the
// same.

#include <stddef.h>
#include <stdint.h>

#include <array>
#include <cmath>
#include <string_view>
#include <utility>
#include <vector>

#include "base/check.h"
#include "base/compiler_specific.h"
#include "base/containers/span.h"
#include "base/memory/ref_counted_memory.h"
#include "base/memory/scoped_refptr.h"
#include "mitto/fonts/custom_font_data.h"
#include "mitto/fonts/font.h"
#include "mitto/fonts/font_custom_platform_data.h"
#include "mitto/fonts/font_description.h"
#include "mitto/fonts/font_orientation.h"
#include "mitto/fonts/font_platform_data.h"
#include "mitto/fonts/font_selection_types.h"
#include "mitto/fonts/font_selector.h"
#include "mitto/fonts/open_type_math.h"
#include "mitto/fonts/segmented_font_data.h"
#include "mitto/fonts/shape_result.h"
#include "mitto/fonts/simple_font_data.h"
#include "mitto/test/fonts/font_test_helpers.h"
#include "third_party/icu/source/common/unicode/udata.h"
#include "third_party/icu/source/common/unicode/utypes.h"

// Which the fuzzer links as the Page program does.
extern "C" {
extern const char mitto_icu_data[];
}

namespace {

using mitto::fonts::CustomFontData;
using mitto::fonts::Font;
using mitto::fonts::FontCustomPlatformData;
using mitto::fonts::FontDescription;
using mitto::fonts::FontOrientation;
using mitto::fonts::FontSelectionCapabilities;
using mitto::fonts::FontSelector;
using mitto::fonts::MathScriptScale;
using mitto::fonts::SegmentedFontData;
using mitto::fonts::SimpleFontData;
using mitto::fonts::TextDirection;

constexpr auto kOrientations = std::to_array<FontOrientation>(
    {FontOrientation::kHorizontal, FontOrientation::kVerticalMixed,
     FontOrientation::kVerticalRotated, FontOrientation::kVerticalUpright});
constexpr auto kSizes = std::to_array<float>({16, 9.37f, 300, 20'000});
// The characters of our test fonts, which the seeds are, and some that join.
constexpr std::u16string_view kText =
    u"Hx0 aOo fi e\u0301 \u6C34\u3001\u3002\uFF08\u6C34\uFF09\uFF0C\uFF1A "
    u"\u0627\u0644\u200D\u2764\uFE0F";

// Has the one font for every family.
class OneFontSelector final : public FontSelector {
 public:
  explicit OneFontSelector(scoped_refptr<const FontCustomPlatformData> font)
      : font_(std::move(font)) {}

  // FontSelector:
  scoped_refptr<const SegmentedFontData> GetFontData(
      const FontDescription& description,
      std::u16string_view family) override {
    auto data = base::MakeRefCounted<SegmentedFontData>();
    data->AppendFace(
        font_->GetFontData(description, FontSelectionCapabilities(),
                           base::MakeRefCounted<CustomFontData>()),
        /*range_set=*/nullptr);
    return data;
  }
  void WillUseFontData(const FontDescription& description,
                       std::u16string_view family,
                       std::u16string_view text) override {}

 private:
  ~OneFontSelector() override = default;

  const scoped_refptr<const FontCustomPlatformData> font_;
};

// What layout asks of a font, or nothing for a file that is none.
std::vector<float> Measure(uint8_t how, base::span<const uint8_t> file) {
  const scoped_refptr<const FontCustomPlatformData> made =
      FontCustomPlatformData::Create(
          base::MakeRefCounted<base::RefCountedBytes>(file));
  if (!made) {
    return {};
  }
  FontDescription description = mitto::fonts::TestFontDescription(u"Mine");
  description.orientation = kOrientations[how & 0x03];
  description.specified_size = description.computed_size =
      kSizes[(how >> 2) & 0x03];
  if (how & 0x10) {
    description.weight = 650;
    description.stretch = 80;
    description.style = 10;
    description.variation_settings = {{"GRAD", -1e30f}, {"opsz", 40}};
  }
  if (how & 0x20) {
    description.feature_settings = {{"aalt", 3}, {"dlig", 1}, {"frac", 1},
                                    {"halt", 1}, {"palt", 1}, {"smcp", 1},
                                    {"vhal", 1}, {"vpal", 1}};
  }
  const auto selector = base::MakeRefCounted<OneFontSelector>(made);
  const Font font(mitto::fonts::TestFontCache(), description, selector.get());

  const SimpleFontData& primary = font.PrimaryFont();
  const MathScriptScale scale =
      GetMathScriptScale(primary.platform_data().face())
          .value_or(MathScriptScale());
  return {
      font.Shape(kText, how & 0x40 ? TextDirection::kRtl : TextDirection::kLtr)
          .Width(),
      font.ZeroWidth(),
      font.IdeographicWidth(),
      primary.metrics().ascent,
      primary.metrics().descent,
      primary.metrics().line_spacing,
      primary.metrics().x_height,
      primary.metrics().cap_height,
      scale.script,
      scale.script_script};
}

}  // namespace

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
  [[maybe_unused]] static const bool initialized = [] {
    UErrorCode status = U_ZERO_ERROR;
    udata_setCommonData(mitto_icu_data, &status);
    CHECK(U_SUCCESS(status));
    return true;
  }();
  // SAFETY: libFuzzer says `data` holds `size` bytes.
  base::span<const uint8_t> bytes = UNSAFE_BUFFERS(base::span(data, size));
  if (bytes.empty()) {
    return 0;
  }
  const uint8_t how = bytes.take_first_elem();
  const std::vector<float> lengths = Measure(how, bytes);
  for (const float length : lengths) {
    CHECK(std::isfinite(length));
  }
  CHECK(lengths == Measure(how, bytes));
  return 0;
}
