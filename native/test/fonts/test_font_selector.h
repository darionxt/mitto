// The smallest selector: a page whose own faces are fonts of the Machine's.

#ifndef MITTO_TEST_FONTS_TEST_FONT_SELECTOR_H_
#define MITTO_TEST_FONTS_TEST_FONT_SELECTOR_H_

#include <string>
#include <string_view>
#include <vector>

#include "base/memory/raw_ref.h"
#include "base/memory/ref_counted.h"
#include "base/memory/scoped_refptr.h"
#include "mitto/fonts/font_cache.h"
#include "mitto/fonts/font_description.h"
#include "mitto/fonts/font_metrics_override.h"
#include "mitto/fonts/font_selector.h"
#include "mitto/fonts/segmented_font_data.h"
#include "mitto/fonts/simple_font_data.h"
#include "mitto/fonts/unicode_range_set.h"

namespace mitto::fonts {

using TestNames = std::vector<std::u16string>;

struct TestFace {
  std::u16string family;
  // The name by which `local()` finds the font of the Machine's, or that of
  // one of loaded_fonts.h if `is_file`.
  std::u16string font;
  bool is_file = false;
  // None for every character.
  std::vector<UnicodeRange> ranges = {};
  bool is_loaded = true;
  bool is_data_url = false;
  FontMetricsOverride metrics_override = {};
  std::vector<FontSetting<int>> feature_settings = {};
};

class TestFontSelector final : public FontSelector {
 public:
  // `cache`, which outlives the selector, has the Machine's fonts.
  explicit TestFontSelector(FontCache& cache);

  // Adds a face that text tries after the ones that its family has.
  void AddFace(TestFace face);
  // Ends the loads of the faces that are the font.
  void FinishLoad(std::u16string_view font);
  void Invalidate(FontInvalidationReason reason) {
    FontFaceInvalidated(reason);
  }

  // The families that fonts have asked for since the last call.
  TestNames TakeAsked();
  // The fonts whose loads have begun, in order.
  const TestNames& loads() const { return loads_->data; }
  // The families that text was announced for, each with a colon and the text.
  const TestNames& announced() const { return announced_; }

  // FontSelector:
  scoped_refptr<const SegmentedFontData> GetFontData(
      const FontDescription& description,
      std::u16string_view family) override;
  void WillUseFontData(const FontDescription& description,
                       std::u16string_view family,
                       std::u16string_view text) override;

 private:
  ~TestFontSelector() override;

  scoped_refptr<const SimpleFontData> FontOf(const FontDescription& description,
                                             const TestFace& face);

  const raw_ref<FontCache> cache_;
  std::vector<TestFace> faces_;
  TestNames asked_;
  TestNames announced_;
  // The fonts of loading faces share it, some of which outlive this.
  const scoped_refptr<base::RefCountedData<TestNames>> loads_;
};

}  // namespace mitto::fonts

#endif  // MITTO_TEST_FONTS_TEST_FONT_SELECTOR_H_
