// The tests of which documents bring their styles up to date for a CSS
// animation: one that names none has to pay nothing for it.
// tests/test_page_css_animations.py has the tests of what an animation does.

#include "mitto/dom/animation/css_animations.h"

#include <string>
#include <string_view>

#include "base/strings/strcat.h"
#include "base/strings/utf_string_conversions.h"
#include "mitto/bindings/exception_state.h"
#include "mitto/bindings/trusted_string.h"
#include "mitto/dom/document.h"
#include "mitto/dom/element.h"
#include "mitto/test/dom/styled_document.h"
#include "mitto/test/unit_test.h"
#include "v8/include/v8-isolate.h"

namespace mitto {

namespace {

bool MayAnimate(std::u16string_view markup) {
  return StyledDocument(markup)->MayAnimateStyles();
}

bool MayAnimateByRule(std::u16string_view declaration) {
  return MayAnimate(
      base::StrCat({u"<style>div { ", declaration, u" }</style><div></div>"}));
}

}  // namespace

TEST(CssAnimationsTest, DeclarationsThatMayAnimate) {
  for (const std::u16string_view declaration :
       {u"animation: a 1s", u"animation: 1s a, none", u"animation-name: a",
        u"animation-name: none, 'a'", u"-webkit-animation: a 1s",
        u"-webkit-animation-name: a", u"animation: var(--x)",
        u"animation-name: var(--x)", u"all: var(--x)"}) {
    SCOPED_TRACE(base::UTF16ToUTF8(declaration));
    EXPECT_TRUE(MayAnimateByRule(declaration));
  }
  for (const std::u16string_view declaration :
       {u"color: red", u"animation: none", u"animation: 1s", u"animation: 1s 2",
        u"animation-name: none", u"animation-name: 1", u"animation-name: unset",
        u"animation-duration: 1s", u"animation-duration: var(--x)",
        u"all: unset", u"color: var(--x)", u"--animation: a 1s"}) {
    SCOPED_TRACE(base::UTF16ToUTF8(declaration));
    EXPECT_FALSE(MayAnimateByRule(declaration));
  }
}

TEST(CssAnimationsTest, PlacesOfADeclarationThatMayAnimate) {
  EXPECT_TRUE(MayAnimate(u"<p style='animation-name: a'></p>"));
  EXPECT_TRUE(MayAnimate(
      u"<style>@media print { p { animation-name: a } }</style><p></p>"));
  EXPECT_TRUE(MayAnimate(
      u"<div><template shadowrootmode=open>"
      u"<style>:host { animation-name: a }</style></template></div>"));
  EXPECT_FALSE(MayAnimate(u""));
  EXPECT_FALSE(MayAnimate(u"<p animation-name=a></p>"));
  // Keyframes alone animate nothing.
  EXPECT_FALSE(
      MayAnimate(u"<style>@keyframes a { to { order: 1 } }</style><p></p>"));
}

TEST(CssAnimationsTest, ACopyOrAChangeMayAnimateItsDocument) {
  const StyledDocument document(u"<p id=changed></p>");
  Element& changed = document.ById(u"changed");
  EXPECT_FALSE(document->MayAnimateStyles());
  bindings::ExceptionState exception_state(v8::Isolate::GetCurrent());
  changed.SetAttribute(u"style", {.value = u"color: red"}, exception_state);
  EXPECT_FALSE(document->MayAnimateStyles());
  changed.SetAttribute(u"style", {.value = u"animation-name: a"},
                       exception_state);
  EXPECT_TRUE(document->MayAnimateStyles());
  EXPECT_FALSE(exception_state.HadException());
  // Which it stays, as the animations that run then are to end too.
  changed.SetAttribute(u"style", {}, exception_state);
  EXPECT_TRUE(document->MayAnimateStyles());
}

}  // namespace mitto
