// The styles of pseudo-elements, and of what is in the parts of controls that
// some of them name. The expected values are those of getComputedStyle() in
// Chrome 157.

#include <optional>
#include <string>
#include <string_view>

#include "base/strings/strcat.h"
#include "base/strings/utf_string_conversions.h"
#include "mitto/dom/document.h"
#include "mitto/dom/element.h"
#include "mitto/dom/html_input_element.h"
#include "mitto/dom/html_names.h"
#include "mitto/dom/style_engine.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/computed_style_constants.h"
#include "mitto/test/dom/styled_document.h"
#include "mitto/test/unit_test.h"

namespace mitto {

namespace {

struct PseudoElementCase {
  const char16_t* markup;
  PseudoId pseudo_id;
  const char16_t* argument;
  const char* expected;
};

struct ElementCase {
  const char16_t* markup;
  // Null for no style.
  const char* expected;
};

std::u16string PageOf(std::u16string_view markup) {
  return base::StrCat({u"<!doctype html>", markup});
}

}  // namespace

TEST(PseudoElementStyleTest, Values) {
  static constexpr PseudoElementCase kCases[] = {
      {u"<style>#e { color: red; display: block }</style><p id=e>",
       kPseudoIdBefore, u"",
       "content: none; display: inline; color: rgb(255, 0, 0)"},
      {u"<style>#e::before { content: 'a'; color: lime; float: left "
       u"}</style><p id=e>",
       kPseudoIdBefore, u"",
       "color: rgb(0, 255, 0); display: block; float: left"},
      {u"<style>#e { display: none } #e::after { content: 'a'; display: table "
       u"}</style><p id=e>",
       kPseudoIdAfter, u"", "display: table"},
      {u"<style>#e { display: flex } #e::before { content: 'a' }</style><p "
       u"id=e>",
       kPseudoIdBefore, u"", "display: block; min-width: auto"},
      {u"<style>#e { display: contents } div { display: grid } #e::before { "
       u"content: 'a' }</style><div><p id=e></div>",
       kPseudoIdBefore, u"", "display: block"},
      {u"<style>#e { width: 7px; margin-left: 3px } #e::after { content: 'a'; "
       u"margin: inherit }</style><p id=e>",
       kPseudoIdAfter, u"", "margin-left: 3px"},
      {u"<style>#e { font-size: 20px } #e::before { content: 'a'; font-size: "
       u"2em; letter-spacing: 1em }</style><p id=e>",
       kPseudoIdBefore, u"", "font-size: 40px; letter-spacing: 40px"},
      {u"<style>#e::before { content: 'a' } #e:hover::before { color: lime "
       u"}</style><p id=e style=\"color: blue\">",
       kPseudoIdBefore, u"", "color: rgb(0, 0, 255)"},
      {u"<p id=e style=\"color: red\" align=center>", kPseudoIdBefore, u"",
       "color: rgb(255, 0, 0); text-align: -webkit-center"},
      {u"<div lang=de><q id=e lang=fr>a</q></div>", kPseudoIdMarker, u"",
       "-webkit-locale: \"fr\""},
      {u"<style>q { color: red } q::before { width: 1px }</style><q id=e "
       u"lang=fr></q>",
       kPseudoIdBefore, u"", "color: rgb(255, 0, 0); -webkit-locale: auto"},
      {u"<style>q::before { width: 1px }</style><div lang=de><q id=e "
       u"lang=fr>a</q></div>",
       kPseudoIdBefore, u"", "-webkit-locale: \"de\""},
      {u"<style>q::after { width: 1px }</style><div lang=de><q id=e "
       u"lang=fr>a</q></div>",
       kPseudoIdAfter, u"", "-webkit-locale: \"de\""},
      {u"<style>q::before { width: 1px }</style><div><q id=e "
       u"lang=fr>a</q></div>",
       kPseudoIdBefore, u"", "-webkit-locale: auto"},
      {u"<ul><li id=e>a</ul>", kPseudoIdMarker, u"",
       "display: inline-block; white-space: pre; margin-left: 0px; "
       "margin-right: 0px; unicode-bidi: isolate; font-variant-numeric: "
       "tabular-nums; text-transform: none; text-indent: 0px"},
      {u"<ul><li id=e style=\"list-style-position: inside\">a</ul>",
       kPseudoIdMarker, u"",
       "display: inline; white-space: normal; margin-left: -1px; margin-right: "
       "16px"},
      {u"<ul><li id=e style=\"list-style-position: inside; font-size: "
       u"20px\">a</ul>",
       kPseudoIdMarker, u"", "margin-left: -1px; margin-right: 20px"},
      {u"<ul><li id=e style=\"list-style-position: inside; direction: rtl; "
       u"font-size: 15.5px\">a</ul>",
       kPseudoIdMarker, u"", "margin-left: 15.5px; margin-right: -1px"},
      {u"<ul><li id=e style=\"list-style-position: inside; writing-mode: "
       u"vertical-rl; font-size: 15.5px\">a</ul>",
       kPseudoIdMarker, u"",
       "margin-left: 0px; margin-top: -1px; margin-bottom: 15.5px"},
      {u"<ol><li id=e style=\"list-style-position: inside\">a</ol>",
       kPseudoIdMarker, u"",
       "display: inline; margin-left: 0px; margin-right: 0px"},
      {u"<ul><li id=e style=\"list-style-type: 'x'; list-style-position: "
       u"inside\">a</ul>",
       kPseudoIdMarker, u"",
       "display: inline; margin-left: 0px; margin-right: 0px"},
      {u"<ul><li id=e style=\"list-style-type: none\">a</ul>", kPseudoIdMarker,
       u"", "display: inline-block; margin-left: 0px; margin-right: 0px"},
      {u"<ul><li id=e style=\"list-style-type: disclosure-open; "
       u"list-style-position: inside; font-size: "
       u"20px\">a</ul>",
       kPseudoIdMarker, u"", "margin-left: 0px; margin-right: 8px"},
      {u"<ul><li id=e style=\"list-style-type: disclosure-closed; "
       u"list-style-position: inside; font-size: "
       u"15px; direction: rtl\">a</ul>",
       kPseudoIdMarker, u"", "margin-left: 6px; margin-right: 0px"},
      {u"<ul><li id=e style=\"display: inline list-item\">a</ul>",
       kPseudoIdMarker, u"",
       "display: inline; margin-left: -1px; margin-right: 16px"},
      {u"<style>#e::marker { color: lime; margin-left: 9px; font-size: 30px; "
       u"display: block }</style><ul><li id=e style=\"list-style-position: "
       u"inside\">a</ul>",
       kPseudoIdMarker, u"",
       "color: rgb(0, 255, 0); margin-left: -1px; margin-right: 30px; "
       "font-size: 30px; display: inline"},
      {u"<p id=e>", kPseudoIdMarker, u"",
       "display: inline-block; white-space: pre; margin-left: 0px; "
       "margin-right: 0px"},
      {u"<details open><summary id=e style=\"list-style-type: "
       u"disclosure-open; list-style-position: inside; font-size: "
       u"20px\">a</summary></details>",
       kPseudoIdMarker, u"",
       "display: inline; margin-left: 0px; margin-right: 8px"},
      {u"<style>#e::first-letter { color: lime; display: block; font-size: "
       u"200% }</style><p id=e>a",
       kPseudoIdFirstLetter, u"",
       "color: rgb(0, 255, 0); display: inline; font-size: 32px"},
      {u"<style>#e::first-letter { color: lime; float: left; width: 2px "
       u"}</style><p id=e>a",
       kPseudoIdFirstLetter, u"",
       "color: rgb(0, 255, 0); display: block; float: left"},
      {u"<style>#e::first-letter { display: none }</style><p id=e>a",
       kPseudoIdFirstLetter, u"", "display: inline"},
      {u"<style>#e { color: red } #e::first-line { color: lime; display: block "
       u"}</style><p id=e>a",
       kPseudoIdFirstLine, u"", "color: rgb(0, 255, 0); display: inline"},
      {u"<style>#e { color: red } #e::backdrop { display: inline }</style><p "
       u"id=e>a",
       kPseudoIdBackdrop, u"",
       "color: rgb(255, 0, 0); display: block; position: absolute"},
      {u"<style>#e::backdrop { display: contents; position: sticky; width: 5px "
       u"}</style><dialog id=e open>a",
       kPseudoIdBackdrop, u"",
       "display: block; position: absolute; background-color: rgba(0, 0, 0, "
       "0); top: auto"},
      {u"<style>#e::backdrop { display: none; position: fixed }</style><p "
       u"id=e>a",
       kPseudoIdBackdrop, u"", "display: none; position: fixed"},
      {u"<dialog id=e>a", kPseudoIdBackdrop, u"",
       "display: block; position: absolute; background-color: rgba(0, 0, 0, "
       "0); top: auto; left: auto"},
      {u"<style>#e { color: red } #e::selection { background-color: lime "
       u"}</style><p id=e>a",
       kPseudoIdSelection, u"",
       "color: rgb(255, 0, 0); background-color: rgb(0, 255, 0)"},
      {u"<style>#e { color: red } #e::selection { color: currentcolor "
       u"}</style><p id=e>a",
       kPseudoIdSelection, u"", "color: rgb(255, 0, 0)"},
      {u"<style>div { color: blue } div::selection { color: currentcolor; "
       u"background-color: currentcolor } #e { color: red }</style><div><p "
       u"id=e>a</div>",
       kPseudoIdSelection, u"",
       "color: rgb(255, 0, 0); background-color: rgb(255, 0, 0)"},
      {u"<style>div::selection { color: lime } #e { color: red "
       u"}</style><div><section><p id=e>a</section></div>",
       kPseudoIdSelection, u"",
       "color: rgb(0, 255, 0); background-color: rgba(0, 0, 0, 0)"},
      {u"<style>div::selection { color: lime; text-shadow: red 1px 1px } "
       u"#e::selection { background-color: red }</style><div><section><p "
       u"id=e>a</section></div>",
       kPseudoIdSelection, u"",
       "color: rgb(0, 255, 0); background-color: rgb(255, 0, 0); text-shadow: "
       "rgb(255, 0, 0) 1px 1px 0px"},
      {u"<style>div::selection { color: lime } #e::selection { color: inherit; "
       u"background-color: inherit }</style><div><p id=e>a</div>",
       kPseudoIdSelection, u"",
       "color: rgb(0, 255, 0); background-color: rgba(0, 0, 0, 0)"},
      {u"<style>div::selection { background-color: lime } #e::selection { "
       u"color: red }</style><div><p id=e>a</div>",
       kPseudoIdSelection, u"",
       "color: rgb(255, 0, 0); background-color: rgb(0, 255, 0)"},
      {u"<style>::selection { color: lime }</style><div><p id=e "
       u"style=\"line-height: 3px; writing-mode: vertical-rl; font-size: 20px; "
       u"width: 2px\">a</div>",
       kPseudoIdSelection, u"",
       "color: rgb(0, 255, 0); line-height: 3px; writing-mode: vertical-rl; "
       "font-size: 20px; display: inline"},
      {u"<style>#e { font-size: 20px } #e::selection { "
       u"text-decoration-thickness: 2em; font-size: 40px }</style><p id=e>a",
       kPseudoIdSelection, u"",
       "text-decoration-thickness: 40px; font-size: 20px"},
      {u"<style>#e { --a: lime } #e::selection { color: var(--a) }</style><p "
       u"id=e>a",
       kPseudoIdSelection, u"", "color: rgb(0, 255, 0)"},
      {u"<style>div { --a: lime } div::selection { color: var(--a) } #e { --a: "
       u"red }</style><div><p id=e>a</div>",
       kPseudoIdSelection, u"", "color: rgb(0, 255, 0)"},
      {u"<a href=x id=e>a</a>", kPseudoIdSelection, u"",
       "color: rgb(0, 0, 238)"},
      {u"<style>a::selection { color: -webkit-link }</style><a href=x "
       u"id=e>a</a>",
       kPseudoIdSelection, u"", "color: rgb(0, 0, 238)"},
      {u"<p id=e>a", kPseudoIdTargetText, u"",
       "color: rgb(0, 0, 0); background-color: rgba(0, 0, 0, 0)"},
      {u"<p id=e style=\"color-scheme: dark\">a", kPseudoIdTargetText, u"",
       "color: rgb(0, 0, 0); background-color: rgba(0, 0, 0, 0)"},
      {u"<p id=e>a", kPseudoIdSearchText, u"",
       "color: rgb(0, 0, 0); background-color: rgba(0, 0, 0, 0)"},
      {u"<p id=e>a", kPseudoIdSpellingError, u"",
       "color: rgb(0, 0, 0); background-color: rgba(0, 0, 0, 0); "
       "text-decoration-line: spelling-error; text-decoration-style: solid; "
       "text-decoration-color: rgb(255, 0, 0)"},
      {u"<p id=e>a", kPseudoIdGrammarError, u"",
       "color: rgb(0, 0, 0); background-color: rgba(0, 0, 0, 0); "
       "text-decoration-line: grammar-error; text-decoration-style: solid; "
       "text-decoration-color: rgb(192, 192, 192)"},
      {u"<style>div::highlight(a) { color: lime } p::highlight(b) { color: red "
       u"}</style><div><p id=e>a</div>",
       kPseudoIdHighlight, u"a", "color: rgb(0, 255, 0)"},
      {u"<style>div::highlight(a) { color: lime } p::highlight(b) { color: red "
       u"}</style><div><p id=e>a</div>",
       kPseudoIdHighlight, u"b", "color: rgb(255, 0, 0)"},
      {u"<style>div::highlight(a) { color: lime } p::highlight(b) { color: red "
       u"}</style><div><p id=e>a</div>",
       kPseudoIdHighlight, u"c", "color: rgb(0, 0, 0)"},
      {u"<style>div::highlight(a) { color: lime } p::highlight(a) { "
       u"background-color: red }</style><div><section><p "
       u"id=e>a</section></div>",
       kPseudoIdHighlight, u"a",
       "color: rgb(0, 255, 0); background-color: rgb(255, 0, 0)"},
      {u"<input id=e placeholder=a>", kPseudoIdPlaceholder, u"",
       "color: rgb(117, 117, 117); display: block; text-overflow: clip; "
       "user-select: auto; pointer-events: none; font-size: 13.3333px"},
      {u"<input id=e placeholder=a value=b>", kPseudoIdPlaceholder, u"",
       "color: rgb(117, 117, 117); display: none"},
      {u"<input id=e>", kPseudoIdPlaceholder, u"",
       "color: rgb(0, 0, 0); display: inline"},
      {u"<input id=e type=checkbox placeholder=a>", kPseudoIdPlaceholder, u"",
       "color: rgb(0, 0, 0); display: inline"},
      {u"<style>#e::placeholder { color: lime; display: inline; opacity: .5 "
       u"}</style><input id=e placeholder=a>",
       kPseudoIdPlaceholder, u"",
       "color: rgb(0, 255, 0); display: block; opacity: 0.5"},
      {u"<style>#e::placeholder { color: lime }</style><input id=e>",
       kPseudoIdPlaceholder, u"", "color: rgb(0, 0, 0)"},
      {u"<style>#e::placeholder { text-overflow: ellipsis }</style><input id=e "
       u"placeholder=a>",
       kPseudoIdPlaceholder, u"", "text-overflow: clip"},
      {u"<style>#e { text-overflow: ellipsis }</style><input id=e "
       u"placeholder=a>",
       kPseudoIdPlaceholder, u"", "text-overflow: ellipsis"},
      {u"<style>#e::-webkit-input-placeholder { color: lime }</style><textarea "
       u"id=e placeholder=a></textarea>",
       kPseudoIdPlaceholder, u"",
       "color: rgb(0, 255, 0); display: block; white-space: pre-wrap"},
      {u"<input id=e type=number placeholder=a disabled>", kPseudoIdPlaceholder,
       u"", "color: rgb(117, 117, 117); display: block"},
      {u"<input id=e type=file>", kPseudoIdFileSelectorButton, u"",
       "color: rgb(0, 0, 0); display: inline-block; background-color: rgb(240, "
       "240, 240); font-size: 13.3333px; margin-right: 4px; border-top-width: "
       "2px; border-top-style: outset; padding-left: 6px; text-align: center; "
       "white-space: nowrap"},
      {u"<input id=e type=file disabled>", kPseudoIdFileSelectorButton, u"",
       "color: rgba(16, 16, 16, 0.3)"},
      {u"<style>#e { display: flex; font-size: 20px } #e::file-selector-button "
       u"{ color: lime }</style><input id=e type=file>",
       kPseudoIdFileSelectorButton, u"",
       "color: rgb(0, 255, 0); display: inline-block; font-size: 20px"},
      {u"<style>#e::file-selector-button { color: lime }</style><input id=e>",
       kPseudoIdFileSelectorButton, u"",
       "color: rgb(0, 0, 0); display: inline"},
      {u"<style>#e::file-selector-button { display: contents }</style><input "
       u"id=e type=file>",
       kPseudoIdFileSelectorButton, u"", "display: none"},
      {u"<details id=e>", kPseudoIdDetailsContent, u"",
       "display: block; content-visibility: hidden"},
      {u"<details id=e open>", kPseudoIdDetailsContent, u"",
       "display: block; content-visibility: visible"},
      {u"<style>#e { color: red } #e::details-content { color: lime; display: "
       u"inline }</style><details id=e open>",
       kPseudoIdDetailsContent, u"", "display: inline; color: rgb(0, 255, 0)"},
      {u"<style>#e::details-content { color: lime }</style><p id=e>",
       kPseudoIdDetailsContent, u"", "display: inline; color: rgb(0, 0, 0)"},
      {u"<select id=e>", kPseudoIdPickerSelect, u"",
       "display: none; color: rgb(0, 0, 0); background-color: rgb(255, 255, "
       "255); border-top-width: 1px; border-top-color: rgb(118, 118, 118); "
       "border-top-left-radius: 2px; padding-top: 0px; margin-top: 0px; "
       "box-sizing: border-box; overflow-y: auto; position: fixed"},
      {u"<select id=e style=\"appearance: base-select\">",
       kPseudoIdPickerSelect, u"",
       "display: none; color: rgb(0, 0, 0); background-color: rgb(255, 255, "
       "255); border-top-color: rgb(118, 118, 118); border-top-left-radius: "
       "2px; min-height: 0px"},
      {u"<style>#e, #e::picker(select) { appearance: base-select; color: lime "
       u"}</style><select id=e></select>",
       kPseudoIdPickerSelect, u"",
       "display: none; color: rgb(0, 255, 0); background-color: rgb(255, 255, "
       "255); border-top-color: rgb(0, 255, 0); border-top-left-radius: 0px; "
       "appearance: base-select"},
      {u"<style>#e::picker(select) { color: lime; background-color: red "
       u"}</style><p id=e>",
       kPseudoIdPickerSelect, u"",
       "color: rgb(0, 0, 0); background-color: rgba(0, 0, 0, 0)"},
      {u"<select id=e size=3>", kPseudoIdPickerSelect, u"",
       "display: inline; color: rgb(0, 0, 0)"},
      {u"<select id=e>", kPseudoIdPickerIcon, u"",
       "display: block; margin-left: auto"},
      // Base appearance reaches an icon that is generated, and one that isn't
      // if it has the appearance itself.
      {u"<select id=e style=\"appearance: base-select\">", kPseudoIdPickerIcon,
       u"", "content: counter(fake-counter-name, disclosure-open)"},
      {u"<style>#e::picker-icon { appearance: none }</style>"
       u"<select id=e style=\"appearance: base-select\">",
       kPseudoIdPickerIcon, u"",
       "content: counter(fake-counter-name, disclosure-open)"},
      {u"<select id=e style=\"appearance: base-select; display: none\">",
       kPseudoIdPickerIcon, u"", "content: none"},
      {u"<style>#e::picker-icon { appearance: base-select }</style>"
       u"<select id=e>",
       kPseudoIdPickerIcon, u"",
       "content: counter(fake-counter-name, disclosure-open); "
       "margin-left: auto"},
      {u"<option id=e>", kPseudoIdCheckMark, u"",
       "display: inline; visibility: visible"},
      {u"<select><option id=e></select>", kPseudoIdCheckMark, u"",
       "display: inline; visibility: visible"},
      {u"<style>#e::scroll-marker-group { color: lime }</style><p id=e>",
       kPseudoIdScrollMarkerGroup, u"",
       "color: rgb(0, 255, 0); display: block; contain: size layout"},
      {u"<p id=e>", kPseudoIdScrollButton, u"down",
       "color: rgb(0, 0, 0); display: inline; user-select: auto"},
      {u"<p id=e>", kPseudoIdScrollButton, u"inline-start",
       "color: rgb(0, 0, 0); display: inline; user-select: auto"},
      // Left and up are a start or an end in the writing mode of the element.
      {u"<style>#e::scroll-button(left) { color: lime }</style><p id=e "
       u"dir=rtl>",
       kPseudoIdScrollButtonInlineEnd, u"", "color: rgb(0, 255, 0)"},
      {u"<style>#e::scroll-button(left) { color: lime }</style><p id=e "
       u"dir=rtl>",
       kPseudoIdScrollButtonInlineStart, u"", "color: rgb(0, 0, 0)"},
      {u"<style>#e::scroll-button(up) { color: lime } "
       u"#e::scroll-button(left) { color: blue }</style><p id=e "
       u"style=\"writing-mode: vertical-rl\">",
       kPseudoIdScrollButtonInlineStart, u"", "color: rgb(0, 255, 0)"},
      {u"<style>#e::scroll-button(up) { color: lime } "
       u"#e::scroll-button(left) { color: blue }</style><p id=e "
       u"style=\"writing-mode: vertical-rl\">",
       kPseudoIdScrollButtonBlockEnd, u"", "color: rgb(0, 0, 255)"},
      // One that is generated has the rules for its direction, and any other
      // those for all.
      {u"<style>#e::scroll-button(up) { content: 'a'; color: lime } "
       u"#e::scroll-button(down) { content: 'b'; color: blue }</style><p "
       u"id=e>",
       kPseudoIdScrollButton, u"up", "color: rgb(0, 255, 0)"},
      {u"<style>#e::scroll-button(up) { content: 'a'; color: lime } "
       u"#e::scroll-button(right) { content: 'b'; color: blue }</style><p "
       u"id=e style=\"writing-mode: vertical-rl\">",
       kPseudoIdScrollButton, u"inline-start", "color: rgb(0, 255, 0)"},
      {u"<style>#e::scroll-button(up) { color: lime } "
       u"#e::scroll-button(down) { color: blue }</style><p id=e>",
       kPseudoIdScrollButton, u"up", "color: rgb(0, 0, 255)"},
      // Its box is beside that of the element.
      {u"<style>div { display: flex } #e::scroll-button(up) { content: 'a' "
       u"}</style><div><p id=e></div>",
       kPseudoIdScrollButton, u"up", "display: block"},
      {u"<style>#e { display: flex } #e::scroll-button(up) { content: 'a' "
       u"}</style><p id=e>",
       kPseudoIdScrollButton, u"up", "display: inline-block"},
      {u"<style>details::details-content { display: flex } "
       u"#e::scroll-button(up) { content: 'a' }</style><details open>"
       u"<summary></summary><p id=e></details>",
       kPseudoIdScrollButton, u"up", "display: block"},
      {u"<style>details::details-content { display: flex } #e { display: "
       u"contents } #e::scroll-button(up) { content: 'a' }</style><details "
       u"open><summary></summary><p id=e></details>",
       kPseudoIdScrollButton, u"up", "display: inline-block"},
      {u"<p id=e>", kPseudoIdColumn, u"",
       "color: rgb(0, 0, 0); display: inline"},
      {u"<html id=e>", kPseudoIdViewTransition, u"",
       "display: block; position: absolute; color: rgb(0, 0, 0); z-index: "
       "auto; top: 0px"},
      {u"<html id=e>", kPseudoIdViewTransitionGroup, u"a",
       "display: block; position: absolute; color: rgb(0, 0, 0); "
       "animation-duration: 0.25s"},
      {u"<html id=e>", kPseudoIdViewTransitionImagePair, u"a",
       "display: block; position: absolute; isolation: auto"},
      {u"<html id=e>", kPseudoIdViewTransitionOld, u"a",
       "display: block; position: absolute; mix-blend-mode: normal"},
      {u"<style>html { color: red } ::view-transition-group(a) { color: lime } "
       u"::view-transition { color: blue }</style><html id=e>",
       kPseudoIdViewTransitionNew, u"a", "color: rgb(0, 255, 0)"},
      {u"<style>html { color: red } ::view-transition-group(a) { color: lime } "
       u"::view-transition { color: blue }</style><html id=e>",
       kPseudoIdViewTransitionNew, u"b", "color: rgb(0, 0, 255)"},
      {u"<style>html { color: red } ::view-transition-group(*) { color: lime "
       u"}</style><html id=e>",
       kPseudoIdViewTransitionGroupChildren, u"b",
       "color: rgb(0, 255, 0); display: block"},
  };
  for (const auto& [markup, pseudo_id, argument, expected] : kCases) {
    SCOPED_TRACE(base::UTF16ToUTF8(markup));
    const StyledDocument document(PageOf(markup));
    const ComputedStyle* const style =
        document.Engine().EnsurePseudoElementStyle(document.ById(u"e"),
                                                   pseudo_id, argument);
    ASSERT_TRUE(style);
    EXPECT_EQ(ValuesOf(*style, expected), expected);
  }
}

TEST(PseudoElementStyleTest, ChildrenOfControls) {
  static constexpr ElementCase kCases[] = {
      {u"<style>details::details-content { color: lime; display: flex "
       u"}</style><details open><summary>a</summary><b id=e>b</b></details>",
       "color: rgb(0, 255, 0); display: block"},
      {u"<style>details::details-content { color: lime; display: flex "
       u"}</style><details open><summary id=e>a</summary><b>b</b></details>",
       "color: rgb(0, 0, 0); display: list-item"},
      {u"<style>details::details-content { color: lime; display: flex "
       u"}</style><details open><i>i</i><summary>a</summary><summary "
       u"id=e>a</summary></details>",
       "color: rgb(0, 255, 0); display: block"},
      {u"<style>details { display: grid } details::details-content { display: "
       u"contents }</style><details open><summary>a</summary><b "
       u"id=e>b</b></details>",
       "display: block"},
      {u"<style>details::details-content { display: flex } p { display: "
       u"contents }</style><details open><summary>a</summary><p><b "
       u"id=e>b</b></p></details>",
       "display: block"},
      {u"<style>details { display: grid } details::details-content, p { "
       u"display: contents }</style><details open><summary>a</summary><p><b "
       u"id=e>b</b></p></details>",
       "display: block"},
      {u"<style>select::picker(select) { color: lime; letter-spacing: 3px "
       u"}</style><select><option id=e>a</select>",
       "color: rgb(0, 255, 0); letter-spacing: 3px; font-weight: 400; "
       "white-space: nowrap; min-height: 24px; padding-left: 2px; display: "
       "block"},
      {u"<style>select, select::picker(select) { appearance: base-select } "
       u"select { color: red }</style><select><option id=e>a</select>",
       "color: rgb(0, 0, 0); display: flex; min-height: 24px; padding-left: "
       "8px; font-weight: 400"},
      {u"<style>select::picker(select) { color: lime; letter-spacing: 3px "
       u"}</style><select><button id=e>a</button><option>a</select>",
       "color: rgb(0, 0, 0); letter-spacing: normal"},
      {u"<style>select::picker(select) { color: lime; letter-spacing: 3px "
       u"}</style><select size=4><option id=e>a</select>",
       "color: rgb(0, 0, 0); letter-spacing: normal; display: block"},
      {u"<style>select::picker(select) { letter-spacing: 3px "
       u"}</style><select><optgroup><option id=e>a</optgroup></select>",
       "letter-spacing: 3px; display: block"},
      {u"<progress><b id=e></b></progress>", nullptr},
      {u"<meter><b id=e></b></meter>", nullptr},
      {u"<video><source id=e></video>", nullptr},
      {u"<audio><b id=e></b></audio>", nullptr},
      {u"<object><b id=e></b></object>", "display: inline"},
      {u"<canvas><b id=e></b></canvas>", "display: inline"},
      {u"<iframe></iframe><svg><use><title id=e></title></use></svg>", nullptr},
      {u"<style>marquee { color: red }</style><marquee><b id=e></b></marquee>",
       "color: rgb(255, 0, 0); display: inline; white-space: nowrap; "
       "text-align: start"},
      {u"<marquee id=e></marquee>",
       "display: inline-block; white-space: nowrap; text-align: start; "
       "overflow-x: hidden; overflow-y: hidden"},
      {u"<center><marquee id=e direction=up></marquee></center>",
       "display: inline-block; white-space: normal; text-align: start; "
       "overflow-x: hidden; overflow-y: hidden"},
      {u"<style>marquee { white-space: pre; overflow: scroll }</style><marquee "
       u"id=e></marquee>",
       "white-space: pre; overflow-x: hidden"},
  };
  for (const auto& [markup, expected] : kCases) {
    SCOPED_TRACE(base::UTF16ToUTF8(markup));
    const StyledDocument document(PageOf(markup));
    const ComputedStyle* const style =
        document.Engine().EnsureComputedStyle(document.ById(u"e"));
    ASSERT_EQ(!!style, !!expected);
    if (style) {
      EXPECT_EQ(ValuesOf(*style, expected), expected);
    }
  }
}

TEST(PseudoElementStyleTest, None) {
  const StyledDocument document(
      u"<style>*::scroll-marker { color: lime }</style>"
      u"<p id=e><progress><b id=hidden>");
  StyleEngine& engine = document.Engine();
  EXPECT_FALSE(engine.EnsurePseudoElementStyle(document.ById(u"e"),
                                               kPseudoIdScrollMarker, {}));
  EXPECT_FALSE(engine.EnsurePseudoElementStyle(document.ById(u"hidden"),
                                               kPseudoIdBefore, {}));
  // A document that shows no element has no style for one.
  EXPECT_FALSE(engine.EnsurePseudoElementStyle(
      *document->CreateElement(html_names::kXhtmlNamespace, std::nullopt, u"p"),
      kPseudoIdBefore, {}));
}

TEST(PseudoElementStyleTest, ScrollMarkers) {
  struct MarkerCase {
    const char16_t* rules;
    bool of_scroller;
    bool of_child;
  };
  static constexpr auto kCases = std::to_array<MarkerCase>({
      {u"#s { scroll-marker-group: after }", false, false},
      {u"#s { scroll-marker-group: after; overflow: auto }", true, true},
      {u"#s { scroll-marker-group: before; overflow: hidden }", true, true},
      {u"#s { scroll-marker-group: after; overflow: clip }", false, false},
      // Those of the scroller itself are not generated.
      {u"#s { scroll-marker-group: after; overflow: auto; display: none }",
       false, true},
      {u"#s { scroll-marker-group: after; overflow: auto; display: contents }",
       false, true},
      {u"#e { scroll-marker-group: after; overflow: auto }", false, true},
      {u"html { scroll-marker-group: after }", true, true},
      {u"body { scroll-marker-group: after }", false, false},
  });
  for (const MarkerCase& marker_case : kCases) {
    SCOPED_TRACE(base::UTF16ToUTF8(marker_case.rules));
    const StyledDocument document(
        base::StrCat({u"<style>*::scroll-marker { content: 'a' } ",
                      marker_case.rules, u"</style><div id=s><p id=e>"}));
    StyleEngine& engine = document.Engine();
    EXPECT_EQ(!!engine.EnsurePseudoElementStyle(document.ById(u"s"),
                                                kPseudoIdScrollMarker, {}),
              marker_case.of_scroller);
    EXPECT_EQ(!!engine.EnsurePseudoElementStyle(document.ById(u"e"),
                                                kPseudoIdScrollMarker, {}),
              marker_case.of_child);
  }
}

TEST(PseudoElementStyleTest, FollowsChanges) {
  const StyledDocument document(
      PageOf(u"<style>p::before, div::selection { color: red }"
             u"#e[title]::before, #outer[title]::selection { color: lime }"
             u"</style><div id=outer><p id=e>"));
  const auto color_of = [&document](PseudoId pseudo_id) {
    return ValuesOf(*document.Engine().EnsurePseudoElementStyle(
                        document.ById(u"e"), pseudo_id, {}),
                    "color: ");
  };
  EXPECT_EQ(color_of(kPseudoIdBefore), "color: rgb(255, 0, 0)");
  EXPECT_EQ(color_of(kPseudoIdSelection), "color: rgb(255, 0, 0)");
  document.ById(u"e").SetAttributeWithoutValidation(u"title", u"");
  EXPECT_EQ(color_of(kPseudoIdBefore), "color: rgb(0, 255, 0)");
  document.ById(u"outer").SetAttributeWithoutValidation(u"title", u"");
  EXPECT_EQ(color_of(kPseudoIdSelection), "color: rgb(0, 255, 0)");
}

// The one element that stands for a part in every element keeps nothing of the
// element before.
TEST(PseudoElementStyleTest, PartsOfTwoElements) {
  const StyledDocument document(
      PageOf(u"<style>#a::details-content { color: red } #b { color: lime }"
             u"</style><details id=a></details><details id=b></details>"));
  const auto color_of = [&document](std::u16string_view id) {
    return ValuesOf(*document.Engine().EnsurePseudoElementStyle(
                        document.ById(id), kPseudoIdDetailsContent, {}),
                    "color: ");
  };
  EXPECT_EQ(color_of(u"a"), "color: rgb(255, 0, 0)");
  EXPECT_EQ(color_of(u"b"), "color: rgb(0, 255, 0)");
  EXPECT_EQ(color_of(u"a"), "color: rgb(255, 0, 0)");
}

TEST(PseudoElementStyleTest, RulesOfShadowTrees) {
  const StyledDocument document(PageOf(
      u"<style>#host::before { top: 1px } #host::part(a)::before { left: 1px }"
      u"</style><div id=host><template shadowrootmode=open><style>"
      u":host::before { top: 2px; left: 2px } ::slotted(b)::before { top: 3px }"
      u"i::before { top: 4px; left: 4px } input::placeholder { color: lime }"
      u"</style><i id=i part=a></i><input id=input placeholder=a><slot></slot>"
      u"</template><b id=b></b></div>"));
  const auto values_of = [&document](Element& element, PseudoId pseudo_id,
                                     std::string_view names) {
    return ValuesOf(
        *document.Engine().EnsurePseudoElementStyle(element, pseudo_id, {}),
        names);
  };
  EXPECT_EQ(values_of(document.ById(u"host"), kPseudoIdBefore, "top: ; left: "),
            "top: 1px; left: 2px");
  EXPECT_EQ(values_of(document.ById(u"b"), kPseudoIdBefore, "top: "),
            "top: 3px");
  EXPECT_EQ(
      values_of(document.ById(u"host", u"i"), kPseudoIdBefore, "top: ; left: "),
      "top: 4px; left: 1px");
  EXPECT_EQ(values_of(document.ById(u"host", u"input"), kPseudoIdPlaceholder,
                      "color: "),
            "color: rgb(0, 255, 0)");
}

// A control in a slot, and one that is a part of a host, take rules for their
// own parts from the trees that the rules for them are in.
TEST(PseudoElementStyleTest, PartsOfControlsInOtherTrees) {
  const StyledDocument document(PageOf(
      u"<style>#host::part(a) { top: 9px } #host::part(a)::placeholder { left: "
      u"1px } #host::part(b)::placeholder { left: 2px }</style>"
      u"<div id=host><template shadowrootmode=open><style>"
      u"::slotted(input)::placeholder { top: 3px }</style>"
      u"<input id=part part=a placeholder=a><slot></slot></template>"
      u"<input id=slotted placeholder=a></div>"));
  const auto values_of = [&document](Element& element) {
    return ValuesOf(*document.Engine().EnsurePseudoElementStyle(
                        element, kPseudoIdPlaceholder, {}),
                    "top: ; left: ");
  };
  EXPECT_EQ(values_of(document.ById(u"host", u"part")), "top: auto; left: 1px");
  EXPECT_EQ(values_of(document.ById(u"slotted")), "top: 3px; left: auto");
}

// :host::part() in the host's own tree reaches the part, but not the parts of
// its control, as in Chrome.
TEST(PseudoElementStyleTest, PartsOfControlsInTheirOwnTree) {
  const StyledDocument document(PageOf(
      u"<div id=host><template shadowrootmode=open><style>"
      u":host::part(a) { top: 1px } :host::part(a)::placeholder { left: 2px }"
      u"</style><input id=part part=a placeholder=a></template></div>"));
  Element& part = document.ById(u"host", u"part");
  EXPECT_EQ(ValuesOf(*document.Engine().EnsureComputedStyle(part), "top: "),
            "top: 1px");
  EXPECT_EQ(ValuesOf(*document.Engine().EnsurePseudoElementStyle(
                         part, kPseudoIdPlaceholder, {}),
                     "left: "),
            "left: auto");
}

// Each element has random() values of its own, though one element stands for
// the part in all.
TEST(PseudoElementStyleTest, RandomValuesOfParts) {
  const StyledDocument document(PageOf(
      u"<style>details::details-content { width: random(--a "
      u"element-scoped, 0px, 1000000px); height: random(--a, 0px, 1000000px) "
      u"}</style><details id=a></details><details id=b></details>"));
  const auto value_of = [&document](std::u16string_view id,
                                    std::string_view name) {
    return ValuesOf(*document.Engine().EnsurePseudoElementStyle(
                        document.ById(id), kPseudoIdDetailsContent, {}),
                    name);
  };
  EXPECT_NE(value_of(u"a", "width: "), value_of(u"b", "width: "));
  EXPECT_EQ(value_of(u"a", "height: "), value_of(u"b", "height: "));
}

TEST(PseudoElementStyleTest, ChangesNothing) {
  const StyledDocument document(
      PageOf(u"<input id=file type=file><select id=select></select>"));
  // A document with a window makes them with its next update.
  static_cast<HTMLInputElement&>(document.ById(u"file")).EnsureShadowSubtree();
  const uint64_t version = document->DomTreeVersion();
  EXPECT_TRUE(document.Engine().EnsurePseudoElementStyle(
      document.ById(u"file"), kPseudoIdFileSelectorButton, {}));
  EXPECT_TRUE(document.Engine().EnsurePseudoElementStyle(
      document.ById(u"select"), kPseudoIdPickerSelect, {}));
  EXPECT_EQ(document->DomTreeVersion(), version);
  // Nor does it outdate the styles of the engine.
  const uint64_t style_version = document.Engine().Version();
  document.Engine().UpdateStyles();
  EXPECT_EQ(document.Engine().Version(), style_version);
}

}  // namespace mitto
