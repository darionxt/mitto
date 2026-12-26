// The texts of counter() and counters(), as Chrome for Testing 157.0.8103.79
// gives them in DOMSnapshot.captureSnapshot for the same markup.

#include "mitto/dom/counters_attachment_context.h"

#include <string>
#include <string_view>

#include "base/strings/strcat.h"
#include "base/strings/utf_string_conversions.h"
#include "mitto/dom/document.h"
#include "mitto/dom/element.h"
#include "mitto/dom/layout_tree_builder_traversal.h"
#include "mitto/dom/node.h"
#include "mitto/layout/casting.h"
#include "mitto/layout/layout_object.h"
#include "mitto/layout/layout_text.h"
#include "mitto/style/computed_style_constants.h"
#include "mitto/test/dom/boxed_document.h"
#include "mitto/test/unit_test.h"

namespace mitto {

namespace {

std::string TextOf(const LayoutObject* box) {
  std::string text;
  for (const LayoutObject* object = box; object;
       object = object->NextInPreOrder(box)) {
    if (const auto* const part = DynamicTo<LayoutText>(object)) {
      text += base::UTF16ToUTF8(part->TransformedText());
    }
  }
  return text;
}

void AppendTexts(const Element& element, std::string& texts) {
  const std::u16string* const id = element.FindAttribute(u"id");
  for (const Node* const node :
       layout_tree_builder_traversal::Children(element)) {
    if (!node->IsElementNode()) {
      continue;
    }
    const auto& child = static_cast<const Element&>(*node);
    if (child.GetPseudoId() == kPseudoIdNone) {
      AppendTexts(child, texts);
    } else if (id && child.GetPseudoId() != kPseudoIdMarker) {
      base::StrAppend(
          &texts, {texts.empty() ? "" : " ", base::UTF16ToUTF8(*id),
                   child.GetPseudoId() == kPseudoIdBefore ? "(" : "::after(",
                   TextOf(child.GetLayoutObject()), ")"});
    }
  }
}

// The text in ::before and ::after of each element with an ID, in the order of
// the tree, such as "a(1) a::after(2)".
std::string Texts(const BoxedDocument& document) {
  document.Update();
  std::string texts;
  AppendTexts(*(*document).DocumentElement(), texts);
  return texts;
}

std::string Texts(std::u16string_view markup) {
  return Texts(BoxedDocument(markup));
}

}  // namespace

TEST(CountersTest, Lists) {
  EXPECT_EQ(Texts(uR"HTML(
    <style>[id]::before { content: counters(list-item, ".") }</style>
    <body>
    <ol id=a><li id=b><li id=c><ol><li id=d><li id=e value=7><li id=f></ol>
    <li id=g></ol><ol start=3><li id=h><li id=i></ol><ul><li id=j><ul>
    <li id=k></ul></ul>
  )HTML"),
            "a(0) b(1) c(2) d(2.1) e(2.2) f(2.3) g(3) h(3) i(4) j(1) k(1.1)");
}

TEST(CountersTest, ReversedLists) {
  EXPECT_EQ(Texts(uR"HTML(
    <style>[id]::before { content: counters(list-item, ".") }</style>
    <body>
    <ol reversed><li id=a><li><ol><li id=b></ol><li id=c><div><li id=d></div>
    </ol><ol reversed start=9><li id=e><li id=f value=2><li id=g></ol>
    <ol reversed><ul><li id=h></ul><li id=i></ol>
  )HTML"),
            "a(0) b(-1.1) c(-2) d(-3) e(9) f(8) g(7) h(1.1) i(0)");
}

TEST(CountersTest, ItemsWithoutAList) {
  EXPECT_EQ(Texts(uR"HTML(
    <style>[id]::before { content: counters(list-item, ".") }</style>
    <body>
    <li id=a><li id=b><div><li id=c></div><div style="display:list-item" id=d>
    </div><li id=e style="display:block"><li id=f>
  )HTML"),
            "a(1) b(2) c(3) d(3) e(3) f(4)");
}

TEST(CountersTest, OtherLists) {
  EXPECT_EQ(Texts(uR"HTML(
    <style>[id]::before { content: counters(list-item, ".") }</style>
    <body>
    <menu><li id=a><li id=b></menu><dir><li id=c><li id=d></dir>
    <ol style="display:contents"><li id=e><li id=f></ol><ol><li id=g><li id=h>
    </ol>
  )HTML"),
            "a(1) b(2) c(1) d(2) e(3) f(4) g(1) h(2)");
}

TEST(CountersTest, AttributesOutOfRange) {
  EXPECT_EQ(Texts(uR"HTML(
    <style>[id]::before { content: counters(list-item, ".") }</style>
    <body>
    <ol start=x><li id=a></ol><ol start=-2><li id=b><li id=c></ol>
    <ol start=2147483647><li id=d><li id=e></ol><ol><li id=f value="5px">
    <li id=g value=""><li id=h value=-3><li id=i></ol>
  )HTML"),
            "a(1) b(-2) c(-1) d(2147483647) e(2147483647) f(1) g(2) h(3) i(4)");
}

TEST(CountersTest, ListItemInRules) {
  EXPECT_EQ(Texts(uR"HTML(
    <style>
      [id]::before { content: counters(list-item, ".") }
      .r { counter-reset: list-item 10 }
      .i { counter-increment: list-item 3 }
      .s { counter-set: list-item 40 }
    </style>
    <body>
    <ol class=r><li id=a><li id=b class=i><li id=c class=s><li id=d></ol><ol>
    <li id=e class="i s"><li id=f class=r><li id=g></ol>
  )HTML"),
            "a(11) b(14) c(40) d(41) e(40) f(40.10) g(41)");
}

TEST(CountersTest, Scopes) {
  EXPECT_EQ(Texts(uR"HTML(
    <style>
      [id]::before { content: counter(c) "|" counters(c, "-") }
      .r { counter-reset: c }
      .i { counter-increment: c }
    </style>
    <body>
    <div id=a class=i></div><div id=b class=i><div id=c class=r>
    <p id=d class=i></p><p id=e class="r i"></p><p id=f class=i></p></div>
    <div id=g class=i></div></div><div id=h class=r></div><div id=i class=i>
    </div>
  )HTML"),
            "a(1|1) b(2|2) c(0|2-0) d(1|2-1) e(1|2-1-1) f(2|2-2) g(3|3) "
            "h(0|0) i(1|1)");
}

TEST(CountersTest, FirstUseInAChild) {
  EXPECT_EQ(Texts(uR"HTML(
    <style>
      [id]::before { content: counter(c) "|" counters(c, "-") }
      .i { counter-increment: c }
    </style>
    <body>
    <div><p id=a class=i></p><p id=b class=i></p></div><p id=c class=i></p>
    <div><p id=d class=i></p></div>
  )HTML"),
            "a(1|1) b(2|2) c(1|1) d(2|2)");
}

TEST(CountersTest, AllThreeProperties) {
  EXPECT_EQ(Texts(uR"HTML(
    <style>[id]::before { content: counter(c) "|" counters(c, "-") }</style>
    <body>
    <div id=a style="counter-reset:c 5;counter-increment:c 2"></div>
    <div id=b style="counter-reset:c 5;counter-increment:c 2;counter-set:c 9">
    </div><div id=c style="counter-set:c 3"></div>
    <div id=d style="counter-increment:c 1 c 2 c 3"></div>
    <div id=e style="counter-reset:c 1 d 2 c 8"></div>
  )HTML"),
            "a(7|7) b(9|9) c(3|3) d(9|9) e(8|8)");
}

TEST(CountersTest, Limits) {
  EXPECT_EQ(Texts(uR"HTML(
    <style>[id]::before { content: counter(c) "|" counters(c, "-") }</style>
    <body>
    <div id=a style="counter-reset:c 2147483647">
    <p id=b style="counter-increment:c"></p>
    <p id=c style="counter-increment:c -1"></p></div>
    <div id=d style="counter-reset:c 2147483647;counter-increment:c 5"></div>
    <div id=e style="counter-reset:c -2147483648;counter-increment:c -1">
    </div><div id=f style="counter-increment:c 2147483647 c 2147483647"></div>
  )HTML"),
            "a(2147483647|2147483647) b(2147483647|2147483647) "
            "c(2147483646|2147483646) d(2147483647|2147483647) "
            "e(-2147483648|-2147483648) f(-1|-1)");
}

TEST(CountersTest, ElementsWithoutBoxes) {
  EXPECT_EQ(Texts(uR"HTML(
    <style>
      [id]::before { content: counter(c) "|" counters(c, "-") }
      .i { counter-increment: c }
    </style>
    <body>
    <div id=a class=i></div><div class=i style="display:none"><p class=i></p>
    </div><div id=b class=i></div><div class=i id=x style="display:contents">
    </div><div id=c class=i></div><div style="visibility:hidden" class=i>
    </div><div id=d></div>
  )HTML"),
            "a(1|1) b(2|2) x(2|2) c(3|3) d(4|4)");
}

TEST(CountersTest, BoxesOfText) {
  // A line break counts, and <wbr> does not.
  EXPECT_EQ(Texts(uR"HTML(
    <style>
      [id]::before { content: counter(c) }
      .i { counter-increment: c }
    </style>
    <body>
    <b class=i></b><wbr class=i><i id=a></i><br class=i><i id=b></i>
  )HTML"),
            "a(1) b(2)");
}

TEST(CountersTest, HiddenContent) {
  const auto texts = [](std::u16string_view box) {
    return Texts(
        base::StrCat({uR"HTML(
      <style>
        [id]::before { content: counter(c) }
        .i { counter-increment: c }
        .h { content-visibility: hidden }
        u::before { content: "x"; display: block; counter-increment: c 4;
                    content-visibility: hidden }
      </style>
      <body>
      <b class=i></b><i id=a></i>)HTML",
                      box, u"<i id=b></i>"}));
  };
  EXPECT_EQ(texts(u"<div class='h i'></div><div class='h i'></div>"),
            "a(1) b(1)");
  EXPECT_EQ(texts(u"<div class=h style='counter-reset: c 5'></div>"),
            "a(1) b(1)");
  EXPECT_EQ(texts(u"<div class=i hidden=until-found></div>"), "a(1) b(1)");
  EXPECT_EQ(texts(u"<div class='h i' style='display: table-cell'></div>"),
            "a(1) b(1)");
  // These have no content that it hides.
  EXPECT_EQ(texts(u"<div class='h i' style='display: table'></div>"),
            "a(1) b(2)");
  EXPECT_EQ(texts(u"<span class='h i'>x</span>"), "a(1) b(2)");
  EXPECT_EQ(texts(u"<u></u>"), "a(1) b(5)");
}

