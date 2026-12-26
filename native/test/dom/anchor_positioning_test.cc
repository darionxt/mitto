// Where CSS anchor positioning puts boxes, which is what Chrome 157 gives for
// the same styles. tests/anchor_cases.js has more of them, as far as a page can
// read the result from its styles.

#include <initializer_list>
#include <string>
#include <string_view>
#include <vector>

#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/utf_string_conversions.h"
#include "mitto/dom/animation_frame_controller.h"
#include "mitto/dom/box_tree.h"
#include "mitto/dom/document.h"
#include "mitto/dom/dom_timer.h"
#include "mitto/dom/element.h"
#include "mitto/dom/html_element.h"
#include "mitto/dom/popover_data.h"
#include "mitto/dom/window.h"
#include "mitto/layout/casting.h"
#include "mitto/layout/layout_box.h"
#include "mitto/layout/layout_object.h"
#include "mitto/layout/layout_view.h"
#include "mitto/test/dom/boxed_document.h"
#include "mitto/test/dom/styled_document.h"
#include "mitto/test/unit_test.h"
#include "v8/include/cppgc/common.h"
#include "v8/include/cppgc/persistent.h"
#include "v8/include/cppgc/testing.h"
#include "v8/include/v8-context.h"
#include "v8/include/v8-cppgc.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-local-handle.h"

