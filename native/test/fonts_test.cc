// Copyright 2015 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Checks the Page's fonts against what Chrome made of them on Windows 10 and on
// Windows 11, each of which has a file of cases:
//
//   fonts_test native/test/fonts/windows_11.json
//
// tools/fonts/expected.py describes the files. The program prints the first
// cases of each kind that differ, with what it expected and what it got, and
// how many there are, and exits with an error if they are not as many as
// `kKnownGaps` says.
//
// It also runs Blink's tests of line breaks and of shaped text, which go by no
// file and which the folders text and fonts beside this hold.
//
// With `--fonts=FOLDER` it shapes text by the font files of that folder, as for
// a caller who has copies of Windows' own (docs/runtime.md). Then fewer cases
// may differ than are known to, and none that does not without the files.
//
// Upstream: third_party/blink/renderer/platform/fonts/shaping/run_segmenter_test.cc

#include <math.h>
#include <stdio.h>

#include <algorithm>
#include <functional>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "base/command_line.h"
#include "base/compiler_specific.h"
#include "base/containers/fixed_flat_map.h"
#include "base/containers/span.h"
#include "base/containers/to_vector.h"
#include "base/files/file.h"
#include "base/files/file_path.h"
#include "base/files/file_util.h"
#include "base/files/scoped_temp_dir.h"
#include "base/functional/bind.h"
#include "base/functional/function_ref.h"
#include "base/json/json_reader.h"
#include "base/memory/raw_ref.h"
#include "base/numerics/safe_conversions.h"
#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/string_util.h"
#include "base/strings/stringprintf.h"
#include "base/strings/utf_string_conversion_utils.h"
#include "base/strings/utf_string_conversions.h"
#include "base/values.h"
#include "build/build_config.h"
#include "mitto/fonts/copied_face.h"
#include "mitto/fonts/font.h"
#include "mitto/fonts/font_cache.h"
#include "mitto/fonts/font_copies.h"
#include "mitto/fonts/font_custom_platform_data.h"
#include "mitto/fonts/font_description.h"
#include "mitto/fonts/font_files.h"
#include "mitto/fonts/font_platform_data.h"
#include "mitto/fonts/font_selection_types.h"
#include "mitto/fonts/font_table.h"
#include "mitto/fonts/harfbuzz_face.h"
#include "mitto/fonts/harfbuzz_shaper.h"
#include "mitto/fonts/layout_locale.h"
#include "mitto/fonts/machine_face.h"
#include "mitto/fonts/open_type_vertical_data.h"
#include "mitto/fonts/run_segmenter.h"
#include "mitto/fonts/shape_result.h"
#include "mitto/fonts/shape_result_spacing.h"
#include "mitto/test/unit_test.h"
#include "third_party/icu/source/common/unicode/ubidi.h"
#include "third_party/icu/source/common/unicode/udata.h"

#if BUILDFLAG(IS_POSIX)
#include <sys/stat.h>
#include <unistd.h>
#elif BUILDFLAG(IS_WIN)
#include <windows.h>
#endif

// ICU's data, as the Page program holds it. See native/page/BUILD.gn.
extern "C" {
extern const char mitto_icu_data[];
}

// The test font of our own, as tools/fonts/sample.py makes it: its numbers as
// one table, and the file itself.
extern "C" {
extern const uint8_t mitto_fonts_sample[];
extern const uint64_t mitto_fonts_sample_size;
extern const uint8_t mitto_fonts_sample_file[];
extern const uint64_t mitto_fonts_sample_file_size;
}

namespace mitto::fonts {
namespace {

// How many cases of a kind are printed, if `--all` does not ask for all.
constexpr int kPrinted = 10;
constexpr char kPrintAll[] = "all";

// The folder of the caller's font files.
constexpr char kFonts[] = "fonts";

// probe.js's device sizes are this much larger, so that no scale makes them
// smaller than they say.
constexpr double kDeviceSizeMargin = 0.004;

// `ex` is measured as a hundred of them, each side to 1/64 px.
constexpr double kExTolerance = 0.02;

// What measure.html measures a line with.
constexpr std::u16string_view kMeasuredLine = u"Hxg";

// An emoji that the font of emoji draws as one glyph.
constexpr std::u16string_view kOneEmoji = u"\U0001F600";

// The Windows whose cases are checked, as the file says.
WindowsVersion g_windows = WindowsVersion::k11;

// How many cases differ on each Windows.
struct Gaps {
  int Count() const {
    return g_windows == WindowsVersion::k10 ? windows_10 : windows_11;
  }

  int windows_10 = 0;
  int windows_11 = 0;
};

// How many cases of a kind differ for reasons that docs/runtime.md gives with
// the Known Gaps of text. Those of a text's widths and heights are at each
// scale.
constexpr auto kKnownGaps = base::MakeFixedFlatMap<std::string_view, Gaps>({
    // Segoe Script.
    {"widths of text 0", {17, 17}},
    {"widths of text 1", {17, 17}},
    {"widths of text 2", {17, 17}},
    {"widths of text 3", {17, 17}},
    {"widths of text 4", {17, 17}},
    // Segoe Script and Gabriola.
    {"widths of text 6", {34, 34}},
    // Mongolian Baiti of Windows 11.
    {"widths of text 7", {0, 17}},
    // Arabic in Calibri and Calibri Light.
    {"widths of text 9", {26, 26}},
    // Devanagari in every family.
    {"widths of text 12", {2312, 2278}},
    // The same families' heights in vertical lines, where letters that lie on
    // their side are measured as in horizontal ones.
    {"heights of text 0", {18, 18}},
    {"heights of text 1", {18, 18}},
    {"heights of text 2", {18, 18}},
    {"heights of text 3", {18, 18}},
    {"heights of text 4", {18, 18}},
    {"heights of text 6", {36, 36}},
    {"heights of text 7", {0, 1}},
    {"heights of text 9", {28, 28}},
    {"heights of text 12", {4760, 4690}},
    // An emoji that the font draws as several glyphs, which is one too few, in
    // every family but Segoe UI Symbol, which has glyphs of its own for the
    // text.
    {"heights of text 5", {4590, 4522}},
    // Devanagari, and what differs above, in each family at one size. At the
    // larger one Windows 11's "Segoe UI Variable Small" differs too.
    {"widths with letter-spacing: 1.5px at 16 px", {138, 138}},
    {"widths with letter-spacing: 1.5px at 72 px", {138, 140}},
    {"widths with letter-spacing: -0.7px at 16 px", {138, 138}},
    {"widths with letter-spacing: -0.7px at 72 px", {138, 140}},
    {"widths with word-spacing: 3.3px at 16 px", {145, 146}},
    {"widths with word-spacing: 3.3px at 72 px", {145, 147}},
    {"widths with font-kerning: none at 16 px", {143, 143}},
    {"widths with font-kerning: none at 72 px", {143, 143}},
    {"widths with font-variant-ligatures: none at 16 px", {138, 138}},
    {"widths with font-variant-ligatures: none at 72 px", {138, 140}},
    {"widths with text-rendering: optimizeSpeed at 16 px", {138, 138}},
    {"widths with text-rendering: optimizeSpeed at 72 px", {138, 140}},
    // The same with a font's features turned off or on, which only Windows 11's
    // Chrome was asked for, in the families that a Machine claims.
    {"widths with font-feature-settings: normal at 16 px", {0, 96}},
    {"widths with font-feature-settings: normal at 72 px", {0, 98}},
    {"widths with font-feature-settings: \"kern\" 0 at 16 px", {0, 94}},
    {"widths with font-feature-settings: \"kern\" 0 at 72 px", {0, 94}},
    {"widths with font-feature-settings: \"liga\" 0 at 16 px", {0, 96}},
    {"widths with font-feature-settings: \"liga\" 0 at 72 px", {0, 98}},
    {"widths with font-feature-settings: \"calt\" 0 at 16 px", {0, 89}},
    {"widths with font-feature-settings: \"calt\" 0 at 72 px", {0, 91}},
    {"widths with font-feature-settings: \"halt\" at 16 px", {0, 96}},
    {"widths with font-feature-settings: \"halt\" at 72 px", {0, 98}},
    {"widths with font-feature-settings: \"hwid\" at 16 px", {0, 96}},
    {"widths with font-feature-settings: \"hwid\" at 72 px", {0, 98}},
    // Letters without a joined form among Unicode's characters, but for 72.
    {"joined letters of Arial 400", {220, 220}},
    {"joined letters of Arial 700", {215, 215}},
    {"joined letters of Calibri 400", {339, 339}},
    {"joined letters of Calibri 700", {339, 339}},
    {"joined letters of Calibri Light 300", {339, 339}},
    {"joined letters of Microsoft Sans Serif 400", {174, 174}},
    {"joined letters of Segoe UI 400", {181, 181}},
    {"joined letters of Segoe UI 700", {181, 181}},
    {"joined letters of Segoe UI Light 300", {281, 281}},
    {"joined letters of Segoe UI Semilight 350", {223, 223}},
    {"joined letters of Segoe UI Semibold 600", {180, 180}},
    {"joined letters of Tahoma 400", {323, 323}},
    {"joined letters of Tahoma 700", {321, 321}},
    {"joined letters of Times New Roman 400", {223, 223}},
    {"joined letters of Times New Roman 700", {218, 218}},
});

// The kinds of cases that were compared.
using Kinds = std::set<std::string, std::less<>>;

// The texts of the cases that are named here.
constexpr size_t kEmojiText = 5;
constexpr size_t kAscii = 6;
constexpr size_t kJapanese = 7;
constexpr size_t kArabic = 9;
constexpr size_t kDevanagari = 12;
constexpr size_t kFullWidth = 13;

// Whether lengths of a text in a family are among the known gaps.
bool MayDiffer(std::string_view family, size_t text) {
  return text == kDevanagari ||
         (family == "Segoe Script" && (text < 5 || text == kAscii)) ||
         (family == "Gabriola" && text == kAscii) ||
         (family == "Mongolian Baiti" &&
          (text == kJapanese || text == kFullWidth) &&
          g_windows == WindowsVersion::k11) ||
         ((family == "Calibri" || family == "Calibri Light") &&
          text == kArabic);
}

// Whether they are with a property's value, at a size.
bool MayDifferWith(std::string_view property,
                   std::string_view value,
                   double size,
                   std::string_view family,
                   size_t text) {
  const bool has_kerning = property != "font-kerning" && value != "\"kern\" 0";
  if (g_windows == WindowsVersion::k11 && family == "Segoe UI Variable Small" &&
      (text == 2 || text == 3)) {
    return has_kerning &&
           (size == 72 || (property == "word-spacing" && text == 3));
  }
  if (text != kDevanagari) {
    if (family == "Segoe Script" || family == "Gabriola") {
      // The others turn off the rules that the numbers lack.
      return MayDiffer(family, text) &&
             (property == "word-spacing" || property == "font-kerning" ||
              (property == "font-feature-settings" && value != "\"calt\" 0"));
    }
    if (text == kArabic && !has_kerning) {
      return false;
    }
  }
  return MayDiffer(family, text);
}

class Results {
 public:
  // `where` tells the cases apart from others of their kind.
  explicit Results(std::string_view kind, std::string_view where = "")
      : kind_(kind), name_(base::StrCat({kind, where})) {}

