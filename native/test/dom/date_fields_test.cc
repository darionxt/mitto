// The user agent's shadow tree of a date or time input
// (base_temporal_input_type.h), what it shows and how wide it is
// (date_time_edit_element.h). tests/test_page_date_fields.py compares the sizes
// that a script sees with Chrome.

#include <cmath>
#include <string>
#include <string_view>

#include "base/check.h"
#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "mitto/dom/element.h"
#include "mitto/dom/html_input_element.h"
#include "mitto/dom/shadow_element_utils.h"
#include "mitto/dom/shadow_root.h"
#include "mitto/geometry/layout_unit.h"
#include "mitto/geometry/physical_offset.h"
#include "mitto/geometry/physical_size.h"
#include "mitto/layout/casting.h"
#include "mitto/layout/layout_box.h"
#include "mitto/layout/map_coordinates.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/computed_style_constants.h"
#include "mitto/test/dom/boxed_document.h"
#include "mitto/test/unit_test.h"

namespace mitto {

namespace {

// Each character is 563/64 pixels wide and each line 20 pixels high.
constexpr char16_t kStyle[] =
    u"<!DOCTYPE html><style>input { font: 16px/20px Consolas; margin: 0 }"
    u"</style>";

std::string ToString(LayoutUnit value) {
  return base::NumberToString(value.ToDouble());
}

std::string ToString(const PhysicalSize& size) {
  return base::StrCat({ToString(size.width), "x", ToString(size.height)});
}

class DateFieldDocument final : public BoxedDocument {
 public:
  explicit DateFieldDocument(std::u16string_view markup)
      : BoxedDocument(base::StrCat({kStyle, markup})) {}

  // With its tree, which only a document with a window makes before it updates
  // its boxes.
  HTMLInputElement& Input() const {
    auto& input = static_cast<HTMLInputElement&>(ById(u"input"));
    CHECK(input.HasHTMLTagName(u"input"));
    input.EnsureShadowSubtree();
    return input;
  }

  Element& Part(const std::u16string& id) const {
    Element* const part = Input().UserAgentShadowRoot()->GetElementById(id);
    CHECK(part);
    return *part;
  }

  std::u16string Text() const {
    return Part(kIdDateTimeEdit).DescendantTextContent();
  }

  std::string Size() const {
    return ToString(LaidOutBox(Input()).StitchedSize());
  }

  // A part's box in the input's, such as "30x40@8,0".
  std::string PlaceOf(const std::u16string& id) const {
    const LayoutBox& box = LaidOutBox(Part(id));
    const PhysicalOffset offset =
        LocalToAncestorPoint(box, PhysicalOffset(), &LaidOutBox(Input()));
    return base::StrCat({ToString(box.StitchedSize()), "@",
                         ToString(offset.left), ",", ToString(offset.top)});
  }