TEST(CountersTest, HiddenContentInLaterCounts) {
  const BoxedDocument document(
      uR"HTML(
    <style>
      [id]::before { content: counter(c) }
      .i { counter-increment: c }
    </style>
    <body>
    <b class=i></b><i id=a></i>
    <div class=i style="content-visibility: hidden"></div><i id=b></i>
  )HTML");
  EXPECT_EQ(Texts(document), "a(1) b(1)");
  document.SetClass(u"b", u"i");
  EXPECT_EQ(Texts(document), "a(1) b(3)");
  document.SetClass(u"b", u"");
  EXPECT_EQ(Texts(document), "a(1) b(2)");
}

TEST(CountersTest, PseudoElementsInLaterCounts) {
  const BoxedDocument document(
      uR"HTML(
    <style>
      #a::before, #b::before, .t::before { content: counter(c) }
      .q::before { content: "x" }
      .l::before { content: "label" / counter(c) }
    </style>
    <body>
    <b style="counter-increment: c"></b><i id=a></i>
    <div style="counter-increment: c; content-visibility: hidden"></div>
    <textarea id=area></textarea><u id=u></u><i id=b></i>
  )HTML");
  EXPECT_EQ(Texts(document), "a(1) b(1)");
  // It gets the style, but no box.
  document.SetClass(u"area", u"t");
  EXPECT_EQ(Texts(document), "a(1) area() b(1)");
  document.SetClass(u"u", u"q");
  EXPECT_EQ(Texts(document), "a(1) area() u(x) b(1)");
  document.SetClass(u"u", u"l");
  EXPECT_EQ(Texts(document), "a(1) area() u(label) b(2)");
}

