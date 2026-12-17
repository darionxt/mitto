// What the theme of form controls does to their styles, and the decorating
// lines that reach an element from those around it. The expected values are
// those of getComputedStyle() in Chrome 157.

#include <string>

#include "base/strings/strcat.h"
#include "base/strings/utf_string_conversions.h"
#include "mitto/dom/document.h"
#include "mitto/dom/element.h"
#include "mitto/dom/style_engine.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/computed_style_constants.h"
#include "mitto/test/dom/styled_document.h"
#include "mitto/test/unit_test.h"

namespace mitto {

namespace {

struct StyleCase {
  const char16_t* markup;
  PseudoId pseudo_id;
  const char* expected;
};

void ExpectValues(const StyleCase& test_case) {
  SCOPED_TRACE(base::UTF16ToUTF8(test_case.markup));
  const StyledDocument document(
      base::StrCat({u"<!doctype html>", test_case.markup}));
  Element& element = document.ById(u"e");
  const ComputedStyle* const style =
      test_case.pseudo_id == kPseudoIdNone
          ? document.Engine().EnsureComputedStyle(element)
          : document.Engine().EnsurePseudoElementStyle(element,
                                                       test_case.pseudo_id, {});
  ASSERT_TRUE(style);
  EXPECT_EQ(ValuesOf(*style, test_case.expected), test_case.expected);
}

AppearanceValue EffectiveAppearanceOf(std::u16string_view markup) {
  const StyledDocument document(markup);
  return document.StyleOf(u"e").EffectiveAppearance();
}

}  // namespace

TEST(LayoutThemeTest, ValuesOfControls) {
  static constexpr StyleCase kCases[] = {
      {u"<input id=e type=radio>", kPseudoIdNone,
       "border-top-left-radius: 50%; border-bottom-right-radius: 50%; "
       "border-top-width: 0px; border-top-style: none; padding-left: 0px; "
       "display: inline-block; margin-left: 5px; line-height: normal"},
      {u"<input id=e type=radio style=\"border: 5px solid red; padding: 7px; "
       u"border-radius: 3px\">",
       kPseudoIdNone,
       "border-top-left-radius: 50%; border-top-width: 0px; border-top-style: "
       "none; border-top-color: rgb(0, 0, 0); padding-left: 0px"},
      {u"<input id=e type=radio style=\"appearance: none; border: 5px solid "
       u"red; padding: 7px; border-radius: 3px\">",
       kPseudoIdNone,
       "border-top-left-radius: 3px; border-top-width: 5px; border-top-style: "
       "solid; border-top-color: rgb(255, 0, 0); padding-left: 7px; "
       "appearance: none"},
      {u"<input id=e type=radio style=\"appearance: button; padding: 7px\">",
       kPseudoIdNone,
       "border-top-left-radius: 50%; padding-left: 0px; appearance: button"},
      {u"<input id=e type=checkbox style=\"border: 5px solid red; padding: "
       u"7px; border-radius: 3px\">",
       kPseudoIdNone,
       "border-top-left-radius: 0px; border-top-width: 0px; border-top-style: "
       "none; border-top-color: rgb(0, 0, 0); padding-left: 0px"},
      {u"<input id=e type=checkbox style=\"display: table-cell\">",
       kPseudoIdNone, "display: inline-block"},
      {u"<input id=e type=checkbox style=\"display: list-item\">",
       kPseudoIdNone, "display: block"},
      {u"<input id=e type=checkbox style=\"display: table; line-height: 3px\">",
       kPseudoIdNone, "display: block; line-height: 3px"},
      {u"<input id=e type=checkbox style=\"display: inline-flex\">",
       kPseudoIdNone, "display: inline-flex"},
      {u"<input id=e type=checkbox style=\"appearance: none; display: "
       u"inline\">",
       kPseudoIdNone, "display: inline"},
      {u"<button id=e style=\"line-height: 3px; display: inline\"></button>",
       kPseudoIdNone, "line-height: 3px; display: inline-block"},
      {u"<button id=e style=\"display: inline; background: red\"></button>",
       kPseudoIdNone, "display: inline-block"},
      {u"<button id=e style=\"display: table-row; border: 0\"></button>",
       kPseudoIdNone, "display: inline-block"},
      {u"<button id=e style=\"display: table; appearance: none\"></button>",
       kPseudoIdNone, "display: table"},
      {u"<input id=e type=submit style=\"line-height: 3px\">", kPseudoIdNone,
       "line-height: normal"},
      {u"<input id=e type=submit style=\"line-height: 3px; background-color: "
       u"red\">",
       kPseudoIdNone, "line-height: 3px"},
      {u"<input id=e type=submit style=\"line-height: 3px; border: 0\">",
       kPseudoIdNone, "line-height: 3px"},
      {u"<input id=e type=submit style=\"line-height: 3px; appearance: "
       u"button\">",
       kPseudoIdNone, "line-height: 3px"},
      {u"<input id=e type=submit style=\"line-height: 3px; appearance: "
       u"menulist\">",
       kPseudoIdNone, "line-height: normal"},
      {u"<input id=e type=button style=\"line-height: 3px; appearance: none; "
       u"display: inline\">",
       kPseudoIdNone, "line-height: 3px; display: inline"},
      {u"<select id=e style=\"line-height: 3px; display: inline\"></select>",
       kPseudoIdNone, "line-height: normal; display: inline-block"},
      {u"<select id=e style=\"line-height: 3px; border: 1px solid\"></select>",
       kPseudoIdNone, "line-height: normal"},
      {u"<select id=e style=\"line-height: 3px; box-shadow: 1px 1px "
       u"red\"></select>",
       kPseudoIdNone, "line-height: normal"},
      {u"<select id=e style=\"line-height: 3px; appearance: none\"></select>",
       kPseudoIdNone, "line-height: 3px"},
      {u"<select id=e style=\"line-height: 3px; appearance: "
       u"menulist-button\"></select>",
       kPseudoIdNone, "line-height: normal"},
      {u"<select id=e style=\"line-height: 3px; appearance: "
       u"base-select\"></select>",
       kPseudoIdNone, "line-height: 3px"},
      {u"<select id=e size=2 style=\"line-height: 3px; display: "
       u"list-item\"></select>",
       kPseudoIdNone, "line-height: 3px; display: block"},
      {u"<select id=e multiple style=\"line-height: 3px\"></select>",
       kPseudoIdNone, "line-height: 3px"},
      {u"<input id=e style=\"line-height: 3px; display: inline; border: 0\">",
       kPseudoIdNone, "line-height: 3px; display: inline-block"},
      {u"<input id=e type=search style=\"line-height: 3px; appearance: "
       u"textfield; display: table\">",
       kPseudoIdNone, "line-height: 3px; display: block"},
      {u"<input id=e type=date style=\"line-height: 3px; display: inline\">",
       kPseudoIdNone, "line-height: 3px; display: inline-block"},
      {u"<input id=e type=color style=\"line-height: 3px; display: inline; "
       u"padding: 9px\">",
       kPseudoIdNone,
       "line-height: 3px; display: inline-block; padding-left: 9px"},
      {u"<input id=e type=file style=\"line-height: 3px; display: inline\">",
       kPseudoIdNone, "line-height: 3px; display: inline"},
      {u"<input id=e type=image style=\"line-height: 3px; display: inline\">",
       kPseudoIdNone, "line-height: 3px; display: inline"},
      {u"<input id=e type=range style=\"line-height: 3px; display: inline\">",
       kPseudoIdNone, "line-height: 3px; display: inline-block"},
      {u"<textarea id=e style=\"line-height: 3px; display: "
       u"inline\"></textarea>",
       kPseudoIdNone, "line-height: 3px; display: inline-block"},
      {u"<progress id=e style=\"display: table-cell\"></progress>",
       kPseudoIdNone, "display: inline-block"},
      {u"<meter id=e style=\"display: inline; background: red\"></meter>",
       kPseudoIdNone, "display: inline-block"},
      {u"<div id=e style=\"appearance: button; display: inline; line-height: "
       u"3px\"></div>",
       kPseudoIdNone, "display: inline; line-height: 3px; appearance: button"},
      {u"<div id=e style=\"appearance: checkbox; display: inline; border: 5px "
       u"solid red\"></div>",
       kPseudoIdNone, "display: inline; border-top-width: 5px"},
      {u"<a id=e style=\"appearance: auto; display: table\"></a>",
       kPseudoIdNone, "display: table"},
  };
  for (const StyleCase& test_case : kCases) {
    ExpectValues(test_case);
  }
}

TEST(LayoutThemeTest, BaseAppearance) {
  static constexpr StyleCase kCases[] = {
      {u"<select style=\"appearance: base-select\"><option id=e>",
       kPseudoIdCheckMark, "visibility: visible"},
      {u"<select><option id=e>", kPseudoIdCheckMark, "visibility: visible"},
      {u"<select size=3 style=\"appearance: base-select\"><option id=e>",
       kPseudoIdCheckMark, "visibility: hidden"},
      {u"<select size=3 style=\"appearance: base-select\"><option id=e>",
       kPseudoIdNone,
       "min-height: 24px; padding-left: 8px; display: flex; color: rgb(0, 0, "
       "0)"},
      {u"<select size=3><option id=e>", kPseudoIdNone,
       "min-height: 16px; padding-left: 2px; display: block; color: rgb(0, 0, "
       "0)"},
      {u"<select multiple style=\"appearance: base-select\"><option id=e>",
       kPseudoIdNone, "min-height: 24px; padding-left: 8px; display: flex"},
      {u"<select id=e style=\"appearance: base-select\">", kPseudoIdNone,
       "display: inline-flex; min-height: calc-size(auto, max(size, 24px, "
       "18px)); padding-left: 8px; border-top-left-radius: 8px; color: rgb(0, "
       "0, 0); background-color: rgba(0, 0, 0, 0)"},
      {u"<select id=e size=3 style=\"appearance: base-select\">", kPseudoIdNone,
       "display: inline-block; padding-left: 0px; border-top-left-radius: 0px; "
       "color: rgb(0, 0, 0); background-color: rgba(0, 0, 0, 0)"},
      {u"<select id=e multiple size=1 style=\"appearance: base-select\">",
       kPseudoIdNone,
       "display: inline-block; padding-left: 0px; border-top-left-radius: 0px; "
       "appearance: base-select"},
  };
  for (const StyleCase& test_case : kCases) {
    ExpectValues(test_case);
  }
}

// Which look the theme draws, which no property shows.
TEST(LayoutThemeTest, EffectiveAppearance) {
  EXPECT_EQ(EffectiveAppearanceOf(u"<div id=e style='appearance: button'>"),
            AppearanceValue::kNone);
  EXPECT_EQ(EffectiveAppearanceOf(u"<button id=e>"), AppearanceValue::kButton);
  EXPECT_EQ(EffectiveAppearanceOf(u"<button id=e style='border: 0'>"),
            AppearanceValue::kNone);
  EXPECT_EQ(EffectiveAppearanceOf(u"<input id=e type=submit>"),
            AppearanceValue::kPushButton);
  EXPECT_EQ(EffectiveAppearanceOf(
                u"<input id=e type=submit style='appearance: button'>"),
            AppearanceValue::kButton);
  EXPECT_EQ(EffectiveAppearanceOf(u"<input id=e>"),
            AppearanceValue::kTextField);
  EXPECT_EQ(EffectiveAppearanceOf(u"<input id=e type=week>"),
            AppearanceValue::kTextField);
  EXPECT_EQ(
      EffectiveAppearanceOf(u"<input id=e style='box-shadow: 1px 1px red'>"),
      AppearanceValue::kNone);
  EXPECT_EQ(EffectiveAppearanceOf(u"<input id=e type=file>"),
            AppearanceValue::kNone);
  EXPECT_EQ(EffectiveAppearanceOf(u"<select id=e>"),
            AppearanceValue::kMenulist);
  EXPECT_EQ(
      EffectiveAppearanceOf(u"<select id=e style='background-color: red'>"),
      AppearanceValue::kMenulistButton);
  EXPECT_EQ(EffectiveAppearanceOf(u"<select id=e size=2>"),
            AppearanceValue::kListbox);
  EXPECT_EQ(EffectiveAppearanceOf(
                u"<select id=e size=2 style='appearance: menulist-button'>"),
            AppearanceValue::kListbox);
  EXPECT_EQ(
      EffectiveAppearanceOf(u"<select id=e style='appearance: base-select'>"),
      AppearanceValue::kBaseSelect);
  EXPECT_EQ(
      EffectiveAppearanceOf(u"<input id=e style='appearance: base-select'>"),
      AppearanceValue::kTextField);
}

TEST(TextDecorationTest, DecorationsInEffect) {
  static constexpr StyleCase kCases[] = {
      {u"<u id=e></u>", kPseudoIdNone,
       "-webkit-text-decorations-in-effect: underline; text-decoration-line: "
       "underline"},
      {u"<u><b id=e></b></u>", kPseudoIdNone,
       "-webkit-text-decorations-in-effect: underline; text-decoration-line: "
       "none"},
      {u"<u><s><b id=e></b></s></u>", kPseudoIdNone,
       "-webkit-text-decorations-in-effect: underline line-through; "
       "text-decoration-line: none"},
      {u"<u><b id=e style=\"text-decoration: overline\"></b></u>",
       kPseudoIdNone,
       "-webkit-text-decorations-in-effect: underline overline; "
       "text-decoration-line: overline"},
      {u"<u><b id=e style=\"display: inline-block\"></b></u>", kPseudoIdNone,
       "-webkit-text-decorations-in-effect: none"},
      {u"<u><b id=e style=\"display: block\"></b></u>", kPseudoIdNone,
       "-webkit-text-decorations-in-effect: underline"},
      {u"<u><b id=e style=\"float: left\"></b></u>", kPseudoIdNone,
       "-webkit-text-decorations-in-effect: none"},
      {u"<u><b id=e style=\"position: absolute\"></b></u>", kPseudoIdNone,
       "-webkit-text-decorations-in-effect: none"},
      {u"<u><b id=e style=\"position: relative\"></b></u>", kPseudoIdNone,
       "-webkit-text-decorations-in-effect: underline"},
      {u"<u style=\"display: contents\"><b id=e></b></u>", kPseudoIdNone,
       "-webkit-text-decorations-in-effect: none"},
      {u"<u style=\"display: contents\" id=e><b></b></u>", kPseudoIdNone,
       "-webkit-text-decorations-in-effect: underline"},
      {u"<s><u style=\"display: contents\"><b id=e></b></u></s>", kPseudoIdNone,
       "-webkit-text-decorations-in-effect: line-through"},
      {u"<u><svg id=e></svg></u>", kPseudoIdNone,
       "-webkit-text-decorations-in-effect: none"},
      {u"<u><svg><g id=e></g></svg></u>", kPseudoIdNone,
       "-webkit-text-decorations-in-effect: none"},
      {u"<svg><g text-decoration=underline><text id=e></text></g></svg>",
       kPseudoIdNone, "-webkit-text-decorations-in-effect: underline"},
      {u"<u><ruby><rt id=e></rt></ruby></u>", kPseudoIdNone,
       "-webkit-text-decorations-in-effect: none"},
      {u"<u><button id=e></button></u>", kPseudoIdNone,
       "-webkit-text-decorations-in-effect: none"},
      {u"<u><i style=\"float: left; text-decoration: overline\"><b "
       u"id=e></b></i></u>",
       kPseudoIdNone, "-webkit-text-decorations-in-effect: overline"},
      {u"<style>u::before { content: 'a' }</style><u id=e></u>",
       kPseudoIdBefore, "-webkit-text-decorations-in-effect: underline"},
      {u"<style>u::before { content: 'a'; display: inline-block }</style><u "
       u"id=e></u>",
       kPseudoIdBefore, "-webkit-text-decorations-in-effect: none"},
      {u"<u id=e></u>", kPseudoIdSelection,
       "-webkit-text-decorations-in-effect: none"},
      {u"<p id=e>", kPseudoIdSpellingError,
       "-webkit-text-decorations-in-effect: spelling-error"},
      {u"<ul style=\"text-decoration: underline\"><li id=e>a", kPseudoIdMarker,
       "-webkit-text-decorations-in-effect: none"},
      {u"<ul style=\"text-decoration: underline\"><li id=e "
       u"style=\"list-style-position: inside\">a",
       kPseudoIdMarker, "-webkit-text-decorations-in-effect: underline"},
  };
  for (const StyleCase& test_case : kCases) {
    ExpectValues(test_case);
  }
}

// A new line on an element reaches those in it.
TEST(TextDecorationTest, FollowsChanges) {
  const StyledDocument document(u"<p id=outer><b><i id=e></i></b>");
  EXPECT_EQ(document.StyleOf(u"e").TextDecorationsInEffect(),
            TextDecorationLine::kNone);
  document.ById(u"outer").SetAttributeWithoutValidation(
      u"style", u"text-decoration: overline");
  EXPECT_EQ(document.StyleOf(u"e").TextDecorationsInEffect(),
            TextDecorationLine::kOverline);
}

}  // namespace mitto