 private:
  const LayoutBox& LaidOutBox(Element& element) const {
    Place(u"input");
    return *To<LayoutBox>(element.GetLayoutObject());
  }
};

// The size of an input whose widest texts have so many characters in so many
// fields, each of which has a pixel on both sides. Beside them are the
// indicator, 16 pixels and 2 on each side, a pixel of padding and 2 pixels of
// border on each side.
std::string DateSize(int characters, int fields) {
  return base::StrCat(
      {base::NumberToString(std::ceil(characters * 563 / 64.0 + 2 * fields) +
                            20 + 1 + 4),
       "x26"});
}

// The indicator of a time is 1.05em, with 3 pixels on each side and 8 more
// before it.
std::string TimeSize(int characters, int fields) {
  constexpr double kIndicator = 1075 / 64.0;
  return base::StrCat(
      {base::NumberToString(std::ceil(characters * 563 / 64.0 + 2 * fields) +
                            kIndicator + 6 + 8 + 1 + 4),
       "x", base::NumberToString(kIndicator + 6 + 4)});
}

TEST(DateFieldsTest, Texts) {
  const auto text_of = [](std::u16string_view attributes) {
    return DateFieldDocument(
               base::StrCat({u"<input id=input type=", attributes, u">"}))
        .Text();
  };
  EXPECT_EQ(text_of(u"date"), u"mm/dd/yyyy");
  EXPECT_EQ(text_of(u"date value=2026-02-13"), u"02/13/2026");
  EXPECT_EQ(text_of(u"date value=12026-12-03"), u"12/03/12026");
  EXPECT_EQ(text_of(u"date value=2026-02-30"), u"mm/dd/yyyy");
  EXPECT_EQ(text_of(u"month"), u"--------- ----");
  EXPECT_EQ(text_of(u"month value=2026-02"), u"February 2026");
  EXPECT_EQ(text_of(u"week"), u"Week --, ----");
  EXPECT_EQ(text_of(u"week value=2026-W07"), u"Week 07, 2026");
  EXPECT_EQ(text_of(u"datetime-local"), u"mm/dd/yyyy --:-- --");
  EXPECT_EQ(text_of(u"datetime-local value=2026-02-13T00:05"),
            u"02/13/2026 12:05 AM");

  EXPECT_EQ(text_of(u"time"), u"--:-- --");
  EXPECT_EQ(text_of(u"time value=12:34"), u"12:34 PM");
  EXPECT_EQ(text_of(u"time value=23:04:05"), u"11:04:05 PM");
  EXPECT_EQ(text_of(u"time value=01:04:05.25"), u"01:04:05.250 AM");
  // The step and the minimum say which fields there are too.
  EXPECT_EQ(text_of(u"time step=1"), u"--:--:-- --");
  EXPECT_EQ(text_of(u"time step=0.5"), u"--:--:--.--- --");
  EXPECT_EQ(text_of(u"time step=any"), u"--:-- --");
  EXPECT_EQ(text_of(u"time min=10:00:30"), u"--:--:-- --");
  EXPECT_EQ(text_of(u"time value=12:34 step=0.5"), u"12:34:00.000 PM");
}

TEST(DateFieldsTest, Sizes) {
  const auto size_of = [](std::u16string_view attributes) {
    return DateFieldDocument(
               base::StrCat({u"<input id=input type=", attributes, u">"}))
        .Size();
  };
  // The last year has six digits, and September and the longest line of dashes
  // nine characters.
  EXPECT_EQ(size_of(u"date"), DateSize(2 + 1 + 2 + 1 + 6, 3));
  EXPECT_EQ(size_of(u"date value=2026-02-13"), DateSize(2 + 1 + 2 + 1 + 6, 3));
  EXPECT_EQ(size_of(u"date max=2035-01-01"), DateSize(2 + 1 + 2 + 1 + 4, 3));
  EXPECT_EQ(size_of(u"date max=2035-01-01 value=12026-02-13"),
            DateSize(2 + 1 + 2 + 1 + 5, 3));
  EXPECT_EQ(size_of(u"month"), DateSize(9 + 1 + 6, 2));
  EXPECT_EQ(size_of(u"month max=2035-01"), DateSize(9 + 1 + 4, 2));
  EXPECT_EQ(size_of(u"week"), DateSize(5 + 2 + 2 + 6, 2));
  EXPECT_EQ(size_of(u"datetime-local"),
            DateSize(2 + 1 + 2 + 1 + 6 + 1 + 2 + 1 + 2 + 1 + 2, 6));
  EXPECT_EQ(size_of(u"time"), TimeSize(2 + 1 + 2 + 1 + 2, 3));
  EXPECT_EQ(size_of(u"time step=1"), TimeSize(2 + 1 + 2 + 1 + 2 + 1 + 2, 4));
  EXPECT_EQ(size_of(u"time step=0.5"),
            TimeSize(2 + 1 + 2 + 1 + 2 + 1 + 3 + 1 + 2, 5));
}

TEST(DateFieldsTest, Parts) {
  const DateFieldDocument document(u"<body><input id=input type=date>");
  EXPECT_EQ(document.Size(), "137x26");
  EXPECT_EQ(document.PlaceOf(kIdDateTimeEdit), "112x22@3,2");
  EXPECT_EQ(document.PlaceOf(kIdPickerIndicator), "20x20@115,3");

  document.SetStyle(u"input", u"width: 80px");
  EXPECT_EQ(document.PlaceOf(kIdPickerIndicator), "20x20@63,3");
  // The padding around the text is at the top and the bottom in any writing
  // mode.
  document.SetStyle(u"input", u"writing-mode: vertical-rl");
  EXPECT_EQ(document.Size(), "24x137");
  // The locale's direction is the input's, whatever the page says, but the
  // padding is where the page's direction has the start.
  document.SetStyle(u"input", u"direction: rtl");
  EXPECT_EQ(document.PlaceOf(kIdDateTimeEdit), "112x22@2,2");
  EXPECT_EQ(document.StyleOf(u"input").Direction(), TextDirection::kLtr);
  // The zoom of the page leaves the pixels beside the fields.
  document.SetStyle(u"input", u"zoom: 2; padding: 0; border: 0");
  EXPECT_EQ(document.PlaceOf(kIdDateTimeEdit),
            base::StrCat({base::NumberToString(std::ceil(12 * 563 / 32.0 + 6)),
                          "x44@0,0"}));
}

TEST(DateFieldsTest, Changes) {
  const DateFieldDocument document(u"<body><input id=input type=date>");
  HTMLInputElement& input = document.Input();
  EXPECT_EQ(document.Size(), DateSize(12, 3));
  input.SetValue(u"2026-02-13");
  EXPECT_EQ(document.Text(), u"02/13/2026");
  input.SetAttributeWithoutValidation(u"max", u"2026-12-31");
  EXPECT_EQ(document.Size(), DateSize(10, 3));
  input.SetValue(u"12026-02-13");
  EXPECT_EQ(document.Size(), DateSize(11, 3));
  input.SetValue(u"");
  EXPECT_EQ(document.Text(), u"mm/dd/yyyy");
  EXPECT_EQ(document.Size(), DateSize(10, 3));

  input.SetAttributeWithoutValidation(u"type", u"time");
  EXPECT_EQ(document.Text(), u"--:-- --");
  EXPECT_EQ(document.Size(), TimeSize(8, 3));
  input.SetAttributeWithoutValidation(u"step", u"1");
  EXPECT_EQ(document.Text(), u"--:--:-- --");
  EXPECT_EQ(document.Size(), TimeSize(11, 4));
  input.SetValue(u"14:05:06");
  EXPECT_EQ(document.Text(), u"02:05:06 PM");
  document.SetStyle(u"input", u"letter-spacing: 1px");
  EXPECT_EQ(
      document.Size(),
      base::StrCat({base::NumberToString(std::ceil(11 * (563 / 64.0 + 1) + 8) +
                                         1075 / 64.0 + 6 + 8 + 1 + 4),
                    "x", base::NumberToString(1075 / 64.0 + 6 + 4)}));
}

}  // namespace

}  // namespace mitto