TEST(CountersTest, SizeContainers) {
  const auto texts = [](std::u16string_view box) {
    return Texts(
        base::StrCat({uR"HTML(
      <style>
        [id]::before { content: counter(c) }
        .i { counter-increment: c }
        .c { container-type: inline-size }
      </style>
      <body>
      <b class=i></b><i id=a></i>)HTML",
                      box, u"<i id=b></i>"}));
  };
  EXPECT_EQ(texts(u"<div class='c i'></div>"), "a(1) b(1)");
  EXPECT_EQ(texts(u"<div class='c i'><p>x</p></div>"), "a(1) b(1)");
  EXPECT_EQ(texts(u"<div class=c style='counter-reset: c 5'><p>x</p></div>"),
            "a(1) b(1)");
  EXPECT_EQ(texts(u"<div class=i style='container-type: size'></div>"),
            "a(1) b(1)");
  EXPECT_EQ(texts(u"<div class='c i' style='position: absolute'></div>"),
            "a(1) b(1)");
  EXPECT_EQ(
      texts(u"<div class='c i'><p class=i style='display: none'></p></div>"),
      "a(1) b(1)");
  EXPECT_EQ(texts(u"<div class='c i'><p style='contain: style'>x</p></div>"),
            "a(1) b(1)");
  // What is in these has all counted again.
  EXPECT_EQ(texts(u"<div class='c i'><i id=x></i></div>"), "a(1) x(2) b(2)");
  EXPECT_EQ(texts(u"<div class='c i' id=x></div>"), "a(1) x(2) b(2)");
  EXPECT_EQ(texts(u"<div class='c i'><b class=i></b></div>"), "a(1) b(2)");
  EXPECT_EQ(
      texts(
          u"<div class='c i'><p class=i style='display: contents'></p></div>"),
      "a(1) b(2)");
  EXPECT_EQ(texts(u"<div class='c i'><div class=c><b class=i></b></div></div>"),
            "a(1) b(2)");
  EXPECT_EQ(texts(u"<div class=i style='content-visibility: hidden'></div>"
                  u"<div class=c><b class=i></b></div>"),
            "a(1) b(2)");
  // Those that do not wait for a size.
  EXPECT_EQ(texts(u"<span class='c i'>x</span>"), "a(1) b(2)");
  EXPECT_EQ(texts(u"<div class='c i' style='display: table'></div>"),
            "a(1) b(2)");
  EXPECT_EQ(texts(u"<fieldset class='c i'></fieldset>"), "a(1) b(2)");
  EXPECT_EQ(texts(u"<button class='c i'></button>"), "a(1) b(2)");
  EXPECT_EQ(texts(u"<div class=i style='container-type: scroll-state'></div>"),
            "a(1) b(2)");
  EXPECT_EQ(
      texts(u"<div class='c i' style='scroll-marker-group: after'></div>"),
      "a(1) b(2)");
  EXPECT_EQ(texts(u"<style>.s::scroll-button(*) { content: 'x' }</style>"
                  u"<div class='c i s' style='overflow: auto'></div>"),
            "a(1) b(2)");
}

