// What `content-visibility: hidden` hides has boxes only from a read of its
// geometry until the next change, and nothing of them shows.

#include <cstdint>
#include <string>
#include <string_view>

#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "mitto/bindings/exception_state.h"
#include "mitto/dom/box_tree.h"
#include "mitto/dom/document.h"
#include "mitto/dom/dom_rect.h"
#include "mitto/dom/dom_rect_list.h"
#include "mitto/dom/element.h"
#include "mitto/dom/html_element.h"
#include "mitto/dom/node.h"
#include "mitto/dom/range.h"
#include "mitto/dom/style_engine.h"
#include "mitto/layout/layout_object.h"
#include "mitto/layout/layout_view.h"
#include "mitto/test/dom/shown_document.h"
#include "mitto/test/unit_test.h"
#include "v8/include/v8-isolate.h"

namespace mitto {

namespace {

constexpr std::u16string_view kHides = u"content-visibility: hidden";

// The size of the box of `id` as a script reads it, and how high that is.
std::string RectOf(const ShownDocument& document, std::u16string_view id) {
  const DOMRect* const rect =
      document.ById(id).GetBoundingClientRectForBinding();
  return base::StrCat({base::NumberToString(rect->Width()), "x",
                       base::NumberToString(rect->Height()), " at ",
                       base::NumberToString(rect->Y())});
}

bool HasBox(const ShownDocument& document, std::u16string_view id) {
  return document.ById(id).GetLayoutObject();
}

BoxTree& BoxesOf(const ShownDocument& document) {
  return *(*document).GetBoxTree();
}

}  // namespace

TEST(HiddenContentTest, ReadGivesBoxesUntilNextChange) {
  const ShownDocument document(
      u"<!doctype html><body style='margin: 0'><div id=o><p id=i "
      u"style='margin: 0; width: 60px; height: 40px'></p></div><div id=b "
      u"style='height: 5px'></div>");
  document.SetStyle(u"o", kHides);
  (*document).UpdateStyleAndLayout();
  EXPECT_FALSE(HasBox(document, u"i"));
  EXPECT_EQ(RectOf(document, u"b"), "800x5 at 0");
  EXPECT_FALSE(HasBox(document, u"i"));

  EXPECT_EQ(RectOf(document, u"i"), "60x40 at 0");
  EXPECT_TRUE(HasBox(document, u"i"));
  EXPECT_TRUE(IsInOpenHiddenContent(document.ById(u"i")));
  EXPECT_FALSE(IsInOpenHiddenContent(document.ById(u"o")));
  // It gives nothing around it a size.
  EXPECT_EQ(RectOf(document, u"o"), "800x0 at 0");
  EXPECT_EQ(RectOf(document, u"b"), "800x5 at 0");
  EXPECT_TRUE(HasBox(document, u"i"));

  document.SetStyle(u"b", u"height: 6px");
  (*document).UpdateStyleAndLayout();
  EXPECT_FALSE(HasBox(document, u"i"));
  EXPECT_FALSE(IsInOpenHiddenContent(document.ById(u"i")));
  EXPECT_EQ(RectOf(document, u"i"), "60x40 at 0");

  document.SetStyle(u"o", u"");
  EXPECT_EQ(RectOf(document, u"b"), "800x6 at 40");
  EXPECT_FALSE(IsInOpenHiddenContent(document.ById(u"i")));
}

TEST(HiddenContentTest, PageWithoutPaysNothing) {
  const ShownDocument document(
      u"<!doctype html><body><div id=a><p id=i>x</p></div>");
  EXPECT_NE(RectOf(document, u"i"), "0x0 at 0");
  const BoxTree& boxes = BoxesOf(document);
  EXPECT_FALSE(boxes.HasHiddenContent());
  EXPECT_FALSE(MayBeInHiddenContent(document.ById(u"i")));

  const uint64_t count = (*document).GetStyleEngine()->MadeStyleCount();
  const LayoutObject* const box = document.ById(u"i").GetLayoutObject();
  EXPECT_FALSE(BoxesOf(document).OpenHiddenContentAround(
      document.ById(u"i"), /*includes_self=*/true, /*only_auto=*/false,
      BoxTree::ForcedPhase::kLayout));
  EXPECT_NE(RectOf(document, u"i"), "0x0 at 0");
  EXPECT_EQ((*document).GetStyleEngine()->MadeStyleCount(), count);
  EXPECT_EQ(document.ById(u"i").GetLayoutObject(), box);
  EXPECT_FALSE(boxes.HasOpenHiddenContent());
  // Nor does one that no longer hides anything.
  document.SetStyle(u"a", kHides);
  EXPECT_NE(RectOf(document, u"i"), "0x0 at 0");
  EXPECT_TRUE(boxes.HasHiddenContent());
  EXPECT_TRUE(boxes.HasOpenHiddenContent());
  document.SetStyle(u"a", u"");
  (*document).UpdateStyleAndLayout();
  EXPECT_FALSE(boxes.HasHiddenContent());
  EXPECT_FALSE(boxes.HasOpenHiddenContent());
}

TEST(HiddenContentTest, OnlyWhatIsAroundOpens) {
  const ShownDocument document(
      u"<!doctype html><body style='margin: 0'><style>p { margin: 0; height: "
      u"10px } div { content-visibility: hidden }</style><div id=a><p "
      u"id=i></p><div id=b><p id=j></p><div id=c><p id=k></p></div></div>"
      u"<p id=l></p></div><div id=d><p id=m></p></div>");
  EXPECT_EQ(RectOf(document, u"l"), "800x10 at 10");
  EXPECT_TRUE(HasBox(document, u"i"));
  EXPECT_TRUE(HasBox(document, u"b"));
  EXPECT_FALSE(HasBox(document, u"j"));
  EXPECT_FALSE(HasBox(document, u"m"));

  EXPECT_EQ(RectOf(document, u"j"), "800x10 at 10");
  EXPECT_TRUE(HasBox(document, u"c"));
  EXPECT_FALSE(HasBox(document, u"k"));
  EXPECT_FALSE(HasBox(document, u"m"));
  // The box of `b` has no other size for that.
  EXPECT_EQ(RectOf(document, u"l"), "800x10 at 10");
  EXPECT_EQ(RectOf(document, u"k"), "800x10 at 20");
  EXPECT_FALSE(HasBox(document, u"m"));
}

TEST(HiddenContentTest, StaysOpenForWhatSnapshotsChange) {
  const ShownDocument document(
      u"<!doctype html><body style='margin: 0'><style>p { margin: 0; height: "
      u"10px }</style><div id=o><div id=h style='content-visibility: hidden'>"
      u"<p id=i></p></div></div><div id=b></div>");
  EXPECT_EQ(RectOf(document, u"i"), "800x10 at 0");
  BoxesOf(document).KeepHiddenContentOpen();
  document.SetStyle(u"b", u"height: 5px");
  (*document).UpdateStyleAndLayout();
  EXPECT_TRUE(HasBox(document, u"i"));
  EXPECT_TRUE(IsInOpenHiddenContent(document.ById(u"i")));
  // For one update alone.
  document.SetStyle(u"b", u"height: 6px");
  (*document).UpdateStyleAndLayout();
  EXPECT_FALSE(HasBox(document, u"i"));

  // What is hidden only now does not open with it.
  EXPECT_EQ(RectOf(document, u"i"), "800x10 at 0");
  BoxesOf(document).KeepHiddenContentOpen();
  document.SetStyle(u"o", kHides);
  (*document).UpdateStyleAndLayout();
  EXPECT_FALSE(HasBox(document, u"h"));
  EXPECT_FALSE(BoxesOf(document).HasOpenHiddenContent());
}

TEST(HiddenContentTest, ReadOfRangeOpensAllInIt) {
  const ShownDocument document(
      u"<!doctype html><body id=body style='margin: 0'><style>p { margin: 0; "
      u"height: 10px } div { content-visibility: hidden }</style><div id=a><p "
      u"id=i></p></div><div id=b><p id=j></p></div><div id=c><p id=k></p>"
      u"</div>");
  Range* const range = Range::Create(*document);
  bindings::ExceptionState exception_state(v8::Isolate::GetCurrent());
  range->SetStartBefore(&document.ById(u"a"), exception_state);
  range->SetEndAfter(&document.ById(u"b"), exception_state);
  // Those of `a` and `b`, as each holds its content whole.
  EXPECT_EQ(range->GetClientRects()->Length(), 2u);
  EXPECT_TRUE(HasBox(document, u"i"));
  EXPECT_TRUE(HasBox(document, u"j"));
  EXPECT_FALSE(HasBox(document, u"k"));

  range->SelectNodeContents(&document.ById(u"c"), exception_state);
  EXPECT_FALSE(exception_state.HadException());
  EXPECT_EQ(range->GetClientRects()->Length(), 1u);
  EXPECT_TRUE(HasBox(document, u"k"));
}

TEST(HiddenContentTest, NothingOfItShows) {
  const ShownDocument document(
      u"<!doctype html><body id=body style='margin: 0'><div id=o><p id=i "
      u"style='margin: 0; height: 40px'></p><p id=j style='position: absolute; "
      u"top: 10px; margin: 0; width: 100%; height: 10px'></p></div>");
  document.SetStyle(u"o",
                    u"content-visibility: hidden; position: relative; height: "
                    u"50px");
  EXPECT_EQ(RectOf(document, u"i"), "800x40 at 0");
  EXPECT_EQ(RectOf(document, u"j"), "800x10 at 10");
  EXPECT_TRUE(HasBox(document, u"i"));
  EXPECT_EQ((*document).ElementFromPoint(5, 5), &document.ById(u"o"));
  EXPECT_EQ((*document).ElementFromPoint(5, 15), &document.ById(u"o"));
  document.ById(u"i").SetAttributeWithoutValidation(u"tabindex", u"0");
  EXPECT_EQ(RectOf(document, u"i"), "800x40 at 0");
  EXPECT_FALSE(document.ById(u"i").IsFocusable());

  document.SetStyle(u"o", u"position: relative");
  EXPECT_EQ((*document).ElementFromPoint(5, 5), &document.ById(u"i"));
  EXPECT_EQ((*document).ElementFromPoint(5, 15), &document.ById(u"j"));
  EXPECT_TRUE(document.ById(u"i").IsFocusable());
}

TEST(HiddenContentTest, KindsOfElements) {
  const ShownDocument document(
      u"<!doctype html><body><span id=span><b id=i>x</b></span><svg id=svg>"
      u"<g id=g><rect id=rect width=5 height=5 /></g></svg><button id=button>"
      u"<b id=j>x</b></button>");
  for (const std::u16string_view id : {u"span", u"svg", u"g", u"button"}) {
    document.SetStyle(id, kHides);
  }
  (*document).UpdateStyleAndLayout();
  // The box of an inline one contains nothing, so it hides nothing either.
  EXPECT_TRUE(HasBox(document, u"i"));
  EXPECT_FALSE(HasBox(document, u"g"));
  EXPECT_FALSE(HasBox(document, u"j"));
  EXPECT_EQ(document.ById(u"rect").GetBoundingClientRectForBinding()->Width(),
            5);
  document.SetStyle(u"svg", u"");
  (*document).UpdateStyleAndLayout();
  EXPECT_TRUE(HasBox(document, u"g"));
  EXPECT_FALSE(HasBox(document, u"rect"));
}

TEST(HiddenContentTest, OwnScrollOffset) {
  const ShownDocument document(
      u"<!doctype html><body><div id=o><p id=i style='margin: 0; height: "
      u"500px'></p></div>");
  Element& o = document.ById(u"o");
  document.SetStyle(u"o", u"height: 50px; overflow: hidden");
  o.SetScrollTop(30);
  EXPECT_EQ(o.ScrollTop(), 30);

  document.SetStyle(
      u"o", u"height: 50px; overflow: hidden; content-visibility: hidden");
  EXPECT_EQ(o.ScrollTop(), 0);
  EXPECT_EQ(RectOf(document, u"i"), "784x500 at 8");
  EXPECT_EQ(o.ScrollTop(), 0);
  // Another box for it does not lose what it had.
  document.SetStyle(u"o",
                    u"height: 50px; overflow: hidden; content-visibility: "
                    u"hidden; display: flow-root");
  EXPECT_EQ(o.ScrollTop(), 0);
  // Nor does another place in the document.
  bindings::ExceptionState exception_state(v8::Isolate::GetCurrent());
  o.ParentNode()->AppendChild(&o, exception_state);
  EXPECT_EQ(o.ScrollTop(), 0);

  document.SetStyle(u"o", u"height: 50px; overflow: hidden");
  EXPECT_EQ(o.ScrollTop(), 30);
  o.SetScrollTop(20);
  document.SetStyle(u"o", u"height: 60px; overflow: hidden");
  EXPECT_EQ(o.ScrollTop(), 20);
}

TEST(HiddenContentTest, StyleFromLayout) {
  // Whether `o` hides anything is known once its container has a size.
  const ShownDocument document(
      u"<!doctype html><body style='margin: 0'><style>#c { container-type: "
      u"inline-size; width: 100px } @container (width > 50px) { #o { "
      u"content-visibility: hidden } }</style><div id=c><div id=o><p id=i "
      u"style='margin: 0; height: 40px'></p></div></div>");
  EXPECT_EQ(RectOf(document, u"i"), "100x40 at 0");
  EXPECT_EQ(RectOf(document, u"o"), "100x0 at 0");
  document.SetStyle(u"c", u"width: 40px");
  EXPECT_EQ(RectOf(document, u"o"), "40x40 at 0");

  // A read opens it by the style from before the layout that shows it.
  document.SetStyle(u"c", u"width: 100px");
  EXPECT_EQ(RectOf(document, u"o"), "100x0 at 0");
  document.SetStyle(u"c", u"width: 40px");
  EXPECT_EQ(RectOf(document, u"i"), "40x40 at 0");
  EXPECT_FALSE(IsInOpenHiddenContent(document.ById(u"i")));
  EXPECT_EQ(RectOf(document, u"o"), "40x40 at 0");
}

}  // namespace mitto