namespace mitto {

namespace {

constexpr std::u16string_view kAnchor =
    u"<div id=a style='position: absolute; left: 100px; top: 80px;"
    u"width: 50px; height: 40px; anchor-name: --a'></div>";
constexpr std::u16string_view kAnchorOutside =
    u"<div style='position: absolute; left: -20px; top: 280px; width: 50px;"
    u"height: 40px; anchor-name: --o'></div>";
constexpr std::u16string_view kRules =
    u"<div id=a style='position: absolute; left: 100px; top: 80px;"
    u"width: 50px; height: 40px; anchor-name: --a'></div><style>"
    u"@position-try --right { inset: auto; left: anchor(--a right);"
    u"top: anchor(--a top) }"
    u"@position-try --wide { inset: auto; left: 0; top: 0; width: 300px }"
    u"@position-try --area { position-area: bottom; width: 20px; margin: 3px }"
    u"</style>";

// `content` in a container of 400px by 300px.
std::u16string Page(std::u16string_view content) {
  return base::StrCat(
      {u"<!DOCTYPE html><style>.b { position: absolute; width: 10px;"
       u"height: 10px }</style><body style='margin: 0'>"
       u"<div id=root style='position: relative; width: 400px;"
       u"height: 300px'>",
       content, u"</div>"});
}

struct Case {
  std::u16string_view style;
  std::string_view place;
};

void ExpectPlaces(std::u16string_view before,
                  std::initializer_list<Case> cases) {
  std::u16string content(before);
  for (const Case& each : cases) {
    content += base::StrCat({u"<div class=b id='", each.style, u"' style='",
                             each.style, u"'></div>"});
  }
  const BoxedDocument document(Page(content));
  for (const Case& each : cases) {
    EXPECT_EQ(base::StrCat({base::UTF16ToUTF8(each.style), ": ",
                            document.Place(each.style)}),
              base::StrCat({base::UTF16ToUTF8(each.style), ": ", each.place}));
  }
}

TEST(AnchorPositioningTest, SidesOfNamedAnchor) {
  ExpectPlaces(
      kAnchor,
      {
          {u"left: anchor(--a left); top: anchor(--a top)", "10x10@100,80"},
          {u"left: anchor(--a right); top: anchor(--a bottom)",
           "10x10@150,120"},
          {u"right: anchor(--a left); bottom: anchor(--a top)", "10x10@90,70"},
          {u"right: anchor(--a right); bottom: anchor(--a bottom)",
           "10x10@140,110"},
          {u"left: anchor(--a start); top: anchor(--a end)", "10x10@100,120"},
          {u"left: anchor(--a self-end); top: anchor(--a self-start)",
           "10x10@150,80"},
          {u"left: anchor(--a inside); top: anchor(--a outside)",
           "10x10@100,120"},
          {u"right: anchor(--a inside); bottom: anchor(--a outside)",
           "10x10@140,70"},
          {u"left: anchor(--a center); top: anchor(--a 25%)", "10x10@125,90"},
          {u"right: anchor(--a center); bottom: anchor(--a 25%)",
           "10x10@115,80"},
          {u"left: anchor(--a -50%); top: anchor(--a 200%)", "10x10@75,160"},
          {u"left: calc(anchor(--a right) + 10px); top: calc(anchor(--a "
           u"bottom) * 2)",
           "10x10@160,240"},
          {u"left: anchor(left --a); top: anchor(top --a)", "10x10@100,80"},
      });
}

TEST(AnchorPositioningTest, BetweenSides) {
  ExpectPlaces(kAnchor,
               {
                   {u"width: auto; height: auto; left: anchor(--a right); "
                    u"right: 0; top: 0; bottom: anchor(--a top)",
                    "250x80@150,0"},
                   {u"width: auto; height: auto; inset: anchor(--a inside)",
                    "50x40@100,80"},
                   {u"width: auto; height: auto; left: 5px; right: anchor(--a "
                    u"left); top: anchor(--a bottom); bottom: 10%",
                    "95x150@5,120"},
                   {u"width: auto; height: auto; left: anchor(--a right); "
                    u"right: anchor(--a left); top: 0; bottom: 0",
                    "0x300@150,0"},
               });
}

TEST(AnchorPositioningTest, DefaultAnchor) {
  ExpectPlaces(
      kAnchor,
      {
          {u"position-anchor: --a; left: anchor(right); top: anchor(bottom)",
           "10x10@150,120"},
          {u"left: anchor(right); top: anchor(bottom)", "10x10@0,0"},
          {u"position-anchor: --none; left: anchor(right, 7px); top: "
           u"anchor(bottom, 8px)",
           "10x10@7,8"},
          {u"position-anchor: --none; left: anchor(--a right); top: "
           u"anchor(bottom)",
           "10x10@150,0"},
          {u"position-anchor: auto; left: anchor(right, 3px)", "10x10@3,0"},
          {u"position-anchor: none; left: anchor(right, 3px)", "10x10@3,0"},
      });
}

// The first anchor goes over two lines, from 0px to 80px. Neither has anything
// else that gives an inline box a fragment.
TEST(AnchorPositioningTest, InlineAnchors) {
  ExpectPlaces(
      u"<style>i { display: inline-block; height: 20px }</style>"
      u"<i style='width: 30px'></i><span style='anchor-name: --a'>"
      u"<i style='width: 40px'></i><br><i style='width: 80px'></i></span>"
      u"<span style='anchor-name: --b'><i style='width: 5px'></i></span>",
      {
          {u"left: anchor(--a left); top: 0", "10x10@0,0"},
          {u"left: anchor(--a right); top: 0", "10x10@80,0"},
          {u"width: anchor-size(--a width); top: 0; left: 0", "80x10@0,0"},
          {u"left: anchor(--b left); top: 0", "10x10@80,0"},
          {u"right: anchor(--b right); top: 0", "10x10@75,0"},
      });
}

// Over the whole of its anchor.
constexpr std::u16string_view kFill =
    u"left: anchor(--a left); top: anchor(--a top);"
    u"width: anchor-size(--a width); height: anchor-size(--a height)";

// The first three as in transform-001.html to -003.html of the
// web-platform-tests. A box goes by what surrounds the anchor once it is
// transformed.
TEST(AnchorPositioningTest, TransformedAnchors) {
  ExpectPlaces(
      u"<div style='padding: 100px 0 0 200px'><div style='width: 50px;"
      u"height: 25px; transform: translate(-200px, -100px) scale(2);"
      u"transform-origin: 0 0; anchor-name: --a'></div></div>",
      {
          {u"position-anchor: --a; position-area: block-end center; "
           u"width: 100%; height: 50px",
           "100x50@0,50"},
          {u"left: anchor(--a left); top: anchor(--a bottom); "
           u"width: anchor-size(--a width); height: anchor-size(--a height)",
           "100x50@0,50"},
      });
  // One transform in another.
  ExpectPlaces(
      u"<div style='width: 0; padding: 104px 0 0 200px'>"
      u"<div style='transform: scale(2)'><div style='width: 25px; height: 12px;"
      u"transform: translate(-100px, -48px) scale(2); transform-origin: 0 0;"
      u"anchor-name: --a'></div></div></div>",
      {{u"position-anchor: --a; position-area: block-end center; "
        u"width: 100%; height: 48px",
        "100x48@0,50"}});
  // AnchorEvaluatorImplTest.Transform of Chromium.
  ExpectPlaces(
      u"<div style='transform: translate(100px, 100px);"
      u"anchor-name: --a'></div>",
      {{kFill, "400x0@100,100"}});
  ExpectPlaces(
      u"<div style='padding: 40px'><div style='width: 60px; height: 20px;"
      u"rotate: 90deg; anchor-name: --a'></div></div>",
      {{kFill, "20x60@60,20"}});
}

TEST(AnchorPositioningTest, AnchorsTransformedInSpace) {
  // transform-004.html.
  ExpectPlaces(
      u"<div style='width: 200px; height: 100px; transform-origin: 0 0;"
      u"transform: perspective(10px) translateZ(-10px);"
      u"anchor-name: --a'></div>",
      {{kFill, "100x50@0,0"}});
  // The perspective of the box around it, which sees from its middle.
  ExpectPlaces(
      u"<div style='width: 200px; height: 100px; perspective: 10px'>"
      u"<div style='height: 100px; transform: translateZ(-10px);"
      u"anchor-name: --a'></div></div>",
      {{kFill, "100x50@50,25"}});
  // Two turns undo each other, as in transform-005.html, unless the first is
  // flattened.
  ExpectPlaces(
      u"<div style='width: 100px; transform-style: preserve-3d;"
      u"transform: rotateY(90deg)'><div style='height: 50px;"
      u"transform: rotateY(-90deg); anchor-name: --a'></div></div>",
      {{kFill, "100x50@0,0"}});
  ExpectPlaces(
      u"<div style='width: 100px; transform: rotateY(90deg)'>"
      u"<div style='height: 50px; transform: rotateY(-90deg);"
      u"anchor-name: --a'></div></div>",
      {{kFill, "0x50@50,0"}});
}

// A transform that both are in moves them together.
TEST(AnchorPositioningTest, AnchorInTransformedContainingBlock) {
  const BoxedDocument document(Page(base::StrCat(
      {u"<div style='position: relative; width: 200px; height: 200px;"
       u"transform: translate(30px, 20px) scale(3)'>",
       kAnchor,
       u"<div class=b id=b style='position-anchor: --a;"
       u"position-area: bottom'></div></div>"})));
  EXPECT_EQ(document.Place(u"b"), "10x10@120,120");
}

// The anchor of transform-007.html, and of -008.html, which has the transform
// around it.
TEST(AnchorPositioningTest, TransformsThatChange) {
  const BoxedDocument document(Page(base::StrCat(
      {u"<style>#a { width: 20px; height: 20px; margin-left: 10px;"
       u"anchor-name: --a; transform-origin: top left }"
       u"#around { transform-origin: top left }</style>"
       u"<div style='height: 30px'></div><div id=around><div id=a></div></div>"
       u"<div class=b id=b style='",
       kFill, u"'></div>"})));
  document.SetStyle(u"a", u"transform: scale(3)");
  EXPECT_EQ(document.Place(u"b"), "60x60@10,30");
  document.SetStyle(u"a", u"transform: scale(2)");
  EXPECT_EQ(document.Place(u"b"), "40x40@10,30");
  document.SetStyle(u"a", u"");
  EXPECT_EQ(document.Place(u"b"), "20x20@10,30");
  document.SetStyle(u"around", u"transform: scale(3)");
  EXPECT_EQ(document.Place(u"b"), "60x60@30,30");
  document.SetStyle(u"around", u"transform: scale(2)");
  EXPECT_EQ(document.Place(u"b"), "40x40@20,30");
  document.SetStyle(u"around", u"");
  EXPECT_EQ(document.Place(u"b"), "20x20@10,30");
}

TEST(AnchorPositioningTest, Areas) {
  ExpectPlaces(
      kAnchor,
      {
          {u"position-anchor: --a; position-area: none", "10x10@0,0"},
          {u"position-anchor: --a; position-area: top", "10x10@120,70"},
          {u"position-anchor: --a; position-area: bottom", "10x10@120,120"},
          {u"position-anchor: --a; position-area: left", "10x10@90,95"},
          {u"position-anchor: --a; position-area: right", "10x10@150,95"},
          {u"position-anchor: --a; position-area: center", "10x10@120,95"},
          {u"position-anchor: --a; position-area: top left", "10x10@90,70"},
          {u"position-anchor: --a; position-area: top right", "10x10@150,70"},
          {u"position-anchor: --a; position-area: bottom left", "10x10@90,120"},
          {u"position-anchor: --a; position-area: bottom right",
           "10x10@150,120"},
          {u"position-anchor: --a; position-area: span-all", "10x10@120,95"},
          {u"position-anchor: --a; position-area: span-top", "10x10@120,110"},
          {u"position-anchor: --a; position-area: span-left", "10x10@140,95"},
          {u"position-anchor: --a; position-area: top span-left",
           "10x10@140,70"},
          {u"position-anchor: --a; position-area: bottom span-right",
           "10x10@100,120"},
          {u"position-anchor: --a; position-area: left span-top",
           "10x10@90,110"},
          {u"position-anchor: --a; position-area: span-all top",
           "10x10@120,70"},
          {u"position-anchor: --a; position-area: block-start", "10x10@120,70"},
          {u"position-anchor: --a; position-area: inline-end", "10x10@150,95"},
          {u"position-anchor: --a; position-area: start", "10x10@90,70"},
          {u"position-anchor: --a; position-area: end", "10x10@150,120"},
          {u"position-anchor: --a; position-area: start end", "10x10@150,70"},
          {u"position-anchor: --a; position-area: span-start", "10x10@140,110"},
          {u"position-anchor: --a; position-area: x-start", "10x10@90,95"},
          {u"position-anchor: --a; position-area: y-end", "10x10@120,120"},
          {u"position-anchor: --a; position-area: self-start", "10x10@90,70"},
          {u"position-anchor: --a; position-area: center center",
           "10x10@120,95"},
          {u"position-anchor: --a; position-area: center left", "10x10@90,95"},
          {u"position-anchor: --a; position-area: x-start span-y-end",
           "10x10@90,80"},
          {u"position-anchor: --a; position-area: span-inline-start block-end",
           "10x10@140,120"},
      });
}

TEST(AnchorPositioningTest, AreasFilled) {
  ExpectPlaces(kAnchor,
               {
                   {u"position-anchor: --a; position-area: none; width: 100%; "
                    u"height: 50%",
                    "400x150@0,0"},
                   {u"position-anchor: --a; position-area: top; width: 100%; "
                    u"height: 50%",
                    "400x40@0,40"},
                   {u"position-anchor: --a; position-area: bottom; width: "
                    u"100%; height: 50%",
                    "400x90@0,120"},
                   {u"position-anchor: --a; position-area: left; width: 100%; "
                    u"height: 50%",
                    "100x150@0,25"},
                   {u"position-anchor: --a; position-area: right; width: 100%; "
                    u"height: 50%",
                    "250x150@150,25"},
                   {u"position-anchor: --a; position-area: center; width: "
                    u"100%; height: 50%",
                    "50x20@100,90"},
                   {u"position-anchor: --a; position-area: top left; width: "
                    u"100%; height: 50%",
                    "100x40@0,40"},
                   {u"position-anchor: --a; position-area: top right; width: "
                    u"100%; height: 50%",
                    "250x40@150,40"},
                   {u"position-anchor: --a; position-area: bottom left; width: "
                    u"100%; height: 50%",
                    "100x90@0,120"},
                   {u"position-anchor: --a; position-area: bottom right; "
                    u"width: 100%; height: 50%",
                    "250x90@150,120"},
                   {u"position-anchor: --a; position-area: span-all; width: "
                    u"100%; height: 50%",
                    "400x150@0,25"},
                   {u"position-anchor: --a; position-area: span-top; width: "
                    u"100%; height: 50%",
                    "400x60@0,60"},
                   {u"position-anchor: --a; position-area: span-left; width: "
                    u"100%; height: 50%",
                    "150x150@0,25"},
                   {u"position-anchor: --a; position-area: top span-left; "
                    u"width: 100%; height: 50%",
                    "150x40@0,40"},
                   {u"position-anchor: --a; position-area: bottom span-right; "
                    u"width: 100%; height: 50%",
                    "300x90@100,120"},
                   {u"position-anchor: --a; position-area: left span-top; "
                    u"width: 100%; height: 50%",
                    "100x60@0,60"},
                   {u"position-anchor: --a; position-area: span-all top; "
                    u"width: 100%; height: 50%",
                    "400x40@0,40"},
                   {u"position-anchor: --a; position-area: block-start; width: "
                    u"100%; height: 50%",
                    "400x40@0,40"},
                   {u"position-anchor: --a; position-area: inline-end; width: "
                    u"100%; height: 50%",
                    "250x150@150,25"},
                   {u"position-anchor: --a; position-area: start; width: 100%; "
                    u"height: 50%",
                    "100x40@0,40"},
                   {u"position-anchor: --a; position-area: end; width: 100%; "
                    u"height: 50%",
                    "250x90@150,120"},
                   {u"position-anchor: --a; position-area: start end; width: "
                    u"100%; height: 50%",
                    "250x40@150,40"},
                   {u"position-anchor: --a; position-area: span-start; width: "
                    u"100%; height: 50%",
                    "150x60@0,60"},
                   {u"position-anchor: --a; position-area: x-start; width: "
                    u"100%; height: 50%",
                    "100x150@0,25"},
                   {u"position-anchor: --a; position-area: y-end; width: 100%; "
                    u"height: 50%",
                    "400x90@0,120"},
                   {u"position-anchor: --a; position-area: self-start; width: "
                    u"100%; height: 50%",
                    "100x40@0,40"},
                   {u"position-anchor: --a; position-area: center center; "
                    u"width: 100%; height: 50%",
                    "50x20@100,90"},
                   {u"position-anchor: --a; position-area: center left; width: "
                    u"100%; height: 50%",
                    "100x20@0,90"},
                   {u"position-anchor: --a; position-area: x-start span-y-end; "
                    u"width: 100%; height: 50%",
                    "100x110@0,80"},
                   {u"position-anchor: --a; position-area: span-inline-start "
                    u"block-end; width: 100%; height: 50%",
                    "150x90@0,120"},
               });
}

TEST(AnchorPositioningTest, InsetsInArea) {
  ExpectPlaces(
      kAnchor,
      {
          {u"position-anchor: --a; position-area: bottom right; width: auto; "
           u"height: auto; place-self: stretch",
           "250x180@150,120"},
          {u"position-anchor: --a; position-area: bottom right; inset: 5px",
           "10x10@155,125"},
          {u"position-anchor: --a; position-area: bottom right; inset: 10%; "
           u"width: auto; height: auto",
           "0x0@175,138"},
          {u"position-anchor: --a; position-area: top left; margin: 4px",
           "10x10@86,66"},
          {u"position-anchor: --a; position-area: top left; right: 7px; "
           u"bottom: 9px",
           "10x10@83,61"},
          {u"position-anchor: --a; position-area: top left; width: 130px; "
           u"height: 100px",
           "130x100@0,0"},
          {u"position-anchor: --a; position-area: bottom; width: 300px",
           "300x10@0,120"},
          {u"position-anchor: --a; position-area: bottom; width: 500px",
           "500x10@0,120"},
          {u"position-anchor: --a; position-area: top; place-self: center",
           "10x10@195,35"},
          {u"position-anchor: --a; position-area: top; place-self: start",
           "10x10@0,0"},
          {u"position-anchor: --a; position-area: right; place-self: end",
           "10x10@390,290"},
          {u"position-anchor: --a; position-area: top; margin: auto",
           "10x10@120,70"},
          {u"position-anchor: --none; position-area: top", "10x10@0,0"},
          {u"position-area: top", "10x10@0,0"},
          {u"position-anchor: --a; position-area: top; left: anchor(--a left); "
           u"top: anchor(--a top)",
           "10x10@100,80"},
      });
}

TEST(AnchorPositioningTest, AnchorPartlyOutside) {
  ExpectPlaces(
      kAnchorOutside,
      {
          {u"position-anchor: --o; position-area: top left", "10x10@-20,270"},
          {u"position-anchor: --o; position-area: bottom right",
           "10x10@30,310"},
          {u"position-anchor: --o; position-area: center; width: 100%; height: "
           u"100%",
           "50x40@-20,280"},
          {u"position-anchor: --o; position-area: right; width: 100%; height: "
           u"100%",
           "370x320@30,0"},
          {u"position-anchor: --o; inset: 0; place-self: anchor-center",
           "10x10@0,290"},
          {u"left: anchor(--o left); top: anchor(--o top)", "10x10@-20,280"},
      });
}

TEST(AnchorPositioningTest, AnchorCenter) {
  ExpectPlaces(
      kAnchor,
      {
          {u"position-anchor: --a; justify-self: anchor-center", "10x10@120,0"},
          {u"position-anchor: --a; align-self: anchor-center", "10x10@0,95"},
          {u"position-anchor: --a; place-self: anchor-center; inset: 0",
           "10x10@120,95"},
          {u"position-anchor: --a; place-self: anchor-center; left: 0; top: 0",
           "10x10@120,95"},
          {u"position-anchor: --a; place-self: anchor-center; inset: 0; width: "
           u"200px; height: 200px",
           "200x200@25,0"},
          {u"position-anchor: --a; place-self: unsafe anchor-center; inset: 0; "
           u"width: 240px; height: 240px",
           "240x240@5,-20"},
          {u"position-anchor: --a; place-self: safe anchor-center; inset: 0; "
           u"width: 240px; height: 240px",
           "240x240@5,0"},
          {u"position-anchor: --a; place-self: anchor-center; inset: 0; width: "
           u"auto; height: auto",
           "0x0@125,100"},
          {u"position-anchor: --a; place-self: anchor-center; inset: 0; "
           u"margin: 2px 4px 6px 8px",
           "10x10@122,93"},
          {u"position-anchor: --none; place-self: anchor-center; inset: 0",
           "10x10@195,145"},
          {u"place-self: anchor-center; inset: 0", "10x10@195,145"},
      });
}

// The area that the lines of a grid give is the containing block there.
TEST(AnchorPositioningTest, AreaOfGrid) {
  const BoxedDocument document(
      Page(u"<style>#g { display: grid; grid: repeat(4, 1fr) / repeat(4, 1fr);"
           u"position: relative; width: 400px; height: 400px }"
           u"#a { position: absolute; left: 100px; top: 150px; width: 150px;"
           u"height: 75px; anchor-name: --a }"
           u".t { grid-area: 2 / 3 / span 2 / auto; position: absolute;"
           u"place-self: stretch; position-anchor: --a;"
           u"position-area: span-bottom span-left }</style>"
           u"<div id=g><div id=a></div><div id=t class=t></div>"
           u"<div id=i class=t style='inset: 10px'></div></div>"));
  EXPECT_EQ(document.Place(u"t"), "150x150@100,150");
  EXPECT_EQ(document.Place(u"i"), "130x130@110,160");
}

TEST(AnchorPositioningTest, FallbacksInAreaOfGrid) {
  const BoxedDocument document(Page(
      u"<style>#g { display: grid; grid: 50px 100px 50px 50px /"
      u"repeat(4, 100px); position: relative }"
      u"#a { grid-area: 2 / 2; margin: 20px 0 0 15px; width: 20px;"
      u"height: 30px; anchor-name: --a }"
      u"#t { grid-area: 2 / 2 / 4 / 4; position: absolute; width: 100px;"
      u"height: 100px; position-anchor: --a; right: anchor(left);"
      u"top: anchor(top); position-try-fallbacks: --wide, --right, --none }"
      u"@position-try --wide { inset: auto; left: anchor(right);"
      u"top: anchor(top); width: 250px }"
      u"@position-try --right { inset: auto; left: anchor(right);"
      u"top: anchor(top) }"
      u"@position-try --none { inset: auto; left: 0; top: 0; width: 0;"
      u"height: 0 }</style>"
      u"<div id=g><div id=a></div><div id=t></div></div>"));
  EXPECT_EQ(document.Place(u"t"), "100x100@135,70");
}

TEST(AnchorPositioningTest, WritingModes) {
  ExpectPlaces(
      kAnchor,
      {
          {u"writing-mode: vertical-rl; left: anchor(--a start); top: "
           u"anchor(--a end)",
           "10x10@100,120"},
          {u"writing-mode: vertical-rl; left: anchor(--a self-start); top: "
           u"anchor(--a self-end)",
           "10x10@150,120"},
          {u"direction: rtl; left: anchor(--a start); top: anchor(--a end)",
           "10x10@100,120"},
          {u"direction: rtl; left: anchor(--a self-start); top: anchor(--a "
           u"self-end)",
           "10x10@150,120"},
          {u"writing-mode: vertical-rl; width: anchor-size(--a block); height: "
           u"anchor-size(--a self-inline)",
           "40x40@0,0"},
          {u"writing-mode: vertical-rl; position-anchor: --a; position-area: "
           u"start",
           "10x10@90,70"},
          {u"writing-mode: vertical-rl; position-anchor: --a; position-area: "
           u"self-start",
           "10x10@150,70"},
          {u"direction: rtl; position-anchor: --a; position-area: block-end "
           u"self-inline-start",
           "10x10@0,0"},
      });
}

TEST(AnchorPositioningTest, Fallbacks) {
  ExpectPlaces(
      kRules,
      {
          {u"left: 0; top: 0; position-try-fallbacks: --right", "10x10@0,0"},
          {u"right: anchor(--a left); top: 0; width: 120px; "
           u"position-try-fallbacks: flip-inline",
           "120x10@150,0"},
          {u"right: anchor(--a left); top: 0; width: 120px; "
           u"position-try-fallbacks: --right",
           "120x10@150,80"},
          {u"right: anchor(--a left); top: 0; width: 120px; "
           u"position-try-fallbacks: --none, --right",
           "120x10@150,80"},
          {u"right: anchor(--a left); top: 0; width: 120px; "
           u"position-try-fallbacks: --none",
           "120x10@-20,0"},
          {u"right: anchor(--a left); top: 0; width: 120px; "
           u"position-try-fallbacks: --right flip-inline, --wide",
           "300x10@0,0"},
          {u"right: anchor(--a left); top: 0; width: 120px; position-anchor: "
           u"--a; position-try-fallbacks: --area",
           "20x10@77,123"},
          {u"right: anchor(--a left); top: 0; width: 500px; "
           u"position-try-fallbacks: --right, flip-inline",
           "500x10@-400,0"},
          {u"bottom: anchor(--a top); left: anchor(--a left); height: 90px; "
           u"position-try-fallbacks: flip-block",
           "10x90@100,120"},
          {u"bottom: anchor(--a top); left: anchor(--a left); height: 90px; "
           u"position-try-fallbacks: flip-inline, flip-block",
           "10x90@100,120"},
          {u"bottom: anchor(--a top); left: anchor(--a left); height: 90px; "
           u"margin: 1px 2px 3px 4px;position-try-fallbacks: flip-block",
           "10x90@104,123"},
          {u"bottom: anchor(--a top); left: anchor(--a left); height: 90px; "
           u"width: 20px; position-try-fallbacks: flip-start",
           "90x20@10,80"},
          {u"bottom: anchor(--a top); left: anchor(--a left); height: 90px; "
           u"position-try-fallbacks: flip-y",
           "10x90@100,120"},
          {u"right: anchor(--a left); top: 0; width: 120px; "
           u"position-try-fallbacks: flip-x",
           "120x10@150,0"},
      });
}

TEST(AnchorPositioningTest, FallbacksForAreas) {
  ExpectPlaces(kAnchor,
               {
                   {u"position-anchor: --a; position-area: top; height: 90px; "
                    u"position-try-fallbacks: flip-block",
                    "10x90@120,120"},
                   {u"position-anchor: --a; position-area: top; height: 90px; "
                    u"position-try-fallbacks: bottom",
                    "10x90@120,120"},
                   {u"position-anchor: --a; position-area: top; height: 90px; "
                    u"position-try-fallbacks: top left, right, bottom",
                    "10x90@150,55"},
                   {u"position-anchor: --a; position-area: top left; height: "
                    u"90px; position-try-fallbacks: flip-block",
                    "10x90@90,120"},
                   {u"position-anchor: --a; position-area: top left; height: "
                    u"90px; width: 110px;position-try-fallbacks: flip-block, "
                    u"flip-inline, flip-block flip-inline",
                    "110x90@150,120"},
                   {u"position-anchor: --a; position-area: left; width: 110px; "
                    u"position-try-fallbacks: flip-start",
                    "110x10@0,95"},
                   {u"position-anchor: --a; position-area: left; width: 110px; "
                    u"position-try-fallbacks: flip-inline",
                    "110x10@150,95"},
                   {u"position-anchor: --a; position-area: left; width: 260px; "
                    u"position-try-fallbacks: flip-inline",
                    "260x10@0,95"},
               });
}

TEST(AnchorPositioningTest, OrderOfFallbacks) {
  ExpectPlaces(kAnchor,
               {
                   {u"position-anchor: --a; position-area: top; position-try: "
                    u"normal left, right, bottom",
                    "10x10@120,70"},
                   {u"position-anchor: --a; position-area: top; position-try: "
                    u"most-width left, right, bottom",
                    "10x10@120,70"},
                   {u"position-anchor: --a; position-area: top; position-try: "
                    u"most-height left, right, bottom",
                    "10x10@90,95"},
                   {u"position-anchor: --a; position-area: top; position-try: "
                    u"most-block-size left, right, bottom",
                    "10x10@90,95"},
                   {u"position-anchor: --a; position-area: top; position-try: "
                    u"most-inline-size left, right, bottom",
                    "10x10@120,70"},
               });
}

TEST(AnchorPositioningTest, FlippedValues) {
  ExpectPlaces(kAnchor,
               {
                   {u"top: anchor(--a -300%); left: 0; position-try-fallbacks: "
                    u"flip-block",
                    "10x10@0,-40"},
                   {u"top: -5px; left: 3px; bottom: 7px; "
                    u"position-try-fallbacks: flip-block",
                    "10x10@3,-5"},
                   {u"top: -5px; left: 3px; width: 20px; max-height: 8px; "
                    u"position-try-fallbacks: flip-start",
                    "20x8@3,-5"},
                   {u"position-anchor: --a; inset: -5px auto auto 3px; "
                    u"align-self: start; position-try-fallbacks: flip-block",
                    "10x10@3,-5"},
                   {u"top: -5px; left: 3px; width: anchor-size(--a width); "
                    u"height: anchor-size(--a height);position-try-fallbacks: "
                    u"flip-start flip-block",
                    "50x40@3,-5"},
               });
}

TEST(AnchorPositioningTest, AnchorThatChanges) {
  const BoxedDocument document(Page(base::StrCat(
      {kAnchor,
       u"<div class=b id=sides style='left: anchor(--a right, 1px);"
       u"top: anchor(--a bottom, 2px)'></div>"
       u"<div class=b id=area style='position-anchor: --a; height: 20px;"
       u"position-area: top; position-try-fallbacks: flip-block'></div>"
       u"<div class=b id=center style='position-anchor: --a; inset: 0;"
       u"place-self: anchor-center'></div>"
       u"<div class=b id=size style='left: 0; top: 0;"
       u"width: anchor-size(--a width, 3px)'></div>"})));
  const auto places = [&] {
    return base::StrCat({document.Place(u"sides"), " ", document.Place(u"area"),
                         " ", document.Place(u"center"), " ",
                         document.Place(u"size")});
  };
  const auto set_anchor = [&](std::u16string_view style) {
    document.SetStyle(
        u"a", base::StrCat({u"position: absolute; height: 40px;", style}));
  };
  EXPECT_EQ(places(), "10x10@150,120 10x20@120,60 10x10@120,95 50x10@0,0");
  set_anchor(u"left: 120px; top: 80px; width: 50px; anchor-name: --a");
  EXPECT_EQ(places(), "10x10@170,120 10x20@140,60 10x10@140,95 50x10@0,0");
  // There is no room above it any more.
  set_anchor(u"left: 120px; top: 10px; width: 50px; anchor-name: --a");
  EXPECT_EQ(places(), "10x10@170,50 10x20@140,50 10x10@140,25 50x10@0,0");
  set_anchor(u"left: 120px; top: 10px; width: 70px; anchor-name: --a");
  EXPECT_EQ(places(), "10x10@190,50 10x20@150,50 10x10@150,25 70x10@0,0");
  set_anchor(u"left: 120px; top: 10px; width: 70px; anchor-name: --c");
  EXPECT_EQ(places(), "10x10@1,2 10x20@0,0 10x10@195,145 3x10@0,0");
  set_anchor(u"left: 120px; top: 10px; width: 70px; anchor-name: --a");
  EXPECT_EQ(places(), "10x10@190,50 10x20@150,50 10x10@150,25 70x10@0,0");
  document.SetStyle(
      u"a", u"width: 30px; height: 20px; margin: 4px; anchor-name: --a");
  EXPECT_EQ(places(), "10x10@34,20 10x20@14,20 10x10@14,5 30x10@0,0");
  document.Remove(u"a");
  EXPECT_EQ(places(), "10x10@1,2 10x20@0,0 10x10@195,145 3x10@0,0");
}

// What fits at one rendering opportunity stays as long as it fits:
// https://drafts.csswg.org/css-anchor-position-1/#last-successful-position-option
class FramedDocument : public BoxedDocument {
 public:
  // Where `b`, above the anchor, can go below it. It has `content` in it.
  explicit FramedDocument(std::u16string_view style,
                          std::u16string_view content = {})
      : BoxedDocument(Page(base::StrCat(
            {u"<style id=s>@position-try --r { position-area: right }</style>",
             kAnchor, u"<div class=b id=b style='position-anchor: --a;",
             u"position-area: top; ", style, u"'>", content, u"</div>"}))) {}