TEST(CountersTest, PseudoElementsInASizeContainer) {
  const auto texts = [](std::u16string_view content) {
    return Texts(
        base::StrCat({uR"HTML(
      <style>
        [id]::before, .t::before { content: counter(c) }
        .l::before { content: "label" / counter(c) }
        .q::before { content: "x" }
        .i { counter-increment: c }
        .h { content-visibility: hidden }
      </style>
      <body>
      <b class=i></b><i id=a></i>
      <div class=i style="container-type: inline-size">)HTML",
                      content, u"</div><i id=b></i>"}));
  };
  EXPECT_EQ(texts(u"<b class=t></b>"), "a(1) b(2)");
  EXPECT_EQ(texts(u"<b class=l></b>"), "a(1) b(2)");
  EXPECT_EQ(texts(u"<b class=q></b>"), "a(1) b(1)");
  // It has the style, but no box.
  EXPECT_EQ(texts(u"<textarea class=t></textarea>"), "a(1) b(1)");
  // What is hidden in it has no style yet.
  EXPECT_EQ(texts(u"<div class=h><b class=i></b></div>"), "a(1) b(1)");
  EXPECT_EQ(texts(u"<div class=h><b class=t></b></div>"), "a(1) b(1)");
  // Its own style is there, and counts in the container alone.
  EXPECT_EQ(texts(u"<div class='h i'></div>"), "a(1) b(2)");
}

