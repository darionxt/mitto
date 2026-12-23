// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Which elements can have the focus, as Blink decides it for a document with
// boxes: by their kind, their tabindex, their style and inertness, and which
// of them sequential navigation reaches. A document that no window shows
// takes the focus nowhere and has no editing host, so focus() itself, the
// events, :focus and :focus-visible and contenteditable are the Page tests'.
//
// Upstream: third_party/blink/renderer/core/dom/element_test.cc

#include <string>
#include <string_view>
#include <vector>

#include "base/memory/scoped_refptr.h"
#include "base/strings/utf_string_conversions.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/dom/box_tree.h"
#include "mitto/dom/document.h"
#include "mitto/dom/element.h"
#include "mitto/dom/html_element.h"
#include "mitto/style/computed_style.h"
#include "mitto/test/dom/styled_document.h"
#include "mitto/test/unit_test.h"
#include "v8/include/cppgc/persistent.h"

namespace mitto {

namespace {

// A document whose elements have boxes too, which one that can have the focus
// needs. Without a window, only Update() brings them up to date.
class BoxedDocument {
 public:
  explicit BoxedDocument(std::u16string_view markup)
      : document_(markup),
        tree_(bindings::MakeGarbageCollected<BoxTree>(*document_,
                                                      document_.Engine())) {}

  Element& ById(std::u16string_view id) const { return document_.ById(id); }
  void Update() const { tree_->Update(); }

