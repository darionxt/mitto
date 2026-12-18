// The tests of the properties of backgrounds, masks, border images, shapes,
// transforms, filters, generated content and SVG. Blink tests most of their
// parsing in Web Platform Tests alone, so the texts here are those that Chrome
// for Testing 157 gave for each declaration, with no shorthand put together.

#include <string>
#include <string_view>

#include "base/strings/strcat.h"
#include "mitto/css/css_parser_context.h"
#include "mitto/css/style_sheet_rules.h"
#include "mitto/test/css/css_test_helpers.h"
#include "mitto/test/css/declaration_expectations.h"
#include "mitto/test/css/style_sheet_text.h"
#include "mitto/test/unit_test.h"

namespace mitto {

namespace {

TEST(CssPaintPropertiesTest, Gradients) {
  ExpectDeclarations({
      {u"background-image: linear-gradient(red, blue);"},
      {u"background-image: linear-gradient(to top left, red, blue)",
       u"background-image: linear-gradient(to left top, red, blue);"},
      {u"background-image: linear-gradient(to left top, red, blue);"},
      {u"background-image: linear-gradient(to bottom, red, blue)",
       u"background-image: linear-gradient(red, blue);"},
      {u"background-image: linear-gradient(45deg, red 10%, 30%, blue 90%);"},
      {u"background-image: linear-gradient(0, red, blue)",
       u"background-image: linear-gradient(0deg, red, blue);"},
      {u"background-image: linear-gradient(red);"},
      {u"background-image: linear-gradient(red 10% 20%, blue)",
       u"background-image: linear-gradient(red 10%, red 20%, blue);"},
      {u"background-image: linear-gradient(calc(1turn - 90deg), red, blue)",
       u"background-image: linear-gradient(calc(270deg), red, blue);"},
      {u"background-image: linear-gradient(in oklch longer hue, red, blue);"},
      {u"background-image: linear-gradient(in oklab, red, blue);"},
      {u"background-image: linear-gradient(in srgb, red, blue)",
       u"background-image: linear-gradient(red, blue);"},
      {u"background-image: linear-gradient(to right in hsl shorter hue, red, "
       u"blue)",
       u"background-image: linear-gradient(to right in hsl, red, blue);"},
      {u"background-image: linear-gradient(in lab 90deg, red, blue)",
       u"background-image: linear-gradient(90deg in lab, red, blue);"},
      {u"background-image: repeating-linear-gradient(red, blue 25%);"},
      {u"background-image: radial-gradient(red, blue);"},
      {u"background-image: radial-gradient(circle, red, blue);"},
      {u"background-image: radial-gradient(ellipse at center, red, blue)",
       u"background-image: radial-gradient(red, blue);"},
      {u"background-image: radial-gradient(ellipse farthest-corner at left, "
       u"red, blue)",
       u"background-image: radial-gradient(at left center, red, blue);"},
      {u"background-image: radial-gradient(10px, red, blue);"},
      {u"background-image: radial-gradient(10px 20%, red, blue);"},
      {u"background-image: radial-gradient(closest-side circle at 10px 20px, "
       u"red, blue)",
       u"background-image: radial-gradient(circle closest-side at 10px 20px, "
       u"red, blue);"},
      {u"background-image: radial-gradient(in hsl, red, blue);"},
      {u"background-image: radial-gradient(0px, red, blue);"},
      {u"background-image: conic-gradient(red, blue);"},
      {u"background-image: conic-gradient(from 0deg, red, blue)",
       u"background-image: conic-gradient(red, blue);"},
      {u"background-image: conic-gradient(from 45deg at 10% top, red 10deg "
       u"20deg, 30%, blue)",
       u"background-image: conic-gradient(from 45deg at 10% top, red 10deg, "
       u"red 20deg, 30%, blue);"},
      {u"background-image: conic-gradient(at center, red, blue 90deg)",
       u"background-image: conic-gradient(red, blue 90deg);"},
      {u"background-image: conic-gradient(from 1turn in oklch, red, blue);"},
      {u"background-image: repeating-conic-gradient(red 0deg, blue 25%);"},
  });
  ExpectRefused(
      {u"background-image: linear-gradient()",
       u"background-image: linear-gradient(to left)",
       u"background-image: linear-gradient(red,)",
       u"background-image: linear-gradient(to left left, red, blue)",
       u"background-image: linear-gradient(left, red, blue)",
       u"background-image: linear-gradient(1, red, blue)",
       u"background-image: linear-gradient(red, 10%)",
       u"background-image: linear-gradient(10%, red, blue)",
       u"background-image: linear-gradient(red, 10%, 20%, blue)",
       u"background-image: linear-gradient(in srgb longer hue, red, blue)",
       u"background-image: linear-gradient(in xyz-d, red, blue)",
       u"background-image: radial-gradient(circle 10%, red, blue)",
       u"background-image: radial-gradient(circle 10px 20px, red, blue)",
       u"background-image: radial-gradient(ellipse 10px, red, blue)",
       u"background-image: radial-gradient(-10px, red, blue)",
       u"background-image: radial-gradient(at, red, blue)",
       u"background-image: radial-gradient(at left 10px, red, blue) x",
       u"background-image: radial-gradient(cover, red, blue)",
       u"background-image: conic-gradient(red 10px, blue)",
       u"background-image: conic-gradient(at left from 45deg, red, blue)",
       u"background-image: conic-gradient(from 10%, red, blue)"});
}

TEST(CssPaintPropertiesTest, PrefixedGradients) {
  ExpectDeclarations({
      {u"background-image: -webkit-linear-gradient(red, blue)",
       u"background-image: -webkit-linear-gradient(top, red, blue);"},
      {u"background-image: -webkit-linear-gradient(top, red, blue);"},
      {u"background-image: -webkit-linear-gradient(left top, red, blue);"},
      {u"background-image: -webkit-linear-gradient(45deg, red 10%, blue);"},
      {u"background-image: -webkit-linear-gradient(in srgb, red, blue)",
       u"background-image: -webkit-linear-gradient(top, red, blue);"},
      {u"background-image: -webkit-repeating-linear-gradient(left, red, blue "
       u"10px);"},
      {u"background-image: -webkit-radial-gradient(red, blue)",
       u"background-image: -webkit-radial-gradient(center, red, blue);"},
      {u"background-image: -webkit-radial-gradient(center, red, blue)",
       u"background-image: -webkit-radial-gradient(center center, red, blue);"},
      {u"background-image: -webkit-radial-gradient(10px 20px, circle cover, "
       u"red, blue);"},
      {u"background-image: -webkit-radial-gradient(center, ellipse contain, "
       u"red, blue)",
       u"background-image: -webkit-radial-gradient(center center, ellipse "
       u"contain, red, blue);"},
      {u"background-image: -webkit-radial-gradient(center, 10px 20%, red, "
       u"blue)",
       u"background-image: -webkit-radial-gradient(center center, 10px 20%, "
       u"red, blue);"},
      {u"background-image: -webkit-repeating-radial-gradient(red, blue 10px)",
       u"background-image: -webkit-repeating-radial-gradient(center, red, blue "
       u"10px);"},
      {u"background-image: -webkit-gradient(linear, left top, right bottom, "
       u"from(red), to(blue))",
       u"background-image: -webkit-gradient(linear, 0% 0%, 100% 100%, "
       u"from(red), to(blue));"},
      {u"background-image: -webkit-gradient(linear, 0 0, 100% 50%, "
       u"color-stop(0.5, red), color-stop(20%, blue))",
       u"background-image: -webkit-gradient(linear, 0 0, 100% 50%, "
       u"color-stop(0.5, red), color-stop(0.2, blue));"},
      {u"background-image: -webkit-gradient(linear, center center, 0 10)",
       u"background-image: -webkit-gradient(linear, 50% 50%, 0 10);"},
      {u"background-image: -webkit-gradient(radial, 10 20, 5, 10 20, 30, "
       u"from(red), to(blue));"},
  });
  ExpectRefused(
      {u"background-image: -webkit-linear-gradient(to top, red, blue)",
       u"background-image: -webkit-linear-gradient(red 10%, 20%, blue)",
       u"background-image: -webkit-gradient(radial, left top, -5, 1 1, 5, "
       u"color-stop(2, red))",
       u"background-image: -webkit-linear-gradient(left left, red, blue)",
       u"background-image: -webkit-radial-gradient(at center, red, blue)",
       u"background-image: -webkit-radial-gradient(center, 10px, red, blue)",
       u"background-image: -webkit-gradient(linear, 10px 0, 0 0, from(red))",
       u"background-image: -webkit-gradient(linear, 0 0, from(red))",
       u"background-image: -webkit-gradient(linear, 0 0, 1 1, "
       u"from(currentcolor, red))",
       u"background-image: -webkit-gradient(conic, 0 0, 1 1)",
       u"background-image: -webkit-gradient(linear, 0 0, 1 1, color-stop(10px, "
       u"red))",
       u"background-image: -webkit-conic-gradient(red, blue)",
       u"background-image: -moz-linear-gradient(red, blue)"});
}

TEST(CssPaintPropertiesTest, ImageFunctions) {
  ExpectDeclarations({
      {u"background-image: url(a.png)", u"background-image: url(\"a.png\");"},
      {u"background-image: url( 'a b.png' ), none",
       u"background-image: url(\"a b.png\"), none;"},
      {u"background-image: url('a.png' cross-origin(anonymous))",
       u"background-image: url(\"a.png\" cross-origin(anonymous));"},
      {u"background-image: url('a.png' referrer-policy(no-referrer) "
       u"integrity('x'))",
       u"background-image: url(\"a.png\" integrity(\"x\") "
       u"referrer-policy(no-referrer));"},
      {u"background-image: image(red);"},
      {u"background-image: image(rgb(0 0 0 / 50%))",
       u"background-image: image(rgba(0, 0, 0, 0.5));"},
      {u"background-image: -webkit-cross-fade(url(a.png), url(b.png), 50%)",
       u"background-image: -webkit-cross-fade(url(\"a.png\"), url(\"b.png\"), "
       u"0.5);"},
      {u"background-image: -webkit-cross-fade(url(a.png), url(b.png), 2)",
       u"background-image: -webkit-cross-fade(url(\"a.png\"), url(\"b.png\"), "
       u"1);"},
      {u"background-image: -webkit-cross-fade(url(a.png), linear-gradient(red, "
       u"blue), -1)",
       u"background-image: -webkit-cross-fade(url(\"a.png\"), "
       u"linear-gradient(red, blue), 0);"},
      {u"background-image: -webkit-cross-fade(url(a.png), url(b.png), calc(10% "
       u"+ 5%))",
       u"background-image: -webkit-cross-fade(url(\"a.png\"), url(\"b.png\"), "
       u"calc(15%));"},
      {u"background-image: image-set('a.png' type('image/png') 2x, url(b.png))",
       u"background-image: image-set(url(\"a.png\") 2x type(\"image/png\"), "
       u"url(\"b.png\") 1x);"},
      {u"background-image: image-set(url(a.png) type(\"image/avif\"))",
       u"background-image: image-set(url(\"a.png\") 1x type(\"image/avif\"));"},
      {u"background-image: -webkit-image-set(url(a.png) 1x, 'b.png' 1.5dppx)",
       u"background-image: image-set(url(\"a.png\") 1x, url(\"b.png\") "
       u"1.5dppx);"},
      {u"background-image: light-dark(url(a.png), none)",
       u"background-image: light-dark(url(\"a.png\"), none);"},
      {u"background-image: light-dark(linear-gradient(red, blue), "
       u"image-set('a.png' 1x))",
       u"background-image: light-dark(linear-gradient(red, blue), "
       u"image-set(url(\"a.png\") 1x));"},
      {u"background-image: -webkit-cross-fade(image-set('a.png' 1x), "
       u"light-dark(none, none), 0)",
       u"background-image: -webkit-cross-fade(image-set(url(\"a.png\") 1x), "
       u"light-dark(none, none), 0);"},
  });
  ExpectRefused(
      {u"background-image: src('a.png')", u"background-image: image()",
       u"background-image: image('a.png')",
       u"background-image: image(red, blue)",
       u"background-image: image(url(a.png))",
       u"background-image: cross-fade(url(a.png), url(b.png), 50%)",
       u"background-image: -webkit-cross-fade(url(a.png), url(b.png))",
       u"background-image: -webkit-cross-fade(url(a.png), url(b.png), 10px)",
       u"background-image: image-set(none 1x)",
       u"background-image: image-set(image-set('a.png' 1x) 1x)",
       u"background-image: image-set('a.png' 1x 2x)",
       u"background-image: image-set('a.png' type(image/png))",
       u"background-image: image-set('a.png' 1x,)",
       u"background-image: light-dark(red, blue)",
       u"background-image: light-dark(none, none, none)",
       u"background-image: element(#a)", u"background-image: 'a.png'",
       u"background-image: -webkit-cross-fade(none, red, 2)"});
}

TEST(CssPaintPropertiesTest, Backgrounds) {
  ExpectDeclarations({
      {u"background-attachment: fixed, local , scroll",
       u"background-attachment: fixed, local, scroll;"},
      {u"background-blend-mode: multiply, luminosity;"},
      {u"background-clip: text;"},
      {u"background-clip: border-area;"},
      {u"background-clip: border-area text;"},
      {u"background-clip: text border-area, padding-box",
       u"background-clip: border-area text, padding-box;"},
      {u"-webkit-background-clip: text", u"background-clip: text;"},
      {u"-webkit-background-origin: padding", u"background-origin: padding;"},
      {u"background-origin: content-box, border-box;"},
      {u"background-position: left",
       u"background-position-x: left; background-position-y: center;"},
      {u"background-position: top",
       u"background-position-x: center; background-position-y: top;"},
      {u"background-position: 10px",
       u"background-position-x: 10px; background-position-y: center;"},
      {u"background-position: bottom 10px right 20%, 1px 2px",
       u"background-position-x: right 20%, 1px; background-position-y: bottom "
       u"10px, 2px;"},
      {u"background-position: top center",
       u"background-position-x: center; background-position-y: top;"},
      {u"background-position: right 10px center",
       u"background-position-x: right 10px; background-position-y: center;"},
      {u"background-position: left 10px top",
       u"background-position-x: left 10px; background-position-y: top;"},
      {u"background-position-x: right 10px, center, 5%;"},
      {u"background-position-y: bottom calc(1px + 2px)",
       u"background-position-y: bottom calc(3px);"},
      {u"background-repeat: repeat no-repeat, no-repeat repeat, round space, "
       u"space space",
       u"background-repeat: repeat-x, repeat-y, round space, space;"},
      {u"background-size: cover, contain, auto;"},
      {u"background-size: auto auto", u"background-size: auto;"},
      {u"background-size: 10px", u"background-size: 10px auto;"},
      {u"background-size: 10px auto;"},
      {u"background-size: auto 10px, 10% 20%;"},
      {u"-webkit-background-size: 10px", u"background-size: 10px 10px;"},
      {u"-webkit-background-size: 10px auto, auto",
       u"background-size: 10px auto, auto;"},
      {u"background: none",
       u"background-image: none; background-position-x: initial; "
       u"background-position-y: initial; background-size: initial; "
       u"background-repeat: initial; background-attachment: initial; "
       u"background-origin: initial; background-clip: initial; "
       u"background-color: initial;"},
      {u"background: red",
       u"background-image: initial; background-position-x: initial; "
       u"background-position-y: initial; background-size: initial; "
       u"background-repeat: initial; background-attachment: initial; "
       u"background-origin: initial; background-clip: initial; "
       u"background-color: red;"},
      {u"background: url(a.png) 10px 20px / cover repeat-x fixed padding-box "
       u"content-box, red",
       u"background-image: url(\"a.png\"), initial; background-position-x: "
       u"10px, initial; background-position-y: 20px, initial; background-size: "
       u"cover, initial; background-repeat: repeat-x, initial; "
       u"background-attachment: fixed, initial; background-origin: "
       u"padding-box, initial; background-clip: content-box, initial; "
       u"background-color: red;"},
  });
  ExpectRefused({u"background-attachment: fixed local",
                 u"background-blend-mode: plus-lighter",
                 u"background-clip: text padding-box",
                 u"background-clip: content",
                 u"-webkit-background-clip: content",
                 u"-webkit-background-clip: border",
                 u"background-clip: text text",
                 u"background-origin: text",
                 u"background-origin: border",
                 u"background-position: left right",
                 u"background-position: 10px left",
                 u"background-position: left 10px 20px",
                 u"background-position-x: top",
                 u"background-position-x: x-start",
                 u"background-position-x: 10px left",
                 u"background-repeat: repeat-x repeat",
                 u"background-repeat: round, ",
                 u"background-size: -1px",
                 u"background-size: 1px 2px 3px",
                 u"background-size: cover auto",
                 u"background: red, blue",
                 u"background: url(a.png) url(b.png)",
                 u"background: / cover",
                 u"background: red blue",
                 u"background: fixed scroll"});
}

TEST(CssPaintPropertiesTest, Masks) {
  ExpectDeclarations({
      {u"mask-image: url(#a), none", u"mask-image: url(\"#a\"), none;"},
      {u"-webkit-mask-image: linear-gradient(red, blue)",
       u"mask-image: linear-gradient(red, blue);"},
      {u"mask-clip: no-clip, fill-box;"},
      {u"mask-clip: stroke-box, view-box, content-box;"},
      {u"-webkit-mask-clip: padding", u"mask-clip: padding;"},
      {u"-webkit-mask-clip: text", u"mask-clip: text;"},
      {u"-webkit-mask-origin: content, border-box",
       u"mask-origin: content, border-box;"},
      {u"mask-origin: fill-box;"},
      {u"mask-composite: subtract, intersect, exclude, add;"},
      {u"-webkit-mask-composite: source-over", u"mask-composite: source-over;"},
      {u"-webkit-mask-composite: xor, source-in, source-out",
       u"mask-composite: xor, source-in, source-out;"},
      {u"-webkit-mask-composite: copy, plus-lighter, destination-atop",
       u"mask-composite: copy, plus-lighter, destination-atop;"},
      {u"mask-mode: alpha, luminance, match-source;"},
      {u"mask-position: left 10px bottom 20px, center",
       u"-webkit-mask-position-x: left 10px, center; -webkit-mask-position-y: "
       u"bottom 20px, center;"},
      {u"-webkit-mask-position-x: 10px, right;"},
      {u"-webkit-mask-position-y: center;"},
      {u"mask-repeat: space, repeat-y;"},
      {u"-webkit-mask-repeat: no-repeat", u"mask-repeat: no-repeat;"},
      {u"mask-size: contain, 10px", u"mask-size: contain, 10px auto;"},
      {u"mask-type: alpha;"},
      {u"mask: url(a.png) center / cover no-repeat view-box no-clip exclude "
       u"luminance",
       u"mask-image: url(\"a.png\"); -webkit-mask-position-x: center; "
       u"-webkit-mask-position-y: center; mask-size: cover; mask-repeat: "
       u"no-repeat; mask-origin: view-box; mask-clip: no-clip; mask-composite: "
       u"exclude; mask-mode: luminance;"},
      {u"-webkit-mask: text url(a.png)",
       u"mask-image: url(\"a.png\"); -webkit-mask-position-x: 0%; "
       u"-webkit-mask-position-y: 0%; mask-size: auto; mask-repeat: repeat; "
       u"mask-origin: border-box; mask-clip: text; mask-composite: add; "
       u"mask-mode: match-source;"},
  });
  ExpectRefused(
      {u"mask-clip: text", u"mask-clip: border", u"mask-clip: none",
       u"mask-origin: no-clip", u"mask-origin: content",
       u"mask-composite: source-over", u"-webkit-mask-composite: subtract",
       u"mask-mode: auto", u"mask-mode: alpha luminance", u"mask: red",
       u"mask: add subtract", u"mask: url(a.png) url(b.png)", u"mask: text"});
}

TEST(CssPaintPropertiesTest, BorderImages) {
  ExpectDeclarations({
      {u"border-image-source: none;"},
      {u"border-image-source: linear-gradient(red, blue);"},
      {u"border-image-slice: 1;"},
      {u"border-image-slice: fill 10% 2", u"border-image-slice: 10% 2 fill;"},
      {u"border-image-slice: 1 2 1 2", u"border-image-slice: 1 2;"},
      {u"border-image-slice: 1 2 3 2 fill", u"border-image-slice: 1 2 3 fill;"},
      {u"border-image-width: auto 1px 2 10%;"},
      {u"border-image-width: 1 1 1 1", u"border-image-width: 1;"},
      {u"border-image-outset: 1px 2;"},
      {u"border-image-repeat: stretch stretch",
       u"border-image-repeat: stretch;"},
      {u"border-image-repeat: round space;"},
      {u"border-image: none",
       u"border-image-source: none; border-image-slice: 100%; "
       u"border-image-width: 1; border-image-outset: 0; border-image-repeat: "
       u"stretch;"},
      {u"border-image: url(a.png) 10 fill / 1px / 2 round",
       u"border-image-source: url(\"a.png\"); border-image-slice: 10 fill; "
       u"border-image-width: 1px; border-image-outset: 2; border-image-repeat: "
       u"round;"},
      {u"border-image: round 10 / / 2 url(a.png)",
       u"border-image-source: url(\"a.png\"); border-image-slice: 10; "
       u"border-image-width: 1; border-image-outset: 2; border-image-repeat: "
       u"round;"},
      {u"-webkit-border-image: url(a.png) 10 / 5px stretch",
       u"-webkit-border-image: url(\"a.png\") 10 fill / 5px stretch;"},
      {u"-webkit-border-image: url(a.png) 10 fill",
       u"-webkit-border-image: url(\"a.png\") 10 fill;"},
      {u"-webkit-mask-box-image: url(a.png) 10 / 5px / 1px round",
       u"-webkit-mask-box-image-source: url(\"a.png\"); "
       u"-webkit-mask-box-image-slice: 10 fill; -webkit-mask-box-image-width: "
       u"5px; -webkit-mask-box-image-outset: 1px; "
       u"-webkit-mask-box-image-repeat: round;"},
      {u"-webkit-mask-box-image-slice: 10;"},
      {u"-webkit-mask-box-image-slice: 10 fill;"},
      {u"-webkit-mask-box-image-width: auto;"},
      {u"-webkit-mask-box-image-outset: 1px;"},
      {u"-webkit-mask-box-image-repeat: space repeat;"},
      {u"-webkit-mask-box-image-source: url(a.png)",
       u"-webkit-mask-box-image-source: url(\"a.png\");"},
      {u"-webkit-box-reflect: below", u"-webkit-box-reflect: below 0px;"},
      {u"-webkit-box-reflect: left 10px;"},
      {u"-webkit-box-reflect: above 10% linear-gradient(red, blue);"},
      {u"-webkit-box-reflect: right 0 url(a.png) 10 fill / 5px / 1px round",
       u"-webkit-box-reflect: right 0px url(\"a.png\") 10 fill / 5px / 1px "
       u"round;"},
  });
  ExpectRefused(
      {u"border-image-slice: 10px", u"border-image-slice: -1",
       u"border-image-slice: fill", u"border-image-slice: fill 1 fill",
       u"border-image-slice: 1 2 3 4 5", u"border-image-width: -1px",
       u"border-image-outset: 10%", u"border-image-outset: auto",
       u"border-image-repeat: repeat-x",
       u"border-image-repeat: round round round",
       u"border-image: 10 / url(a.png)", u"border-image: / 1px",
       u"border-image: url(a.png) 10 / / ",
       u"border-image: url(a.png) url(b.png)", u"-webkit-box-reflect: none",
       u"-webkit-box-reflect: middle", u"-webkit-box-reflect: 10px below",
       u"-webkit-box-reflect: below none 10"});
}

TEST(CssPaintPropertiesTest, BasicShapes) {
  ExpectDeclarations({
      {u"clip-path: none;"},
      {u"clip-path: url(#a)", u"clip-path: url(\"#a\");"},
      {u"clip-path: border-box;"},
      {u"clip-path: margin-box;"},
      {u"clip-path: fill-box;"},
      {u"clip-path: view-box circle()", u"clip-path: circle() view-box;"},
      {u"clip-path: circle() border-box", u"clip-path: circle();"},
      {u"clip-path: circle() view-box;"},
      {u"clip-path: inset(1px);"},
      {u"clip-path: inset(1px 2px 1px 2px)", u"clip-path: inset(1px 2px);"},
      {u"clip-path: inset(1px 2% round 3px);"},
      {u"clip-path: inset(1px round 1px 2px / 3px);"},
      {u"clip-path: inset(1px round 0)", u"clip-path: inset(1px);"},
      {u"clip-path: circle();"},
      {u"clip-path: circle(10px);"},
      {u"clip-path: circle(closest-side)", u"clip-path: circle();"},
      {u"clip-path: circle(farthest-side at left 10px top 20px);"},
      {u"clip-path: circle(10% at bottom)",
       u"clip-path: circle(10% at center bottom);"},
      {u"clip-path: ellipse();"},
      {u"clip-path: ellipse(1px 2px at 3px 4px);"},
      {u"clip-path: ellipse(closest-side farthest-side);"},
      {u"clip-path: ellipse(farthest-side closest-side at right)",
       u"clip-path: ellipse(farthest-side closest-side at right center);"},
      {u"clip-path: polygon(1px 2px, 3% 4%);"},
      {u"clip-path: polygon(evenodd, 1px 2px);"},
      {u"clip-path: polygon(nonzero, 1px 2px)",
       u"clip-path: polygon(1px 2px);"},
      {u"clip-path: polygon(round 5px, 1px 2px, 3px 4px);"},
      {u"clip-path: polygon(evenodd round 5px, 1px 2px);"},
      {u"clip-path: path(\"M0,0L10,10z\")",
       u"clip-path: path(\"M 0 0 L 10 10 Z\");"},
      {u"clip-path: path(evenodd, \"M 1e2 0 h.5.5\")",
       u"clip-path: path(evenodd, \"M 100 0 h 0.5 h 0.5\");"},
      {u"clip-path: path(nonzero, \"m0 0\")", u"clip-path: path(\"m 0 0\");"},
      {u"clip-path: rect(1px 2px auto auto);"},
      {u"clip-path: rect(auto auto auto auto round 2px);"},
      {u"clip-path: xywh(1px 2px 3px 4px);"},
      {u"clip-path: xywh(1px 2% 3px 4px round 10% / 1px);"},
  });
  ExpectRefused({u"clip-path: none border-box",
                 u"clip-path: circle(-1px)",
                 u"clip-path: circle(10px 20px)",
                 u"clip-path: circle(at)",
                 u"clip-path: circle(10px, 20px)",
                 u"clip-path: circle(auto)",
                 u"clip-path: circle(farthest-corner)",
                 u"clip-path: ellipse(1px)",
                 u"clip-path: ellipse(1px 2px 3px)",
                 u"clip-path: polygon()",
                 u"clip-path: polygon(1px)",
                 u"clip-path: polygon(1px 2px,)",
                 u"clip-path: polygon(round, 1px 2px)",
                 u"clip-path: polygon(1px 2px 3px 4px)",
                 u"clip-path: inset()",
                 u"clip-path: inset(1px 2px 3px 4px 5px)",
                 u"clip-path: inset(1px round)",
                 u"clip-path: inset(auto)",
                 u"clip-path: path()",
                 u"clip-path: path(\"M 1\")",
                 u"clip-path: path(\"M0 0 x\")",
                 u"clip-path: path(odd, \"M0 0\")",
                 u"clip-path: path(M0 0)",
                 u"clip-path: path(\"\")",
                 u"clip-path: rect(1px 2px 3px)",
                 u"clip-path: rect(1px, 2px, 3px, 4px)",
                 u"clip-path: xywh(1px 2px -3px 4px)",
                 u"clip-path: xywh(auto 2px 3px 4px)",
                 u"clip-path: circle() circle()",
                 u"clip-path: content-box padding-box",
                 u"clip-path: half-border-box",
                 u"clip-path: ray(45deg)"});
}

TEST(CssPaintPropertiesTest, ShapeFunction) {
  ExpectDeclarations({
      {u"clip-path: shape(from 1px 2px, line to 3px 4px, close);"},
      {u"clip-path: shape(evenodd from center, move by 1px 2px)",
       u"clip-path: shape(evenodd from center center, move by 1px 2px);"},
      {u"clip-path: shape(nonzero from 0 0, hline to 10px, vline by 10%)",
       u"clip-path: shape(from 0px 0px, hline to 10px, vline by 10%);"},
      {u"clip-path: shape(from 0 0, hline to right, vline to center)",
       u"clip-path: shape(from 0px 0px, hline to right, vline to center);"},
      {u"clip-path: shape(from 0 0, hline to x-end, vline to y-start)",
       u"clip-path: shape(from 0px 0px, hline to x-end, vline to y-start);"},
      {u"clip-path: shape(from 0 0, line to left 10px top 20px)",
       u"clip-path: shape(from 0px 0px, line to left 10px top 20px);"},
      {u"clip-path: shape(from 0 0, curve to 1px 2px with 3px 4px)",
       u"clip-path: shape(from 0px 0px, curve to 1px 2px with 3px 4px);"},
      {u"clip-path: shape(from 0 0, curve by 1px 2px with 3px 4px / 5px 6px "
       u"from end)",
       u"clip-path: shape(from 0px 0px, curve by 1px 2px with 3px 4px / 5px "
       u"6px from end);"},
      {u"clip-path: shape(from 0 0, curve to 1px 2px with 3px 4px from start / "
       u"center)",
       u"clip-path: shape(from 0px 0px, curve to 1px 2px with 3px 4px from "
       u"start / center center);"},
      {u"clip-path: shape(from 0 0, smooth to 1px 2px)",
       u"clip-path: shape(from 0px 0px, smooth to 1px 2px);"},
      {u"clip-path: shape(from 0 0, smooth by 1px 2px with 3px 4px from "
       u"origin)",
       u"clip-path: shape(from 0px 0px, smooth by 1px 2px with 3px 4px from "
       u"origin);"},
      {u"clip-path: shape(from 0 0, arc to 1px 2px of 3px)",
       u"clip-path: shape(from 0px 0px, arc to 1px 2px of 3px);"},
      {u"clip-path: shape(from 0 0, arc by 1px 2px of 3px 4% large rotate "
       u"45deg cw)",
       u"clip-path: shape(from 0px 0px, arc by 1px 2px of 3px 4% cw large "
       u"rotate 45deg);"},
      {u"clip-path: shape(from 0 0, arc to 1px 2px of 3px 3px small ccw)",
       u"clip-path: shape(from 0px 0px, arc to 1px 2px of 3px 3px);"},
  });
  ExpectRefused(
      {u"clip-path: shape()",
       u"clip-path: shape(from 0 0)",
       u"clip-path: shape(from 0 0,)",
       u"clip-path: shape(0 0, close)",
       u"clip-path: shape(from 0 0, close close)",
       u"clip-path: shape(from 0 0, line 1px 2px)",
       u"clip-path: shape(from 0 0, line by left top)",
       u"clip-path: shape(from 0 0, hline by right)",
       u"clip-path: shape(from 0 0, hline to top)",
       u"clip-path: shape(from 0 0, vline to left)",
       u"clip-path: shape(from 0 0, curve to 1px 2px)",
       u"clip-path: shape(from 0 0, smooth to 1px 2px with 1px 2px / 3px 4px)",
       u"clip-path: shape(from 0 0, arc to 1px 2px)",
       u"clip-path: shape(from 0 0, arc to 1px 2px of 3px cw ccw)",
       u"clip-path: shape(from 0 0, arc to 1px 2px of 3px 4px 5px)",
       u"clip-path: shape(from 0 0, curve by 1px 2px with 3px 4px from "
       u"middle)",
       u"clip-path: shape(from 0 0, line)",
       u"clip-path: shape(from 0 0, [a])",
       u"clip-path: border-box shape(from 0 0, line)",
       u"offset: auto shape(from 0 0, hline)",
       u"shape-outside: shape(from 0 0, calc(1px)) margin-box"});
}

// A shape() that ends or starts a block where a keyword belongs takes what
// follows it too.
TEST(CssPaintPropertiesTest, WhatFollowsABrokenShapeFunction) {
  struct Test {
    std::u16string_view shape;
    std::u16string_view rules;
  };
  const Test tests[] = {
      {u"shape(from 0 0, line)", u"a { left: 1px; }"},
      {u"shape(from 0 0, hline) border-box", u"a { left: 1px; }"},
      {u"shape(from 0 0, curve to 1px 2px with 3px 4px from [a])",
       u"a { left: 1px; }"},
      // A style attribute with this one stops Chrome's renderer.
      {u"border-box shape(from 0 0, line)", u"a { left: 1px; }"},
      {u"shape(from 0 0, line 1px 2px)",
       u"a { left: 1px; top: 2px; } b { top: 3px; }"},
      {u"shape(from 0 0, curve to 1px 2px with 3px 4px from)",
       u"a { left: 1px; top: 2px; } b { top: 3px; }"},
      {u"shape(from 0 0, arc to 1px 2px of 3px (a))",
       u"a { left: 1px; top: 2px; } b { top: 3px; }"},
  };
  for (const Test& test : tests) {
    SCOPED_TRACE(test.shape);
    const std::u16string sheet =
        base::StrCat({u"a { left: 1px; clip-path: ", test.shape,
                      u"; top: 2px } b { top: 3px }"});
    EXPECT_EQ(test.rules,
              StyleSheetText(*ParseStyleSheet(sheet, MakeTestParserContext())));
  }
}

TEST(CssPaintPropertiesTest, ShapesOutsideAndBorder) {
  ExpectDeclarations({
      {u"shape-outside: none;"},
      {u"shape-outside: url(a.png)", u"shape-outside: url(\"a.png\");"},
      {u"shape-outside: margin-box;"},
      {u"shape-outside: circle() margin-box", u"shape-outside: circle();"},
      {u"shape-outside: content-box inset(1px)",
       u"shape-outside: inset(1px) content-box;"},
      {u"shape-outside: path(\"M0 0L1 1\")",
       u"shape-outside: path(\"M 0 0 L 1 1\");"},
      {u"shape-outside: shape(from 0 0, close)",
       u"shape-outside: shape(from 0px 0px, close);"},
      {u"shape-outside: rect(1px 2px 3px 4px);"},
      {u"shape-outside: linear-gradient(red, blue);"},
      {u"shape-margin: 10%;"},
      {u"shape-image-threshold: 0.5;"},
      {u"shape-image-threshold: 50%", u"shape-image-threshold: 0.5;"},
      {u"shape-image-threshold: 2;"},
      {u"border-shape: none;"},
      {u"border-shape: circle();"},
      {u"border-shape: circle() padding-box;"},
      {u"border-shape: inset(1px) border-box circle(1px) half-border-box;"},
      {u"object-view-box: none;"},
      {u"object-view-box: inset(10px);"},
      {u"object-view-box: rect(1px 2px 3px 4px);"},
      {u"object-view-box: xywh(1px 2px 3px 4px);"},
      {u"object-position: left 10px bottom 20%;"},
      {u"object-position: 10px", u"object-position: 10px center;"},
  });
  ExpectRefused(
      {u"shape-outside: fill-box", u"shape-outside: circle() view-box",
       u"shape-outside: none margin-box", u"shape-margin: -1px",
       u"shape-margin: auto", u"shape-image-threshold: red",
       u"border-shape: border-box", u"border-shape: circle() circle() circle()",
       u"border-shape: none circle()", u"object-view-box: circle()",
       u"object-view-box: inset(10px) border-box",
       u"object-position: left 10px top"});
}

TEST(CssPaintPropertiesTest, Offsets) {
  ExpectDeclarations({
      {u"offset-path: none;"},
      {u"offset-path: url(#a)", u"offset-path: url(\"#a\");"},
      {u"offset-path: url(#a) border-box", u"offset-path: url(\"#a\");"},
      {u"offset-path: path(\"M0 0 H 1\")",
       u"offset-path: path(\"M 0 0 H 1\");"},
      {u"offset-path: circle(10px) padding-box;"},
      {u"offset-path: view-box;"},
      {u"offset-path: border-box circle()", u"offset-path: circle();"},
      {u"offset-path: ray(45deg);"},
      {u"offset-path: ray(closest-side 45deg)", u"offset-path: ray(45deg);"},
      {u"offset-path: ray(45deg sides contain at left top);"},
      {u"offset-path: ray(contain 45deg farthest-corner)",
       u"offset-path: ray(45deg farthest-corner contain);"},
      {u"offset-distance: 10%;"},
      {u"offset-rotate: auto;"},
      {u"offset-rotate: 45deg auto", u"offset-rotate: auto 45deg;"},
      {u"offset-rotate: reverse 1turn;"},
      {u"offset-rotate: 90deg;"},
      {u"offset-rotate: auto 0deg;"},
      {u"offset-anchor: auto;"},
      {u"offset-anchor: left 10px top 20px;"},
      {u"offset-position: normal;"},
      {u"offset-position: auto;"},
      {u"offset-position: bottom", u"offset-position: center bottom;"},
      {u"offset: none",
       u"offset-position: normal; offset-path: none; offset-distance: 0px; "
       u"offset-rotate: auto; offset-anchor: auto;"},
      {u"offset: path(\"M0 0\") 10px auto 45deg",
       u"offset-position: normal; offset-path: path(\"M 0 0\"); "
       u"offset-distance: 10px; offset-rotate: auto 45deg; offset-anchor: "
       u"auto;"},
      {u"offset: 10px 20px ray(45deg) / center",
       u"offset-position: 10px 20px; offset-path: ray(45deg); offset-distance: "
       u"0px; offset-rotate: auto; offset-anchor: center center;"},
      {u"offset: 10px",
       u"offset-position: 10px center; offset-path: none; offset-distance: "
       u"0px; offset-rotate: auto; offset-anchor: auto;"},
      {u"offset: auto",
       u"offset-position: auto; offset-path: none; offset-distance: 0px; "
       u"offset-rotate: auto; offset-anchor: auto;"},
      {u"offset: normal url(#a) reverse 50%",
       u"offset-position: normal; offset-path: url(\"#a\"); offset-distance: "
       u"50%; offset-rotate: reverse; offset-anchor: auto;"},
  });
  ExpectRefused(
      {u"offset-path: ray()", u"offset-path: ray(0)",
       u"offset-path: ray(45deg 45deg)", u"offset-path: ray(45deg at)",
       u"offset-path: ray(45deg cover)", u"offset-path: none border-box",
       u"offset-path: margin-box", u"offset-rotate: auto auto",
       u"offset-rotate: 0", u"offset-rotate: auto reverse",
       u"offset-anchor: none", u"offset-anchor: normal",
       u"offset-position: none", u"offset-distance: auto", u"offset: / center",
       u"offset: none 10px 20px 30px", u"offset: path(\"M0 0\") 10px 20px"});
}

TEST(CssPaintPropertiesTest, Transforms) {
  ExpectDeclarations({
      {u"transform: none;"},
      {u"transform: translate(10px);"},
      {u"transform: translate(10px, 0)", u"transform: translate(10px, 0px);"},
      {u"transform: translate(10%, 20%) scale(2);"},
      {u"transform: translateX(1em) translateY(2%) translateZ(3px);"},
      {u"transform: translate3d(1px, 2%, 3px);"},
      {u"transform: rotate(0)", u"transform: rotate(0deg);"},
      {u"transform: rotate(45deg) rotateX(1turn) rotateY(1rad) "
       u"rotateZ(100grad);"},
      {u"transform: rotate3d(1, 0, 0, 45deg);"},
      {u"transform: scale(2, 3);"},
      {u"transform: scale(50%)", u"transform: scale(0.5);"},
      {u"transform: scale(50%, 1.5)", u"transform: scale(0.5, 1.5);"},
      {u"transform: scaleX(2) scaleY(10%) scaleZ(0.5)",
       u"transform: scaleX(2) scaleY(0.1) scaleZ(0.5);"},
      {u"transform: scale3d(1, 2, 300%)", u"transform: scale3d(1, 2, 3);"},
      {u"transform: skew(10deg);"},
      {u"transform: skew(10deg, 20deg) skewX(0) skewY(1deg)",
       u"transform: skew(10deg, 20deg) skewX(0deg) skewY(1deg);"},
      {u"transform: matrix(1, 2, 3, 4, 5, 6);"},
      {u"transform: matrix3d(1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1);"},
      {u"transform: perspective(100px);"},
      {u"transform: perspective(none);"},
      {u"transform: TRANSLATEx(calc(1px + 2px))",
       u"transform: translateX(calc(3px));"},
      {u"transform: translate(calc(10% + 1px));"},
      {u"-webkit-transform: rotate(10deg)", u"transform: rotate(10deg);"},
      {u"transform-origin: left", u"transform-origin: left center;"},
      {u"transform-origin: top", u"transform-origin: center top;"},
      {u"transform-origin: 10px 20%;"},
      {u"transform-origin: bottom right 10px",
       u"transform-origin: right bottom 10px;"},
      {u"transform-origin: 10px", u"transform-origin: 10px center;"},
      {u"-webkit-transform-origin-x: left", u"-webkit-transform-origin-x: 0%;"},
      {u"-webkit-transform-origin-y: 10%;"},
      {u"-webkit-transform-origin-z: 1px;"},
      {u"perspective: none;"},
      {u"perspective: 100px;"},
      {u"perspective: 0", u"perspective: 0px;"},
      {u"-webkit-perspective: 100", u"perspective: 100px;"},
      {u"perspective-origin: top left", u"perspective-origin: left top;"},
      {u"-webkit-perspective-origin-x: right",
       u"-webkit-perspective-origin-x: 100%;"},
      {u"-webkit-perspective-origin-y: center",
       u"-webkit-perspective-origin-y: 50%;"},
      {u"rotate: none;"},
      {u"rotate: 45deg;"},
      {u"rotate: z 45deg", u"rotate: 45deg;"},
      {u"rotate: 45deg x", u"rotate: x 45deg;"},
      {u"rotate: 0 1 0 45deg", u"rotate: y 45deg;"},
      {u"rotate: 1 2 3 45deg;"},
      {u"rotate: 0 0 1 45deg", u"rotate: 45deg;"},
      {u"rotate: 0 0 -1 45deg", u"rotate: -45deg;"},
      {u"scale: none;"},
      {u"scale: 2;"},
      {u"scale: 2 2", u"scale: 2;"},
      {u"scale: 50%", u"scale: 0.5;"},
      {u"scale: 1 2 1", u"scale: 1 2;"},
      {u"scale: 1 2 3;"},
      {u"scale: 2 2 2;"},
      {u"translate: none;"},
      {u"translate: 10px;"},
      {u"translate: 10px 0", u"translate: 10px;"},
      {u"translate: 10px 0 0", u"translate: 10px;"},
      {u"translate: 10px 0% 0", u"translate: 10px 0%;"},
      {u"translate: 10% 20% 30px;"},
      {u"translate: 0 0 1px", u"translate: 0px 0px 1px;"},
  });
  ExpectRefused({u"transform: translate()",
                 u"transform: translate(10)",
                 u"transform: translate(1px 2px)",
                 u"transform: translate(1px, 2px, 3px)",
                 u"transform: translateZ(10%)",
                 u"transform: rotate(45)",
                 u"transform: rotate()",
                 u"transform: rotate() translateX(1px)",
                 u"transform: rotate(0) rotateZ()",
                 u"transform: rotate3d(1, 0, 45deg)",
                 u"transform: scale(1px)",
                 u"transform: matrix(1, 2, 3, 4, 5)",
                 u"transform: matrix(10%, 2, 3, 4, 5, 6)",
                 u"transform: perspective(100)",
                 u"transform: perspective(-1px)",
                 u"transform: perspective(10%)",
                 u"transform: none none",
                 u"transform: rotate(1deg), rotate(2deg)",
                 u"transform-origin: 10px 20px 30%",
                 u"transform-origin: left 10px top 20px",
                 u"transform-origin: left left",
                 u"transform-origin: top 10px",
                 u"perspective: -1px",
                 u"perspective: 10%",
                 u"perspective: 100",
                 u"rotate: 0",
                 u"rotate: x",
                 u"rotate: 1 0 45deg",
                 u"rotate: x 1 0 0 45deg",
                 u"scale: 1 2 3 4",
                 u"scale: 1px",
                 u"translate: 10",
                 u"translate: 1px 2px 10%",
                 u"translate: 1px, 2px"});
}

TEST(CssPaintPropertiesTest, Filters) {
  ExpectDeclarations({
      {u"filter: none;"},
      {u"filter: blur();"},
      {u"filter: blur(0)", u"filter: blur(0px);"},
      {u"filter: blur(5px) brightness(2) contrast(50%);"},
      {u"filter: grayscale();"},
      {u"filter: grayscale(2)", u"filter: grayscale(1);"},
      {u"filter: sepia(200%) saturate(200%) invert(-0) opacity(0.5)",
       u"filter: sepia(100%) saturate(200%) invert(0) opacity(0.5);"},
      {u"filter: hue-rotate(0)", u"filter: hue-rotate(0deg);"},
      {u"filter: hue-rotate(90deg) hue-rotate();"},
      {u"filter: drop-shadow(1px 2px);"},
      {u"filter: drop-shadow(red 1px 2px 3px);"},
      {u"filter: drop-shadow(1px 2px 3px red)",
       u"filter: drop-shadow(red 1px 2px 3px);"},
      {u"filter: url(#a)", u"filter: url(\"#a\");"},
      {u"filter: url(a.svg#b) blur(1px)",
       u"filter: url(\"a.svg#b\") blur(1px);"},
      {u"-webkit-filter: opacity()", u"filter: opacity();"},
      {u"backdrop-filter: blur(2px);"},
      {u"backdrop-filter: url(#a)", u"backdrop-filter: url(\"#a\");"},
      {u"filter: brightness(calc(1 + 1))", u"filter: brightness(calc(2));"},
  });
  ExpectRefused({u"filter: blur(10%)", u"filter: blur(-1px)",
                 u"filter: blur(5)", u"filter: grayscale(-1)",
                 u"filter: brightness(1 2)", u"filter: hue-rotate(90)",
                 u"filter: drop-shadow()", u"filter: drop-shadow(1px)",
                 u"filter: drop-shadow(1px 2px 3px 4px)",
                 u"filter: drop-shadow(1px 2px inset)",
                 u"filter: drop-shadow(1px 2px, 3px 4px)",
                 u"filter: none blur(1px)", u"filter: blur(1px), blur(2px)",
                 u"filter: opacity(1px)", u"filter: custom()"});
}

TEST(CssPaintPropertiesTest, ContentAndCursors) {
  ExpectDeclarations({
      {u"content: none;"},
      {u"content: normal;"},
      {u"content: 'a' \"b\"", u"content: \"a\" \"b\";"},
      {u"content: url(a.png)", u"content: url(\"a.png\");"},
      {u"content: url(a.png) / 'alt'", u"content: url(\"a.png\") / \"alt\";"},
      {u"content: 'a' / ''", u"content: \"a\" / \"\";"},
      {u"content: 'a' / 'b' counter(c)", u"content: \"a\" / \"b\" counter(c);"},
      {u"content: counter(a);"},
      {u"content: counter(a, decimal)", u"content: counter(a);"},
      {u"content: counter(a, lower-roman);"},
      {u"content: counter(a, none);"},
      {u"content: counter(none);"},
      {u"content: counters(a, '.')", u"content: counters(a, \".\");"},
      {u"content: counters(a, '.', upper-roman)",
       u"content: counters(a, \".\", upper-roman);"},
      {u"content: counter(a, symbols(cyclic '*' '-'))",
       u"content: counter(a, symbols(cyclic \"*\" \"-\"));"},
      {u"content: open-quote 'a' close-quote no-open-quote no-close-quote",
       u"content: open-quote \"a\" close-quote no-open-quote no-close-quote;"},
      {u"content: linear-gradient(red, blue);"},
      {u"content: image-set('a.png' 1x)",
       u"content: image-set(url(\"a.png\") 1x);"},
      {u"cursor: auto;"},
      {u"cursor: pointer;"},
      {u"cursor: url(a.png), auto", u"cursor: url(\"a.png\"), auto;"},
      {u"cursor: url(a.png) 1 2, url(b.png), move",
       u"cursor: url(\"a.png\") 1 2, url(\"b.png\"), move;"},
      {u"cursor: url(a.png) 1.5 -2, grab",
       u"cursor: url(\"a.png\") 1 -2, grab;"},
      {u"cursor: -webkit-grab;"},
      {u"cursor: -webkit-zoom-in;"},
      {u"cursor: image-set('a.png' 1x) 1 1, text",
       u"cursor: image-set(url(\"a.png\") 1x) 1 1, text;"},
      {u"list-style-image: url(a.png)", u"list-style-image: url(\"a.png\");"},
      {u"list-style-image: none;"},
      {u"list-style-image: linear-gradient(red, blue);"},
      {u"list-style: none",
       u"list-style-position: initial; list-style-image: initial; "
       u"list-style-type: none;"},
      {u"list-style: none none",
       u"list-style-position: initial; list-style-image: none; "
       u"list-style-type: none;"},
      {u"list-style: inside url(a.png) square",
       u"list-style-position: inside; list-style-image: url(\"a.png\"); "
       u"list-style-type: square;"},
      {u"list-style: none square",
       u"list-style-position: initial; list-style-image: none; "
       u"list-style-type: square;"},
      {u"list-style: inside outside",
       u"list-style-position: inside; list-style-image: initial; "
       u"list-style-type: outside;"},
      {u"image-orientation: none;"},
      {u"image-orientation: from-image;"},
  });
  ExpectRefused({u"content: ;",
                 u"content: none 'a'",
                 u"content: 'a' normal",
                 u"content: 'a' /",
                 u"content: / 'a'",
                 u"content: none / 'a'",
                 u"content: 'a' / url(a.png)",
                 u"content: counter()",
                 u"content: counter(a decimal)",
                 u"content: counters(a)",
                 u"content: counters(a, b)",
                 u"content: 'a', 'b'",
                 u"cursor: url(a.png)",
                 u"cursor: url(a.png) 1, auto",
                 u"cursor: auto, url(a.png)",
                 u"cursor: linear-gradient(red, blue), auto",
                 u"cursor: url(a.png) 1px 2px, auto",
                 u"cursor: none none",
                 u"cursor: hand",
                 u"list-style: none none none",
                 u"list-style: none url(a.png) square none",
                 u"image-orientation: 90deg",
                 u"image-orientation: flip"});
}

TEST(CssPaintPropertiesTest, SvgPaint) {
  ExpectDeclarations({
      {u"fill: none;"},
      {u"fill: red;"},
      {u"fill: url(#a)", u"fill: url(\"#a\");"},
      {u"fill: url(#a) none", u"fill: url(\"#a\") none;"},
      {u"fill: url(#a) blue", u"fill: url(\"#a\") blue;"},
      {u"fill: context-stroke;"},
      {u"fill: light-dark(red, blue);"},
      {u"stroke: currentcolor;"},
      {u"stroke: url(a.svg#b) rgb(1 2 3)",
       u"stroke: url(\"a.svg#b\") rgb(1, 2, 3);"},
      {u"stroke-width: 2;"},
      {u"stroke-width: 2px;"},
      {u"stroke-width: 10%;"},
      {u"stroke-dashoffset: -1;"},
      {u"stroke-dashoffset: 1em;"},
      {u"stroke-dasharray: none;"},
      {u"stroke-dasharray: 1;"},
      {u"stroke-dasharray: 1 2px, 3%", u"stroke-dasharray: 1, 2px, 3%;"},
      {u"stroke-miterlimit: 1;"},
      {u"stroke-miterlimit: 0.5;"},
      {u"paint-order: normal;"},
      {u"paint-order: fill;"},
      {u"paint-order: stroke;"},
      {u"paint-order: markers stroke;"},
      {u"paint-order: fill stroke markers", u"paint-order: fill;"},
      {u"paint-order: stroke markers fill", u"paint-order: stroke markers;"},
      {u"marker: none",
       u"marker-start: none; marker-mid: none; marker-end: none;"},
      {u"marker: url(#a)",
       u"marker-start: url(\"#a\"); marker-mid: url(\"#a\"); marker-end: "
       u"url(\"#a\");"},
      {u"marker-start: url(#a)", u"marker-start: url(\"#a\");"},
      {u"marker-mid: none;"},
      {u"marker-end: url(a.svg#b)", u"marker-end: url(\"a.svg#b\");"},
      {u"cx: 1;"},
      {u"cy: 1px;"},
      {u"r: 10%;"},
      {u"r: 2;"},
      {u"rx: auto;"},
      {u"ry: 1em;"},
      {u"x: -1;"},
      {u"y: calc(1px + 10%)", u"y: calc(10% + 1px);"},
      {u"d: none;"},
      {u"d: path(\"M0,0 1,1\")", u"d: path(\"M 0 0 L 1 1\");"},
      {u"d: path(\"\")", u"d: none;"},
      {u"d: path(\"m1 2 3 4Z M 5-6\")", u"d: path(\"m 1 2 l 3 4 Z M 5 -6\");"},
  });
  ExpectRefused({u"fill: auto",
                 u"fill: none red",
                 u"fill: url(#a) context-fill",
                 u"fill: red url(#a)",
                 u"fill: url(#a) url(#b)",
                 u"stroke-width: -1",
                 u"stroke-width: auto",
                 u"stroke-dasharray: 1,,2",
                 u"stroke-dasharray: -1",
                 u"stroke-dasharray: none 1",
                 u"stroke-miterlimit: -1",
                 u"stroke-miterlimit: 1px",
                 u"paint-order: fill fill",
                 u"paint-order: normal fill",
                 u"paint-order: fill, stroke",
                 u"marker: url(#a) none",
                 u"marker-start: linear-gradient(red, blue)",
                 u"cx: auto",
                 u"r: -1",
                 u"rx: -1px",
                 u"d: path(evenodd, \"M0 0\")",
                 u"d: path(\"M0 0 x\")",
                 u"d: \"M0 0\"",
                 u"d: url(#a)"});
}

}  // namespace

}  // namespace mitto