TEST(CountersTest, ListItemsInASizeContainer) {
  const auto texts = [](std::u16string_view type) {
    return Texts(base::StrCat(
        {u"<style>[id]::before { content: counter(list-item) }</style>"
         u"<body style='container-type: ",
         type, u"'><ol><li id=a value=7><li id=b></ol>"}));
  };
  EXPECT_EQ(texts(u"normal"), "a(1) b(2)");
  EXPECT_EQ(texts(u"inline-size"), "a(7) b(1)");
}

TEST(CountersTest, CountersOfPseudoElements) {
  EXPECT_EQ(Texts(uR"HTML(
    <style>
      [id]::before { counter-increment: c; content: counter(c) }
      [id]::after { content: counters(c, "."); counter-reset: c 4 }
      .m { display: list-item }
      .m::marker { counter-increment: c 100 }
    </style>
    <body>
    <div id=a></div><div id=b class=m><p id=c></p></div><div id=d></div>
  )HTML"),
            "a(1) a::after(4) b(1) c(2) c::after(2.4) b::after(4) d(1) "
            "d::after(4)");
}

TEST(CountersTest, Containment) {
  EXPECT_EQ(Texts(uR"HTML(
    <style>
      [id]::before { content: counter(c) "|" counters(c, "-") }
      .r { counter-reset: c 3 }
      .i { counter-increment: c }
      .s { contain: style }
    </style>
    <body>
    <div class=r><div id=a class="i s"><p id=b class=i></p><p id=c class=i>
    </p></div><div id=d class=i></div><div class=s><p id=e></p>
    <p id=f class=r></p></div><p id=g></p></div>
  )HTML"),
            "a(4|4) b(1|4-1) c(2|4-2) d(5|5) e(5|5) f(3|5-3) g(5|5)");
}

TEST(CountersTest, ListItemsInContainment) {
  EXPECT_EQ(Texts(uR"HTML(
    <style>[id]::before { content: counters(list-item, ".") }</style>
    <body>
    <ol><li id=a><li style="contain:style" id=b><div><li id=c><li id=d></div>
    </li><li id=e></ol>
  )HTML"),
            "a(1) b(2) c(3) d(4) e(5)");
}

TEST(CountersTest, StylesOfText) {
  EXPECT_EQ(Texts(uR"HTML(
    <style>
      @counter-style own {
        system: extends decimal;
        negative: m;
        pad: 3 "0"
      }
      [id] { counter-reset: c 3 d -3 }
      #a::before { content: counter(c, own) }
      #b::before { content: counter(d, own) }
      #c::before { content: counter(c, none) "x" }
      #d::before { content: counter(c, nothing) }
      #e::before { content: counter(c, symbols("*")) }
      #f::before { content: counter(c, symbols(cyclic "a" "b")) }
      #g::before { content: counter(nothing) }
      #h::before { content: counters(nothing, "-",own) }
      #i::before { content: counter(c, DISC) counter(c, Upper-Roman) }
      #j::before { content: counters(c, "") }
    </style>
    <body>
    <div id=a></div><div id=b></div><div id=c></div><div id=d></div><div id=e>
    </div><div id=f></div><div id=g></div><div id=h></div><div id=i></div>
    <div id=j><p id=j></p></div>
  )HTML"),
            "a(003) b(m03) c(x) d(3) e(***) f(a) g(0) h(000) i(\u2022III) "
            "j(3) j(33)");
}

