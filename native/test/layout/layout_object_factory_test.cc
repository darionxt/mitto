// The box that each kind of element has.

#include "mitto/layout/layout_object_factory.h"

#include <optional>
#include <string>

#include "base/strings/strcat.h"
#include "base/strings/utf_string_conversions.h"
#include "mitto/dom/document.h"
#include "mitto/dom/element.h"
#include "mitto/dom/html_names.h"
#include "mitto/layout/layout_object.h"
#include "mitto/style/computed_style.h"
#include "mitto/test/layout/box_tree_for_test.h"
#include "mitto/test/unit_test.h"

namespace mitto {

namespace {

std::string BoxOf(Element& element, const ComputedStyle& style) {
  LayoutObject* const box = CreateLayoutObject(element, style);
  if (!box) {
    return "none";
  }
  box->SetStyle(&style);
  return Dump(*box);
}

std::string BoxOf(BoxTreeForTest& tree,
                  const std::u16string& name,
                  EDisplay display) {
  return BoxOf(tree.CreateElement(name), *BoxTreeForTest::Style(display));
}

std::string BoxOfInput(BoxTreeForTest& tree,
                       const std::u16string& type,
                       EDisplay display) {
  Element& input = tree.CreateElement(u"input");
  input.SetAttributeWithoutValidation(u"type", type);
  return BoxOf(input, *BoxTreeForTest::Style(display));
}

TEST(LayoutObjectFactoryTest, Displays) {
  static constexpr struct {
    EDisplay display;
    const char* box;
  } kCases[] = {
      {EDisplay::kNone, "none"},
      {EDisplay::kContents, "none"},
      {EDisplay::kInline, "Inline"},
      {EDisplay::kRuby, "Inline"},
      {EDisplay::kRubyText, "Inline"},
      {EDisplay::kBlock, "BlockFlow"},
      {EDisplay::kFlowRoot, "BlockFlow"},
      {EDisplay::kInlineBlock, "BlockFlow"},
      {EDisplay::kListItem, "ListItem"},
      {EDisplay::kTable, "Table"},
      {EDisplay::kInlineTable, "Table"},
      {EDisplay::kTableRowGroup, "TableSection"},
      {EDisplay::kTableHeaderGroup, "TableSection"},
      {EDisplay::kTableFooterGroup, "TableSection"},
      {EDisplay::kTableRow, "TableRow"},
      {EDisplay::kTableCell, "TableCell"},
      {EDisplay::kTableCaption, "TableCaption"},
      {EDisplay::kTableColumn, "TableCol"},
      {EDisplay::kTableColumnGroup, "TableColGroup"},
      {EDisplay::kWebkitBox, "FlexibleBox"},
      {EDisplay::kFlex, "FlexibleBox"},
      {EDisplay::kInlineFlex, "FlexibleBox"},
      {EDisplay::kGrid, "Grid"},
      {EDisplay::kInlineGrid, "Grid"},
  };
  BoxTreeForTest tree;
  for (const auto& test : kCases) {
    SCOPED_TRACE(test.box);
    EXPECT_EQ(BoxOf(tree, u"div", test.display), test.box);
  }
}

TEST(LayoutObjectFactoryTest, Elements) {
  static constexpr struct {
    const char16_t* name;
    EDisplay display;
    const char* box;
  } kCases[] = {
      {u"br", EDisplay::kInline, "BR"},
      {u"br", EDisplay::kBlock, "BR"},
      {u"br", EDisplay::kNone, "none"},
      {u"wbr", EDisplay::kInline, "WordBreak"},
      {u"img", EDisplay::kInline, "Image"},
      {u"img", EDisplay::kBlock, "Image"},
      {u"img", EDisplay::kContents, "none"},
      {u"canvas", EDisplay::kInline, "HTMLCanvas"},
      {u"video", EDisplay::kInline, "Video"},
      {u"audio", EDisplay::kInline, "none"},
      // Without a frame in it.
      {u"iframe", EDisplay::kInline, "none"},
      {u"frame", EDisplay::kBlock, "none"},
      {u"frameset", EDisplay::kNone, "Replaced"},
      {u"embed", EDisplay::kInline, "none"},
      {u"noembed", EDisplay::kInline, "none"},
      {u"noscript", EDisplay::kInline, "none"},
      {u"fieldset", EDisplay::kBlock, "Fieldset"},
      {u"fieldset", EDisplay::kGrid, "Fieldset"},
      {u"button", EDisplay::kInlineBlock, "BlockFlow"},
      {u"button", EDisplay::kInline, "BlockFlow"},
      {u"button", EDisplay::kInlineFlex, "FlexibleBox"},
      {u"textarea", EDisplay::kInline, "TextControlMultiLine"},
      {u"select", EDisplay::kInlineBlock, "FlexibleBox"},
      {u"progress", EDisplay::kInline, "Inline"},
      // Chrome has an element of this name only behind a feature, which the
      // stable ones of the test's isolate hold.
      {u"fencedframe", EDisplay::kInline, "IFrame"},
  };
  BoxTreeForTest tree;
  for (const auto& test : kCases) {
    const std::u16string name = test.name;
    SCOPED_TRACE(base::UTF16ToUTF8(name));
    EXPECT_EQ(BoxOf(tree, name, test.display), test.box);
  }

  Element& audio = tree.CreateElement(u"audio");
  audio.SetAttributeWithoutValidation(u"controls", u"");
  EXPECT_EQ(BoxOf(audio, *BoxTreeForTest::Style(EDisplay::kInline)), "Media");
  Element& embed = tree.CreateElement(u"embed");
  embed.SetAttributeWithoutValidation(u"type", u"text/plain");
  EXPECT_EQ(BoxOf(embed, *BoxTreeForTest::Style(EDisplay::kInline)),
            "EmbeddedObject");
  embed.SetAttributeWithoutValidation(u"type", u"image/png");
  EXPECT_EQ(BoxOf(embed, *BoxTreeForTest::Style(EDisplay::kInline)), "Image");
  Element& list_box = tree.CreateElement(u"select");
  list_box.SetAttributeWithoutValidation(u"size", u"4");
  EXPECT_EQ(BoxOf(list_box, *BoxTreeForTest::Style(EDisplay::kInlineBlock)),
            "BlockFlow");
}

TEST(LayoutObjectFactoryTest, Inputs) {
  BoxTreeForTest tree;
  EXPECT_EQ(BoxOfInput(tree, u"hidden", EDisplay::kInline), "none");
  EXPECT_EQ(BoxOfInput(tree, u"image", EDisplay::kInline), "Image");
  EXPECT_EQ(BoxOfInput(tree, u"range", EDisplay::kInlineBlock), "FlexibleBox");
  EXPECT_EQ(BoxOfInput(tree, u"text", EDisplay::kInlineBlock),
            "TextControlSingleLine");
  EXPECT_EQ(BoxOfInput(tree, u"text", EDisplay::kInline),
            "TextControlSingleLine");
  EXPECT_EQ(BoxOfInput(tree, u"submit", EDisplay::kFlex), "BlockFlow");
  EXPECT_EQ(BoxOfInput(tree, u"checkbox", EDisplay::kInline), "Inline");
  EXPECT_EQ(BoxOfInput(tree, u"checkbox", EDisplay::kInlineBlock), "BlockFlow");
  EXPECT_EQ(BoxOfInput(tree, u"date", EDisplay::kInline), "BlockFlow");
  EXPECT_EQ(BoxOfInput(tree, u"date", EDisplay::kInlineFlex), "FlexibleBox");
}

TEST(LayoutObjectFactoryTest, SvgAndMathMl) {
  BoxTreeForTest tree;
  Document& document = tree.GetDocument();
  Element& svg =
      *document.CreateElement(html_names::kSvgNamespace, std::nullopt, u"svg");
  Element& path =
      *document.CreateElement(html_names::kSvgNamespace, std::nullopt, u"path");
  Element& math = *document.CreateElement(html_names::kMathMlNamespace,
                                          std::nullopt, u"math");
  const auto inline_style = BoxTreeForTest::Style(EDisplay::kInline);
  EXPECT_EQ(BoxOf(svg, *inline_style), "SVGRoot");
  EXPECT_EQ(BoxOf(svg, *BoxTreeForTest::Style(EDisplay::kNone)), "none");
  EXPECT_EQ(BoxOf(path, *inline_style), "none");
  EXPECT_EQ(BoxOf(math, *BoxTreeForTest::Style(EDisplay::kMath)), "BlockFlow");
  svg.ParserAppendChild(&path);
  Element& inner =
      *document.CreateElement(html_names::kSvgNamespace, std::nullopt, u"svg");
  svg.ParserAppendChild(&inner);
  EXPECT_EQ(BoxOf(inner, *inline_style), "SVGViewportContainer");
  // As an update of the tree of boxes leaves it.
  path.BoxState().parent = &svg;
  EXPECT_EQ(BoxOf(path, *inline_style), "SVGPath");
}

}  // namespace

}  // namespace mitto