  std::string Place() const { return BoxedDocument::Place(u"b"); }
  std::string PlaceWith(std::u16string_view style) const {
    SetStyle(u"b", base::StrCat(
                       {u"position-anchor: --a; position-area: top; ", style}));
    return Place();
  }
  std::string PlaceWithAnchorAt(std::u16string_view top) const {
    SetStyle(u"a", base::StrCat({u"position: absolute; left: 100px;"
                                 u"width: 50px; height: 40px;"
                                 u"anchor-name: --a; top: ",
                                 top}));
    return Place();
  }
  bool UpdateFallbacks() const {
    return GetBoxTree().UpdateLastSuccessfulFallbacks();
  }
  // Whether the frame after the next change has to look at them.
  bool HasFallbacks() const { return GetBoxTree().HasPositionTryFallbacks(); }
  // What happens at a rendering opportunity.
  std::string PlaceInFrame() const {
    Place();
    while (UpdateFallbacks()) {
      Place();
    }
    return Place();
  }
};

TEST(AnchorPositioningTest, LastSuccessfulFallback) {
  constexpr std::u16string_view kHigh =
      u"height: 90px; position-try-fallbacks: flip-block";
  constexpr std::u16string_view kLow =
      u"height: 50px; position-try-fallbacks: flip-block";
  const FramedDocument document(kHigh);
  EXPECT_EQ(document.Place(), "10x90@120,120");
  // Both fit, and nothing is remembered yet.
  EXPECT_EQ(document.PlaceWith(kLow), "10x50@120,30");
  EXPECT_EQ(document.PlaceWith(kHigh), "10x90@120,120");
  EXPECT_EQ(document.PlaceInFrame(), "10x90@120,120");
  EXPECT_EQ(document.PlaceWith(kLow), "10x50@120,120");
  EXPECT_EQ(document.PlaceInFrame(), "10x50@120,120");
  EXPECT_EQ(document.PlaceInFrame(), "10x50@120,120");
  // Another list starts again.
  EXPECT_EQ(document.PlaceWith(
                u"height: 50px; position-try-fallbacks: flip-block, left"),
            "10x50@120,30");
  EXPECT_EQ(document.PlaceInFrame(), "10x50@120,30");
}

TEST(AnchorPositioningTest, LastSuccessfulFallbackThatDoesNotFit) {
  constexpr std::u16string_view kLow =
      u"height: 50px; position-try-fallbacks: flip-block";
  const FramedDocument document(
      u"height: 90px; position-try-fallbacks: flip-block");
  EXPECT_EQ(document.PlaceInFrame(), "10x90@120,120");
  EXPECT_EQ(document.PlaceWith(kLow), "10x50@120,120");
  EXPECT_EQ(document.PlaceWithAnchorAt(u"240px"), "10x50@120,190");
  EXPECT_EQ(document.PlaceInFrame(), "10x50@120,190");
  EXPECT_EQ(document.PlaceWithAnchorAt(u"80px"), "10x50@120,30");
  EXPECT_EQ(document.PlaceInFrame(), "10x50@120,30");
}

// A frame looks also at a box whose own style fits, as a change may have it
// take a fallback that no script reads.
TEST(AnchorPositioningTest, FallbacksThatDoNotCountYet) {
  const FramedDocument document(
      u"height: 50px; position-try-fallbacks: flip-block");
  EXPECT_EQ(document.PlaceInFrame(), "10x50@120,30");
  EXPECT_TRUE(document.HasFallbacks());
  EXPECT_FALSE(document.ById(u"b").GetOutOfFlowData());
  document.PlaceWith(u"height: 50px");
  EXPECT_EQ(document.PlaceInFrame(), "10x50@120,30");
  EXPECT_FALSE(document.HasFallbacks());
}

TEST(AnchorPositioningTest, NoFallbackThatFits) {
  const FramedDocument document(
      u"height: 90px; position-try-fallbacks: flip-block");
  EXPECT_EQ(document.PlaceInFrame(), "10x90@120,120");
  EXPECT_EQ(
      document.PlaceWith(u"height: 290px; position-try-fallbacks: flip-block"),
      "10x290@120,10");
  EXPECT_EQ(document.PlaceInFrame(), "10x290@120,10");
  EXPECT_EQ(
      document.PlaceWith(u"height: 50px; position-try-fallbacks: flip-block"),
      "10x50@120,120");
  EXPECT_EQ(document.PlaceInFrame(), "10x50@120,120");
}

TEST(AnchorPositioningTest, LastSuccessfulFallbackWithoutBox) {
  constexpr std::u16string_view kLow =
      u"height: 50px; position-try-fallbacks: flip-block";
  for (const std::u16string_view other :
       {u"display: none;", u"position: static;"}) {
    SCOPED_TRACE(base::UTF16ToUTF8(other));
    const FramedDocument document(
        u"height: 90px; position-try-fallbacks: flip-block");
    EXPECT_EQ(document.PlaceInFrame(), "10x90@120,120");
    EXPECT_EQ(document.PlaceWith(kLow), "10x50@120,120");
    // It counts until a frame sees the box gone.
    document.SetStyle(u"b", base::StrCat({other, kLow}));
    document.Update();
    EXPECT_EQ(document.PlaceWith(kLow), "10x50@120,120");
    document.SetStyle(u"b", base::StrCat({other, kLow}));
    document.BoxedDocument::Place(u"root");
    EXPECT_FALSE(document.UpdateFallbacks());
    EXPECT_EQ(document.PlaceWith(kLow), "10x50@120,30");
  }
}

// It stays while the box is gone, and the frames after go on looking at it.
TEST(AnchorPositioningTest, LastSuccessfulFallbackInHiddenContent) {
  constexpr std::u16string_view kRoot =
      u"position: relative; width: 400px; height: 300px;";
  const FramedDocument document(
      u"height: 90px; position-try-fallbacks: flip-block");
  EXPECT_FALSE(document.HasFallbacks());
  EXPECT_EQ(document.PlaceInFrame(), "10x90@120,120");
  EXPECT_TRUE(document.HasFallbacks());
  document.SetStyle(u"root",
                    base::StrCat({kRoot, u"content-visibility: hidden"}));
  document.BoxedDocument::Place(u"root");
  EXPECT_FALSE(document.UpdateFallbacks());
  EXPECT_TRUE(document.HasFallbacks());
  document.SetStyle(u"root", kRoot);
  EXPECT_EQ(
      document.PlaceWith(u"height: 50px; position-try-fallbacks: flip-block"),
      "10x50@120,120");
}

// A document that a window shows, laid out by its reads and its frames alone.
class ShownDocument {
 public:
  explicit ShownDocument(std::u16string_view markup)
      : document_(markup),
        handle_scope_(v8::Isolate::GetCurrent()),
        context_(v8::Context::New(v8::Isolate::GetCurrent())),
        timers_(v8::Isolate::GetCurrent(), context_),
        frames_(v8::Isolate::GetCurrent(), context_) {
    // No event loop runs its frames.
    frames_.DeferLifecycleUpdates();
    Window* const window = Window::Create();
    window->SetTimers(&timers_);
    window->SetAnimationFrames(&frames_);
    window->SetDocument(&*document_);
  }
  ShownDocument(const ShownDocument&) = delete;
  ShownDocument& operator=(const ShownDocument&) = delete;
  ~ShownDocument() {
    document_->DefaultView()->SetAnimationFrames(nullptr);
    document_->DefaultView()->SetTimers(nullptr);
  }