TEST(CountersTest, ShadowTrees) {
  EXPECT_EQ(Texts(uR"HTML(
    <style>
      @counter-style own { symbols: D }
      @counter-style outer { symbols: O }
      [id] { counter-increment: c }
      [id]::before { content: counter(c, own) }
    </style>
    <body>
    <div id=a></div><div id=b><template shadowrootmode=open><style>
      @counter-style own { symbols: S }
      [id] { counter-increment: c }
      [id]::before { content: counter(c, own) counter(c, outer) }
    </style>
    <p id=c></p><slot></slot><p id=d></p></template><p id=e></p></div>
    <div id=f></div>
  )HTML"),
            "a(D) b(DD) c(SSSOOO) e(DDDD) d(SSSSSOOOOO) f(DDDDDD)");
}

// The name of a counter style is one of the tree whose sheet has it.
TEST(CountersTest, StylesOfOtherTrees) {
  EXPECT_EQ(Texts(uR"HTML(
    <style>
      @counter-style own { symbols: D }
      #h::part(p)::before { content: counter(c, own) }
    </style>
    <body>
    <div id=h><template shadowrootmode=open><style>
      @counter-style own { symbols: S }
      :host { counter-reset: c 1 }
      :host::before, ::slotted(*)::before, #b::before {
        content: counter(c, own)
      }
    </style><p id=a part=p></p><p id=b></p><slot></slot></template><p id=c></p>
    </div>
  )HTML"),
            "h(S) a(D) b(S) c(S)");
}

TEST(CountersTest, SlottedItems) {
  EXPECT_EQ(Texts(uR"HTML(
    <style>[id]::before { content: counters(list-item, ".") }</style>
    <body>
    <div><template shadowrootmode=open>
    <style>[id]::before { content: counters(list-item, ".") }</style>
    <ol><slot name=x></slot><li id=a><slot></slot></ol></template><li id=b>
    <li id=c slot=x></div>
  )HTML"),
            "c(1) a(2) b(3)");
}

// As Chrome writes them anew: only when counter properties or containment of
// an element change, when one with them comes or goes, or with a new counter().
TEST(CountersTest, ChangedItems) {
  const BoxedDocument document(
      u"<style>@counter-style own { symbols: X }</style>"
      u"<style id=s>@counter-style own { symbols: Y }</style>"
      u"<style>[id]::before { content: counter(list-item, own) }</style>"
      u"<body><ol id=l><li id=a><li id=b><li id=c value=5></ol>");
  EXPECT_EQ(Texts(document), "l(0) a(Y) b(YY) c(YYY)");
  document.SetStyle(u"b", u"display: none");
  EXPECT_EQ(Texts(document), "l(0) a(Y) c(YYY)");
  document.SetStyle(u"b", u"");
  EXPECT_EQ(Texts(document), "l(0) a(Y) b(YY) c(YYYYY)");
  document.ById(u"a").SetAttributeWithoutValidation(u"value", u"2");
  EXPECT_EQ(Texts(document), "l(0) a(Y) b(YY) c(YYYYY)");
  document.SetStyle(u"c", u"counter-increment: list-item 2");
  EXPECT_EQ(Texts(document), "l(0) a(YY) b(Y) c(YYY)");
  document.Remove(u"a");
  EXPECT_EQ(Texts(document), "l(0) b(Y) c(YYY)");
  document.Remove(u"s");
  EXPECT_EQ(Texts(document), "l(0) b(Y) c(YYY)");
  document.SetStyle(u"l", u"display: none");
  EXPECT_EQ(Texts(document), "");
  document.SetStyle(u"l", u"");
  EXPECT_EQ(Texts(document), "l(0) b(X) c(XXX)");
}

