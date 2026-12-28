// What the attributes of an element do to its style. The expected values are
// those of getComputedStyle() in Chrome 157.

#include "mitto/dom/presentational_hints.h"

#include <optional>
#include <string>
#include <string_view>
#include <utility>

#include "base/memory/scoped_refptr.h"
#include "base/strings/strcat.h"
#include "base/strings/utf_string_conversions.h"
#include "mitto/css/color.h"
#include "mitto/css/css_property_value_set.h"
#include "mitto/dom/document.h"
#include "mitto/dom/element.h"
#include "mitto/dom/qualified_name.h"
#include "mitto/dom/style_version.h"
#include "mitto/style/computed_style.h"
#include "mitto/test/dom/styled_document.h"
#include "mitto/test/unit_test.h"

namespace mitto {

namespace {

// The document is in no box, as only a layout knows the size of one.
std::u16string PageOf(std::u16string_view markup) {
  return base::StrCat({u"<!doctype html><html style='display: none'>", markup});
}

std::string ColorOf(const StyledDocument& document) {
  return ValuesOf(document.StyleOf(u"e"), "color: ");
}

}  // namespace

TEST(PresentationalHintsTest, Attributes) {
  struct Case {
    const char16_t* markup;
    const char* expected;
  };
  static constexpr Case kCases[] = {
      {u"<div id=e align=middle></div>", "text-align: -webkit-center"},
      {u"<div id=e align=center></div>", "text-align: -webkit-center"},
      {u"<div id=e align=left></div>", "text-align: -webkit-left"},
      {u"<div id=e align=RIGHT></div>", "text-align: -webkit-right"},
      {u"<div id=e align=justify></div>", "text-align: justify"},
      {u"<div id=e align=nonsense></div>", "text-align: start"},
      {u"<p id=e align=center></p>", "text-align: -webkit-center"},
      {u"<h1 id=e align=middle></h1>", "text-align: center"},
      {u"<h1 id=e align=center></h1>", "text-align: center"},
      {u"<center id=e align=left></center>", "text-align: left"},
      {u"<span id=e contenteditable></span>",
       "-webkit-user-modify: read-write; overflow-wrap: break-word; "
       "-webkit-line-break: after-white-space; line-break: after-white-space"},
      {u"<span id=e contenteditable=TRUE></span>",
       "-webkit-user-modify: read-write; overflow-wrap: break-word"},
      {u"<span id=e contenteditable=plaintext-only></span>",
       "-webkit-user-modify: read-write-plaintext-only; overflow-wrap: "
       "break-word"},
      {u"<span id=e contenteditable=false></span>",
       "-webkit-user-modify: read-only; overflow-wrap: normal"},
      {u"<span id=e contenteditable=nonsense></span>",
       "-webkit-user-modify: read-only; overflow-wrap: normal"},
      {u"<div id=e hidden></div>",
       "display: none; content-visibility: visible"},
      {u"<div id=e hidden=until-found></div>",
       "display: block; content-visibility: hidden"},
      {u"<div id=e hidden style=\"display:inline\"></div>", "display: inline"},
      {u"<div id=e draggable=true></div>",
       "-webkit-user-drag: element; user-select: none"},
      {u"<div id=e draggable=false></div>",
       "-webkit-user-drag: none; user-select: auto"},
      {u"<div id=e dir=rtl></div>", "direction: rtl; unicode-bidi: isolate"},
      {u"<div id=e dir=LTR></div>", "direction: ltr; unicode-bidi: isolate"},
      {u"<span id=e dir=rtl></span>", "direction: rtl; unicode-bidi: isolate"},
      {u"<div id=e dir=auto>abc</div>",
       "direction: ltr; unicode-bidi: isolate"},
      {u"<div id=e dir=auto>&#x5d0;</div>",
       "direction: rtl; unicode-bidi: isolate"},
      {u"<span id=e dir=auto>&#x5d0;</span>",
       "direction: rtl; unicode-bidi: isolate"},
      {u"<bdi id=e>&#x5d0;</bdi>", "direction: rtl; unicode-bidi: isolate"},
      {u"<bdi id=e dir=ltr>&#x5d0;</bdi>",
       "direction: ltr; unicode-bidi: isolate"},
      {u"<bdo id=e dir=auto>&#x5d0;</bdo>",
       "direction: rtl; unicode-bidi: isolate-override"},
      {u"<pre id=e dir=auto>&#x5d0;</pre>",
       "direction: rtl; unicode-bidi: plaintext"},
      {u"<textarea id=e dir=auto>&#x5d0;</textarea>",
       "direction: rtl; unicode-bidi: plaintext"},
      {u"<input id=e dir=auto value=&#x5d0;>",
       "direction: rtl; unicode-bidi: isolate"},
      {u"<input id=e type=search dir=auto value=&#x5d0;>",
       "direction: rtl; unicode-bidi: plaintext"},
      {u"<input id=e type=tel dir=auto value=1>",
       "direction: ltr; unicode-bidi: plaintext"},
      {u"<input id=e type=tel>", "direction: ltr; unicode-bidi: normal"},
      {u"<input id=e type=email dir=auto value=a>",
       "direction: ltr; unicode-bidi: plaintext"},
      {u"<div dir=rtl><div id=e dir=nonsense></div></div>",
       "direction: rtl; unicode-bidi: isolate"},
      {u"<div id=e lang=fr></div>", "-webkit-locale: \"fr\""},
      {u"<div lang=fr><div id=e lang></div></div>", "-webkit-locale: auto"},
      {u"<div id=e lang=\"a&quot;b\"></div>", "-webkit-locale: \"a\\\"b\""},
      {u"<ol id=e type=a></ol>", "list-style-type: lower-alpha"},
      {u"<ol id=e type=A></ol>", "list-style-type: upper-alpha"},
      {u"<ol id=e type=i></ol>", "list-style-type: lower-roman"},
      {u"<ol id=e type=I></ol>", "list-style-type: upper-roman"},
      {u"<ol id=e type=1></ol>", "list-style-type: decimal"},
      {u"<ol id=e type=disc></ol>", "list-style-type: decimal"},
      {u"<ul id=e type=disc></ul>", "list-style-type: disc"},
      {u"<ul id=e type=CIRCLE></ul>", "list-style-type: circle"},
      {u"<ul id=e type=square></ul>", "list-style-type: square"},
      {u"<ul id=e type=a></ul>", "list-style-type: disc"},
      {u"<ul id=e type=none></ul>", "list-style-type: none"},
      {u"<li id=e type=none></li>", "list-style-type: none"},
      {u"<li id=e type=A></li>", "list-style-type: upper-alpha"},
      {u"<li id=e type=square></li>", "list-style-type: square"},
      {u"<li id=e type=nonsense></li>", "list-style-type: disc"},
      {u"<embed id=e hidden width=5>",
       "width: 5px; height: 0px; display: inline"},
      {u"<embed id=e width=5 height=10% vspace=2 hspace=3 align=middle>",
       "width: 5px; height: 10%; margin: 2px 3px; vertical-align: "
       "-webkit-baseline-middle; float: none"},
      {u"<object id=e border=3 width=5 align=left></object>",
       "border: 3px solid rgb(0, 0, 0); width: 5px; float: left; "
       "vertical-align: top"},
      {u"<iframe id=e width=100 height=50% frameborder=0 align=right></iframe>",
       "width: 100px; height: 50%; border-width: 0px; float: right; "
       "vertical-align: top"},
      {u"<iframe id=e frameborder=yes></iframe>", "border-width: 0px"},
      {u"<iframe id=e frameborder=1></iframe>", "border-width: 2px"},
      {u"<iframe id=e></iframe>", "border-width: 2px"},
      {u"<img id=e width=10 height=20>",
       "width: 10px; height: 20px; aspect-ratio: auto 10 / 20"},
      {u"<img id=e width=10% height=20>",
       "width: 10%; height: 20px; aspect-ratio: auto"},
      {u"<img id=e width=10.5 height=.5>",
       "width: 10.5px; height: auto; aspect-ratio: auto"},
      {u"<img id=e width=\"10*\" height=20>",
       "width: auto; height: 20px; aspect-ratio: auto"},
      {u"<img id=e width=\" 12px\" height=\"7.abc\">",
       "width: 12px; height: 7px; aspect-ratio: auto 12 / 7"},
      {u"<img id=e width=0 height=0>",
       "width: 0px; height: 0px; aspect-ratio: auto 0 / 0"},
      {u"<img id=e width=-3 height=+3>",
       "width: auto; height: auto; aspect-ratio: auto"},
      {u"<img id=e border=2 vspace=1 hspace=10% align=absmiddle>",
       "border: 2px solid rgb(0, 0, 0); margin: 1px 10%; vertical-align: "
       "middle"},
      {u"<img id=e border=x>", "border: 0px solid rgb(0, 0, 0)"},
      {u"<img id=e align=abscenter>", "vertical-align: middle"},
      {u"<img id=e align=absbottom>", "vertical-align: bottom"},
      {u"<img id=e align=top>", "vertical-align: top"},
      {u"<img id=e align=bottom>", "vertical-align: baseline"},
      {u"<img id=e align=texttop>", "vertical-align: text-top"},
      {u"<img id=e align=center>", "vertical-align: -webkit-baseline-middle"},
      {u"<img id=e align=nonsense>", "vertical-align: baseline"},
      {u"<img id=e valign=super>", "vertical-align: super"},
      {u"<picture><source srcset=\"data:,a 1x\"><img id=e width=1 "
       u"height=2></picture>",
       "width: 1px; height: 2px; aspect-ratio: auto 1 / 2"},
      {u"<input id=e type=image width=5 height=6 border=3 align=left vspace=1>",
       "width: 5px; height: 6px; aspect-ratio: auto 5 / 6; border: 3px solid "
       "rgb(0, 0, 0); float: left; margin: 1px 0px"},
      {u"<input id=e type=text width=5 height=6 border=3 align=left hspace=4>",
       "width: auto; height: auto; aspect-ratio: auto; border-width: 2px; "
       "float: none; margin: 0px 4px"},
      {u"<input id=e type=hidden width=5 height=6>",
       "width: 5px; height: 6px; aspect-ratio: auto 5 / 6; display: none"},
      {u"<video id=e width=16 height=9></video>",
       "width: 16px; height: 9px; aspect-ratio: auto 16 / 9"},
      {u"<canvas id=e width=16 height=9></canvas>",
       "width: auto; height: auto; aspect-ratio: auto 16 / 9"},
      {u"<canvas id=e width=16></canvas>",
       "width: auto; height: auto; aspect-ratio: auto"},
      {u"<canvas id=e width=16.5 height=0></canvas>",
       "width: auto; height: auto; aspect-ratio: auto 16 / 0"},
      {u"<hr id=e align=left>", "margin: 8px auto 8px 0px"},
      {u"<hr id=e align=right>", "margin: 8px 0px 8px auto"},
      {u"<hr id=e align=center>", "margin: 8px auto"},
      {u"<hr id=e width=50% size=1>",
       "width: 50%; border-width: 1px 1px 0px; height: auto"},
      {u"<hr id=e size=7>", "border-width: 1px; height: 5px"},
      {u"<hr id=e size=-7>", "border-width: 1px 1px 0px; height: auto"},
      {u"<hr id=e color=red>",
       "border: 1px solid rgb(255, 0, 0); background-color: rgb(255, 0, 0)"},
      {u"<hr id=e noshade>",
       "border-style: solid; border-color: rgb(128, 128, 128); "
       "background-color: rgb(128, 128, 128)"},
      {u"<hr id=e noshade color=blue>",
       "border-style: solid; border-color: rgb(0, 0, 255); background-color: "
       "rgb(0, 0, 255)"},
      {u"<br id=e clear=all>", "clear: both"},
      {u"<br id=e clear=left>", "clear: left"},
      {u"<br id=e clear>", "clear: none"},
      {u"<font id=e size=1></font>", "font-size: 10px"},
      {u"<font id=e size=2></font>", "font-size: 13px"},
      {u"<font id=e size=3></font>", "font-size: 16px"},
      {u"<font id=e size=4></font>", "font-size: 18px"},
      {u"<font id=e size=5></font>", "font-size: 24px"},
      {u"<font id=e size=6></font>", "font-size: 32px"},
      {u"<font id=e size=7></font>", "font-size: 48px"},
      {u"<font id=e size=99></font>", "font-size: 48px"},
      {u"<font id=e size=+1></font>", "font-size: 18px"},
      {u"<font id=e size=-1></font>", "font-size: 13px"},
      {u"<font id=e size=\"  +2x\"></font>", "font-size: 24px"},
      {u"<font id=e size=0></font>", "font-size: 10px"},
      {u"<font id=e size=x></font>", "font-size: 16px"},
      {u"<font id=e size=99999999999></font>", "font-size: 10px"},
      {u"<font id=e color=red face=\"Arial, foo bar\"></font>",
       "color: rgb(255, 0, 0); font-family: Arial, \"foo bar\""},
      {u"<font id=e face=inherit></font>", "font-family: \"Times New Roman\""},
      {u"<font id=e face=\"12\"></font>", "font-family: \"Times New Roman\""},
      {u"<font id=e color=#abc></font>", "color: rgb(170, 187, 204)"},
      {u"<font id=e color=#aabbcc></font>", "color: rgb(170, 187, 204)"},
      {u"<font id=e color=#aabbccdd></font>", "color: rgb(170, 188, 221)"},
      {u"<font id=e color=chucknorris></font>", "color: rgb(192, 0, 0)"},
      {u"<font id=e color=\"\"></font>", "color: rgb(0, 0, 0)"},
      {u"<font id=e color=\" \"></font>", "color: rgb(0, 0, 0)"},
      {u"<font id=e color=\"#\"></font>", "color: rgb(0, 0, 0)"},
      {u"<font id=e color=transparent></font>", "color: rgb(0, 0, 0)"},
      {u"<font id=e color=TransParent></font>", "color: rgb(0, 0, 0)"},
      {u"<font id=e color=\" Red \"></font>", "color: rgb(255, 0, 0)"},
      {u"<font id=e color=12></font>", "color: rgb(1, 2, 0)"},
      {u"<font id=e color=#12345></font>", "color: rgb(18, 52, 80)"},
      {u"<font id=e color=0000ffx0000ff00></font>", "color: rgb(0, 240, 15)"},
      {u"<font id=e color=\"rgb(1,2,3)\"></font>", "color: rgb(0, 16, 48)"},
      {u"<font id=e color=canvastext></font>", "color: rgb(202, 160, 0)"},
      {u"<font id=e color=currentcolor></font>", "color: rgb(192, 224, 0)"},
      {u"<font id=e color=\"&#x1f600;12\"></font>", "color: rgb(0, 18, 0)"},
      {u"<marquee id=e bgcolor=red width=5 height=6% vspace=1 "
       u"hspace=2></marquee>",
       "background-color: rgb(255, 0, 0); width: 5px; height: 6%; margin: 1px "
       "2px"},
      {u"<pre id=e wrap></pre>",
       "white-space: pre-wrap; white-space-collapse: preserve; text-wrap-mode: "
       "wrap"},
      {u"<xmp id=e wrap></xmp>", "white-space: pre-wrap"},
      {u"<listing id=e wrap></listing>", "white-space: pre-wrap"},
      {u"<textarea id=e wrap=off></textarea>",
       "white-space: pre; overflow-wrap: normal"},
      {u"<textarea id=e wrap=hard></textarea>",
       "white-space: pre-wrap; overflow-wrap: break-word"},
      {u"<textarea id=e wrap></textarea>",
       "white-space: pre-wrap; overflow-wrap: break-word"},
      {u"<textarea id=e align=center></textarea>", "text-align: start"},
      {u"<table id=e width=0 height=0></table>", "width: auto; height: 0px"},
      {u"<table id=e width=50% height=20></table>", "width: 50%; height: 20px"},
      {u"<table id=e border></table>",
       "border-width: 1px; border-style: outset; border-color: rgb(0, 0, 0)"},
      {u"<table id=e border=0></table>",
       "border-width: 0px; border-style: none"},
      {u"<table id=e border=3 bordercolor=red></table>",
       "border-width: 3px; border-style: solid; border-color: rgb(255, 0, 0)"},
      {u"<table id=e border=x></table>",
       "border-width: 1px; border-style: outset"},
      {u"<table id=e bgcolor=blue valign=top cellspacing=4></table>",
       "background-color: rgb(0, 0, 255); vertical-align: top; border-spacing: "
       "4px"},
      {u"<table id=e cellspacing=10%></table>", "border-spacing: 2px"},
      {u"<table id=e align=center></table>",
       "margin-left: auto; margin-right: auto; float: none"},
      {u"<table id=e align=left></table>",
       "margin-left: 0px; margin-right: 0px; float: left"},
      {u"<table id=e rules=all></table>",
       "border-collapse: collapse; border-style: hidden; border-width: 0px"},
      {u"<table id=e rules=x></table>",
       "border-collapse: separate; border-style: none"},
      {u"<table id=e rules=cols border=2></table>",
       "border-collapse: collapse; border-style: outset; border-width: 2px"},
      {u"<table id=e frame=above></table>",
       "border-style: solid hidden hidden; border-width: 1px 0px 0px"},
      {u"<table id=e frame=below border=5></table>",
       "border-style: hidden hidden solid; border-width: 0px 0px 5px"},
      {u"<table id=e frame=hsides></table>", "border-style: solid hidden"},
      {u"<table id=e frame=vsides></table>", "border-style: hidden solid"},
      {u"<table id=e frame=lhs></table>",
       "border-style: hidden hidden hidden solid"},
      {u"<table id=e frame=rhs></table>",
       "border-style: hidden solid hidden hidden"},
      {u"<table id=e frame=box></table>",
       "border-style: solid; border-width: 1px"},
      {u"<table id=e frame=BORDER></table>", "border-style: solid"},
      {u"<table id=e frame=void></table>", "border-style: hidden"},
      {u"<table id=e frame=x border=1></table>", "border-style: outset"},
      {u"<table><caption id=e align=bottom></caption></table>",
       "caption-side: bottom"},
      {u"<table><colgroup><col id=e width=20 align=right></colgroup></table>",
       "width: 20px; text-align: -webkit-right"},
      {u"<table><colgroup id=e width=10%></colgroup></table>", "width: 10%"},
      {u"<table><tr id=e bgcolor=red height=20 align=center "
       u"valign=bottom></tr></table>",
       "background-color: rgb(255, 0, 0); height: 20px; text-align: "
       "-webkit-center; vertical-align: bottom"},
      {u"<table><tbody id=e align=absmiddle valign=middle></tbody></table>",
       "text-align: center; vertical-align: middle"},
      {u"<table><tr><td id=e nowrap width=0 height=0></table>",
       "white-space: nowrap; width: auto; height: auto"},
      {u"<table><tr><td id=e width=20 height=10%></table>",
       "width: 20px; height: 10%"},
      {u"<table><tr><td id=e></table>",
       "padding: 1px; border-style: none; border-width: 0px; border-color: "
       "rgb(0, 0, 0)"},
      {u"<table border><tr><td id=e></table>",
       "padding: 1px; border-style: inset; border-width: 1px; border-color: "
       "rgb(0, 0, 0)"},
      {u"<table border=1 bordercolor=red><tr><th id=e></table>",
       "padding: 1px; border-style: solid; border-width: 1px; border-color: "
       "rgb(255, 0, 0)"},
      {u"<table border=1 cellpadding=5><tr><td id=e></table>",
       "padding: 5px; border-style: inset"},
      {u"<table cellpadding=0><tr><td id=e></table>", "padding: 0px"},
      {u"<table cellpadding><tr><td id=e></table>", "padding: 1px"},
      {u"<table cellpadding=x><tr><td id=e></table>", "padding: 0px"},
      {u"<table rules=rows><tr><td id=e></table>",
       "border-style: solid none; border-width: 1px 0px; border-color: rgb(0, "
       "0, 0)"},
      {u"<table rules=cols><tr><td id=e></table>",
       "border-style: none solid; border-width: 0px 1px"},
      {u"<table rules=all><tr><td id=e></table>",
       "border-style: solid; border-width: 1px"},
      {u"<table rules=none border=1><tr><td id=e></table>",
       "border-style: none; border-width: 0px"},
      {u"<table rules=groups border=1><tr><td id=e></table>",
       "border-style: none; border-width: 0px"},
      {u"<table rules=groups><tbody id=e><tr><td></table>",
       "border-style: solid none; border-width: 1px 0px"},
      {u"<table rules=groups><thead id=e><tr><td></table>",
       "border-style: solid none; border-width: 1px 0px"},
      {u"<table rules=groups><colgroup id=e></colgroup><tr><td></table>",
       "border-style: none solid; border-width: 0px 1px"},
      {u"<table rules=groups><tr id=e><td></table>",
       "border-style: none; border-width: 0px"},
      {u"<svg id=e width=10 height=20></svg>", "width: 10px; height: 20px"},
      {u"<svg id=e width=x height=20%></svg>", "width: 100%; height: 20%"},
      {u"<svg id=e width=-5 height=\"calc(1px + 2%)\"></svg>",
       "width: auto; height: calc(2% + 1px)"},
      {u"<svg><svg id=e width=10 height=20 x=3></svg></svg>",
       "width: auto; height: auto; x: 3px"},
      {u"<svg><g id=e font-size=20 opacity=.5 fill=red letter-spacing=3 "
       u"visibility=hidden></g></svg>",
       "font-size: 20px; opacity: 0.5; letter-spacing: 3px; visibility: "
       "hidden"},
      {u"<svg><g id=e color=red direction=rtl display=none "
       u"text-anchor=middle></g></svg>",
       "color: rgb(255, 0, 0); direction: rtl; display: none; text-anchor: "
       "middle"},
      // An animation's `fill` is no color.
      {u"<svg><g id=e fill=red></g></svg>", "fill: rgb(255, 0, 0)"},
      {u"<svg><set id=e fill=freeze color=red></svg>",
       "fill: rgb(0, 0, 0); color: rgb(255, 0, 0)"},
      {u"<svg><animate id=e fill=red></svg>", "fill: rgb(0, 0, 0)"},
      {u"<svg><animateMotion id=e fill=red></svg>", "fill: rgb(0, 0, 0)"},
      {u"<svg><animateTransform id=e fill=red></svg>", "fill: rgb(0, 0, 0)"},
      {u"<svg><g id=e font-size=\"20 px\" color=\"rgb(1,2,3) x\"></g></svg>",
       "font-size: 16px; color: rgb(0, 0, 0)"},
      {u"<svg><rect id=e width=10 height=-3 x=5 rx=2 /></svg>",
       "width: 10px; height: auto; x: 5px; rx: 2px"},
      {u"<svg><rect id=e width=2em height=10% y=1mm /></svg>",
       "width: 32px; height: 10%; y: 3.77953px"},
      // A variable's value comes in the document's mode, but SVG's geometry
      // properties take a unitless length in any mode.
      {u"<svg><rect id=e style=\"--a: 20; --b: 5px\" width=var(--a) "
       u"height=var(--b) x=var(--a) /></svg>",
       "width: auto; height: 5px; x: 20px"},
      {u"<svg><rect id=e style=\"--a: 20\" y=var(--a) rx=var(--a) "
       u"height=var(--a) /></svg>",
       "y: 20px; rx: 20px; height: auto"},
      {u"<svg><text id=e xml:space=preserve></text></svg>",
       "white-space: pre; white-space-collapse: preserve; text-wrap-mode: "
       "nowrap"},
      {u"<svg><text id=e xml:space=default></text></svg>",
       "white-space: nowrap"},
      {u"<svg><g id=e xml:space=preserve></g></svg>", "white-space: normal"},
      {u"<svg><g id=e lang=fr></g></svg>", "-webkit-locale: \"fr\""},
      {u"<svg><g id=e xml:lang=de lang=fr></g></svg>",
       "-webkit-locale: \"de\""},
      {u"<svg><image id=e width=10 height=20 /></svg>",
       "width: 10px; height: 20px"},
      {u"<svg><foreignObject id=e width=10 height=20 /></svg>",
       "width: 10px; height: 20px"},
      {u"<svg><use id=e width=10 height=20 x=1 /></svg>",
       "width: auto; height: auto; x: 1px"},
      {u"<svg><symbol id=e width=10 height=20 /></svg>",
       "width: 10px; height: 20px"},
      {u"<math><mi id=e mathvariant=normal></mi></math>",
       "text-transform: none"},
      {u"<math><mi id=e></mi></math>", "text-transform: math-auto"},
      {u"<math><mrow id=e dir=rtl mathsize=20px mathcolor=red "
       u"mathbackground=blue></mrow></math>",
       "direction: rtl; font-size: 20px; color: rgb(255, 0, 0); "
       "background-color: rgb(0, 0, 255)"},
      {u"<math><mrow id=e mathsize=larger></mrow></math>", "font-size: 16px"},
      {u"<math><mrow id=e mathsize=x-large></mrow></math>", "font-size: 16px"},
      {u"<math><mrow id=e mathsize=200%></mrow></math>", "font-size: 32px"},
      {u"<math><mrow id=e displaystyle=true></mrow></math>",
       "math-style: normal"},
      {u"<math displaystyle=true><mrow id=e displaystyle=FALSE></mrow></math>",
       "math-style: compact"},
      {u"<math><mrow id=e scriptlevel=2></mrow></math>",
       "math-depth: 2; font-size: 9.6px"},
      {u"<math><mrow id=e scriptlevel=+1></mrow></math>",
       "math-depth: 1; font-size: 11.68px"},
      {u"<math><mrow id=e scriptlevel=-12></mrow></math>",
       "math-depth: -12; font-size: 975.034px"},
      {u"<math><mrow id=e scriptlevel=x></mrow></math>", "math-depth: 0"},
      {u"<math><mpadded id=e width=10px height=20px></mpadded></math>",
       "width: 10px; height: auto"},
      {u"<math><mspace id=e width=10px height=20px depth=1em></mspace></math>",
       "width: 10px; height: 36px"},
      {u"<math><mspace id=e height=20px depth=10%></mspace></math>",
       "width: auto; height: 20px"},
      {u"<math><mspace id=e depth=7px></mspace></math>",
       "width: auto; height: 7px"},
      // Chrome adds the attributes as they are, so a sum with a unitless 0 is
      // no length.
      {u"<math><mspace id=e height=0 depth=7px></mspace></math>",
       "width: auto; height: auto"},
      {u"<math><mspace id=e height=0px depth=7px></mspace></math>",
       "width: auto; height: 7px"},
      {u"<math><mspace id=e width=\"calc(1px + 1em)\"></mspace></math>",
       "width: auto"},
      {u"<body id=e marginwidth=3 marginheight=4>", "margin: 4px 3px"},
      {u"<body id=e leftmargin=3 topmargin=4>", "margin: 4px 3px"},
      {u"<body id=e marginwidth=3px marginheight=-4>", "margin: 8px 3px"},
      {u"<body id=e marginwidth=5%>", "margin: 8px 5px"},
      {u"<body id=e bgcolor=red text=blue>",
       "background-color: rgb(255, 0, 0); color: rgb(0, 0, 255)"},
      {u"<body id=e dir=nonsense>", "direction: ltr"},
      {u"<body text=green link=red><a id=e href=x>y</a>",
       "color: rgb(255, 0, 0)"},
      {u"<body text=green vlink=red link=#00f><a id=e href=x>y</a>",
       "color: rgb(0, 0, 255)"},
      {u"<body link=nonsense><a id=e href=x>y</a>", "color: rgb(0, 224, 224)"},
      {u"<body link=\"\"><a id=e href=x>y</a>", "color: rgb(0, 0, 238)"},
      {u"<body text=green><a id=e>y</a>", "color: rgb(0, 128, 0)"},
      {u"<frameset id=e bordercolor=red border=3></frameset>",
       "border-color: rgb(255, 0, 0); border-width: 0px"},
      {u"<div id=e width=5 bgcolor=red color=red border=1></div>",
       "width: auto; background-color: rgba(0, 0, 0, 0); color: rgb(0, 0, 0); "
       "border-width: 0px"},
  };
  for (const auto& [markup, expected] : kCases) {
    SCOPED_TRACE(base::UTF16ToUTF8(markup));
    const StyledDocument document(PageOf(markup));
    EXPECT_EQ(ValuesOf(document.StyleOf(u"e"), expected), expected);
  }
}

// The author's rules come after them, whatever their specificity.
TEST(PresentationalHintsTest, OrderInCascade) {
  const StyledDocument document(
      PageOf(u"<style>* { width: 1px }</style>"
             u"<table id=e width=5 height=6 hidden>"));
  EXPECT_EQ(ValuesOf(document.StyleOf(u"e"),
                     "width: 1px; height: 6px; display: none"),
            "width: 1px; height: 6px; display: none");
}

TEST(PresentationalHintsTest, ChangedAttributes) {
  const StyledDocument document(
      PageOf(u"<table id=table><tr><td id=e width=5></table>"));
  EXPECT_EQ(ValuesOf(document.StyleOf(u"e"), "width: 5px; padding-top: 1px"),
            "width: 5px; padding-top: 1px");

  document.ById(u"e").SetAttributeWithoutValidation(u"width", u"7");
  document.ById(u"table").SetAttributeWithoutValidation(u"cellpadding", u"3");
  EXPECT_EQ(ValuesOf(document.StyleOf(u"e"), "width: 7px; padding-top: 3px"),
            "width: 7px; padding-top: 3px");
}

// A cell's table is the one around it in the flat tree.
TEST(PresentationalHintsTest, CellOfTableAroundShadowTree) {
  const StyledDocument document(
      PageOf(u"<table cellpadding=4><tr><td><div id=host>"
             u"<template shadowrootmode=open><td id=e></template>"
             u"</div></table>"));
  EXPECT_EQ(ValuesOf(document.StyleOf(document.ById(u"host", u"e")),
                     "padding-top: 4px"),
            "padding-top: 4px");
}

// A color that is none leaves the one before it, and no attribute is Chrome's
// own. Any body element counts.
TEST(PresentationalHintsTest, LinkColors) {
  const StyledDocument document(
      PageOf(u"<body id=body link=red><a id=e href=x>"));
  EXPECT_EQ(ColorOf(document), "color: rgb(255, 0, 0)");

  Element& body = document.ById(u"body");
  body.SetAttributeWithoutValidation(u"link", u"transparent");
  EXPECT_EQ(ColorOf(document), "color: rgb(255, 0, 0)");
  body.SetAttributeWithoutValidation(u"link", u"lime");
  EXPECT_EQ(ColorOf(document), "color: rgb(0, 255, 0)");
  body.RemoveAttribute(QualifiedName{.local_name = u"link"});
  EXPECT_EQ(ColorOf(document), "color: rgb(0, 0, 238)");
}

// What an attribute stands for is the same until one is written, if it may be
// an image.
TEST(PresentationalHintsTest, KeepsImages) {
  const StyledDocument document(PageOf(
      u"<table id=a background=a.png></table><table id=b width=1></table>"
      u"<svg><g id=c filter='url(a.svg#f)' /></svg>"));
  for (const std::u16string_view id : {u"a", u"c"}) {
    SCOPED_TRACE(id);
    Element& element = document.ById(id);
    const scoped_refptr<const CssPropertyValueSet> hints =
        PresentationAttributeStyle(element);
    ASSERT_TRUE(hints);
    EXPECT_TRUE(hints == PresentationAttributeStyle(element));
    element.SetAttributeWithoutValidation(u"title", u"x");
    EXPECT_TRUE(hints == PresentationAttributeStyle(element));
  }
  Element& table = document.ById(u"a");
  const scoped_refptr<const CssPropertyValueSet> hints =
      PresentationAttributeStyle(table);
  table.SetAttributeWithoutValidation(u"background", u"b.png");
  const scoped_refptr<const CssPropertyValueSet> others =
      PresentationAttributeStyle(table);
  EXPECT_FALSE(hints == others);
  EXPECT_TRUE(others == PresentationAttributeStyle(table));
  table.SetAttributeWithoutValidation(u"background", u"b.png");
  EXPECT_FALSE(others == PresentationAttributeStyle(table));
  table.RemoveAttribute(QualifiedName{.local_name = u"background"});
  EXPECT_FALSE(table.HintsWithImage());
  EXPECT_FALSE(PresentationAttributeStyle(table));
  PresentationAttributeStyle(document.ById(u"b"));
  EXPECT_FALSE(document.ById(u"b").HintsWithImage());
}

// Each write of such an attribute counts as another rule, though the style is
// equal, and nothing else does.
TEST(PresentationalHintsTest, CountsWritesOfImages) {
  const StyledDocument document(
      PageOf(u"<table id=a background=a.png width=1></table>"));
  Element& table = document.ById(u"a");
  const QualifiedName name{.local_name = u"background"};
  scoped_refptr<const ComputedStyle> last(&document.StyleOf(table));
  const auto is_as_before = [&document, &table, &last] {
    scoped_refptr<const ComputedStyle> style(&document.StyleOf(table));
    EXPECT_FALSE(style == last);
    EXPECT_TRUE(*style == *last);
    return std::exchange(last, style)->RulesHash() == style->RulesHash();
  };
  IncrementStyleVersion();
  EXPECT_TRUE(is_as_before());
  table.SetAttributeWithoutValidation(u"width", u"1");
  EXPECT_TRUE(is_as_before());

  table.SetAttributeWithoutValidation(name, u"a.png");
  EXPECT_FALSE(is_as_before());
  table.RemoveAttribute(name);
  table.SetAttributeWithoutValidation(name, u"a.png");
  EXPECT_FALSE(is_as_before());
  IncrementStyleVersion();
  EXPECT_TRUE(is_as_before());
}

// Not every element has an image in its `background`.
TEST(PresentationalHintsTest, NamesNoImage) {
  const StyledDocument document(
      PageOf(u"<div id=a align=center background=a.png></div>"
             u"<table id=b width=1 background=' '></table>"));
  const QualifiedName name{.local_name = u"background"};
  for (const std::u16string_view id : {u"a", u"b"}) {
    SCOPED_TRACE(id);
    Element& element = document.ById(id);
    const std::u16string value = *element.FindAttribute(u"background");
    EXPECT_FALSE(MayStandForImage(element, name, value));
    const scoped_refptr<const ComputedStyle> last(&document.StyleOf(element));
    EXPECT_FALSE(element.HintsWithImage());
    element.SetAttributeWithoutValidation(name, value);
    const ComputedStyle& style = document.StyleOf(element);
    EXPECT_FALSE(last.get() == &style);
    EXPECT_TRUE(last->RulesHash() == style.RulesHash());
  }
  EXPECT_TRUE(MayStandForImage(document.ById(u"b"), name, u"a.png"));
}

TEST(PresentationalHintsTest, NoHints) {
  const StyledDocument document(
      PageOf(u"<div id=a></div><div id=b class=c width=1></div>"));
  EXPECT_FALSE(PresentationAttributeStyle(document.ById(u"a")));
  EXPECT_FALSE(PresentationAttributeStyle(document.ById(u"b")));
  EXPECT_FALSE(AdditionalPresentationAttributeStyle(document.ById(u"a")));
}

}  // namespace mitto
