// Checks the Page's fonts against what Chrome made of them on Windows:
//
//   fonts_test native/test/fonts/windows_11.json
//
// tools/fonts/expected.py describes the file. The program prints the first
// cases of each kind that differ, with what it expected and what it got, and
// how many there are, and exits with an error if there is any. The widths in
// the families of `kNeedHarfBuzz` may differ, and then at least one has to.

#include <math.h>
#include <stdio.h>

#include <algorithm>
#include <map>
#include <optional>
#include <string>
#include <string_view>

#include "base/command_line.h"
#include "base/containers/fixed_flat_map.h"
#include "base/files/file_path.h"
#include "base/files/file_util.h"
#include "base/json/json_reader.h"
#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/string_util.h"
#include "base/strings/stringprintf.h"
#include "base/strings/utf_string_conversion_utils.h"
#include "base/strings/utf_string_conversions.h"
#include "base/values.h"
#include "mitto/fonts/font.h"
#include "mitto/fonts/font_cache.h"
#include "mitto/fonts/font_description.h"
#include "mitto/fonts/font_table.h"
#include "mitto/fonts/layout_locale.h"
#include "third_party/icu/source/common/unicode/udata.h"

// ICU's data, as the Page program holds it. See native/page/BUILD.gn.
extern "C" {
extern const char mitto_icu_data[];
}

namespace mitto::fonts {
namespace {

// The families whose letters change by their neighbours in ways that only
// HarfBuzz follows, which the Runtime does not hold yet.
constexpr std::string_view kNeedHarfBuzz[] = {"Gabriola", "Mongolian Baiti",
                                              "Segoe Script"};

// How many cases of a kind are printed.
constexpr int kPrinted = 10;

// probe.js's device sizes are this much larger, so that no scale makes them
// smaller than they say.
constexpr double kDeviceSizeMargin = 0.004;

// `ex` is measured as a hundred of them, each side to 1/64 px.
constexpr double kExTolerance = 0.02;

// What measure.html measures a line with.
constexpr std::u16string_view kMeasuredLine = u"Hxg";

class Results {
 public:
  explicit Results(std::string_view kind) : kind_(kind) {}

  // Counts a case, and says what differs if `expected` is not `got`.
  template <typename T>
  void Check(std::string_view name, const T& expected, const T& got) {
    ++cases_;
    if (expected == got) {
      return;
    }
    if (++failures_ <= kPrinted) {
      fprintf(stderr, "%s of %s: expected %s, got %s\n", kind_.c_str(),
              std::string(name).c_str(), ToString(expected).c_str(),
              ToString(got).c_str());
    }
  }

  // Prints the counts. True if no case differed.
  bool Report() const {
    printf("%s: %d of %d as Chrome\n", kind_.c_str(), cases_ - failures_,
           cases_);
    return cases_ && !failures_;
  }

 private:
  static std::string ToString(const std::string& value) { return value; }
  static std::string ToString(double value) {
    return base::NumberToString(value);
  }

  const std::string kind_;
  int cases_ = 0;
  int failures_ = 0;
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

std::string NameOf(const base::Value& family) {
  return family.is_none() ? "the default font" : family.GetString();
}

std::string PostScriptNameOf(const SimpleFontData& font) {
  const FontFace& face = font.platform_data().face();
  return std::string(face.table().Text(face.numbers().postscript));
}

bool CheckWidths(FontCache& cache, const base::DictValue& root) {
  Results results("widths");
  std::map<std::string, Results> inexact;
  for (const std::string_view family : kNeedHarfBuzz) {
    inexact.emplace(family, Results(base::StrCat({"widths in ", family})));
  }
  const base::ListValue& families = *root.FindList("families");
  const base::ListValue& texts = *root.FindList("texts");
  const base::ListValue& cases = *root.FindList("cases");
  const base::ListValue& widths = *root.FindList("widths");
  for (size_t i = 0; i < families.size(); ++i) {
    for (size_t j = 0; j < cases.size(); ++j) {
      const base::ListValue& each = cases[j].GetList();
      const float scale = static_cast<float>(each[0].GetDouble());
      const double size =
          each[2].GetBool()
              ? (each[1].GetDouble() + kDeviceSizeMargin) / each[0].GetDouble()
              : each[1].GetDouble();
      FontDescription description =
          Describe(families[i], size, each[3].GetDouble(), each[4]);
      description.computed_size *= scale;
      const Font font(cache, description);
      for (size_t k = 0; k < texts.size(); ++k) {
        const std::string name = NameOf(families[i]);
        const auto known = inexact.find(name);
        (known == inexact.end() ? results : known->second)
            .Check(base::StrCat({name, ", case ", base::NumberToString(j),
                                 ", text ", base::NumberToString(k)}),
                   widths[i].GetList()[k].GetList()[j].GetDouble(),
                   font.Shape(base::UTF8ToUTF16(texts[k].GetString()))
                           .SnappedWidth() *
                       64.0);
      }
    }
  }
  bool passed = results.Report();
  for (const auto& [family, its_results] : inexact) {
    if (its_results.Report()) {
      fprintf(stderr, "%s needs no HarfBuzz: take it off the list\n",
              family.c_str());
      passed = false;
    }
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
    const scoped_refptr<const SimpleFontData> font = cache.GetLocalFontData(
        description, base::UTF8ToUTF16(each[0].GetString()));
    local.Check(each[0].GetString(), each[1].GetString(),
                font ? PostScriptNameOf(*font) : std::string("no font"));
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
  FontCache cache(FontTable::Windows11(), {"en-US", "en"});
  bool passed = CheckWidths(cache, *root->FindDict("widths"));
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
    fprintf(stderr, "usage: fonts_test CASES.json\n");
    return 2;
  }
  return mitto::fonts::Run(base::FilePath(arguments[0])) ? 0 : 1;
}
