#include "mitto/test/fonts/test_font_selector.h"

#include <algorithm>
#include <utility>

#include "base/check.h"
#include "base/strings/strcat.h"
#include "base/strings/utf_string_conversions.h"
#include "mitto/fonts/custom_font_data.h"
#include "mitto/fonts/font_custom_platform_data.h"
#include "mitto/fonts/font_selection_types.h"
#include "mitto/test/fonts/loaded_fonts.h"

namespace mitto::fonts {

namespace {

// Of a face that is not there yet, as Blink's CSSCustomFontData.
class LoadingFontData final : public CustomFontData {
 public:
  LoadingFontData(const TestFace& face,
                  scoped_refptr<base::RefCountedData<TestNames>> loads)
      : font_(face.font),
        is_data_url_(face.is_data_url),
        loads_(std::move(loads)) {}

  // CustomFontData:
  void BeginLoadIfNeeded() const override {
    if (!IsLoading()) {
      loads_->data.push_back(font_);
    }
  }
  bool IsLoading() const override {
    return std::ranges::contains(loads_->data, font_);
  }
  bool IsLoadingFallback() const override { return true; }
  bool IsPendingDataUrl() const override { return is_data_url_; }

 private:
  ~LoadingFontData() override = default;

  const std::u16string font_;
  const bool is_data_url_;
  const scoped_refptr<base::RefCountedData<TestNames>> loads_;
};

}  // namespace

TestFontSelector::TestFontSelector(FontCache& cache)
    : cache_(cache),
      loads_(base::MakeRefCounted<base::RefCountedData<TestNames>>()) {}

TestFontSelector::~TestFontSelector() = default;

void TestFontSelector::AddFace(TestFace face) {
  faces_.push_back(std::move(face));
}

void TestFontSelector::FinishLoad(std::u16string_view font) {
  for (TestFace& face : faces_) {
    if (face.font == font) {
      face.is_loaded = true;
    }
  }
  FontFaceInvalidated(FontInvalidationReason::kFontFaceLoaded);
}

TestNames TestFontSelector::TakeAsked() {
  return std::exchange(asked_, {});
}

scoped_refptr<const SegmentedFontData> TestFontSelector::GetFontData(
    const FontDescription& description,
    std::u16string_view family) {
  asked_.emplace_back(family);
  scoped_refptr<SegmentedFontData> found;
  for (const TestFace& face : faces_) {
    if (face.family != family) {
      continue;
    }
    if (!found) {
      found = base::MakeRefCounted<SegmentedFontData>();
    }
    found->AppendFace(FontOf(description, face),
                      face.ranges.empty()
                          ? nullptr
                          : base::MakeRefCounted<UnicodeRangeSet>(face.ranges));
  }
  return found;
}

void TestFontSelector::WillUseFontData(const FontDescription& description,
                                       std::u16string_view family,
                                       std::u16string_view text) {
  announced_.push_back(base::StrCat({family, u":", text}));
}

scoped_refptr<const SimpleFontData> TestFontSelector::FontOf(
    const FontDescription& description,
    const TestFace& face) {
  if (!face.is_loaded) {
    return cache_->GetLoadingFallbackFontData(
        description, base::MakeRefCounted<LoadingFontData>(face, loads_));
  }
  const scoped_refptr<const FontCustomPlatformData> font =
      face.is_file ? CreateLoadedFont(base::UTF16ToASCII(face.font))
                   : cache_->GetLocalFont(face.font);
  CHECK(font);
  FontDescription merged = description;
  merged.MergeFontFeatureSettingsWithDescriptor(face.feature_settings);
  return font
      ->GetFontData(merged, FontSelectionCapabilities(),
                    base::MakeRefCounted<CustomFontData>())
      ->MetricsOverriddenFontData(face.metrics_override);
}

}  // namespace mitto::fonts