TEST(CountersTest, ChangedDirectives) {
  const BoxedDocument document(
      u"<style>[id]::before { content: counters(c, \".\") }"
      u".i { counter-increment: c }</style><body>"
      u"<div id=a class=i><p id=b class=i></p><p id=c class=i></p></div>"
      u"<div id=d class=i></div>");
  EXPECT_EQ(Texts(document), "a(1) b(2) c(3) d(4)");
  document.SetStyle(u"b", u"display: none");
  EXPECT_EQ(Texts(document), "a(1) c(2) d(3)");
  document.SetStyle(u"b", u"");
  EXPECT_EQ(Texts(document), "a(1) b(2) c(3) d(4)");
  document.SetStyle(u"a", u"contain: style");
  EXPECT_EQ(Texts(document), "a(1) b(1.1) c(1.2) d(2)");
  document.SetStyle(u"a", u"counter-reset: c 4");
  EXPECT_EQ(Texts(document), "a(5) b(6) c(7) d(8)");
  document.Remove(u"c");
  EXPECT_EQ(Texts(document), "a(5) b(6) d(7)");
  document.SetClass(u"d", u"");
  EXPECT_EQ(Texts(document), "a(5) b(6) d(6)");
  document.SetStyle(u"a", u"");
  EXPECT_EQ(Texts(document), "a(1) b(2) d(2)");
}

// The `value` of an item counts from the first change on.
// As in Chrome, the box of an element alone has nothing counted again, so that
// one in `display: contents` still counts if it had a box before.
TEST(CountersTest, ChangedBoxes) {
  const BoxedDocument document(
      u"<style>i { counter-increment: c } #b::before { content: counter(c) }"
      u"</style><body><i id=a></i><div id=w><i></i></div><div id=b></div>");
  const auto text_with = [&](std::u16string_view id,
                             std::u16string_view display) {
    document.SetStyle(id, base::StrCat({u"display: ", display}));
    return Texts(document);
  };
  EXPECT_EQ(Texts(document), "b(2)");
  EXPECT_EQ(text_with(u"a", u"contents"), "b(2)");
  EXPECT_EQ(text_with(u"a", u"block"), "b(2)");
  EXPECT_EQ(text_with(u"a", u"none"), "b(0)");
  EXPECT_EQ(text_with(u"a", u"inline"), "b(2)");
  EXPECT_EQ(text_with(u"a", u"contents"), "b(2)");
  EXPECT_EQ(text_with(u"a", u"none"), "b(0)");
  EXPECT_EQ(text_with(u"a", u"contents"), "b(0)");
  EXPECT_EQ(text_with(u"w", u"contents"), "b(0)");
  EXPECT_EQ(text_with(u"w", u"none"), "b(0)");
  EXPECT_EQ(text_with(u"w", u"contents"), "b(1)");
  EXPECT_EQ(text_with(u"w", u"block"), "b(1)");
}

TEST(CountersTest, ChangedValues) {
  const BoxedDocument document(
      u"<style>[id]::before { content: counter(list-item) }</style><body>"
      u"<ol id=l><li id=a value=5><li id=b>"
      u"<li id=d style=\"display: none\"></ol>");
  EXPECT_EQ(Texts(document), "l(0) a(1) b(2)");
  document.ById(u"a").SetAttributeWithoutValidation(u"title", u"x");
  EXPECT_EQ(Texts(document), "l(0) a(1) b(2)");
  document.ById(u"b").SetAttributeWithoutValidation(u"value", u"9");
  EXPECT_EQ(Texts(document), "l(0) a(1) b(2)");
  document.SetStyle(u"b", u"color: red");
  EXPECT_EQ(Texts(document), "l(0) a(1) b(2)");
  document.SetStyle(u"d", u"");
  EXPECT_EQ(Texts(document), "l(0) a(5) b(9) d(1)");
  document.ById(u"l").SetAttributeWithoutValidation(u"start", u"3");
  EXPECT_EQ(Texts(document), "l(0) a(5) b(9) d(1)");
  (*document).DocumentElement()->SetAttributeWithoutValidation(
      u"style", u"display: none");
  EXPECT_EQ(Texts(document), "");
  (*document).DocumentElement()->SetAttributeWithoutValidation(u"style", u"");
  EXPECT_EQ(Texts(document), "l(2) a(3) b(4) d(5)");
}

}  // namespace mitto