 private:
  const StyledDocument document_;
  const cppgc::Persistent<BoxTree> tree_;
};

// The ids among `ids` of the elements that `test` holds for.
template <typename Test>
std::vector<std::string> Holding(const BoxedDocument& document,
                                 const std::vector<std::u16string_view>& ids,
                                 Test test) {
  document.Update();
  std::vector<std::string> holding;
  for (const std::u16string_view id : ids) {
    if (test(document.ById(id))) {
      holding.push_back(base::UTF16ToUTF8(id));
    }
  }
  return holding;
}

std::vector<std::string> Focusable(
    const BoxedDocument& document,
    const std::vector<std::u16string_view>& ids) {
  return Holding(document, ids,
                 [](const Element& element) { return element.IsFocusable(); });
}

TEST(FocusTest, ByKind) {
  const BoxedDocument document(
      u"<!DOCTYPE html><body>"
      u"<a id=link href=x>a</a><a id=anchor>a</a>"
      u"<button id=button></button><button id=disabled disabled></button>"
      u"<input id=input><input id=hidden type=hidden><textarea id=textarea>"
      u"</textarea>"
      u"<fieldset id=fieldset disabled><legend><input id=in-legend></legend>"
      u"<input id=in-fieldset></fieldset>"
      u"<select id=select><option id=option>o</option>"
      u"<optgroup id=group label=g><option id=grouped>p</option></optgroup>"
      u"</select>"
      u"<output id=output></output><output id=output-tabindex tabindex=0>"
      u"</output>"
      u"<details open><summary id=summary>s</summary>"
      u"<summary id=second>t</summary></details>"
      u"<video id=video controls></video><video id=silent></video>"
      u"<dialog id=closed></dialog><dialog id=open open></dialog>"
      u"<span id=span tabindex=-1>s</span><div id=div>d</div>"
      u"<img id=img alt=i>");
  EXPECT_EQ(
      Focusable(document,
                {u"link",      u"anchor",      u"button",   u"disabled",
                 u"input",     u"hidden",      u"textarea", u"fieldset",
                 u"in-legend", u"in-fieldset", u"select",   u"option",
                 u"group",     u"grouped",     u"output",   u"output-tabindex",
                 u"summary",   u"second",      u"video",    u"silent",
                 u"closed",    u"open",        u"span",     u"div",
                 u"img"}),
      (std::vector<std::string>{"link", "button", "input", "textarea",
                                "in-legend", "select", "output-tabindex",
                                "summary", "video", "open", "span"}));
}

TEST(FocusTest, ByTabIndex) {
  const BoxedDocument document(
      u"<!DOCTYPE html><body>"
      u"<div id=zero tabindex=0>a</div><div id=negative tabindex=-1>b</div>"
      u"<div id=positive tabindex=3>c</div><div id=empty tabindex=''>d</div>"
      u"<div id=junk tabindex=x>e</div>"
      u"<button id=button tabindex=-1></button><a id=link href=x>f</a>");
  const std::vector<std::u16string_view> ids = {
      u"zero", u"negative", u"positive", u"empty", u"junk", u"button", u"link"};
  EXPECT_EQ(Focusable(document, ids),
            (std::vector<std::string>{"zero", "negative", "positive", "button",
                                      "link"}));
  // A negative tabindex keeps sequential navigation away, and a link is in
  // it as Chrome tabs to links.
  EXPECT_EQ(Holding(document, ids,
                    [](const Element& element) {
                      return element.IsKeyboardFocusable();
                    }),
            (std::vector<std::string>{"zero", "positive", "link"}));
}

TEST(FocusTest, ByStyle) {
  const BoxedDocument document(
      u"<!DOCTYPE html><body>"
      u"<div id=none style=display:none tabindex=0></div>"
      u"<div id=hidden hidden tabindex=0></div>"
      u"<div id=invisible style=visibility:hidden tabindex=0></div>"
      u"<div id=visible-inside style=visibility:hidden>"
      u"<div id=visible style=visibility:visible tabindex=0>v</div></div>"
      u"<div id=contents style=display:contents tabindex=0>c</div>"
      u"<div id=shown tabindex=0>s</div>");
  EXPECT_EQ(Focusable(document, {u"none", u"hidden", u"invisible", u"visible",
                                 u"contents", u"shown"}),
            (std::vector<std::string>{"visible", "shown"}));
}

TEST(FocusTest, Inertness) {
  const BoxedDocument document(
      u"<!DOCTYPE html><body>"
      u"<div id=inert inert tabindex=0><button id=in-inert></button></div>"
      u"<div id=css style=interactivity:inert tabindex=0>"
      u"<button id=in-css></button>"
      u"<button id=auto style=interactivity:auto></button></div>"
      u"<button id=outside></button>");
  // interactivity: auto inside a subtree that it made inert does not undo it.
  EXPECT_EQ(Focusable(document, {u"inert", u"in-inert", u"css", u"in-css",
                                 u"auto", u"outside"}),
            (std::vector<std::string>{"outside"}));
  document.ById(u"inert").RemoveAttribute(std::u16string(u"inert"));
  EXPECT_EQ(Focusable(document, {u"inert", u"in-inert"}),
            (std::vector<std::string>{"inert", "in-inert"}));
}

// A move of the focus makes the styles of its own document out of date, and
// those of no other.
TEST(FocusTest, FocusWithinRenewsItsDocument) {
  const StyledDocument document(
      u"<!DOCTYPE html><style>div:focus-within { opacity: 0.5 }</style>"
      u"<div id=outer><div id=inner><button id=button></button></div></div>");
  const StyledDocument other(u"<!DOCTYPE html><p id=p>p</p>");
  const scoped_refptr<const ComputedStyle> style_in_other(&other.StyleOf(u"p"));
  EXPECT_EQ(document.StyleOf(u"inner").Opacity(), 1.0f);

  Element& button = document.ById(u"button");
  button.SetHasFocusWithinUpToAncestor(true, &document.ById(u"outer"));
  EXPECT_EQ(document.StyleOf(u"inner").Opacity(), 0.5f);
  EXPECT_EQ(document.StyleOf(u"outer").Opacity(), 1.0f);

  button.SetHasFocusWithinUpToAncestor(true, nullptr);
  EXPECT_EQ(document.StyleOf(u"outer").Opacity(), 0.5f);

  button.SetHasFocusWithinUpToAncestor(false, nullptr);
  EXPECT_EQ(document.StyleOf(u"inner").Opacity(), 1.0f);
  EXPECT_EQ(document.StyleOf(u"outer").Opacity(), 1.0f);
  EXPECT_EQ(&other.StyleOf(u"p"), style_in_other.get());
}

TEST(FocusTest, NothingHasTheFocusWithoutAWindow) {
  const StyledDocument document(
      u"<!DOCTYPE html><body><button id=button></button>");
  Element& button = document.ById(u"button");
  button.Focus();
  EXPECT_FALSE(button.IsFocused());
  EXPECT_FALSE(document->FocusedElement());
  EXPECT_FALSE(document->HasFocus());
  EXPECT_EQ(document->ActiveElement(), document->Body());
}

}  // namespace

}  // namespace mitto