  // Counts a case, and says what differs if `expected` is not `got`. Only a
  // case that `may_differ` is one of `kKnownGaps`.
  template <typename T>
  void Check(std::string_view name,
             const T& expected,
             const T& got,
             bool may_differ = false) {
    ++cases_;
    if (expected == got) {
      return;
    }
    const bool is_surprise = !may_differ && ++surprises_ <= kPrinted;
    if (++failures_ <= kPrinted || is_surprise || prints_all_) {
      fprintf(stderr, "%s of %s: expected %s, got %s\n", name_.c_str(),
              std::string(name).c_str(), ToString(expected).c_str(),
              ToString(got).c_str());
    }
  }

  // Prints the counts. True if as many cases differed as are known to, or no
  // more than that with the font files.
  bool Report() const {
    const auto known = kKnownGaps.find(kind_);
    const int expected = known == kKnownGaps.end() ? 0 : known->second.Count();
    printf("%s: %d of %d as Chrome\n", name_.c_str(), cases_ - failures_,
           cases_);
    const bool is_expected =
        has_files_ ? failures_ <= expected : failures_ == expected;
    if (!is_expected) {
      fprintf(stderr, "%s: %d differ, and %d are known to\n", name_.c_str(),
              failures_, expected);
    }
    if (expected && surprises_) {
      fprintf(stderr, "%s: %d of them are none of those\n", name_.c_str(),
              surprises_);
    }
    return cases_ && is_expected && surprises_ == 0;
  }

 private:
  static std::string ToString(const std::string& value) { return value; }
  static std::string ToString(double value) {
    return base::NumberToString(value);
  }

  const std::string kind_;
  const std::string name_;
  const bool prints_all_ =
      base::CommandLine::ForCurrentProcess()->HasSwitch(kPrintAll);
  const bool has_files_ =
      base::CommandLine::ForCurrentProcess()->HasSwitch(kFonts);
  int cases_ = 0;
  int failures_ = 0;
  // Of the failures, those that are not known.
  int surprises_ = 0;
};

// What `font-style` asks for, such as "oblique 20deg".
float SlopeOf(std::string_view style) {
  if (style == "normal") {
    return kNormalSlopeValue;
  }
  const std::optional<std::string_view> angle =
      base::RemovePrefix(style, "oblique ");
  double degrees = kItalicSlopeValue;
  CHECK(!angle || base::StringToDouble(
                      base::RemoveSuffix(*angle, "deg").value(), &degrees));
  return static_cast<float>(degrees);
}

// The style of an element whose `font-family` is `family`, or the page's
// default if that is null.
FontDescription Describe(const base::Value& family,
                         double size,
                         double weight,
                         const base::Value& style) {
  using GenericFamily = FontDescription::GenericFamily;
  static constexpr auto kGenericFamilies =
      base::MakeFixedFlatMap<std::string_view, GenericFamily>({
          {"serif", GenericFamily::kSerif},
          {"sans-serif", GenericFamily::kSansSerif},
          {"monospace", GenericFamily::kMonospace},
          {"cursive", GenericFamily::kCursive},
          {"fantasy", GenericFamily::kFantasy},
          {"math", GenericFamily::kNone},
          {"emoji", GenericFamily::kNone},
          {"ui-serif", GenericFamily::kNone},
          {"ui-sans-serif", GenericFamily::kNone},
          {"ui-monospace", GenericFamily::kNone},
          {"ui-rounded", GenericFamily::kNone},
      });
  FontDescription description;
  description.computed_size = static_cast<float>(size);
  description.weight = static_cast<float>(weight);
  description.style = SlopeOf(style.GetString());
  if (family.is_none()) {
    description.generic_family = GenericFamily::kStandard;
    return description;
  }
  const auto generic = kGenericFamilies.find(family.GetString());
  const bool is_generic = generic != kGenericFamilies.end();
  description.families.push_back(
      {base::UTF8ToUTF16(family.GetString()), is_generic});
  if (is_generic) {
    description.generic_family = generic->second;
  }
  return description;
}

// The direction that a browser reads `text` in, if all of it reads in one.
TextDirection DirectionOf(std::u16string_view text) {
  return ubidi_getBaseDirection(
             text.data(), base::checked_cast<int32_t>(text.size())) == UBIDI_RTL
             ? TextDirection::kRtl
             : TextDirection::kLtr;
}

std::string NameOf(const base::Value& family) {
  return family.is_none() ? "the default font" : family.GetString();
}

std::string PostScriptNameOf(const SimpleFontData& font) {
  const MachineFace* const face = font.platform_data().face().AsMachineFace();
  return face ? std::string(face->table().Text(face->numbers().postscript))
              : "a loaded font";
}

// The fonts that a text is measured with, and those without the caller's files,
// which are the same ones if it gave none.
struct Caches {
  // Whether a case that is known to differ may do so: not if its width was
  // Chrome's before the files. `measure` gives the width with a cache.
  bool MayDiffer(double expected,
                 base::FunctionRef<double(FontCache&)> measure) const {
    return with_files == by_numbers || measure(*by_numbers) != expected;
  }

