// The boxes of list items and the texts of their markers. The texts are as
// Chrome for Testing 157.0.8103.79 gives them in DOMSnapshot.captureSnapshot
// for the same markup.

#include <string>
#include <string_view>

#include "base/strings/strcat.h"
#include "base/strings/utf_string_conversions.h"
#include "mitto/dom/document.h"
#include "mitto/dom/element.h"
#include "mitto/dom/layout_tree_builder_traversal.h"
#include "mitto/dom/node.h"
#include "mitto/dom/pseudo_element.h"
#include "mitto/fonts/font.h"
#include "mitto/fonts/font_height.h"
#include "mitto/fonts/simple_font_data.h"
#include "mitto/geometry/layout_unit.h"
#include "mitto/geometry/physical_size.h"
#include "mitto/layout/casting.h"
#include "mitto/layout/layout_box.h"
#include "mitto/layout/layout_object.h"
#include "mitto/layout/layout_text.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/computed_style_constants.h"
#include "mitto/style/style_font.h"
#include "mitto/test/dom/boxed_document.h"
#include "mitto/test/unit_test.h"

namespace mitto {

namespace {

void AppendMarkers(const Element& element, std::string& texts) {
  const std::u16string* const id = element.FindAttribute(u"id");
  for (const Node* const node :
       layout_tree_builder_traversal::Children(element)) {
    if (!node->IsElementNode()) {
      continue;
    }
    const auto& child = static_cast<const Element&>(*node);
    if (child.GetPseudoId() == kPseudoIdNone) {
      AppendMarkers(child, texts);
      continue;
    }
    const LayoutObject* const marker = child.GetLayoutObject();
    if (!id || child.GetPseudoId() != kPseudoIdMarker || !marker) {
      continue;
    }
    std::string text;
    for (const LayoutObject* object = marker; object;
         object = object->NextInPreOrder(marker)) {
      if (const auto* const part = DynamicTo<LayoutText>(object)) {
        text += base::UTF16ToUTF8(part->TransformedText());
      }
    }
    if (!text.empty()) {
      base::StrAppend(&texts, {texts.empty() ? "" : " ", base::UTF16ToUTF8(*id),
                               "(", text, ")"});
    }
  }
}

// The text in the marker of each element with an ID, if it has some, in the
// order of the tree, such as "a(1. ) b(2. )".
std::string Markers(const BoxedDocument& document) {
  document.Update();
  std::string texts;
  AppendMarkers(*(*document).DocumentElement(), texts);
  return texts;
}

std::string Markers(std::u16string_view markup) {
  return Markers(BoxedDocument(markup));
}

}  // namespace

// The marker is the first child, also before ::before, and an outside one does
// not make the item one of inline children.
TEST(ListItemsTest, Boxes) {
  const struct {
    std::u16string_view markup;
    std::string_view boxes;
  } kCases[] = {
      {u"<ol><li>x</ol>", "ol(li(::marker('1. ') 'x'))"},
      {u"<ol><li></ol>", "ol(li(::marker('1. ')))"},
      {u"<ol><li><p>x</p></ol>", "ol(li(::marker('1. ') p('x')))"},
      {u"<ol><li>x<p>y</p></ol>", "ol(li(::marker('1. ') *('x') p('y')))"},
      {u"<ol><li> <ul></ul></li></ol>", "ol(li(::marker('1. ') ul))"},
      {u"<ol style=\"list-style-position: inside\"><li>x</ol>",
       "ol(li(::marker('1. ') 'x'))"},
      {u"<ol style=\"list-style-position: inside\"><li><p>x</p></ol>",
       "ol(li(*(::marker('1. ')) p('x')))"},
      {u"<style>li::before { content: \"b\" }</style><ol><li>x</ol>",
       "ol(li(::marker('1. ') ::before('b') 'x'))"},
      {u"<ol><li style=\"display: inline list-item\">x</ol>",
       "ol(li(::marker('1. ') 'x'))"},
      {u"<ol><li style=\"list-style: none\">x</ol>", "ol(li('x'))"},
      {u"<ol><li style=\"display: block\">x</ol>", "ol(li('x'))"},
  };
  for (const auto& test : kCases) {
    SCOPED_TRACE(base::UTF16ToUTF8(test.markup));
    const BoxedDocument document(base::StrCat({u"<body>", test.markup}));
    EXPECT_EQ(document.Boxes(), test.boxes);
  }
}

// What comes and goes in an item leaves the marker in its place.
TEST(ListItemsTest, ChangedChildren) {
  const BoxedDocument document(
      u"<body><ol><li id=l><p id=p>x</p><b id=b>y</b></ol>");
  EXPECT_EQ(document.Boxes(), "ol(li#l(::marker('1. ') p#p('x') *(b#b('y'))))");
  document.SetStyle(u"p", u"display: none");
  EXPECT_EQ(document.Boxes(), "ol(li#l(::marker('1. ') b#b('y')))");
  document.SetStyle(u"p", u"");
  EXPECT_EQ(document.Boxes(), "ol(li#l(::marker('1. ') p#p('x') *(b#b('y'))))");
  document.Remove(u"b");
  EXPECT_EQ(document.Boxes(), "ol(li#l(::marker('1. ') p#p('x')))");
  document.SetStyle(u"l", u"list-style-position: inside");
  EXPECT_EQ(document.Boxes(), "ol(li#l(*(::marker('1. ')) p#p('x')))");
  document.SetStyle(u"l", u"");
  EXPECT_EQ(document.Boxes(), "ol(li#l(::marker('1. ') p#p('x')))");
}

// An image takes the place of the text, with `list-style-type` or without.
TEST(ListItemsTest, Images) {
  EXPECT_EQ(Markers(u"<style>#a{list-style-image:linear-gradient(red,blue)}"
                    u"#c{list-style:none linear-gradient(red,blue)}</style>"
                    u"<body><ol><li id=a><li id=b><li id=c></ol>"),
            "b(2. )");
}

// An outside marker takes no room. One for an image keeps 7 pixels off.
TEST(ListItemsTest, PlaceOfOutsideMarker) {
  const BoxedDocument document(
      u"<body style=\"margin: 0\"><ol style=\"margin: 0\">"
      u"<li id=a><div id=b style=\"height: 20px\"></div>"
      u"<li id=c style=\"list-style-image: url(data:,x)\">"
      u"<div style=\"height: 20px\"></div></ol>");
  EXPECT_EQ(document.Place(u"a"), "760x20@40,0");
  EXPECT_EQ(document.Place(u"b"), "760x20@0,0");
  EXPECT_EQ(document.Place(u"c"), "760x20@40,20");
}

// Nor does it beside a line, which it leaves where it is without a marker, from
// either side and with an indent, also before a block, where the text gives the
// line a baseline in quirks mode. An item without content has a line for it.
TEST(ListItemsTest, LineBesideOutsideMarker) {
  constexpr std::u16string_view kMarkup =
      u"<style>body, ol { margin: 0 } li { line-height: 10px }"
      u"i { display: inline-block; vertical-align: top;"
      u" width: 10px; height: 10px }</style>"
      u"<body><ol style=\"padding: 0 0 0 40px; width: 300px\">"
      u"<li id=a><i id=b></i></li>"
      u"<li id=c style=\"width: max-content\"><i></i></li>"
      u"<li dir=rtl><i id=d></i></li>"
      u"<li style=\"text-indent: 20px\"><i id=e></i></li>"
      u"<li style=\"text-indent: 20px\"><i id=f></i>x<p></p><i id=g></i></li>"
      u"<li id=h></li></ol>";
  const BoxedDocument document(kMarkup);
  const BoxedDocument unmarked(
      std::u16string(kMarkup).append(u"<style>li { list-style: none }"));
  EXPECT_EQ(document.Place(u"a"), "300x10@40,0");
  EXPECT_EQ(document.Place(u"b"), "10x10@0,0");
  EXPECT_EQ(document.Place(u"c"), "10x10@40,10");
  EXPECT_EQ(document.Place(u"d"), "10x10@290,0");
  EXPECT_EQ(document.Place(u"e"), "10x10@20,0");
  for (const std::u16string_view id :
       {u"a", u"b", u"c", u"d", u"e", u"f", u"g"}) {
    EXPECT_EQ(document.Place(id), unmarked.Place(id));
  }
  EXPECT_EQ(document.Place(u"f"), "10x10@20,0");
  EXPECT_EQ(document.Place(u"h"), "300x10@40,76");
  EXPECT_EQ(unmarked.Place(u"h"), "300x0@40,76");
}

// The text of a marker and of a counter follows the style of its
// pseudo-element.
TEST(ListItemsTest, ChangedStyles) {
  constexpr std::u16string_view kMarkup =
      u"<style>li { width: max-content }"
      u"::marker { font-size: var(--size); content: counter(list-item) }"
      u"b { display: inline-block }"
      u"b::before { font-size: var(--size); content: counter(list-item) }"
      u"</style><body><ol id=l style=\"--size: 40px\">"
      u"<li id=a><p></p></li><li><b id=b></b></li></ol>";
  const BoxedDocument large(kMarkup);
  const BoxedDocument document(kMarkup);
  document.SetStyle(u"l", u"--size: 10px");
  const std::string small_marker = document.Place(u"a");
  const std::string small_counter = document.Place(u"b");
  document.SetStyle(u"l", u"--size: 40px");
  EXPECT_NE(small_marker, large.Place(u"a"));
  EXPECT_NE(small_counter, large.Place(u"b"));
  EXPECT_EQ(document.Place(u"a"), large.Place(u"a"));
  EXPECT_EQ(document.Place(u"b"), large.Place(u"b"));
}

TEST(ListItemsTest, Lists) {
  EXPECT_EQ(
      Markers(u"<style>[id]::before{content:counters(list-item,\".\")}</style>"
              u"<body><ol id=a><li id=b><li id=c><ol><li id=d><li id=e value=7>"
              u"<li id=f></ol><li id=g></ol><ol start=3><li id=h><li id=i></ol>"
              u"<ul><li id=j><ul><li id=k></ul></ul>"),
      "b(1. ) c(2. ) d(1. ) e(7. ) f(8. ) g(3. ) h(3. ) i(4. ) "
      "j(\u2022 ) k(\u25e6 )");
}

TEST(ListItemsTest, ReversedLists) {
  EXPECT_EQ(
      Markers(
          u"<style>[id]::before{content:counters(list-item,\".\")}</style>"
          u"<body><ol reversed><li id=a><li><ol><li id=b></ol><li id=c><div>"
          u"<li id=d></div></ol><ol reversed start=9><li id=e>"
          u"<li id=f value=2><li id=g></ol><ol reversed><ul><li id=h></ul>"
          u"<li id=i></ol>"),
      "a(4. ) b(1. ) c(2. ) d(1. ) e(9. ) f(2. ) g(1. ) h(\u25e6 ) "
      "i(1. )");
}

TEST(ListItemsTest, ItemsWithoutAList) {
  EXPECT_EQ(
      Markers(u"<style>[id]::before{content:counters(list-item,\".\")}</style>"
              u"<body><li id=a><li id=b><div><li id=c></div>"
              u"<div style=\"display:list-item\" id=d></div>"
              u"<li id=e style=\"display:block\"><li id=f>"),
      "a(\u2022 ) b(\u2022 ) c(\u2022 ) d(\u2022 ) f(\u2022 )");
}

TEST(ListItemsTest, OtherLists) {
  EXPECT_EQ(
      Markers(
          u"<style>[id]::before{content:counters(list-item,\".\")}</style>"
          u"<body><menu><li id=a><li id=b></menu><dir><li id=c><li id=d></dir>"
          u"<ol style=\"display:contents\"><li id=e><li id=f></ol><ol>"
          u"<li id=g><li id=h></ol>"),
      "a(\u2022 ) b(\u2022 ) c(\u2022 ) d(\u2022 ) e(1. ) f(2. ) "
      "g(1. ) h(2. )");
}

TEST(ListItemsTest, AttributesOutOfRange) {
  EXPECT_EQ(
      Markers(u"<style>[id]::before{content:counters(list-item,\".\")}</style>"
              u"<body><ol start=x><li id=a></ol><ol start=-2><li id=b><li id=c>"
              u"</ol><ol start=2147483647><li id=d><li id=e></ol><ol>"
              u"<li id=f value=\"5px\"><li id=g value=\"\"><li id=h value=-3>"
              u"<li id=i></ol>"),
      "a(1. ) b(-2. ) c(-1. ) d(2147483647. ) e(2147483647. ) f(5. ) "
      "g(6. ) h(-3. ) i(-2. )");
}

TEST(ListItemsTest, ListItemInRules) {
  EXPECT_EQ(
      Markers(u"<style>[id]::before{content:counters(list-item,\".\")}"
              u".r{counter-reset:list-item 10}.i{counter-increment:list-item 3}"
              u".s{counter-set:list-item 40}</style><body><ol class=r><li id=a>"
              u"<li id=b class=i><li id=c class=s><li id=d></ol><ol>"
              u"<li id=e class=\"i s\"><li id=f class=r><li id=g></ol>"),
      "a(1. ) b(4. ) c(40. ) d(41. ) e(40. ) f(41. ) g(42. )");
}

TEST(ListItemsTest, CountersOfPseudoElements) {
  EXPECT_EQ(
      Markers(
          u"<style>[id]::before{counter-increment:c;content:counter(c)}"
          u"[id]::after{content:counters(c,\".\");counter-reset:c 4}"
          u".m{display:list-item}.m::marker{counter-increment:c 100}</style>"
          u"<body><div id=a></div><div id=b class=m><p id=c></p></div>"
          u"<div id=d></div>"),
      "b(\u2022 )");
}

TEST(ListItemsTest, ListItemsInContainment) {
  EXPECT_EQ(
      Markers(
          u"<style>[id]::before{content:counters(list-item,\".\")}</style>"
          u"<body><ol><li id=a><li style=\"contain:style\" id=b><div><li id=c>"
          u"<li id=d></div></li><li id=e></ol>"),
      "a(1. ) b(2. ) c(3. ) d(4. ) e(5. )");
  // A reversed list counts its items without the one that contains style, as
  // Chrome does.
  EXPECT_EQ(Markers(u"<body><ol reversed><li style=\"contain:style\" id=a>"
                    u"<li id=b></ol>"),
            "a(1. ) b(0. )");
}

TEST(ListItemsTest, SlottedItems) {
  EXPECT_EQ(
      Markers(
          u"<style>[id]::before{content:counters(list-item,\".\")}</style>"
          u"<body><div><template shadowrootmode=open>"
          u"<style>[id]::before{content:counters(list-item,\".\")}</style><ol>"
          u"<slot name=x></slot><li id=a><slot></slot></ol></template>"
          u"<li id=b><li id=c slot=x></div>"),
      "c(1. ) a(2. ) b(3. )");
}

TEST(ListItemsTest, Types) {
  EXPECT_EQ(
      Markers(u"<style>@counter-style own{system:numeric;symbols:\"0\" \"1\" "
              u"\"2\";prefix:\"(\";suffix:\") \"}"
              u"@counter-style child{system:extends own}"
              u"@counter-style other{system:extends own;prefix:\""
              u"<\";suffix:\">\"}@counter-style plain{symbols:A "
              u"B}@counter-style dot{system:extends disc}"
              u"</style><body><ol><li id=a style='list-style-type:own'>"
              u"<li id=b style='list-style-type:child'>"
              u"<li id=c style='list-style-type:other'>"
              u"<li id=d style='list-style-type:plain'>"
              u"<li id=e style='list-style-type:dot'>"
              u"<li id=f style='list-style-type:\"x \"'>"
              u"<li id=g style='list-style-type:\"\"'>"
              u"<li id=h style='list-style-type:none'>"
              u"<li id=i style='list-style-type:disc'>"
              u"<li id=j style='list-style-type:disclosure-open'>"
              u"<li id=k style='list-style-type:disclosure-closed'>"
              u"<li id=l style='list-style-type:symbols(\"*\" \"+\")'>"
              u"<li id=m style='list-style-type:symbols(cyclic \"*\" \"+\")'>"
              u"<li id=n style='list-style-type:missing'></ol>"),
      "a((1) ) b((2) ) c(<10>) d(BB. ) e(\u2022 ) f(x ) i(\u2022 ) "
      "j(\u25be ) k(\u25b8 ) l(++++++ ) m(* ) n(14. )");
}

TEST(ListItemsTest, SymbolMarkers) {
  // Chrome's: a style that extends a disclosure one shows its symbol for every
  // number, and one that extends disc does not.
  EXPECT_EQ(
      Markers(u"<style>@counter-style closed{system:extends disclosure-closed;"
              u"range:0 0}@counter-style twice{system:extends closed}"
              u"@counter-style dot{system:extends disc;range:0 0}</style>"
              u"<body><ol><li id=a style='list-style-type:closed'>"
              u"<li id=b style='list-style-type:twice'>"
              u"<li id=c style='list-style-type:dot'></ol>"),
      "a(\u25b8 ) b(\u25b8 ) c(3 )");
}

// A symbol is as wide as its font's size or ascent says, whatever the font has
// for its characters. Each item has a box of 10px after the symbol.
TEST(ListItemsTest, WidthsOfSymbols) {
  const BoxedDocument document(
      u"<!DOCTYPE html><style>@counter-style own{system:extends "
      u"disclosure-closed;suffix:\"xx\"}"
      u"body{font-size:20px}li,b{width:max-content}"
      u"li{list-style-position:inside}"
      u"i{display:inline-block;width:10px}"
      u"b{display:block}div{counter-reset:c 1}"
      u"#one::before{content:counter(c,disclosure-open)}"
      u"#two::before{content:counters(c,'',own)}</style>"
      u"<body><ul><li id=disc style='list-style-type:disc'><i></i></li>"
      u"<li id=square style='list-style-type:square'><i></i></li>"
      u"<li id=open style='list-style-type:disclosure-open'><i></i></li>"
      u"<li id=own style='list-style-type:own'><i></i></li>"
      u"<li id=text style='list-style-type:\"\u2022 \"'><i></i></li></ul>"
      u"<div><div><b id=one></b><b id=two></b></div></div>");
  const auto width = [&document](std::u16string_view id) {
    document.Place(id);
    return To<LayoutBox>(document.ById(id).GetLayoutObject())
        ->StitchedSize()
        .width.ToDouble();
  };
  document.Update();
  const int ascent = document.StyleOf(u"disc")
                         .GetFont()
                         ->GetFont()
                         .PrimaryFont()
                         .metrics()
                         .GetFontHeight()
                         .ascent.ToInt();
  // 0.66 of the font's size, in the units of layout.
  const double triangle = LayoutUnit(13.2).ToDouble();
  // With margins of -1px and the font's size.
  const double disc = (ascent * 2 / 3 + 1) / 2 + 2 - 1 + 20 + 10;
  EXPECT_DOUBLE_EQ(width(u"disc"), disc);
  EXPECT_DOUBLE_EQ(width(u"square"), disc);
  // With a margin of 0.4 of the font's size.
  EXPECT_DOUBLE_EQ(width(u"open"), triangle + 8 + 10);
  EXPECT_DOUBLE_EQ(width(u"own"), triangle + 8 + 10);
  EXPECT_DOUBLE_EQ(width(u"one"), triangle);
  EXPECT_DOUBLE_EQ(width(u"two"), 2 * triangle);

  // A symbol comes with the same text.
  document.SetStyle(u"text", u"list-style-type:disc");
  EXPECT_DOUBLE_EQ(width(u"text"), disc);

  // Outside, its place goes by the font too.
  const auto place = [&document](std::u16string_view id) {
    document.Place(id);
    return To<LayoutBox>(document.ById(id)
                             .GetPseudoElement(kPseudoIdMarker)
                             ->GetLayoutObject())
        ->PhysicalLocation()
        .left.ToDouble();
  };
  document.SetStyle(u"disc", u"list-style:disc outside");
  EXPECT_DOUBLE_EQ(place(u"disc"), -(ascent * 2 / 3) - 8);
  document.SetStyle(u"disc", u"list-style:own outside");
  EXPECT_DOUBLE_EQ(place(u"disc"), -triangle - 8);
}

TEST(ListItemsTest, Content) {
  EXPECT_EQ(
      Markers(
          u"<style>#a::marker{content:\"c\"}#b::marker{content:none}"
          u"#c::marker{content:normal}"
          u"#d::marker{content:counter(list-item) \")\"}#e{list-style:none}"
          u"#e::marker{content:\"e\"}#f{list-style:none}#f::marker{color:red}"
          u"#g::marker{content:\"\"}"
          u"#h::marker{content:\"h\" attr(id) open-quote}"
          u"#i::marker{display:none}</style><body><ol><li id=a><li id=b>"
          u"<li id=c><li id=d><li id=e><li id=f><li id=g><li id=h><li id=i>"
          u"</ol>"),
      "a(c) c(3. ) d(4)) e(e) h(hh\u201c) i(9. )");
}

TEST(ListItemsTest, Displays) {
  EXPECT_EQ(
      Markers(u"<style>#a{display:list-item}#b{display:inline list-item}"
              u"#c{display:flow-root list-item}"
              u"#d{display:inline flow-root list-item}#e{display:block}"
              u"#f{display:contents}#g{display:flex}</style><body><div id=a>x"
              u"</div><div id=b>x</div><div id=c>x</div><div id=d>x</div><ol>"
              u"<li id=e>x</li><li id=f>x</li><li id=g>x</li><li id=h>x</li>"
              u"<li id=i>x</li></ol>"),
      "a(\u2022 ) b(\u2022 ) c(\u2022 ) d(\u2022 ) h(1. ) i(2. )");
}

TEST(ListItemsTest, OtherElements) {
  EXPECT_EQ(
      Markers(
          u"<style>[id]{display:list-item}</style><body><button id=a>x"
          u"</button><input id=b><img id=c><details id=d open><summary id=e>x"
          u"</summary></details><fieldset id=f><legend id=g>x</legend>"
          u"</fieldset><select id=h></select><textarea id=i></textarea>"
          u"<iframe id=j></iframe><video id=k></video>"),
      "d(\u2022 ) e(\u25be ) g(\u2022 )");
}

TEST(ListItemsTest, Summaries) {
  EXPECT_EQ(
      Markers(
          u"<body><details><summary id=a>x</summary></details><details open>"
          u"<summary id=b>x</summary></details><details dir=rtl>"
          u"<summary id=c>x</summary></details>"),
      "a(\u25b8 ) b(\u25be ) c(\u25b8 )");
}

TEST(ListItemsTest, Position) {
  EXPECT_EQ(
      Markers(u"<style>#a{list-style-position:inside}"
              u"#b{list-style-position:outside}</style><body><ol><li id=a>x"
              u"<li id=b>x<li id=c><p>x</p>"
              u"<li id=d style=\"list-style-position:inside\"><p>x</p></ol>"),
      "a(1. ) b(2. ) c(3. ) d(4. )");
}

TEST(ListItemsTest, ShadowTrees) {
  EXPECT_EQ(
      Markers(
          u"<style>@counter-style own{symbols:D}</style><body><div id=h>"
          u"<template shadowrootmode=open><style>@counter-style own{symbols:S}"
          u"ol{list-style-type:own}</style><ol><li id=a><slot></slot></ol>"
          u"</template><li id=b style=\"list-style-type:own\"></div>"),
      "a(S. ) b(DD. )");
}

// An inherited name stays one of the tree whose sheet has it.
TEST(ListItemsTest, StylesOfOtherTrees) {
  EXPECT_EQ(
      Markers(
          u"<style>@counter-style own{symbols:D}</style><body>"
          u"<div style=\"list-style-type:own\"><template shadowrootmode=open>"
          u"<style>@counter-style own{symbols:S}</style><li id=a value=1>"
          u"</template></div><div><template shadowrootmode=open>"
          u"<style>@counter-style own{symbols:S}:host{list-style-type:own}"
          u"</style><slot></slot></template><li id=b value=1></div>"),
      "a(D. ) b(S. )");
}

TEST(ListItemsTest, PseudoElements) {
  EXPECT_EQ(
      Markers(
          u"<style>#a::before{content:\"x\";display:list-item}"
          u"#b::after{content:\"x\";display:list-item}"
          u"#c::before{content:\"x\";display:list-item;list-style-type:decimal}"
          u"</style><body><div id=a></div><div id=b></div><ol><li id=c>"
          u"<li id=d></ol>"),
      "c(1. ) d(3. )");
}

TEST(ListItemsTest, ChangedTypes) {
  const BoxedDocument document(
      u"<style>.x{list-style-type:own}</style><style id=s></style><body>"
      u"<ol id=l><li id=a><li id=b class=x></ol>");
  EXPECT_EQ(Markers(document), "a(1. ) b(2. )");
  document.SetStyle(u"l", u"list-style-type: upper-roman");
  EXPECT_EQ(Markers(document), "a(I. ) b(2. )");
  document.ById(u"s").SetTextContent(u"@counter-style own { symbols: O }");
  EXPECT_EQ(Markers(document), "a(I. ) b(OO. )");
  document.SetStyle(u"a", u"list-style-type: none");
  EXPECT_EQ(Markers(document), "b(OO. )");
  document.SetStyle(u"a", u"list-style-type: \"s\"");
  EXPECT_EQ(Markers(document), "a(s) b(OO. )");
  document.SetStyle(u"a", u"list-style-position: inside");
  EXPECT_EQ(Markers(document), "a(I. ) b(OO. )");
  document.SetStyle(u"a", u"display: block");
  EXPECT_EQ(Markers(document), "b(O. )");
  document.SetStyle(u"a", u"");
  EXPECT_EQ(Markers(document), "a(I. ) b(OO. )");
  document.Remove(u"s");
  EXPECT_EQ(Markers(document), "a(I. ) b(2. )");
}

TEST(ListItemsTest, ChangedLists) {
  const BoxedDocument document(
      u"<body><ol id=l><li id=a><li id=b><li id=c></ol>");
  EXPECT_EQ(Markers(document), "a(1. ) b(2. ) c(3. )");
  document.ById(u"l").SetAttributeWithoutValidation(u"start", u"5");
  EXPECT_EQ(Markers(document), "a(5. ) b(6. ) c(7. )");
  document.ById(u"l").SetAttributeWithoutValidation(u"reversed", u"");
  EXPECT_EQ(Markers(document), "a(5. ) b(4. ) c(3. )");
  document.ById(u"l").RemoveAttribute(u"start");
  EXPECT_EQ(Markers(document), "a(3. ) b(2. ) c(1. )");
  document.Move(u"c", u"l", document.ById(u"l").FirstChild());
  EXPECT_EQ(Markers(document), "c(3. ) a(2. ) b(1. )");
  document.SetStyle(u"a", u"display: none");
  EXPECT_EQ(Markers(document), "c(2. ) b(1. )");
  document.ById(u"b").SetAttributeWithoutValidation(u"value", u"8");
  EXPECT_EQ(Markers(document), "c(2. ) b(8. )");
  document.ById(u"l").RemoveAttribute(u"reversed");
  EXPECT_EQ(Markers(document), "c(1. ) b(8. )");
  document.SetStyle(u"a", u"");
  EXPECT_EQ(Markers(document), "c(1. ) a(2. ) b(8. )");
  document.SetStyle(u"b", u"counter-set: list-item 20");
  EXPECT_EQ(Markers(document), "c(1. ) a(2. ) b(8. )");
  document.Remove(u"b");
  EXPECT_EQ(Markers(document), "c(1. ) a(2. )");
}

TEST(ListItemsTest, ChangedContent) {
  const BoxedDocument document(
      u"<style>.m::marker{content:\"m\"}</style><body><ol><li id=a>x"
      u"<li id=b>x</ol>");
  EXPECT_EQ(Markers(document), "a(1. ) b(2. )");
  document.SetClass(u"a", u"m");
  EXPECT_EQ(Markers(document), "a(m) b(2. )");
  document.ById(u"a").SetTextContent(u"");
  EXPECT_EQ(Markers(document), "a(m) b(2. )");
  document.SetClass(u"a", u"");
  EXPECT_EQ(Markers(document), "a(1. ) b(2. )");
}

TEST(ListItemsTest, ListItems) {
  const BoxedDocument document(
      u"<style>@counter-style own { symbols: X }</style>"
      u"<style id=s>@counter-style own { symbols: Y }</style>"
      u"<style>[id]::before { content: counter(list-item, own) }</style>"
      u"<body><ol id=l><li id=a><li id=b><li id=c value=5></ol>");
  EXPECT_EQ(Markers(document), "a(1. ) b(2. ) c(5. )");
  document.SetStyle(u"b", u"display: none");
  EXPECT_EQ(Markers(document), "a(1. ) c(5. )");
  document.SetStyle(u"b", u"");
  EXPECT_EQ(Markers(document), "a(1. ) b(2. ) c(5. )");
  document.ById(u"a").SetAttributeWithoutValidation(u"value", u"2");
  EXPECT_EQ(Markers(document), "a(2. ) b(3. ) c(5. )");
  document.SetStyle(u"c", u"counter-increment: list-item 2");
  EXPECT_EQ(Markers(document), "a(2. ) b(3. ) c(5. )");
  document.Remove(u"a");
  EXPECT_EQ(Markers(document), "b(1. ) c(5. )");
  document.Remove(u"s");
  EXPECT_EQ(Markers(document), "b(1. ) c(5. )");
  document.SetStyle(u"l", u"display: none");
  EXPECT_EQ(Markers(document), "");
  document.SetStyle(u"l", u"");
  EXPECT_EQ(Markers(document), "b(1. ) c(5. )");
}

TEST(ListItemsTest, ValueOfAnItem) {
  const BoxedDocument document(
      u"<style>[id]::before { content: counter(list-item) }</style><body>"
      u"<ol id=l><li id=a value=5><li id=b>"
      u"<li id=d style=\"display: none\"></ol>");
  EXPECT_EQ(Markers(document), "a(5. ) b(6. )");
  document.ById(u"a").SetAttributeWithoutValidation(u"title", u"x");
  EXPECT_EQ(Markers(document), "a(5. ) b(6. )");
  document.ById(u"b").SetAttributeWithoutValidation(u"value", u"9");
  EXPECT_EQ(Markers(document), "a(5. ) b(9. )");
  document.SetStyle(u"b", u"color: red");
  EXPECT_EQ(Markers(document), "a(5. ) b(9. )");
  document.SetStyle(u"d", u"");
  EXPECT_EQ(Markers(document), "a(5. ) b(9. ) d(10. )");
  document.ById(u"l").SetAttributeWithoutValidation(u"start", u"3");
  EXPECT_EQ(Markers(document), "a(5. ) b(9. ) d(10. )");
  (*document).DocumentElement()->SetAttributeWithoutValidation(
      u"style", u"display: none");
  EXPECT_EQ(Markers(document), "");
  (*document).DocumentElement()->SetAttributeWithoutValidation(u"style", u"");
  EXPECT_EQ(Markers(document), "a(5. ) b(9. ) d(10. )");
}

}  // namespace mitto
