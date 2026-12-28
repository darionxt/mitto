// What a container keeps for the queries that ask for its scroll-state(), frame
// by frame. tests/scroll_state_cases.js has what a script sees of that, in
// Chrome too.

#include "mitto/dom/scroll_state_query_snapshot.h"

#include <string>
#include <string_view>

#include "base/strings/strcat.h"
#include "base/time/time.h"
#include "mitto/bindings/exception_state.h"
#include "mitto/dom/document.h"
#include "mitto/dom/element.h"
#include "mitto/dom/style_engine.h"
#include "mitto/layout/casting.h"
#include "mitto/layout/compositor_scroll.h"
#include "mitto/layout/container_state.h"
#include "mitto/layout/layout_box.h"
#include "mitto/layout/layout_object.h"
#include "mitto/layout/scrollable_area.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/computed_style_constants.h"
#include "mitto/style/style_scroll_types.h"
#include "mitto/test/dom/shown_document.h"
#include "mitto/test/unit_test.h"
#include "ui/gfx/geometry/vector2d_f.h"
#include "v8/include/v8-isolate.h"

namespace mitto {

namespace {

// `s` is a container that scrolls `x`, which is 200px high in its 100px, and
// `y` below it. `rules` ask for the state of the container.
std::u16string WithContainer(std::u16string_view rules) {
  return base::StrCat(
      {u"<!doctype html><style>body { margin: 0 }"
       u"#s { overflow: auto; scrollbar-width: none; width: 100px;"
       u" height: 100px; container-type: scroll-state }"
       u"#x { height: 200px }",
       rules, u"</style><div id=s><div id=x></div><div id=y></div></div>"});
}

// The style of `id` as a script reads it, which asks for no layout.
int ZIndexOf(const ShownDocument& document, std::u16string_view id) {
  return document.ById(id).EnsureComputedStyle()->ZIndex();
}

ScrollableArea& AreaOf(const ShownDocument& document, std::u16string_view id) {
  return To<LayoutBox>(document.ById(id).GetLayoutObject())
      ->EnsureScrollableArea();
}

const ContainerState& StateOf(const ShownDocument& document,
                              std::u16string_view id) {
  return document.ById(id).GetScrollStateQuerySnapshot()->State();
}

bool WaitsForSnapshots(const ShownDocument& document) {
  return (*document).WaitsForLayoutInFrame(LayoutReason::kPostLayoutSnapshots);
}

// A container that no longer scrolls once it is styled for that it does.
constexpr std::u16string_view kFitsWhileItScrolls =
    u"@container scroll-state(scrollable) { #x { height: 50px } }";

TEST(ScrollStateQuerySnapshotTest, OnceForEachFrame) {
  ShownDocument document(WithContainer(kFitsWhileItScrolls));
  // No frame has come yet, whose snapshot would count.
  EXPECT_EQ(document.TopOf(u"y"), 200);
  EXPECT_TRUE(WaitsForSnapshots(document));
  for (const int top : {50, 200, 50, 200}) {
    document.RunFrame();
    EXPECT_FALSE(WaitsForSnapshots(document));
    EXPECT_EQ(document.TopOf(u"y"), top);
    // Only a frame takes another one.
    EXPECT_EQ(document.TopOf(u"y"), top);
  }
}

// The frame takes one before any script asks for a style, which counts whatever
// changes until then.
TEST(ScrollStateQuerySnapshotTest, FrameBeforeTheFirstRead) {
  ShownDocument document(WithContainer(kFitsWhileItScrolls));
  // The parser's call, which here came before the document had its window.
  (*document).DidNameScrollState();
  EXPECT_TRUE(WaitsForSnapshots(document));
  document.RunFrame();
  EXPECT_FALSE(WaitsForSnapshots(document));
  EXPECT_TRUE(document.ById(u"s").GetScrollStateQuerySnapshot());
  document.SetStyle(u"y", u"color: red");
  EXPECT_TRUE(WaitsForSnapshots(document));
  EXPECT_EQ(document.TopOf(u"y"), 50);
  EXPECT_EQ(document.TopOf(u"y"), 50);
  document.RunFrame();
  EXPECT_EQ(document.TopOf(u"y"), 200);
}

// The same if a frame has left the first layout to a script.
TEST(ScrollStateQuerySnapshotTest, OnceForTheLastFrame) {
  ShownDocument document(WithContainer(kFitsWhileItScrolls));
  document.RunFrame();
  EXPECT_FALSE(document.ById(u"s").GetScrollStateQuerySnapshot());
  EXPECT_EQ(document.TopOf(u"y"), 50);
  EXPECT_EQ(document.TopOf(u"y"), 50);
  EXPECT_FALSE(WaitsForSnapshots(document));
  document.RunFrame();
  EXPECT_EQ(document.TopOf(u"y"), 200);

  // A change waits for the next frame.
  document.SetStyle(u"y", u"color: red");
  EXPECT_EQ(document.TopOf(u"y"), 200);
  EXPECT_TRUE(WaitsForSnapshots(document));
  document.RunFrame();
  EXPECT_EQ(document.TopOf(u"y"), 50);
}

TEST(ScrollStateQuerySnapshotTest, StyleThatAScriptReads) {
  constexpr std::u16string_view kRules =
      u"@container scroll-state(scrollable: bottom) { #x { z-index: 1 } }"
      u"@container scroll-state(scrollable: top) { #y { z-index: 1 } }";
  ShownDocument document(WithContainer(kRules));
  EXPECT_EQ(ZIndexOf(document, u"x"), 0);
  document.RunFrame();
  EXPECT_EQ(ZIndexOf(document, u"x"), 1);
  EXPECT_EQ(ZIndexOf(document, u"y"), 0);

  ShownDocument other(WithContainer(kRules));
  (*other).DidNameScrollState();
  other.RunFrame();
  EXPECT_EQ(ZIndexOf(other, u"x"), 1);
  AreaOf(other, u"s")
      .SetProgrammaticScrollOffset(ScrollOffset(0, 100),
                                   ScrollBehavior::kInstant);
  EXPECT_EQ(ZIndexOf(other, u"x"), 1);
  EXPECT_EQ(ZIndexOf(other, u"y"), 0);
  other.RunFrame();
  EXPECT_EQ(ZIndexOf(other, u"x"), 0);
  EXPECT_EQ(ZIndexOf(other, u"y"), 1);
}

// A new query of a container that has been laid out before.
TEST(ScrollStateQuerySnapshotTest, QueryThatComesLater) {
  ShownDocument document(WithContainer(
      u"@container scroll-state(scrollable) { .q { z-index: 1 } }"));
  document.TopOf(u"y");
  document.RunFrame();
  for (const std::u16string_view id : {u"x", u"y"}) {
    document.ById(id).SetAttributeWithoutValidation(u"class", u"q");
    EXPECT_EQ(ZIndexOf(document, id), id == u"x" ? 0 : 1);
    document.RunFrame();
    EXPECT_EQ(ZIndexOf(document, id), 1);
  }
}

// No frame has seen the style of hidden content before a script asks for it.
TEST(ScrollStateQuerySnapshotTest, HiddenContent) {
  ShownDocument document(
      u"<style>#s { overflow: hidden; height: 100px;"
      u" container-type: scroll-state } #x { height: 200px }"
      u"@container scroll-state(scrollable) { i { z-index: 1 } }</style>"
      u"<div id=s><div id=x></div><p hidden><i id=in></i></p></div>");
  document.TopOf(u"x");
  document.RunFrame();
  EXPECT_FALSE(document.ById(u"s").GetScrollStateQuerySnapshot());
  EXPECT_EQ(ZIndexOf(document, u"in"), 0);
  EXPECT_EQ(ZIndexOf(document, u"in"), 0);
  document.RunFrame();
  EXPECT_EQ(ZIndexOf(document, u"in"), 1);
}

// Another state makes no style again unless a query comes to something else.
TEST(ScrollStateQuerySnapshotTest, StateThatNoQueryTells) {
  ShownDocument document(WithContainer(
      u"@container scroll-state(scrollable) { #x { z-index: 1 } }"));
  document.TopOf(u"y");
  document.RunFrame();
  EXPECT_EQ(StateOf(document, u"s").scrollable.vertical, kContainerEdgeEnd);
  EXPECT_EQ(ZIndexOf(document, u"x"), 1);

  const StyleEngine& engine = *(*document).GetStyleEngine();
  const uint64_t made_style_count = engine.MadeStyleCount();
  AreaOf(document, u"s")
      .SetProgrammaticScrollOffset(ScrollOffset(0, 40),
                                   ScrollBehavior::kInstant);
  document.RunFrame();
  EXPECT_EQ(StateOf(document, u"s").scrollable.vertical, kContainerEdgeBoth);
  EXPECT_EQ(ZIndexOf(document, u"x"), 1);
  EXPECT_EQ(engine.MadeStyleCount(), made_style_count);
}

// A query for a size too is not known from the size alone.
TEST(ScrollStateQuerySnapshotTest, SizeAndState) {
  ShownDocument document(
      WithContainer(u"#s { container-type: size scroll-state }"
                    u"@container (width >= 100px) and scroll-state(scrollable:"
                    u" top) { #x { z-index: 1 } }"));
  document.TopOf(u"y");
  document.RunFrame();
  EXPECT_EQ(ZIndexOf(document, u"x"), 0);
  AreaOf(document, u"s")
      .SetProgrammaticScrollOffset(ScrollOffset(0, 40),
                                   ScrollBehavior::kInstant);
  document.RunFrame();
  EXPECT_EQ(ZIndexOf(document, u"x"), 1);
}

TEST(ScrollStateQuerySnapshotTest, StateThatIsForgotten) {
  constexpr std::u16string_view kRules =
      u"@container scroll-state(scrollable) { #x { z-index: 1 } }";
  ShownDocument document(WithContainer(kRules));
  document.TopOf(u"y");
  document.RunFrame();
  Element& container = document.ById(u"s");
  EXPECT_EQ(ZIndexOf(document, u"x"), 1);
  document.SetStyle(u"s", u"overflow: visible");
  document.RunFrame();
  EXPECT_TRUE(container.GetScrollStateQuerySnapshot());
  EXPECT_TRUE(StateOf(document, u"s").scrollable.IsNone());

  for (const std::u16string_view style :
       {u"display: none", u"container-type: normal"}) {
    document.SetStyle(u"s", u"");
    document.RunFrame();
    EXPECT_EQ(ZIndexOf(document, u"x"), 1);
    document.SetStyle(u"s", style);
    document.RunFrame();
    EXPECT_FALSE(container.GetScrollStateQuerySnapshot());
    EXPECT_EQ(ZIndexOf(document, u"x"), 0);
  }

  document.SetStyle(u"s", u"");
  document.RunFrame();
  EXPECT_EQ(ZIndexOf(document, u"x"), 1);
  bindings::ExceptionState exception_state(v8::Isolate::GetCurrent());
  container.ParentNode()->RemoveChild(&container, exception_state);
  EXPECT_FALSE(container.GetScrollStateQuerySnapshot());
}

TEST(ScrollStateQuerySnapshotTest, Snapped) {
  ShownDocument document(
      u"<!doctype html><style>#s { overflow: hidden; height: 100px;"
      u" scroll-snap-type: y mandatory } .a { height: 100px;"
      u" container-type: scroll-state; scroll-snap-align: start }"
      u"@container scroll-state(snapped: y) { i { z-index: 1 } }</style>"
      u"<div id=s><div class=a id=a><i id=in-a></i></div>"
      u"<div class=a id=b><i id=in-b></i></div></div>");
  document.TopOf(u"b");
  document.RunFrame();
  EXPECT_EQ(StateOf(document, u"a").snapped.vertical, kContainerEdgeBoth);
  EXPECT_EQ(StateOf(document, u"a").snapped.horizontal, kContainerEdgeNone);
  EXPECT_EQ(ZIndexOf(document, u"in-a"), 1);
  EXPECT_EQ(ZIndexOf(document, u"in-b"), 0);
  for (const std::u16string_view style :
       {u"scroll-snap-type: none", u"overflow: visible"}) {
    document.SetStyle(u"s", style);
    EXPECT_EQ(ZIndexOf(document, u"in-a"), 1);
    document.RunFrame();
    EXPECT_TRUE(StateOf(document, u"a").snapped.IsNone());
    EXPECT_EQ(ZIndexOf(document, u"in-a"), 0);
    document.SetStyle(u"s", u"");
    document.RunFrame();
    EXPECT_EQ(ZIndexOf(document, u"in-a"), 1);
  }
}

// The end of a scroll that runs from one frame to the next.
void FinishScroll(ShownDocument& document, ScrollableArea& area) {
  document.RunFrame();
  const base::TimeTicks end = base::TimeTicks::Now() + base::Seconds(10);
  area.ApplyCompositorUpdate(end);
  area.ServiceScrollAnimations(end);
  document.RunFrame();
}

// Where the last relative scroll went, such as "right down".
std::string LastScrolled(const ScrollableArea& area) {
  const auto word = [](unsigned edge, std::string_view start,
                       std::string_view end) {
    return edge == kContainerEdgeNone    ? std::string_view("none")
           : edge == kContainerEdgeStart ? start
                                         : end;
  };
  const ContainerEdges& scrolled = area.LastScrolled();
  return base::StrCat({word(scrolled.horizontal, "left", "right"), " ",
                       word(scrolled.vertical, "up", "down")});
}

TEST(ScrollStateQuerySnapshotTest, KeysThatScroll) {
  using enum ScrollGranularity;
  using enum ScrollDirectionPhysical;
  ShownDocument document(WithContainer(u"#x { width: 300px; height: 900px }"));
  document.TopOf(u"y");
  document.RunFrame();
  ScrollableArea& area = AreaOf(document, u"s");
  const auto press = [&](ScrollGranularity granularity,
                         ScrollDirectionPhysical direction) {
    EXPECT_TRUE(area.UserScroll(granularity, direction, {}));
    FinishScroll(document, area);
    return LastScrolled(area);
  };
  EXPECT_EQ(LastScrolled(area), "none none");
  // The End key goes to a place, and the others go some way.
  EXPECT_EQ(press(kScrollByDocument, kScrollDown), "none none");
  EXPECT_EQ(press(kScrollByLine, kScrollUp), "none up");
  EXPECT_EQ(press(kScrollByLine, kScrollRight), "right up");
  EXPECT_EQ(press(kScrollByDocument, kScrollUp), "right up");
  EXPECT_EQ(press(kScrollByPage, kScrollDown), "right down");
}

TEST(ScrollStateQuerySnapshotTest, WheelThatScrolls) {
  ShownDocument document(WithContainer(u"#x { width: 300px; height: 900px }"));
  document.TopOf(u"y");
  document.RunFrame();
  ScrollableArea& area = AreaOf(document, u"s");
  area.SetProgrammaticScrollOffset(ScrollOffset(0, 300),
                                   ScrollBehavior::kInstant);
  EXPECT_EQ(LastScrolled(area), "none none");
  const auto turn = [&](const gfx::Vector2dF& delta, bool is_precise) {
    CompositorScroll& scroll = area.EnsureCompositorScroll();
    scroll.Begin();
    EXPECT_TRUE(scroll.Update(
        delta, is_precise,
        {.time = base::TimeTicks::Now(), .interval = base::Hertz(60)},
        base::TimeDelta()));
    scroll.End();
    FinishScroll(document, area);
    return LastScrolled(area);
  };
  EXPECT_EQ(turn(gfx::Vector2dF(0, -40), /*is_precise=*/true), "none up");
  EXPECT_EQ(turn(gfx::Vector2dF(50, 0), /*is_precise=*/false), "right up");
  EXPECT_EQ(turn(gfx::Vector2dF(0, 40), /*is_precise=*/false), "right down");
}

}  // namespace

}  // namespace mitto