  const raw_ref<FontCache> with_files;
  const raw_ref<FontCache> by_numbers;
};

// How the text of a vertical line stands with a value of `text-orientation`.
FontOrientation OrientationOf(std::string_view text_orientation) {
  if (text_orientation == "upright") {
    return FontOrientation::kVerticalUpright;
  }
  if (text_orientation == "mixed") {
    return FontOrientation::kVerticalMixed;
  }
  CHECK_EQ(text_orientation, "sideways");
  return FontOrientation::kVerticalRotated;
}

// How long layout makes a text along its line. It cuts text of mixed
// orientation before it gives it to the shaper, whatever its characters.
double LengthOf(FontCache& cache,
                const FontDescription& description,
                std::u16string_view text) {
  const Font font(cache, description);
  const TextDirection direction = DirectionOf(text);
  if (description.orientation != FontOrientation::kVerticalMixed) {
    return font.Shape(text, direction).SnappedWidth();
  }
  const std::vector<RunSegmenter::Range> segments =
      RunSegmenter::Segment(text, description.orientation);
  return HarfBuzzShaper(cache, text, segments)
      .Shape(font, direction, 0, base::checked_cast<uint32_t>(text.size()))
      .SnappedWidth();
}

// The lengths of texts along their lines, which `root` has as `name`: "widths",
// or the "heights" of vertical lines, whose cases say how the text stands and
// whose "rows" say which of the heights a family has.
bool CheckLengths(const Caches& caches,
                  const base::DictValue& root,
                  std::string_view name,
                  Kinds& compared) {
  const base::ListValue& families = *root.FindList("families");
  const base::ListValue& texts = *root.FindList("texts");
  const base::ListValue& cases = *root.FindList("cases");
  const base::ListValue& lengths = *root.FindList(name);
  const base::ListValue* const rows = root.FindList("rows");
  const bool is_vertical = name == "heights";
  bool passed = true;
  for (size_t i = 0; i < texts.size(); ++i) {
    const std::u16string text = base::UTF8ToUTF16(texts[i].GetString());
    const std::string kind =
        base::StrCat({name, " of text ", base::NumberToString(i)});
    compared.insert(kind);
    std::map<double, Results> by_scale;
    for (size_t j = 0; j < families.size(); ++j) {
      const size_t row =
          rows ? base::checked_cast<size_t>((*rows)[j].GetInt()) : j;
      for (size_t k = 0; k < cases.size(); ++k) {
        const base::ListValue& each = cases[k].GetList();
        const float scale = static_cast<float>(each[0].GetDouble());
        Results& results =
            by_scale
                .try_emplace(each[0].GetDouble(), kind,
                             base::StrCat({" at the scale ",
                                           base::NumberToString(scale)}))
                .first->second;
        const double size = each[2].GetBool()
                                ? (each[1].GetDouble() + kDeviceSizeMargin) /
                                      each[0].GetDouble()
                                : each[1].GetDouble();
        FontDescription description =
            Describe(families[j], size, each[3].GetDouble(), each[4]);
        description.computed_size *= scale;
        if (is_vertical) {
          description.orientation = OrientationOf(each[5].GetString());
        }
        const double expected =
            lengths[row].GetList()[i].GetList()[k].GetDouble();
        const auto measure = [&](FontCache& cache) {
          return LengthOf(cache, description, text) * 64.0;
        };
        const double length = measure(*caches.with_files);
        // One of the emoji has a glyph more in Chrome, as tall as any emoji.
        const bool lacks_glyph =
            is_vertical && i == kEmojiText &&
            expected - length ==
                LengthOf(*caches.with_files, description, kOneEmoji) * 64.0;
        results.Check(base::StrCat({NameOf(families[j]), ", case ",
                                    base::NumberToString(k)}),
                      expected, length,
                      (lacks_glyph || MayDiffer(NameOf(families[j]), i)) &&
                          caches.MayDiffer(expected, measure));
      }
    }
    for (const auto& [scale, results] : by_scale) {
      passed &= results.Report();
    }
  }
  return passed;
}

// Gives a style the setting of a property of CSS.
void SetProperty(std::string_view name,
                 std::string_view value,
                 FontDescription& description) {
  using LigaturesState = FontDescription::LigaturesState;
  const auto pixels = [value] {
    double number = 0;
    CHECK(
        base::StringToDouble(base::RemoveSuffix(value, "px").value(), &number));
    return static_cast<float>(number);
  };
  if (name == "letter-spacing") {
    description.letter_spacing = pixels();
  } else if (name == "word-spacing") {
    description.word_spacing = pixels();
  } else if (name == "font-kerning") {
    CHECK_EQ(value, "none");
    description.kerning = FontDescription::Kerning::kNone;
  } else if (name == "font-variant-ligatures") {
    CHECK_EQ(value, "none");
    description.common_ligatures = LigaturesState::kDisabled;
    description.contextual_ligatures = LigaturesState::kDisabled;
  } else if (name == "font-feature-settings") {
    // One feature that is on, or off by a 0 after it, or none.
    if (value != "normal") {
      CHECK_EQ(value.front(), '"');
      description.feature_settings = {{.tag = std::string(value.substr(1u, 4u)),
                                       .value = value.ends_with(" 0") ? 0 : 1}};
    }
  } else {
    CHECK_EQ(name, "text-rendering");
    CHECK_EQ(value, "optimizeSpeed");
    description.optimizes_speed = true;
  }
}

// Text with spacing, and with its kerning, its ligatures or a font's features
// off or on.
bool CheckSettings(const Caches& caches,
                   const base::DictValue& root,
                   Kinds& compared) {
  const base::ListValue& families = *root.FindList("families");
  const base::ListValue& texts = *root.FindList("texts");
  const base::ListValue& widths = *root.FindList("widths");
  const base::ListValue& cases = *root.FindList("cases");
  bool passed = true;
  for (size_t i = 0; i < cases.size(); ++i) {
    const base::ListValue& each = cases[i].GetList();
    const std::string& property = each[0].GetString();
    const std::string& value = each[1].GetString();
    const double size = each[2].GetDouble();
    const std::string kind =
        base::StrCat({"widths with ", property, ": ", value, " at ",
                      base::NumberToString(size), " px"});
    compared.insert(kind);
    Results results(kind);
    for (size_t j = 0; j < families.size(); ++j) {
      FontDescription description = Describe(
          families[j], size, kNormalWeightValue, base::Value("normal"));
      SetProperty(property, value, description);
      for (size_t k = 0; k < texts.size(); ++k) {
        const std::u16string text = base::UTF8ToUTF16(texts[k].GetString());
        const double expected = widths[j].GetList()[k].GetList()[i].GetDouble();
        const auto measure = [&](FontCache& cache) {
          ShapeResult result =
              Font(cache, description).Shape(text, DirectionOf(text));
          // measure.html keeps white space.
          result.ApplySpacing(
              ShapeResultSpacing(text, description,
                                 /*allow_word_spacing_anywhere=*/true));
          return result.SnappedWidth() * 64.0;
        };
        results.Check(
            base::StrCat(
                {NameOf(families[j]), ", text ", base::NumberToString(k)}),
            expected, measure(*caches.with_files),
            MayDifferWith(property, value, size, NameOf(families[j]), k) &&
                caches.MayDiffer(expected, measure));
      }
    }
    passed &= results.Report();
  }
  return passed;
}

// Arabic's letters as they join, in each face that has them.
bool CheckJoined(const Caches& caches,
                 const base::DictValue& root,
                 Kinds& compared) {
  const base::ListValue& texts = *root.FindList("texts");
  bool passed = true;
  for (const base::Value& face : *root.FindList("faces")) {
    const base::ListValue& each = face.GetList();
    const FontDescription description = Describe(
        each[0], *root.FindDouble("size"), each[1].GetDouble(), each[2]);
    const base::ListValue& widths = each[3].GetList();
    const std::string kind =
        base::StrCat({"joined letters of ", NameOf(each[0]), " ",
                      base::NumberToString(each[1].GetDouble())});
    compared.insert(kind);
    Results results(kind);
    for (size_t i = 0; i < texts.size(); ++i) {
      if (widths[i].is_none()) {
        continue;
      }
      const std::string& text = texts[i].GetString();
      const double expected = widths[i].GetDouble();
      const auto measure = [&](FontCache& cache) {
        return static_cast<double>(
            Font(cache, description)
                .Shape(base::UTF8ToUTF16(text), TextDirection::kRtl)
                .SnappedWidth());
      };
      results.Check(text, expected, measure(*caches.with_files),
                    caches.MayDiffer(expected, measure));
    }
    passed &= results.Report();
  }
  return passed;
}

// What a line holds above and below its baseline.
struct LineBox {
  double ascent = 0;
  double descent = 0;
};

// The line that layout makes of `text` with `line-height: normal`, as Blink's
// InlineBoxState does: as high as the first font's, and those of the text.
LineBox MeasureLine(const Font& font, std::u16string_view text) {
  LineBox box;
  const auto unite = [&box](const FontMetrics& metrics) {
    const double height = metrics.ascent + metrics.descent;
    const double leading = floor((metrics.line_spacing - height) / 2);
    box.ascent = std::max(box.ascent, metrics.ascent + leading);
    box.descent =
        std::max(box.descent, metrics.line_spacing - metrics.ascent - leading);
  };
  unite(font.PrimaryFont().metrics());
  for (const ShapedRun& run : font.Shape(text).runs()) {
    unite(run.font->metrics());
  }
  return box;
}

bool CheckMetrics(FontCache& cache, const base::ListValue& cases) {
  Results ex("ex"), ch("ch"), ic("ic"), line("line heights"),
      baseline("baselines");
  for (const base::Value& value : cases) {
    const base::ListValue& each = value.GetList();
    const double size = each[1].GetDouble();
    const Font font(cache,
                    Describe(each[0], size, each[2].GetDouble(), each[3]));
    const std::string name = base::StrCat(
        {NameOf(each[0]), " at ", base::NumberToString(size), " px, ",
         base::NumberToString(each[2].GetDouble()), " ", each[3].GetString()});
    const FontMetrics& metrics = font.PrimaryFont().metrics();
    const auto check_hundred = [&name](Results& results, double expected,
                                       double got) {
      // A value that is near enough counts as the one that was measured.
      results.Check(name, expected,
                    fabs(expected - got * 100) < 100 * kExTolerance
                        ? expected
                        : got * 100);
    };
    check_hundred(ex, each[4].GetDouble(), metrics.x_height);
    check_hundred(ch, each[5].GetDouble(), font.ZeroWidth());
    check_hundred(ic, each[6].GetDouble(), font.IdeographicWidth());
    const LineBox box = MeasureLine(font, kMeasuredLine);
    line.Check(name, each[7].GetDouble(), box.ascent + box.descent);
    baseline.Check(name, each[8].GetDouble(), box.ascent);
  }
  bool passed = true;
  for (const Results* results : {&ex, &ch, &ic, &line, &baseline}) {
    passed &= results->Report();
  }
  return passed;
}

bool CheckFaces(FontCache& cache, const base::DictValue& root) {
  Results results("faces");
  const base::ListValue& names = *root.FindList("names");
  const base::ListValue& cases = *root.FindList("cases");
  const base::ListValue& families = *root.FindList("families");
  const base::ListValue& faces = *root.FindList("faces");
  for (size_t i = 0; i < families.size(); ++i) {
    for (size_t j = 0; j < cases.size(); ++j) {
      const base::Value& face = faces[i].GetList()[j];
      if (face.is_none()) {
        continue;
      }
      // What stands after the family's name, the weight, style and stretch.
      const base::ListValue& each = cases[j].GetList();
      const std::string& suffix = each[0].GetString();
      FontDescription description = Describe(
          suffix.empty()
              ? families[i].Clone()
              : base::Value(base::StrCat({families[i].GetString(), suffix})),
          100, each[1].GetDouble(), each[2]);
      description.stretch = static_cast<float>(each[3].GetDouble());
      const Font font(cache, description);
      results.Check(
          base::StrCat({NameOf(families[i]), suffix, ", ",
                        base::NumberToString(each[1].GetDouble()), " ",
                        each[2].GetString(), " ",
                        base::NumberToString(each[3].GetDouble()), "%"}),
          names[static_cast<size_t>(face.GetInt())].GetString(),
          PostScriptNameOf(font.PrimaryFont()));
    }
  }
  return results.Report();
}

// The names that fonts have in other languages, in CSS and in `local()`.
bool CheckNames(FontCache& cache, const base::DictValue& root) {
  Results families("families' names");
  for (const base::Value& value : *root.FindList("families")) {
    const base::ListValue& each = value.GetList();
    const Font font(cache, Describe(each[0], 100, each[1].GetDouble(),
                                    base::Value("normal")));
    families.Check(each[0].GetString(), each[2].GetString(),
                   PostScriptNameOf(font.PrimaryFont()));
  }
  Results local("local() names");
  const FontDescription description =
      Describe(base::Value(), 100, kNormalWeightValue, base::Value("normal"));
  for (const base::Value& value : *root.FindList("local")) {
    const base::ListValue& each = value.GetList();
    const scoped_refptr<const FontCustomPlatformData> font =
        cache.GetLocalFont(base::UTF8ToUTF16(each[0].GetString()));
    local.Check(each[0].GetString(), each[1].GetString(),
                font ? PostScriptNameOf(*font->GetFontData(
                           description, FontSelectionCapabilities()))
                     : std::string("no font"));
  }
  const bool passed = families.Report();
  return local.Report() && passed;
}

// Characters that no font has.
bool CheckMissing(FontCache& cache, const base::DictValue& root) {
  Results results("missing glyphs");
  const base::ListValue& characters = *root.FindList("characters");
  for (const base::Value& value : *root.FindList("widths")) {
    const base::ListValue& each = value.GetList();
    const Font font(
        cache, Describe(each[0], *root.FindDouble("size"), each[1].GetDouble(),
                        base::Value("normal")));
    for (size_t i = 0; i < characters.size(); ++i) {
      std::u16string text;
      base::WriteUnicodeCharacter(characters[i].GetInt(), &text);
      results.Check(base::StrCat({NameOf(each[0]), ", ",
                                  base::NumberToString(each[1].GetDouble()),
                                  ", character ", base::NumberToString(i)}),
                    each[2 + i].GetDouble(),
                    static_cast<double>(font.Shape(text).SnappedWidth()));
    }
  }
  return results.Report();
}

bool CheckEmoji(FontCache& cache, const base::DictValue& root) {
  Results results("emoji");
  const Font font(cache, Describe(base::Value(), *root.FindDouble("size"),
                                  kNormalWeightValue, base::Value("normal")));
  for (const base::Value& value : *root.FindList("widths")) {
    const base::ListValue& each = value.GetList();
    const std::string& sequence = each[0].GetString();
    results.Check(sequence, each[1].GetDouble(),
                  static_cast<double>(
                      font.Shape(base::UTF8ToUTF16(sequence)).SnappedWidth()));
  }
  return results.Report();
}

bool CheckFallback(FontCache& cache, const base::ListValue& languages) {
  Results results("fallback fonts");
  for (const base::Value& entry : languages) {
    const base::Value& language = entry.GetList()[0];
    FontDescription description =
        Describe(base::Value(), 16, kNormalWeightValue, base::Value("normal"));
    if (!language.is_none()) {
      description.locale = LayoutLocale(language.GetString());
    }
    const Font font(cache, description);
    for (const base::Value& value : entry.GetList()[1].GetList()) {
      const base::ListValue& each = value.GetList();
      for (int character = each[0].GetInt(); character <= each[1].GetInt();
           ++character) {
        std::u16string text;
        base::WriteUnicodeCharacter(character, &text);
        results.Check(
            base::StrCat(
                {base::StringPrintf("U+%04X", character), " in ",
                 language.is_none() ? "no language" : language.GetString()}),
            each[2].GetString(),
            PostScriptNameOf(*font.Shape(text).runs().front().font));
      }
    }
  }
  return results.Report();
}

// Each glyph's number and advance, after its font where that changes.
std::string GlyphsOf(const ShapeResult& result) {
  std::string glyphs;
  const SimpleFontData* font = nullptr;
  for (const ShapedRun& run : result.runs()) {
    if (run.font.get() != font) {
      font = run.font.get();
      base::StrAppend(&glyphs, {" ", PostScriptNameOf(*font)});
    }
    for (const ShapedGlyph& glyph : run.glyphs) {
      base::StringAppendF(&glyphs, " %u:%d", uint32_t{glyph.glyph},
                          glyph.advance);
    }
  }
  return glyphs;
}

// Checks what a line breaker and a caret ask of shaped text, which Chrome's
// answers are not recorded of, against the text's glyphs: that a part between
// two safe places to break is the same as that part shaped by itself, and that
// places and offsets lead to each other.
bool CheckShapes(FontCache& cache, const base::DictValue& root) {
  Results cuts("cuts"), joins("joined parts"), ends("widths of all glyphs"),
      places("places of characters"), carets("carets");
  const base::ListValue& texts = *root.FindList("texts");
  for (const base::Value& family : *root.FindList("families")) {
    const Font font(
        cache, Describe(family, 16, kNormalWeightValue, base::Value("normal")));
    for (size_t i = 0; i < texts.size(); ++i) {
      const std::u16string text = base::UTF8ToUTF16(texts[i].GetString());
      const uint32_t length = base::checked_cast<uint32_t>(text.size());
      const TextDirection direction = DirectionOf(text);
      const HarfBuzzShaper shaper(cache, text);
      const ShapeResult whole = shaper.Shape(font, direction, 0, length);
      const auto name = [&](uint32_t offset) {
        return base::StrCat({NameOf(family), ", text ", base::NumberToString(i),
                             ", offset ", base::NumberToString(offset)});
      };

      whole.EnsurePositionData();
      ends.Check(name(0), static_cast<double>(whole.SnappedWidth()) * 64,
                 static_cast<double>(whole.CachedWidth(0, length)));
      ShapeResult joined(0, 0, direction);
      int32_t last_place = 0;
      for (uint32_t offset = 0; offset < length;) {
        const uint32_t end = whole.NextSafeToBreakOffset(offset + 1);
        // A part by itself may go to other fonts than beside the text whose
        // first character asked for one, as in Blink.
        const ShapeResult part = shaper.Shape(font, direction, offset, end);
        const ShapeResult cut = whole.SubRange(offset, end);
        if (std::ranges::equal(part.runs(), cut.runs(), {}, &ShapedRun::font,
                               &ShapedRun::font)) {
          cuts.Check(name(offset), GlyphsOf(part), GlyphsOf(cut));
        }
        for (uint32_t inner = offset; inner < end; ++inner) {
          cuts.Check(name(inner), static_cast<double>(offset),
                     static_cast<double>(
                         whole.CachedPreviousSafeToBreakOffset(inner)));
        }
        whole.CopyRange(offset, end, joined);

        // The left edge of a left-to-right part, and the right one of another.
        const int32_t place = whole.CachedPositionForOffset(offset);
        places.Check(name(offset), true,
                     offset == 0 || (whole.IsLtr() ? place >= last_place
                                                   : place <= last_place));
        // One way adds floats, and may come out just beside a whole unit.
        const double position =
            static_cast<double>(whole.PositionForOffset(offset)) * 64;
        places.Check(name(offset), true,
                     place - position > -0.01 && place - position < 1.01);
        last_place = place;
        // A part without a width has the place of the one after it.
        if (whole.CachedWidth(offset, end) > 1) {
          const float x =
              (static_cast<float>(place) + (whole.IsLtr() ? 1.0f : -1.0f)) / 64;
          carets.Check(
              name(offset), static_cast<double>(offset),
              static_cast<double>(whole.CaretOffsetForHitTest(x, text)));
        }
        offset = end;
      }
      // A part of right-to-left text is only joined to the one run before it,
      // as in Blink.
      joins.Check(name(0), GlyphsOf(whole), GlyphsOf(joined));
      joins.Check(name(length), static_cast<double>(length),
                  static_cast<double>(joined.NumCharacters()));
      // Joining may merge two runs of one font.
      joins.Check(name(0), true,
                  whole.IsRtl() || joined.runs().size() <= whole.runs().size());
    }
  }
  bool passed = cuts.Report();
  passed &= joins.Report();
  passed &= ends.Report();
  passed &= places.Report();
  passed &= carets.Report();
  return passed;
}

// Ranges without a character, and a style that names one font many times.
bool CheckEdges(FontCache& cache) {
  Results results("edges");
  const base::Value arial("Arial"), normal("normal");
  FontDescription description = Describe(arial, 16, kNormalWeightValue, normal);
  const Font font(cache, description);
  for (const std::u16string_view text :
       {std::u16string_view(u"one \u0434\u0432\u0430"),
        std::u16string_view(u"\u05E9\u05DC\u05D5\u05DD \u0645\u0631")}) {
    const std::string name = base::UTF16ToUTF8(text);
    const uint32_t length = base::checked_cast<uint32_t>(text.size());
    const HarfBuzzShaper shaper(cache, text);
    const ShapeResult whole = shaper.Shape(font, DirectionOf(text), 0, length);
    for (uint32_t offset = 0; offset <= length; ++offset) {
      for (const ShapeResult& empty :
           {shaper.Shape(font, DirectionOf(text), offset, offset),
            whole.SubRange(offset, offset)}) {
        results.Check(name, 0.0, static_cast<double>(empty.NumCharacters()));
        results.Check(name, true, empty.runs().empty());
      }
    }
  }

  // Arial has no such letter, so every family is asked before the fallback.
  constexpr std::u16string_view kThai = u"\u0E01";
  const std::string expected = GlyphsOf(font.Shape(kThai, TextDirection::kLtr));
  // Not a reference to the list's own first family, which assign() frees.
  const FontFamily family = description.families.front();
  description.families.assign(100'000, family);
  results.Check(
      "a font named often", expected,
      GlyphsOf(Font(cache, description).Shape(kThai, TextDirection::kLtr)));
  return results.Report();
}

// What a single glyph that draws a whole text is.
constexpr char kOfCharacter[] = "a character's glyph";
constexpr char kOfRuleAlone[] = "a glyph that no character has";

// One of those, or what else draws the text.
std::string DrawnBy(const ShapeResult& result) {
  if (result.runs().size() != 1 || result.runs()[0].glyphs.size() != 1) {
    return "not one glyph";
  }
  const ShapedRun& run = result.runs()[0];
  const Glyph glyph = run.glyphs[0].glyph;
  if (glyph == kMissingGlyph) {
    return "the missing glyph";
  }
  const FontPlatformData& platform_data = run.font->platform_data();
  // With a copy of the font, the glyphs have the file's numbers.
  const CopiedFace* const copy = platform_data.GetHarfBuzzFace().copy();
  const bool is_of_character =
      copy ? copy->GlyphInTable(glyph).has_value()
           : platform_data.face().AsMachineFace()->IsOfCharacter(glyph);
  return is_of_character ? kOfCharacter : kOfRuleAlone;
}

// Checks how much wider a bold that DirectWrite makes up draws a letter, and a
// ligature whose glyph no character has: a pixel at a size of GDI's widths, as
// tools/fonts/write.py finds it for every character, and else a fiftieth of an
// em in the font's units.
bool CheckMadeUpBold(FontCache& cache) {
  struct Case {
    double size;
    double weight;
    double width;
  };
  static constexpr Case kCases[] = {
      {16, 400, 16}, {16, 700, 17}, {128, 400, 128}, {128, 700, 130.5}};
  Results results("made-up bold");
  const base::Value gothic("MS Gothic"), normal("normal");
  for (const std::u16string_view text : {u"\u304B", u"\u304B\u309A"}) {
    for (const Case& each : kCases) {
      const ShapeResult shaped =
          Font(cache, Describe(gothic, each.size, each.weight, normal))
              .Shape(text, TextDirection::kLtr);
      const std::string name = base::StrCat(
          {base::UTF16ToUTF8(text), ", ", base::NumberToString(each.size),
           " px, ", base::NumberToString(each.weight)});
      results.Check(name,
                    std::string(text.size() > 1 ? kOfRuleAlone : kOfCharacter),
                    DrawnBy(shaped));
      results.Check(name, each.width, static_cast<double>(shaped.Width()));
    }
  }
  return results.Report();
}

// Checks `letter-spacing` and `word-spacing` by CSS's rules, in text whose
// widths in Chrome are not recorded.
bool CheckSpacing(FontCache& cache) {
  struct Case {
    std::u16string_view text;
    // How many characters have each of the spacings after them.
    int letters;
    int words;
  };
  static constexpr Case kCases[] = {
      {u"a word", 6, 1},
      // A text does not start with a word.
      {u" a word", 7, 1},
      {u"\u00A0a\tb", 4, 1},
      {u"e\u0301e", 2, 0},
      {u"a\u200Bb", 2, 0},
      // The letters of a cursive script stay joined.
      {u"\u0645\u0631\u062D\u0628\u0627 \u0628", 1, 1},
      {u"\u05E9\u05DC\u05D5\u05DD", 4, 0},
  };
  Results results("spacing");
  const base::Value arial("Arial");
  for (const Case& each : kCases) {
    FontDescription description =
        Describe(arial, 16, kNormalWeightValue, base::Value("normal"));
    // As letter spacing does.
    description.common_ligatures = FontDescription::LigaturesState::kDisabled;
    description.contextual_ligatures =
        FontDescription::LigaturesState::kDisabled;
    const TextDirection direction = DirectionOf(each.text);
    const float width =
        Font(cache, description).Shape(each.text, direction).Width();
    description.letter_spacing = 1.5f;
    description.word_spacing = -0.25f;
    ShapeResult result = Font(cache, description).Shape(each.text, direction);
    result.ApplySpacing(ShapeResultSpacing(each.text, description));
    results.Check(
        base::UTF16ToUTF8(each.text),
        static_cast<double>(width) + 1.5 * each.letters - 0.25 * each.words,
        static_cast<double>(result.Width()));
  }
  return results.Report();
}

// The bytes that embed_data.py put into the program.
base::span<const uint8_t> GetSampleFile() {
  // SAFETY: embed_data.py gives the number of the bytes beside them.
  return UNSAFE_BUFFERS(
      base::span(&mitto_fonts_sample_file[0],
                 static_cast<size_t>(mitto_fonts_sample_file_size)));
}

// The tables of a face, from its file in `folder`, if there is one.
std::optional<FontTables> ReadTables(const FontFolder& folder,
                                     const FaceFile& file) {
  const std::optional<std::vector<uint8_t>> bytes =
      folder.Read(file.sha256, file.size);
  return bytes ? ReadFontTables(*bytes, file.index) : std::nullopt;
}

// The font files of a folder, as they give the tables of a face.
class Copies {
 public:
  explicit Copies(const base::FilePath& folder)
      : folder_(folder),
        fonts_(base::MakeRefCounted<FontCopies>(
            base::BindRepeating(&Copies::Read, base::Unretained(this)))) {}

  // What a FontCache takes, which asks nothing of it after this is gone.
  const scoped_refptr<FontCopies>& fonts() const { return fonts_; }

  // The faces that were asked for, and those of them that the folder has.
  int asked() const { return asked_; }
  int found() const { return found_; }

 private:
  std::optional<FontTables> Read(const FaceFile& file) {
    std::optional<FontTables> tables = ReadTables(folder_, file);
    ++asked_;
    found_ += tables ? 1 : 0;
    return tables;
  }

  const FontFolder folder_;
  int asked_ = 0;
  int found_ = 0;
  const scoped_refptr<FontCopies> fonts_;
};

// Checks text that is shaped by the caller's copy of a font, with the test font
// of our own. One pixel is one of its units at most sizes here, so that a
// length is the sum of the advances that tools/fonts/sample.py gives the
// glyphs.
bool CheckCopies() {
  struct Case {
    std::string_view family;
    double weight;
    double size;
    std::u16string_view text;
    // By the numbers alone, and with the file.
    double by_table;
    double by_copy;
    // As `lang` gives it, if the text has a language.
    std::string_view language = {};
    // Whether the text stands upright in a vertical line.
    bool is_upright = false;
  };
  static constexpr std::string_view kStatic = "Mitto Sample Static";
  static constexpr std::string_view kVariable = "Mitto Sample Variable";
  static constexpr std::string_view kPlain = "Mitto Sample Plain";
  static constexpr Case kCases[] = {
      // What the numbers hold too.
      {kStatic, 400, 1000, u"a bac", 500 + 250 + 510 + 500 + 440,
       500 + 250 + 510 + 500 + 440},
      {kStatic, 400, 1000, u"AV", 600 + 610 - 80, 600 + 610 - 80},
      // A letter before "b" is another one, which no character has or which
      // "e" has, also over an accent.
      {kStatic, 400, 1000, u"aba", 500 + 510 + 500, 300 + 510 + 500},
      {kStatic, 400, 1000, u"cb", 440 + 510, 450 + 510},
      {kStatic, 400, 1000, u"a\u0301b", 500 + 510, 300 + 510},
      // A letter that joins, without characters for its joined forms.
      {kStatic, 400, 1000, u"\u0750\u0750\u0750", 700 * 3, 310 + 320 + 330},
      {kStatic, 400, 1000, u"\u0750", 700, 700},
      // A letter that English has a glyph of its own for, as text without a
      // language has, whose language is Chrome's.
      {kStatic, 400, 1000, u"d", 520, 360},
      {kStatic, 400, 1000, u"d", 520, 360, "en-GB"},
      {kStatic, 400, 1000, u"d", 520, 520, "de"},
      // A sequence that the font has a glyph for, and one that it has not.
      {kStatic, 400, 1000, u"\u2229", 800, 800},
      {kStatic, 400, 1000, u"\u2229\uFE00", 800, 900},
      {kStatic, 400, 1000, u"a\uFE00", 500, 500},
      // A bold that DirectWrite makes up adds a fiftieth of an em to each.
      {kStatic, 700, 1000, u"aba", 500 + 510 + 500 + 20 * 3,
       300 + 510 + 500 + 20 * 3},
      // At a size with bitmaps, "a" and "e" have GDI's widths, and the others
      // the nearest whole pixels.
      {kStatic, 400, 12, u"aba", 9 + 6 + 9, 4 + 6 + 9},
      {kStatic, 400, 12, u"cb", 5 + 6, 11 + 6},
      // There a bold that DirectWrite makes up is a pixel wider, also in the
      // letter that no character has.
      {kStatic, 700, 12, u"aba", 10 + 7 + 10, 5 + 7 + 10},
      // Between two whole sizes, the widths are those of the nearest one.
      {kStatic, 400, 12.5, u"\u2229\uFE00", 10, 12},
      // The advances and the kerning go by the weight.
      {kVariable, 400, 1000, u"ab", 500 + 510, 300 + 510},
      {kVariable, 700, 1000, u"ab", 600 + 610, 350 + 610},
      {kVariable, 700, 1000, u"AV", 700 + 710 - 120, 700 + 710 - 120},
      // A font that does not say how its advances vary is left to the numbers.
      {kPlain, 700, 1000, u"ab", 600 + 610, 600 + 610},
      {kPlain, 700, 1000, u"AV", 700 + 710 - 120, 700 + 710 - 120},
      // In a vertical line, glyphs that the numbers hold too, where a letter
      // does not change with its neighbours. The last one is past the entries
      // of the file's `vmtx`.
      {kStatic, 400, 1000, u"ab", 900 + 940, 900 + 940, "", true},
      {kStatic, 400, 1000, u"a\u2229", 900 + 1010, 900 + 1010, "", true},
      // A letter that upright text draws by another glyph.
      {kStatic, 400, 1000, u"e", 870, 870, "", true},
      // Glyphs that only the file has, whose advances the numbers lack.
      {kStatic, 400, 1000, u"d", 950, 850, "", true},
      {kStatic, 400, 1000, u"\u2229\uFE00", 1010, 700, "", true},
      // A font without vertical metrics, whose glyphs are all as high as its
      // ascent and descent together.
      {kVariable, 400, 1000, u"ab", 1000 + 1000, 1000 + 1000, "", true},
  };

  // SAFETY: embed_data.py gives the number of the bytes beside them.
  const FontTable table(UNSAFE_BUFFERS(base::span(
      &mitto_fonts_sample[0], static_cast<size_t>(mitto_fonts_sample_size))));
  // The file's name says nothing, and a file of the same size is not it.
  std::vector<uint8_t> other = base::ToVector(GetSampleFile());
  other.back() ^= 1;
  base::ScopedTempDir with_file, without_file;
  CHECK(with_file.CreateUniqueTempDir() && without_file.CreateUniqueTempDir());
  CHECK(base::WriteFile(with_file.GetPath().AppendASCII("1"), other) &&
        base::WriteFile(with_file.GetPath().AppendASCII("2"), GetSampleFile()));
  CHECK(base::WriteFile(without_file.GetPath().AppendASCII("1"), other));
  const Copies copies(with_file.GetPath()), others(without_file.GetPath());

  Results by_table("numbers alone"), by_copy("with a copy of the font"),
      by_other("with a font that is no copy"), asked("faces asked for");
  FontCache table_cache(table, {"en"});
  FontCache other_cache(table, {"en"}, others.fonts());
  FontCache copy_cache(table, {"en"}, copies.fonts());
  for (const Case& each : kCases) {
    FontDescription description = Describe(base::Value(each.family), each.size,
                                           each.weight, base::Value("normal"));
    if (!each.language.empty()) {
      description.locale = LayoutLocale(each.language);
    }
    if (each.is_upright) {
      description.orientation = FontOrientation::kVerticalUpright;
    }
    const auto width = [&](FontCache& cache) {
      return static_cast<double>(Font(cache, description)
                                     .Shape(each.text, DirectionOf(each.text))
                                     .Width());
    };
    const std::string name = base::StrCat(
        {each.family, ", ", base::NumberToString(each.weight), ", ",
         base::NumberToString(each.size), " px, ", each.language,
         each.is_upright ? " upright " : " ", base::UTF16ToUTF8(each.text)});
    // Only a text to shape asks for the file.
    Font(copy_cache, description).PrimaryFont();
    if (&each == &kCases[0]) {
      asked.Check("metrics", 0, copies.asked());
    }
    by_table.Check(name, each.by_table, width(table_cache));
    by_copy.Check(name, each.by_copy, width(copy_cache));
    by_other.Check(name, each.by_table, width(other_cache));
  }
  // Two instances of a variable face share its tables.
  asked.Check("all texts", 3, copies.asked());
  asked.Check("the file's", 3, copies.found());
  asked.Check("the other file's", 0, others.found());

  // In the file, the sequence's own glyph has a number that a character has in
  // the table, and "a" has one beyond those. The numbers are asked for a letter
  // alone, since they have no glyph for the sequence, and HarfBuzz then draws
  // its selector as a second, invisible one.
  const FontDescription description = Describe(
      base::Value(kStatic), 1000, kNormalWeightValue, base::Value("normal"));
  const auto drawn_by = [&](FontCache& cache, std::u16string_view text) {
    return DrawnBy(Font(cache, description).Shape(text, DirectionOf(text)));
  };
  by_table.Check("a letter", std::string(kOfCharacter),
                 drawn_by(table_cache, u"a"));
  by_copy.Check("a sequence", std::string(kOfRuleAlone),
                drawn_by(copy_cache, u"\u2229\uFE00"));
  by_copy.Check("a letter", std::string(kOfCharacter),
                drawn_by(copy_cache, u"a"));

  // A file that has changed since the folder was listed, or is gone.
  const base::FilePath path = with_file.GetPath().AppendASCII("2");
  const FontFolder folder(with_file.GetPath());
  const FaceFile file = *table.FileOf(0);
  Results listed("files that change");
  listed.Check("as listed", true, ReadTables(folder, file).has_value());
  base::ScopedTempDir with_link;
  CHECK(with_link.CreateUniqueTempDir());
  const base::FilePath link = with_link.GetPath().AppendASCII("1");
#if BUILDFLAG(IS_WIN)
  // Only an administrator makes one, or a user whose Windows is in developer
  // mode.
  const bool is_linked =
      ::CreateSymbolicLink(link.value().c_str(), path.value().c_str(),
                           SYMBOLIC_LINK_FLAG_ALLOW_UNPRIVILEGED_CREATE);
#else
  const bool is_linked = base::CreateSymbolicLink(path, link);
  CHECK(is_linked);
#endif
  if (is_linked) {
    // As long as this is open, Windows lets nobody else read the file. The
    // folder can be listed all the same.
    base::File kept(path, base::File::FLAG_OPEN | base::File::FLAG_READ |
                              base::File::FLAG_WIN_EXCLUSIVE_READ);
    CHECK(kept.IsValid());
    const FontFolder links(with_link.GetPath());
    kept.Close();
    listed.Check("a link by its file's size", true, links.HasSize(file.size));
    listed.Check("a link", true, ReadTables(links, file).has_value());
  }
  CHECK(base::AppendToFile(path, GetSampleFile().first(1u)));
  listed.Check("longer", false, ReadTables(folder, file).has_value());
  CHECK(base::WriteFile(path, GetSampleFile().first(100u)));
  listed.Check("shorter", false, ReadTables(folder, file).has_value());
  CHECK(base::DeleteFile(path));
  listed.Check("gone", false, ReadTables(folder, file).has_value());
  CHECK(base::CreateDirectory(path));
  listed.Check("a folder", false, ReadTables(folder, file).has_value());
  CHECK(base::DeleteFile(path));
#if BUILDFLAG(IS_POSIX)
  // Opening it would wait for a writer, which never comes.
  CHECK_EQ(mkfifo(path.value().c_str(), 0600), 0);
  listed.Check("a FIFO", false, ReadTables(folder, file).has_value());
  listed.Check("a FIFO that is listed", false,
               FontFolder(with_file.GetPath()).HasSize(0));
  CHECK(base::DeleteFile(path));
  CHECK(base::CreateSymbolicLink(base::FilePath("/dev/zero"), path));
  listed.Check("a device", false, ReadTables(folder, file).has_value());
  CHECK(base::DeleteFile(path));
  CHECK(base::WriteFile(path, GetSampleFile()));
  // The superuser reads any file.
  CHECK(base::SetPosixFilePermissions(path, 0));
  listed.Check("unreadable", geteuid() == 0,
               ReadTables(folder, file).has_value());
#endif

  bool passed = by_table.Report();
  passed &= by_copy.Report();
  passed &= listed.Report();
  passed &= by_other.Report();
  passed &= asked.Report();
  return passed;
}

// Checks which Windows sends a version as sec-ch-ua-platform-version.
bool CheckPlatformVersions() {
  Results results("platform versions");
  for (const std::string_view version : {"1.0.0", "8.0.0", "10.0.0"}) {
    results.Check(version, true,
                  WindowsVersionOf(version) == WindowsVersion::k10);
  }
  for (const std::string_view version : {"14.0.0", "15.0.0", "19.0.0"}) {
    results.Check(version, true,
                  WindowsVersionOf(version) == WindowsVersion::k11);
  }
  return results.Report();
}

// Files that end too early or whose head is wrong give no tables, or only such
// as lie in them.
bool CheckDamagedFiles() {
  Results results("damaged font files");
  const base::span<const uint8_t> file = GetSampleFile();
  for (uint32_t index = 0; index < 4; ++index) {
    const std::string name =
        base::StrCat({"face ", base::NumberToString(index)});
    const std::optional<FontTables> whole = ReadFontTables(file, index);
    results.Check(name, index < 3, whole.has_value());
    if (!whole) {
      continue;
    }
    // Its own vector, so that a sanitizer sees a read beyond it.
    for (size_t length = 0; length < file.size(); ++length) {
      const std::vector<uint8_t> cut = base::ToVector(file.first(length));
      const std::optional<FontTables> tables = ReadFontTables(cut, index);
      results.Check(name, true, !tables || *tables == *whole);
    }
    for (size_t place = 0; place < file.size(); ++place) {
      std::vector<uint8_t> changed = base::ToVector(file);
      changed[place] = 0xFF;
      const std::optional<FontTables> tables = ReadFontTables(changed, index);
      results.Check(
          name, true,
          !tables || std::ranges::all_of(*tables, [&](const auto& table) {
            return table.second.size() <= file.size();
          }));
    }
  }
  results.Check("no face", false, ReadFontTables({}, 0).has_value());
  return results.Report();
}

// Checks the vertical advances of files whose `vhea` or `vmtx` is damaged,
// which come from those that are whole, or not at all.
bool CheckAdvanceHeights() {
  static constexpr uint32_t kVhea = FontTag("vhea"), kVmtx = FontTag("vmtx");
  // The number of the entries of `vmtx` is at the end of `vhea`, and each entry
  // has four bytes.
  static constexpr size_t kGlyphs = 18, kEntries = 15, kCountAt = 34;
  Results results("vertical advances of damaged fonts");
  const FontTables whole = *ReadFontTables(GetSampleFile(), 0);
  const std::vector<uint16_t> heights = LoadAdvanceHeights(whole, kGlyphs);
  CHECK_EQ(heights.size(), kEntries);
  results.Check("the first glyph", 1010, int{heights.front()});
  results.Check("a letter", 900, int{heights[13]});

  const auto check = [&](std::string_view name, size_t expected,
                         const FontTables& tables, size_t glyphs = kGlyphs) {
    const std::vector<uint16_t> found = LoadAdvanceHeights(tables, glyphs);
    results.Check(name, static_cast<double>(expected),
                  static_cast<double>(found.size()));
    results.Check(name, true,
                  std::ranges::equal(found, base::span(heights).first(
                                                std::min(expected, kEntries))));
  };
  // Vectors of their own, so that a sanitizer sees a read beyond them.
  const auto with = [&](uint32_t tag, base::span<const uint8_t> bytes) {
    FontTables tables = whole;
    tables[tag] = base::ToVector(bytes);
    return tables;
  };
  const auto with_count = [&](uint8_t high, uint8_t low) {
    FontTables tables = whole;
    tables[kVhea][kCountAt] = high;
    tables[kVhea][kCountAt + 1] = low;
    return tables;
  };
  for (size_t length = 0; length < whole.at(kVhea).size(); ++length) {
    check("a short vhea", 0,
          with(kVhea, base::span(whole.at(kVhea)).first(length)));
  }
  for (size_t length = 0; length <= whole.at(kVmtx).size(); ++length) {
    check("a short vmtx", length < 4 * kEntries ? 0 : kEntries,
          with(kVmtx, base::span(whole.at(kVmtx)).first(length)));
  }
  for (const uint32_t tag : {kVhea, kVmtx}) {
    FontTables tables = whole;
    tables.erase(tag);
    check(tag == kVhea ? "no vhea" : "no vmtx", 0, tables);
  }
  check("no entries", 0, with_count(0, 0));
  check("fewer entries", 3, with_count(0, 3));
  check("more entries than the table holds", 0, with_count(0xFF, 0xFF));
  check("more entries than glyphs", 10, whole, 10);
  check("no glyphs", 0, whole, 0);
  return results.Report();
}

// Checks the runs that a text is shaped in, with Blink's own cases of
// horizontal text.
bool CheckSegments() {
  struct Run {
    std::u16string_view text;
    UScriptCode script;
    FontFallbackPriority priority;
  };
  static constexpr auto kText = FontFallbackPriority::kText;
  static constexpr auto kEmoji = FontFallbackPriority::kEmojiEmoji;
  const std::vector<Run> cases[] = {
      // CombiningCircle.
      {{u"\u25CC\u0301\u25CC\u0300\u25CC\u0308\u25CC\u0302\u25CC\u0304\u25CC"
        u"\u030A",
        USCRIPT_LATIN, kText}},
      // JapanesePunctuationMixedInsideHorizontal.
      {{u"\u3044\u308D\u306F\u306B.\u2026\u00A1\u307B\u3078\u3068",
        USCRIPT_HIRAGANA, kText}},
      // PunctuationDevanagariCombining.
      {{u"\u0915+\u0947", USCRIPT_DEVANAGARI, kText}},
      // EmojiZWJSequences.
      {{u"\U0001F469\u200D\U0001F469\u200D\U0001F467\u200D\U0001F466\U0001F469"
        u"\u200D\u2764\uFE0F\u200D\U0001F48B\u200D\U0001F468",
        USCRIPT_LATIN, kEmoji},
       {u"abcd", USCRIPT_LATIN, kText},
       {u"\U0001F469\u200D\U0001F469", USCRIPT_LATIN, kEmoji},
       {u"\u200D\u200Defg", USCRIPT_LATIN, kText}},
      // DingbatsMiscSymbolsModifier.
      {{u"\u26F9\U0001F3FB\u270D\U0001F3FB\u270A\U0001F3FC", USCRIPT_COMMON,
        kEmoji}},
      // ArmenianCyrillicCase.
      {{u"\u0561\u0562\u0563", USCRIPT_ARMENIAN, kText},
       {u"\u03B1\u03B2\u03B3", USCRIPT_GREEK, kText},
       {u"\u0531\u0532\u0533", USCRIPT_ARMENIAN, kText}},
      // EmojiSubdivisionFlags.
      {{u"\U0001F3F4\U000E0067\U000E0062\U000E0077\U000E006C\U000E0073"
        u"\U000E007F\U0001F3F4\U000E0067\U000E0062\U000E0073\U000E0063"
        u"\U000E0074\U000E007F\U0001F3F4\U000E0067\U000E0062\U000E0065"
        u"\U000E006E\U000E0067\U000E007F",
        USCRIPT_COMMON, kEmoji}},
      // NonEmojiPresentationSymbols.
      {{u"\u2626\u262A\u2638\u271D\u2721\u2627\u2628\u2629\u262B\u262C\u2670"
        u"\u2671\u271F\u2720",
        USCRIPT_COMMON, kText}},
      // CJKBracketsAfterLatinLetter.
      {{u"A", USCRIPT_LATIN, kText},
       {u"\u300C\u56FD\u300D", USCRIPT_HAN, kText}},
      // CJKBracketsAfterLatinParenthesis.
      {{u"A(", USCRIPT_LATIN, kText},
       {u"\u300C\u56FD\u300D", USCRIPT_HAN, kText},
       {u")", USCRIPT_LATIN, kText}},
      // CJKBracketsWithLatinParenthesisInside.
      {{u"A", USCRIPT_LATIN, kText},
       {u"\u300C\u56FD(", USCRIPT_HAN, kText},
       {u"A", USCRIPT_LATIN, kText},
       {u")\u300D", USCRIPT_HAN, kText}},
      // CJKBracketsAfterUnmatchingLatinParenthesis.
      {{u"A((", USCRIPT_LATIN, kText},
       {u"\u300C\u56FD\u300D", USCRIPT_HAN, kText},
       {u")", USCRIPT_LATIN, kText}},
  };
  Results results("runs of text");
  for (const std::vector<Run>& runs : cases) {
    std::u16string text;
    std::vector<RunSegmenter::Range> expected;
    for (const Run& run : runs) {
      const uint32_t start = base::checked_cast<uint32_t>(text.size());
      text += run.text;
      expected.push_back({.start = start,
                          .end = base::checked_cast<uint32_t>(text.size()),
                          .script = run.script,
                          .font_fallback_priority = run.priority});
    }
    RunSegmenter segmenter(text);
    for (const RunSegmenter::Range& wanted : expected) {
      RunSegmenter::Range got;
      const std::string name = base::UTF16ToUTF8(text);
      results.Check(name, true, segmenter.Consume(&got));
      results.Check(name, static_cast<double>(wanted.end),
                    static_cast<double>(got.end));
      results.Check(name, std::string(uscript_getShortName(wanted.script)),
                    std::string(uscript_getShortName(got.script)));
      results.Check(name, static_cast<double>(wanted.font_fallback_priority),
                    static_cast<double>(got.font_fallback_priority));
    }
    RunSegmenter::Range got;
    results.Check(base::UTF16ToUTF8(text), false, segmenter.Consume(&got));
  }
  return results.Report();
}

// Reads the file, or says why it cannot.
std::optional<base::DictValue> ReadCases(const base::FilePath& path) {
  std::string contents;
  if (!base::ReadFileToString(path, &contents)) {
    fprintf(stderr, "cannot read %s\n", path.AsUTF8Unsafe().c_str());
    return std::nullopt;
  }
  std::optional<base::DictValue> root =
      base::JSONReader::ReadDict(contents, base::JSON_PARSE_RFC);
  if (!root) {
    fprintf(stderr, "%s is no JSON object\n", path.AsUTF8Unsafe().c_str());
  }
  return root;
}

bool Run(const base::FilePath& path) {
  const std::optional<base::DictValue> root = ReadCases(path);
  if (!root) {
    return false;
  }
  const std::optional<int> windows = root->FindInt("windows");
  if (windows != 10 && windows != 11) {
    fprintf(stderr, "the file says neither Windows 10 nor 11\n");
    return false;
  }
  g_windows = windows == 10 ? WindowsVersion::k10 : WindowsVersion::k11;
  std::optional<Copies> copies;
  const base::CommandLine& command_line =
      *base::CommandLine::ForCurrentProcess();
  if (command_line.HasSwitch(kFonts)) {
    copies.emplace(command_line.GetSwitchValuePath(kFonts));
  }
  const std::vector<std::string> languages = {"en-US", "en"};
  const FontTable& table = FontTable::Of(g_windows);
  FontCache cache(table, languages, copies ? copies->fonts() : nullptr);
  FontCache by_numbers(table, languages);
  const Caches caches{.with_files = raw_ref(cache),
                      .by_numbers = raw_ref(copies ? by_numbers : cache)};
  Kinds compared;
  bool passed =
      CheckLengths(caches, *root->FindDict("widths"), "widths", compared);
  passed &=
      CheckLengths(caches, *root->FindDict("vertical"), "heights", compared);
  passed &= CheckSettings(caches, *root->FindDict("settings"), compared);
  if (const base::DictValue* features = root->FindDict("features")) {
    passed &= CheckSettings(caches, *features, compared);
  }
  passed &= CheckJoined(caches, *root->FindDict("joined"), compared);
  if (copies) {
    printf("faces by the folder's files: %d of %d\n", copies->found(),
           copies->asked());
    if (copies->found() == 0) {
      fprintf(stderr, "the folder has no font file that this Windows has\n");
      passed = false;
    }
  }
  for (const auto& [kind, gaps] : kKnownGaps) {
    if (gaps.Count() && !compared.contains(kind)) {
      fprintf(stderr, "%s: no such case, and %d are known to differ\n",
              std::string(kind).c_str(), gaps.Count());
      passed = false;
    }
  }
  passed &= CheckPlatformVersions();
  passed &= CheckCopies();
  passed &= CheckDamagedFiles();
  passed &= CheckAdvanceHeights();
  passed &= CheckSegments();
  passed &= CheckShapes(cache, *root->FindDict("widths"));
  passed &= CheckEdges(cache);
  passed &= CheckMadeUpBold(cache);
  passed &= CheckSpacing(cache);
  passed &= CheckMetrics(cache, *root->FindList("metrics"));
  passed &= CheckFaces(cache, *root->FindDict("faces"));
  passed &= CheckNames(cache, *root->FindDict("names"));
  passed &= CheckMissing(cache, *root->FindDict("missing"));
  passed &= CheckEmoji(cache, *root->FindDict("emoji"));
  passed &= CheckFallback(cache, *root->FindList("fallback"));
  return passed;
}

}  // namespace
}  // namespace mitto::fonts

int main(int argc, char** argv) {
  UErrorCode status = U_ZERO_ERROR;
  udata_setCommonData(mitto_icu_data, &status);
  if (U_FAILURE(status)) {
    fprintf(stderr, "ICU did not take its data\n");
    return 1;
  }
  base::CommandLine::Init(argc, argv);
  const base::CommandLine::StringVector arguments =
      base::CommandLine::ForCurrentProcess()->GetArgs();
  if (arguments.size() != 1) {
    fprintf(stderr, "usage: fonts_test [--all] [--fonts=FOLDER] CASES.json\n");
    return 2;
  }
  const int tests = mitto::unit_test::RunAllTests(/*filter=*/"");
  return mitto::fonts::Run(base::FilePath(arguments[0])) ? tests : 1;
}