  void RunFrame() { frames_.RunPostLifecycleSteps(); }
  bool WaitsForFrame() const { return frames_.HasScheduledFrameTasks(); }
  bool IsLaidOut() const { return document_->DidFirstLayout(); }
  void SetStyle(std::u16string_view id, std::u16string_view style) const {
    document_.ById(id).SetAttributeWithoutValidation(u"style",
                                                     std::u16string(style));
  }
  // What a script that reads it gets.
  int TopOf(std::u16string_view id) const {
    document_->UpdateStyleAndLayout();
    return To<LayoutBox>(document_.ById(id).GetLayoutObject())
        ->PhysicalLocation()
        .top.ToInt();
  }

 private:
  const StyledDocument document_;
  const v8::HandleScope handle_scope_;
  const v8::Local<v8::Context> context_;
  DOMTimerCoordinator timers_;
  AnimationFrameController frames_;
};

std::u16string PageWithFallback() {
  return Page(base::StrCat({kAnchor,
                            u"<div class=b id=b style='position-anchor: --a;"
                            u"position-area: top; height: 90px;"
                            u"position-try-fallbacks: flip-block'></div>"}));
}

constexpr std::u16string_view kLowWithFallback =
    u"position-anchor: --a; position-area: top; height: 50px;"
    u"position-try-fallbacks: flip-block";

TEST(AnchorPositioningTest, FallbackOfFrameBeforeFirstRead) {
  ShownDocument document(PageWithFallback());
  document.RunFrame();
  EXPECT_EQ(document.TopOf(u"b"), 120);
  document.SetStyle(u"b", kLowWithFallback);
  EXPECT_EQ(document.TopOf(u"b"), 120);
}

TEST(AnchorPositioningTest, FallbackThatNoFrameSaw) {
  ShownDocument document(PageWithFallback());
  EXPECT_EQ(document.TopOf(u"b"), 120);
  document.SetStyle(u"b", kLowWithFallback);
  EXPECT_EQ(document.TopOf(u"b"), 30);
}

TEST(AnchorPositioningTest, FallbackChangedAfterFrame) {
  ShownDocument document(Page(base::StrCat({kAnchor, u"<div class=b id=b>"})));
  document.RunFrame();
  document.SetStyle(u"b",
                    u"position-anchor: --a; position-area: top; height: 90px;"
                    u"position-try-fallbacks: flip-block");
  EXPECT_EQ(document.TopOf(u"b"), 120);
  document.SetStyle(u"b", kLowWithFallback);
  EXPECT_EQ(document.TopOf(u"b"), 30);
}

// Without fallbacks a document costs no layout and no frame.
TEST(AnchorPositioningTest, FramesOfDocumentWithoutFallbacks) {
  ShownDocument document(
      Page(base::StrCat({kAnchor,
                         u"<div class=b id=b style='position-anchor: --a;"
                         u"position-area: top'></div>"})));
  EXPECT_FALSE(document.WaitsForFrame());
  document.RunFrame();
  EXPECT_FALSE(document.WaitsForFrame());
  EXPECT_FALSE(document.IsLaidOut());
  EXPECT_EQ(document.TopOf(u"b"), 70);
  EXPECT_FALSE(document.WaitsForFrame());
  document.SetStyle(u"b", u"position-anchor: --a; position-area: bottom");
  document.RunFrame();
  EXPECT_FALSE(document.WaitsForFrame());
}

// One with fallbacks waits for its first read too.
TEST(AnchorPositioningTest, FramesBeforeFirstReadWithFallbacks) {
  ShownDocument document(PageWithFallback());
  document.RunFrame();
  EXPECT_FALSE(document.WaitsForFrame());
  EXPECT_FALSE(document.IsLaidOut());
  document.TopOf(u"b");
  EXPECT_TRUE(document.WaitsForFrame());
}

// Other rules count also where no fallback was chosen.
TEST(AnchorPositioningTest, ChangedRules) {
  const BoxedDocument document(base::StrCat(
      {u"<style id=s></style>", kAnchor,
       u"<div id=b style='position: absolute; width: 10px; height: 50px; "
       u"position-anchor: --a; position-area: top; "
       u"position-try: most-height --r'></div>"}));
  EXPECT_EQ(document.Place(u"b"), "10x50@120,30");
  document.ById(u"s").SetTextContent(
      u"@position-try --r { position-area: left }");
  EXPECT_EQ(document.Place(u"b"), "10x50@90,75");
  document.ById(u"s").SetTextContent(u"");
  EXPECT_EQ(document.Place(u"b"), "10x50@120,30");
}

// The layout after the change still prefers what the old rule gave, and the
// rendering opportunity sees that the rule is another one.
TEST(AnchorPositioningTest, ChangedRuleOfLastSuccessfulFallback) {
  const FramedDocument document(u"height: 90px; position-try-fallbacks: --r");
  EXPECT_EQ(document.PlaceInFrame(), "10x90@150,55");
  EXPECT_EQ(document.PlaceWith(u"height: 50px; position-try-fallbacks: --r"),
            "10x50@150,75");
  EXPECT_EQ(document.PlaceInFrame(), "10x50@150,75");
  document.ById(u"s").SetTextContent(
      u"@position-try --r { position-area: left }");
  EXPECT_EQ(document.Place(), "10x50@90,75");
  EXPECT_EQ(document.PlaceInFrame(), "10x50@120,30");
}

TEST(AnchorPositioningTest, LastSuccessfulFallbackByOrder) {
  const FramedDocument document(
      u"height: 50px; position-try: most-height flip-block");
  EXPECT_EQ(document.PlaceInFrame(), "10x50@120,120");
  EXPECT_EQ(document.PlaceWithAnchorAt(u"200px"), "10x50@120,240");
  EXPECT_EQ(document.PlaceInFrame(), "10x50@120,240");
  EXPECT_EQ(
      document.PlaceWith(u"height: 60px; position-try: most-height flip-block"),
      "10x60@120,240");
  EXPECT_EQ(document.PlaceInFrame(), "10x60@120,240");
  EXPECT_EQ(document.PlaceWith(
                u"height: 230px; position-try: most-height flip-block"),
            "10x230@120,70");
}

// A name is another one in the sheets of another tree. The document's `--a` is
// at 300px, and that of the shadow tree at 100px.
TEST(AnchorPositioningTest, NamesOfShadowTrees) {
  const BoxedDocument document(Page(
      u"<style>#h::part(p) { left: anchor(--a left, 1px) }</style>"
      u"<div class=b style='left: 300px; anchor-name: --a'></div>"
      u"<div class=b style='left: 200px; anchor-name: --o'></div>"
      u"<div id=h><template shadowrootmode=open><style>"
      u"div, ::slotted(*) { position: absolute; width: 10px; height: 10px }"
      u"#a { left: 100px; anchor-name: --a }"
      u"#b, ::slotted(*) { left: anchor(--a left, 2px) }"
      u"#c { left: anchor(--o left, 3px) }"
      u"#e { position-anchor: --a; left: anchor(left, 4px) }</style>"
      u"<div id=a></div><div id=b></div><div id=c></div><div id=d part=p>"
      u"</div><div id=e></div><slot></slot></template><div id=f></div></div>"
      u"<div id=g class=b style='left: anchor(--a left, 5px)'></div>"));
  EXPECT_EQ(document.Place(u"h", u"b"), "10x10@100,0");
  EXPECT_EQ(document.Place(u"h", u"c"), "10x10@3,0");
  EXPECT_EQ(document.Place(u"h", u"d"), "10x10@300,0");
  EXPECT_EQ(document.Place(u"h", u"e"), "10x10@100,0");
  EXPECT_EQ(document.Place(u"f"), "10x10@100,0");
  EXPECT_EQ(document.Place(u"g"), "10x10@300,0");
}

// Two trees with the same sheet have two names all the same.
TEST(AnchorPositioningTest, NamesOfTreesWithSameSheet) {
  constexpr std::u16string_view kShadowTree =
      u"<template shadowrootmode=open><style>div { position: absolute;"
      u"width: 10px; height: 10px } #a { anchor-name: --a }"
      u"#b { left: anchor(--a right) }</style><div id=a></div><div id=b></div>"
      u"</template></div>";
  const BoxedDocument document(Page(
      base::StrCat({u"<div id=g>", kShadowTree,
                    u"<div id=h style='margin-left: 200px'>", kShadowTree})));
  EXPECT_EQ(document.Place(u"g", u"b"), "10x10@10,0");
  EXPECT_EQ(document.Place(u"h", u"b"), "10x10@210,0");
}

// anchor-scope keeps only the names of its own tree, also with `all`.
TEST(AnchorPositioningTest, ScopesOfShadowTrees) {
  for (const std::u16string_view scope : {u"all", u"--a"}) {
    const BoxedDocument document(Page(base::StrCat(
        {u"<style>#h::part(p) { anchor-scope: ", scope,
         u" }</style><div id=h><template shadowrootmode=open><style>"
         u".b { position: absolute; width: 10px; height: 10px }"
         u"#a { left: 100px; anchor-name: --a }"
         u"#b, #c { left: anchor(--a left, 1px) } #s { anchor-scope: ",
         scope,
         u" }</style><div id=a class=b></div><div part=p><div id=b class=b>"
         u"</div></div><div id=s><div id=c class=b></div></div></template>"
         u"</div>"})));
    EXPECT_EQ(document.Place(u"h", u"b"), "10x10@100,0");
    EXPECT_EQ(document.Place(u"h", u"c"), "10x10@1,0");
  }
}

// A flipped anchor() stays one of the sheet that it is in, where the flip
// itself comes after the rules of the document.
TEST(AnchorPositioningTest, FlippedNameOfShadowTree) {
  const BoxedDocument document(
      Page(u"<div class=b style='left: 300px; anchor-name: --a'></div>"
           u"<div id=h><template shadowrootmode=open><style>"
           u"#a, ::slotted(*) { position: absolute; width: 10px; height: 10px }"
           u"#a { left: 0; anchor-name: --a } ::slotted(*) {"
           u"right: anchor(--a left); position-try-fallbacks: flip-inline }"
           u"</style><div id=a></div><slot></slot></template><div id=b></div>"
           u"</div>"));
  EXPECT_EQ(document.Place(u"b"), "10x10@10,0");
}

// A @position-try rule is looked for from the tree of the value outwards.
TEST(AnchorPositioningTest, FallbacksOfShadowTrees) {
  const BoxedDocument document(Page(
      u"<style>@position-try --r { left: 1px } @position-try --o { left: 3px }"
      u"#h::part(p), #g { position-try-fallbacks: --r }"
      u"#i { position-try-fallbacks: --s }"
      u"#g, #i { left: 9999px }</style>"
      u"<div id=h><template shadowrootmode=open><style>"
      u"@position-try --r { left: 2px } @position-try --s { left: 4px }"
      u"div, :host, ::slotted(*) { position: absolute; width: 1px;"
      u"height: 1px; left: 9999px } :host { width: 10px }"
      u":host, #b, ::slotted(*) { position-try-fallbacks: --r }"
      u"#c { position-try-fallbacks: --o }</style>"
      u"<div id=b></div><div id=c></div><div id=d part=p></div><slot></slot>"
      u"</template><div id=f></div></div>"
      u"<div id=g class=b></div><div id=i class=b></div>"));
  EXPECT_EQ(document.Place(u"h"), "10x1@2,0");
  EXPECT_EQ(document.Place(u"h", u"b"), "1x1@2,0");
  EXPECT_EQ(document.Place(u"h", u"c"), "1x1@3,0");
  EXPECT_EQ(document.Place(u"h", u"d"), "1x1@1,0");
  EXPECT_EQ(document.Place(u"f"), "1x1@2,0");
  EXPECT_EQ(document.Place(u"g"), "10x10@1,0");
  EXPECT_EQ(document.Place(u"i"), "10x10@9999,0");
}

// An anchor() in a @position-try rule is one of the tree whose rules came last
// for the element, as in Chrome 157, and not of the rule's own.
TEST(AnchorPositioningTest, AnchorOfFallbackOfOuterTree) {
  const struct {
    std::u16string_view anchor;
    std::string_view place;
  } kCases[] = {
      {u"<div style='left: 200px; anchor-name: --a'></div>", "10x10@200,0"},
      {u"", "10x10@1,0"},
  };
  for (const auto& each : kCases) {
    SCOPED_TRACE(base::UTF16ToUTF8(each.anchor));
    const BoxedDocument document(Page(base::StrCat(
        {u"<style>@position-try --r { left: anchor(--a left, 1px) }</style>"
         u"<div class=b style='left: 100px; anchor-name: --a'></div>"
         u"<div id=h><template shadowrootmode=open><style>"
         u"div { position: absolute; top: 0; width: 10px; height: 10px }"
         u"#b { left: 9999px; position-try-fallbacks: --r }</style>",
         each.anchor, u"<div id=b></div></template></div>"})));
    EXPECT_EQ(document.Place(u"h", u"b"), each.place);
  }
}

TEST(AnchorPositioningTest, AnchoredQueries) {
  // Above the anchor is room for 80px.
  const struct {
    std::u16string_view style;
    std::vector<std::u16string_view> holding;
    std::vector<std::u16string_view> others;
  } kCases[] = {
      {u"height: 50px; position-try-fallbacks: flip-block",
       {u"(fallback: none)", u"(not (fallback))"},
       {u"(fallback)", u"(fallback: flip-block)", u"(fallback: any)"}},
      {u"height: 90px; position-try-fallbacks: flip-block",
       {u"(fallback: flip-block)", u"(fallback)", u"(not (fallback: none))"},
       {u"(fallback: none)", u"(fallback: flip-y)", u"(fallback: any)",
        u"(fallback: --r flip-block)"}},
      {u"height: 90px; position-try-fallbacks: bottom",
       {u"(fallback: bottom)", u"(fallback: span-all bottom)",
        u"(fallback: block-end)", u"(fallback: self-y-end)", u"(fallback: any)",
        u"(fallback: any bottom)"},
       {u"(fallback: top)", u"(fallback: right)", u"(fallback: left bottom)",
        u"(fallback: flip-block)", u"(fallback: --r)"}},
      {u"height: 90px; position-try-fallbacks: --none, --r",
       {u"(fallback: --r)"},
       {u"(fallback: right)", u"(fallback: --none)",
        u"(fallback: --r flip-block)"}},
  };
  for (const auto& each : kCases) {
    const auto width_with = [&](std::u16string_view query) {
      const FramedDocument document(
          base::StrCat({u"container-type: anchored; ", each.style}),
          base::StrCat({u"<style>@container anchored", query,
                        u"{ #in { width: 3px } }</style><div id=in></div>"}));
      return document.BoxedDocument::Place(u"in");
    };
    for (const std::u16string_view query : each.holding) {
      SCOPED_TRACE(base::UTF16ToUTF8(base::StrCat({each.style, query})));
      EXPECT_EQ(width_with(query), "3x0@0,0");
    }
    for (const std::u16string_view query : each.others) {
      SCOPED_TRACE(base::UTF16ToUTF8(base::StrCat({each.style, query})));
      EXPECT_NE(width_with(query), "3x0@0,0");
    }
  }
}

TEST(AnchorPositioningTest, AnchoredQueriesWhenFallbackChanges) {
  constexpr std::u16string_view kHigh =
      u"height: 90px; container-type: anchored;"
      u"position-try-fallbacks: flip-block";
  constexpr std::u16string_view kLow =
      u"height: 50px; container-type: anchored;"
      u"position-try-fallbacks: flip-block";
  const FramedDocument document(
      kHigh,
      u"<style>@container anchored(fallback: flip-block) {"
      u"#in { width: 3px } #b::before { content: 'x'; height: 5px;"
      u"display: block } }</style><div id=in></div>");
  const auto place = [&](std::u16string_view style) {
    return base::StrCat(
        {document.PlaceWith(style), " ", document.BoxedDocument::Place(u"in")});
  };
  EXPECT_EQ(place(kHigh), "10x90@120,120 3x0@0,5");
  EXPECT_FALSE(document.View().NeedsLayout());
  EXPECT_EQ(place(kLow), "10x50@120,30 10x0@0,0");
  EXPECT_FALSE(document.View().NeedsLayout());
  EXPECT_EQ(document.PlaceWithAnchorAt(u"10px"), "10x50@120,50");
  EXPECT_EQ(document.BoxedDocument::Place(u"in"), "3x0@0,5");
  EXPECT_EQ(document.PlaceInFrame(), "10x50@120,50");
  // What fit last stays, though both fit.
  EXPECT_EQ(document.PlaceWithAnchorAt(u"80px"), "10x50@120,120");
  EXPECT_EQ(document.BoxedDocument::Place(u"in"), "3x0@0,5");
  // Not a container for the query any more.
  EXPECT_EQ(place(u"height: 90px; position-try-fallbacks: flip-block"),
            "10x90@120,120 10x0@0,0");
}

// A precise collection, for which only the heap and its persistent handles keep
// objects alive, and no pointer that is left on the stack.
void CollectGarbage() {
  v8::Isolate* const isolate = v8::Isolate::GetCurrent();
  const cppgc::testing::OverrideEmbedderStackStateScope no_stack(
      isolate->GetCppHeap()->GetHeapHandle(),
      cppgc::EmbedderStackState::kNoHeapPointers);
  isolate->LowMemoryNotification();
}

TEST(AnchorPositioningTest, PopoverWhoseInvokerIsCollected) {
  const BoxedDocument document(
      Page(u"<div id=invoker style='position: absolute; left: 0; top: 0;"
           u"width: 50px; height: 20px'></div><div id=other></div>"
           u"<div id=p popover style='display: block; position: absolute;"
           u"inset: auto; margin: 0; padding: 0; border: 0; width: 10px;"
           u"height: 10px; position-anchor: auto; left: anchor(right, 3px);"
           u"top: 0'></div>"));
  auto& popover = static_cast<HTMLElement&>(document.ById(u"p"));
  PopoverData& data = *popover.GetPopoverData();
  // What showing it does, which only a popover in a window can.
  data.set_visibility_state(PopoverVisibilityState::kShowing);
  popover.InvokePopover(document.ById(u"invoker"));
  data.set_implicit_anchor(data.invoker());
  data.invoker()->SetMayBeImplicitAnchor();
  EXPECT_TRUE(data.invoker()->GetOpenPopoverTarget() == &popover);
  EXPECT_EQ(document.Place(u"p"), "10x10@50,0");

  const cppgc::WeakPersistent<Element> invoker(data.invoker());
  CollectGarbage();
  EXPECT_TRUE(invoker);
  EXPECT_EQ(document.Place(u"p"), "10x10@50,0");

  document.Remove(u"invoker");
  EXPECT_EQ(document.Place(u"p"), "10x10@3,0");
  CollectGarbage();
  EXPECT_FALSE(invoker);
  EXPECT_FALSE(data.invoker());
  EXPECT_FALSE(popover.ImplicitAnchorElement());
  document.SetStyle(u"root",
                    u"position: relative; width: 300px; height: 300px");
  EXPECT_EQ(document.Place(u"p"), "10x10@3,0");

  // Nothing of the old invoker is left when there is another.
  Element& other = document.ById(u"other");
  EXPECT_FALSE(other.GetOpenPopoverTarget());
  popover.InvokePopover(other);
  EXPECT_TRUE(other.GetOpenPopoverTarget() == &popover);
  EXPECT_EQ((*document).InvokedPopovers().size(), 1u);
}

// An inline box without a fragment gets one as it becomes the implicit anchor,
// though its block keeps the items of its lines.
TEST(AnchorPositioningTest, PopoverOfInlineBoxAfterLayout) {
  const BoxedDocument document(
      Page(u"<style>i { display: inline-block; height: 20px }</style>"
           u"<i style='width: 30px'></i><span id=invoker>"
           u"<i style='width: 40px'></i></span>"
           u"<div id=p popover style='display: block; position: absolute;"
           u"inset: auto; margin: 0; padding: 0; border: 0; width: 10px;"
           u"height: 10px; position-anchor: auto; left: anchor(right, 3px);"
           u"top: 0'></div>"));
  PopoverData& data =
      *static_cast<HTMLElement&>(document.ById(u"p")).GetPopoverData();
  // What showing it does, which only a popover in a window can. Its state
  // comes before the layout, as nothing here says that its style has changed.
  data.set_visibility_state(PopoverVisibilityState::kShowing);
  EXPECT_EQ(document.Place(u"p"), "10x10@3,0");
  data.set_implicit_anchor(&document.ById(u"invoker"));
  document.ById(u"invoker").SetMayBeImplicitAnchor();
  EXPECT_EQ(document.Place(u"p"), "10x10@70,0");
}

TEST(AnchorPositioningTest, MarksNothingWhenItIsDone) {
  const BoxedDocument document(Page(
      base::StrCat({kRules,
                    u"<div class=b id=b style='right: anchor(--a left); top: 0;"
                    u"width: 120px; position-try-fallbacks: --right, --wide'>"
                    u"<div id=in style='width: 50%'></div></div>"})));
  EXPECT_EQ(document.Place(u"b"), "120x10@150,80");
  EXPECT_FALSE(document.View().NeedsLayout());
  EXPECT_EQ(document.Place(u"in"), "60x0@0,0");
  document.Update();
  EXPECT_FALSE(document.View().NeedsLayout());
}

}  // namespace

}  // namespace mitto
