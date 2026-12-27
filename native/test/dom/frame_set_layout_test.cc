// The rows and columns of a <frameset>, in the view of BoxedDocument, which is
// 800 by 600 pixels. A document without a window has no frames, so each cell
// holds another <frameset>.

#include <optional>
#include <string>
#include <string_view>

#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/utf_string_conversions.h"
#include "mitto/bindings/exception_state.h"
#include "mitto/dom/document.h"
#include "mitto/dom/element.h"
#include "mitto/dom/html_dimension.h"
#include "mitto/dom/html_names.h"
#include "mitto/layout/layout_object.h"
#include "mitto/test/dom/boxed_document.h"
#include "mitto/test/unit_test.h"
#include "v8/include/v8-isolate.h"

namespace mitto {
namespace {

using Kind = HtmlDimension::Kind;

std::u16string FrameSet(std::u16string_view attributes, int count) {
  std::u16string markup =
      base::StrCat({u"<frameset id=set ", attributes, u">"});
  for (int i = 0; i < count; ++i) {
    markup += base::StrCat(
        {u"<frameset id=", std::u16string(1, u'a' + i), u"></frameset>"});
  }
  return markup + u"</frameset>";
}

// The boxes of the frameset's cells.
std::string Cells(const BoxedDocument& document, int count) {
  std::string places;
  for (int i = 0; i < count; ++i) {
    if (i > 0) {
      places += " ";
    }
    places += document.Place(std::u16string(1, u'a' + i));
  }
  return places;
}

TEST(FrameSetLayoutTest, RowsAndColumns) {
  const struct {
    std::u16string_view attributes;
    int count;
    std::string_view cells;
  } kCases[] = {
      {u"", 1, "800x600@0,0"},
      {u"cols='25%,*'", 2, "198x600@0,0 596x600@204,0"},
      {u"rows='50,50%,*'", 3, "800x50@0,0 800x294@0,56 800x244@0,356"},
      // What is left goes to the last of the relative ones.
      {u"cols='*,2*,0*'", 3, "197x600@0,0 394x600@203,0 197x600@603,0"},
      {u"cols='*,*,*' border=4", 3, "264x600@0,0 264x600@268,0 264x600@536,0"},
      // Without one, the others grow.
      {u"cols='100,100'", 2, "397x600@0,0 397x600@403,0"},
      {u"cols='33,33,33'", 3, "262x600@0,0 262x600@268,0 264x600@536,0"},
      {u"cols='25%,25%'", 2, "397x600@0,0 397x600@403,0"},
      {u"cols='100,25%'", 2, "100x600@0,0 694x600@106,0"},
      // And where they do not fit, they shrink.
      {u"cols='1000,3000'", 2, "198x600@0,0 596x600@204,0"},
      {u"cols='50%,75%'", 2, "317x600@0,0 477x600@323,0"},
      {u"cols='600,50%,*'", 3, "600x600@0,0 188x600@606,0 0x600@800,0"},
      {u"cols='*,*' rows='100,*'", 4,
       "397x100@0,0 397x100@403,0 397x494@0,106 397x494@403,106"},
      // Those without a cell have no size.
      {u"cols='*,*'", 3, "397x600@0,0 397x600@403,0 0x0@0,0"},
      {u"cols='1. 5 %,*'", 2, "11x600@0,0 783x600@17,0"},
      {u"cols='99999999999,*'", 2, "397x600@0,0 397x600@403,0"},
      {u"cols='*,*' style='writing-mode: vertical-rl; direction: rtl'", 2,
       "397x600@0,0 397x600@403,0"},
  };
  for (const auto& test : kCases) {
    SCOPED_TRACE(base::UTF16ToUTF8(test.attributes));
    const BoxedDocument document(FrameSet(test.attributes, test.count));
    EXPECT_EQ(Cells(document, test.count), test.cells);
  }
}

TEST(FrameSetLayoutTest, Borders) {
  const struct {
    std::u16string_view attributes;
    std::string_view cells;
  } kCases[] = {
      {u"border=0", "400x600@0,0 400x600@400,0"},
      {u"border=10", "395x600@0,0 395x600@405,0"},
      {u"border=4px", "398x600@0,0 398x600@402,0"},
      {u"border=abc", "400x600@0,0 400x600@400,0"},
      // One that is not 0 is no less than a pixel.
      {u"border=-3", "399x600@0,0 400x600@400,0"},
      {u"frameborder=0", "400x600@0,0 400x600@400,0"},
      {u"frameborder=No border=10", "400x600@0,0 400x600@400,0"},
      {u"frameborder=1", "397x600@0,0 397x600@403,0"},
      {u"frameborder=abc", "397x600@0,0 397x600@403,0"},
      {u"style='zoom: 2'", "394x600@0,0 394x600@406,0"},
  };
  for (const auto& test : kCases) {
    SCOPED_TRACE(base::UTF16ToUTF8(test.attributes));
    const BoxedDocument document(
        FrameSet(base::StrCat({u"cols='*,*' ", test.attributes}), 2));
    EXPECT_EQ(Cells(document, 2), test.cells);
  }
}

// The borders of those inside, where they have no attribute of their own.
TEST(FrameSetLayoutTest, BordersOfTheFrameSetAround) {
  const auto inner = [](std::u16string_view outer,
                        std::u16string_view attributes) {
    const BoxedDocument document(base::StrCat(
        {u"<frameset ", outer, u"><frameset cols='*,*' ", attributes,
         u"><frameset id=a></frameset><frameset id=b></frameset></frameset>",
         u"</frameset>"}));
    return Cells(document, 2);
  };
  EXPECT_EQ(inner(u"border=20", u""), "390x600@0,0 390x600@410,0");
  EXPECT_EQ(inner(u"border=20", u"border=10"), "395x600@0,0 395x600@405,0");
  EXPECT_EQ(inner(u"frameborder=0", u""), "400x600@0,0 400x600@400,0");
  EXPECT_EQ(inner(u"frameborder=0", u"border=10"), "400x600@0,0 400x600@400,0");
  // One with a border of its own still has the size of that around, 0.
  EXPECT_EQ(inner(u"frameborder=0", u"frameborder=1"),
            "400x600@0,0 400x600@400,0");
}

// The size of the outer one is that of the viewport, whatever its style is, and
// `display: none` leaves the box of each.
TEST(FrameSetLayoutTest, StyleDoesNotCount) {
  const BoxedDocument document(
      u"<frameset id=set cols='*,*' style='display: none; width: 50px;"
      u" height: 50px; margin: 5px; border: 5px solid; padding: 5px;"
      u" position: absolute; float: right'>"
      u"<frameset id=a style='display: none; width: 10px; margin: 5px;"
      u" border: 5px solid'></frameset>"
      u"<frameset id=b></frameset></frameset>");
  EXPECT_EQ(document.Place(u"set"), "800x600@5,5");
  EXPECT_EQ(Cells(document, 2), "397x600@0,0 397x600@403,0");
}

// Neither text nor another element has a box in it.
TEST(FrameSetLayoutTest, HasOnlyFrames) {
  const BoxedDocument document(
      u"<frameset id=set> <frameset id=a> </frameset> </frameset>");
  bindings::ExceptionState exception_state(v8::Isolate::GetCurrent());
  Element* const div = (*document).CreateElement(html_names::kXhtmlNamespace,
                                                 std::nullopt, u"div");
  div->SetTextContent(u"x");
  document.ById(u"set").AppendChild(div, exception_state);
  document.Update();
  EXPECT_EQ(Describe(*document.ById(u"set").GetLayoutObject()),
            "frameset#set(frameset#a)");
}

TEST(FrameSetLayoutTest, AttributesChange) {
  const BoxedDocument document(FrameSet(u"cols='*,*'", 2));
  Element& set = document.ById(u"set");
  EXPECT_EQ(Cells(document, 2), "397x600@0,0 397x600@403,0");
  set.SetAttributeWithoutValidation(u"cols", u"100,*");
  EXPECT_EQ(Cells(document, 2), "100x600@0,0 694x600@106,0");
  set.SetAttributeWithoutValidation(u"border", u"0");
  EXPECT_EQ(Cells(document, 2), "100x600@0,0 700x600@100,0");
  // The columns stay without the attribute, and the border does not.
  set.RemoveAttribute(u"cols");
  set.RemoveAttribute(u"border");
  EXPECT_EQ(Cells(document, 2), "100x600@0,0 694x600@106,0");
  set.SetAttributeWithoutValidation(u"rows", u"50%,*");
  EXPECT_EQ(Cells(document, 2), "100x297@0,0 694x297@106,0");
  document.Remove(u"a");
  EXPECT_EQ(document.Place(u"b"), "100x297@0,0");
  // Another viewport.
  EXPECT_EQ(document.Place(u"set", 400), "400x600@0,0");
}

TEST(FrameSetLayoutTest, ParsesListsOfDimensions) {
  const auto parsed = [](std::u16string_view value) {
    std::string result;
    for (const HtmlDimension& dimension : ParseListOfDimensions(value)) {
      const char* const unit = dimension.kind == Kind::kAbsolute     ? "px"
                               : dimension.kind == Kind::kPercentage ? "%"
                                                                     : "*";
      if (!result.empty()) {
        result += " ";
      }
      result += base::StrCat({base::NumberToString(dimension.value), unit});
    }
    return result;
  };
  EXPECT_EQ(parsed(u""), "");
  EXPECT_EQ(parsed(u","), "");
  EXPECT_EQ(parsed(u",,"), "0* 0*");
  EXPECT_EQ(parsed(u"1,2%,3*,"), "1px 2% 3*");
  EXPECT_EQ(parsed(u" 1 , 2 % , 3 * , "), "1px 2% 3* 0*");
  EXPECT_EQ(parsed(u"1.25,1. 2 5 %,1.,1.x"), "1.25px 1.25% 1px 1px");
  EXPECT_EQ(parsed(u"*,%,abc,-1,.5%"), "0* 0% 0px 0px 0px");
  EXPECT_EQ(parsed(u"4294967295,4294967296"), "4294967295px 0*");
}

}  // namespace
}  // namespace mitto
