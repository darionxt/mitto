// Copyright 2016 The Chromium Authors
// Copyright 2024 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Which elements can have the focus, as Blink decides it for a document with
// boxes: by their kind, their tabindex, their style and inertness, and which
// of them sequential navigation reaches, in which order. A document that no
// window shows takes the focus nowhere and has no editing host, so focus()
// itself, the events, :focus and :focus-visible and contenteditable are the
// Page tests', and so are popovers, which open only in a window. The orders of
// shadow trees and focusgroups are those of web-platform-tests that Chrome
// passes, which press Tab through testdriver.js.
//
// Upstream: third_party/blink/renderer/core/dom/element_test.cc
// Upstream: third_party/blink/renderer/core/page/focus_controller_test.cc
// Upstream: third_party/blink/renderer/core/dom/focusgroup_flags_test.cc

#include <string>
#include <string_view>
#include <vector>

#include "base/memory/scoped_refptr.h"
#include "base/strings/strcat.h"
#include "base/strings/string_split.h"
#include "base/strings/utf_string_conversions.h"
#include "mitto/bindings/exception_state.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/dom/box_tree.h"
#include "mitto/dom/document.h"
#include "mitto/dom/element.h"
#include "mitto/dom/focus_controller.h"
#include "mitto/dom/focus_params.h"
#include "mitto/dom/focusgroup.h"
#include "mitto/dom/html_details_element.h"
#include "mitto/dom/html_dialog_element.h"
#include "mitto/dom/html_element.h"
#include "mitto/dom/node.h"
#include "mitto/dom/popover_data.h"
#include "mitto/dom/shadow_root.h"
#include "mitto/geometry/layout_unit.h"
#include "mitto/geometry/physical_size.h"
#include "mitto/style/computed_style.h"
#include "mitto/test/dom/styled_document.h"
#include "mitto/test/unit_test.h"
#include "v8/include/cppgc/persistent.h"
#include "v8/include/v8-isolate.h"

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

  Document* operator->() const { return document_.operator->(); }
  Element& ById(std::u16string_view id) const { return document_.ById(id); }
  void Update() const { tree_->Update(); }
  // The same, and their layout, which gives a flexbox's items their order.
  void Layout() const {
    tree_->Update();
    tree_->Layout(PhysicalSize(LayoutUnit(800), LayoutUnit(600)));
  }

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

// The element at `path`, as web-platform-tests' focus-utils.js names one: the
// ids of the hosts on the way into nested shadow trees, then its own, with
// "/" between them.
Element& ByPath(const BoxedDocument& document, std::u16string_view path) {
  const std::vector<std::u16string_view> ids = base::SplitStringPiece(
      path, u"/", base::KEEP_WHITESPACE, base::SPLIT_WANT_ALL);
  Element* element = &document.ById(ids.front());
  for (size_t i = 1; i < ids.size(); ++i) {
    const ShadowRoot* const shadow_root = element->GetShadowRoot();
    CHECK(shadow_root);
    element = shadow_root->GetElementById(std::u16string(ids[i]));
    CHECK(element);
  }
  return *element;
}

Element* Next(Element& element) {
  return FocusController::FindFocusableElementForTesting(FocusType::kForward,
                                                         element);
}

Element* Previous(Element& element) {
  return FocusController::FindFocusableElementForTesting(FocusType::kBackward,
                                                         element);
}

// That sequential navigation goes through `paths` in order, and back the
// other way, as assert_focus_navigation_bidirectional() checks.
void ExpectOrder(const BoxedDocument& document,
                 const std::vector<std::u16string_view>& paths) {
  document.Update();
  for (size_t i = 0; i + 1 < paths.size(); ++i) {
    Element& from = ByPath(document, paths[i]);
    Element& to = ByPath(document, paths[i + 1]);
    EXPECT_EQ(Next(from), &to) << "after " << base::UTF16ToUTF8(paths[i]);
    EXPECT_EQ(Previous(to), &from)
        << "before " << base::UTF16ToUTF8(paths[i + 1]);
  }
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

// The summary that Chrome gives a <details> without one can have the focus too,
// and comes before the content, as any main summary does wherever it stands.
TEST(FocusTest, SummariesOfDetails) {
  const BoxedDocument document(
      u"<!DOCTYPE html><body><a id=before href=x>a</a>"
      u"<details id=without open><a id=in href=x>b</a></details>"
      u"<details open><a id=content href=x>c</a><summary id=summary>s</summary>"
      u"</details><details><a id=hidden href=x>d</a></details>"
      u"<a id=after href=x>e</a>");
  document.Update();
  auto& details = static_cast<HTMLDetailsElement&>(document.ById(u"without"));
  Element& summary = *details.MainSummary();
  EXPECT_TRUE(static_cast<HTMLElement&>(summary).IsMainSummary());
  EXPECT_TRUE(summary.IsFocusable());
  EXPECT_FALSE(details.IsFocusable());
  EXPECT_EQ(Next(document.ById(u"before")), &summary);
  EXPECT_EQ(Next(summary), &document.ById(u"in"));
  EXPECT_EQ(Previous(document.ById(u"in")), &summary);
  EXPECT_EQ(Previous(summary), &document.ById(u"before"));
  ExpectOrder(document, {u"in", u"summary", u"content"});
  EXPECT_FALSE(document.ById(u"hidden").IsFocusable());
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

// A modal dialog makes the rest of the document inert until it goes, also where
// its removal reaches no style of the rest by itself.
TEST(FocusTest, InertnessOfModalDialog) {
  const BoxedDocument document(
      u"<!DOCTYPE html><body><p id=outside tabindex=0>o</p>"
      u"<div><dialog id=dialog open><p id=inside tabindex=0>i</p></dialog>"
      u"</div><dialog id=other open></dialog>");
  auto& dialog = static_cast<HTMLDialogElement&>(document.ById(u"dialog"));
  EXPECT_EQ(Focusable(document, {u"outside", u"inside"}),
            (std::vector<std::string>{"outside", "inside"}));
  dialog.SetIsModal(true);
  EXPECT_EQ(Focusable(document, {u"outside", u"inside"}),
            (std::vector<std::string>{"inside"}));
  // A dialog above it that is not modal, as one that shows as a popover,
  // changes nothing.
  document->AddToTopLayer(document.ById(u"other"));
  EXPECT_EQ(document->ActiveModalDialog(), &dialog);
  dialog.SetIsModal(false);
  EXPECT_FALSE(document->ActiveModalDialog());
  EXPECT_EQ(Focusable(document, {u"outside", u"inside"}),
            (std::vector<std::string>{"outside", "inside"}));
  dialog.SetIsModal(true);
  EXPECT_EQ(Focusable(document, {u"outside", u"inside"}),
            (std::vector<std::string>{"inside"}));
  bindings::ExceptionState exception_state(v8::Isolate::GetCurrent());
  dialog.Remove(exception_state);
  EXPECT_FALSE(document->ActiveModalDialog());
  EXPECT_EQ(Focusable(document, {u"outside"}),
            (std::vector<std::string>{"outside"}));
}

// A modal dialog escapes the inertness that it inherits, and not its own.
TEST(FocusTest, InertnessOfModalDialogInAnInertParent) {
  const BoxedDocument document(
      u"<!DOCTYPE html><body><div inert>"
      u"<dialog id=dialog open><p id=in-dialog tabindex=0>d</p></dialog>"
      u"<dialog id=inert inert open><p id=in-inert tabindex=0>i</p></dialog>"
      u"<dialog id=inherits style='interactivity: inherit' open>"
      u"<p id=in-inherits tabindex=0>h</p></dialog></div>");
  const auto focusable_with_modal = [&](std::u16string_view id) {
    auto& dialog = static_cast<HTMLDialogElement&>(document.ById(id));
    dialog.SetIsModal(true);
    const std::vector<std::string> focusable =
        Focusable(document, {u"in-dialog", u"in-inert", u"in-inherits"});
    dialog.SetIsModal(false);
    return focusable;
  };
  EXPECT_EQ(focusable_with_modal(u"dialog"),
            (std::vector<std::string>{"in-dialog"}));
  EXPECT_EQ(focusable_with_modal(u"inert"), std::vector<std::string>());
  EXPECT_EQ(focusable_with_modal(u"inherits"),
            (std::vector<std::string>{"in-inherits"}));
}

// A dialog and a popover hold the element that gets the focus back weakly, and
// a popover its invoker too, so one that left the document goes. A collection
// takes what looks like a pointer on the stack for one, which may keep a few.
TEST(FocusTest, RemovedElementToFocusAgainIsCollected) {
  constexpr size_t kCount = 20;
  std::u16string markup = u"<!DOCTYPE html><body>";
  for (size_t i = 0; i < kCount; ++i) {
    markup += u"<p tabindex=0>p</p><dialog></dialog>";
  }
  const BoxedDocument document(markup);
  std::vector<cppgc::WeakPersistent<Element>> focused;
  std::vector<cppgc::Persistent<PopoverData>> popovers;
  std::vector<cppgc::Persistent<Element>> held;
  for (Node* node = document->Body()->FirstChild(); node;
       node = node->NextSibling()->NextSibling()) {
    auto& element = static_cast<Element&>(*node);
    document.Update();
    document->SetFocusedElement(&element, FocusParams());
    EXPECT_EQ(document->FocusedElement(), &element);
    static_cast<HTMLDialogElement&>(*element.NextSibling()).SetFocusForDialog();
    popovers.emplace_back(
        bindings::MakeGarbageCollected<PopoverData>(PopoverValueType::kAuto));
    popovers.back()->set_previously_focused_element(&element);
    popovers.back()->set_invoker(&element);
    focused.emplace_back(&element);
    held.emplace_back(&element);
  }
  const auto collect = [&] {
    v8::Isolate::GetCurrent()->LowMemoryNotification();
    std::erase_if(focused, [](const cppgc::WeakPersistent<Element>& element) {
      return !element;
    });
    return focused.size();
  };

  bindings::ExceptionState exception_state(v8::Isolate::GetCurrent());
  for (const cppgc::WeakPersistent<Element>& element : focused) {
    document->Body()->RemoveChild(element.Get(), exception_state);
  }
  document.Update();
  // Strong references keep them all.
  EXPECT_EQ(collect(), kCount);
  held.clear();
  EXPECT_TRUE(collect() < kCount / 2);
}

TEST(FocusTest, FocusDelegates) {
  const BoxedDocument document(
      u"<!DOCTYPE html><body>"
      u"<dialog id=dialog open><div id=dialog-minus tabindex=-1></div>"
      u"<input id=dialog-input></dialog>"
      u"<dialog id=dialog-auto open><input id=first>"
      u"<div autofocus><input id=inner autofocus></div>"
      u"<input autofocus></dialog>"
      u"<div id=div><div id=div-minus tabindex=-1></div><input></div>");
  document.Update();
  // A dialog's focus goes only to what the sequential order has. An element
  // with autofocus that can't have the focus is passed over, and what it
  // holds is not.
  EXPECT_EQ(document.ById(u"dialog").GetFocusDelegate(),
            &document.ById(u"dialog-input"));
  EXPECT_EQ(document.ById(u"dialog").GetAutofocusDelegate(), nullptr);
  EXPECT_EQ(document.ById(u"dialog-auto").GetFocusDelegate(),
            &document.ById(u"inner"));
  EXPECT_EQ(document.ById(u"dialog-auto").GetAutofocusDelegate(),
            &document.ById(u"inner"));
  EXPECT_EQ(document.ById(u"div").GetFocusDelegate(),
            &document.ById(u"div-minus"));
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

TEST(FocusTest, FindFocusableAfterElement) {
  const BoxedDocument document(
      u"<!DOCTYPE html><body><input id=first><div id=second></div>"
      u"<input id=third><div id=fourth tabindex=0></div>");
  document.Update();
  Element& first = document.ById(u"first");
  Element& second = document.ById(u"second");
  Element& third = document.ById(u"third");
  Element& fourth = document.ById(u"fourth");
  EXPECT_EQ(Next(first), &third);
  EXPECT_EQ(Next(second), &third);
  EXPECT_EQ(Next(third), &fourth);
  EXPECT_EQ(Next(fourth), nullptr);
  EXPECT_EQ(Previous(first), nullptr);
  EXPECT_EQ(Previous(second), &first);
  EXPECT_EQ(Previous(third), &first);
  EXPECT_EQ(Previous(fourth), &third);
}

TEST(FocusTest, OrderByTabIndex) {
  const BoxedDocument document(
      u"<!DOCTYPE html><body>"
      u"<div id=a tabindex=2>a</div><div id=b tabindex=0>b</div>"
      u"<div id=c tabindex=1>c</div><div id=d tabindex=2>d</div>"
      u"<div id=e tabindex=0>e</div><div id=f tabindex=-1>f</div>");
  // Positive tabindexes first, the lowest first and equal ones in tree
  // order, then the rest in tree order.
  ExpectOrder(document, {u"c", u"a", u"d", u"b", u"e"});
  EXPECT_EQ(Previous(document.ById(u"c")), nullptr);
  EXPECT_EQ(Next(document.ById(u"e")), nullptr);
  // From an element that sequential navigation never reaches, it goes on in
  // tree order.
  EXPECT_EQ(Next(document.ById(u"f")), nullptr);
  EXPECT_EQ(Previous(document.ById(u"f")), &document.ById(u"e"));
}

TEST(FocusTest, FindScopeOwnerSlot) {
  const StyledDocument document(
      u"<!DOCTYPE html><body><div id=host>"
      u"<template shadowrootmode=open><slot id=slot></slot></template>"
      u"<div id=inner1></div><div id=inner2></div></div>");
  Element& host = document.ById(u"host");
  Element& slot = document.ById(u"host", u"slot");
  EXPECT_EQ(FocusController::FindScopeOwnerSlotOrReadingFlowContainer(host),
            nullptr);
  EXPECT_EQ(FocusController::FindScopeOwnerSlotOrReadingFlowContainer(slot),
            nullptr);
  EXPECT_EQ(FocusController::FindScopeOwnerSlotOrReadingFlowContainer(
                document.ById(u"inner1")),
            &slot);
  EXPECT_EQ(FocusController::FindScopeOwnerSlotOrReadingFlowContainer(
                document.ById(u"inner2")),
            &slot);
}

// shadow-dom/focus-navigation/focus-navigation-slots.html.
TEST(FocusTest, OrderThroughSlots) {
  const BoxedDocument document(
      u"<!DOCTYPE html><body><input id=i0 tabindex=0>"
      u"<div id=x-foo>"
      u"<input id=i2 slot=s1 tabindex=2><input id=i1 slot=s1 tabindex=1>"
      u"<input id=i3 slot=s2 tabindex=3><input id=i4 slot=s4 tabindex=4>"
      u"<input id=i5 slot=s4 tabindex=5>"
      u"<template shadowrootmode=open>"
      u"<div id=x-bar tabindex=5><slot id=s4 name=s4 slot=s3></slot>"
      u"<template shadowrootmode=open>"
      u"<slot id=s3 name=s3 tabindex=2></slot><input id=k1 tabindex=1>"
      u"</template></div>"
      u"<input id=j1 tabindex=1><slot id=s2 name=s2 tabindex=3></slot>"
      u"<slot id=s1 name=s1 tabindex=2></slot><input id=j2 tabindex=4>"
      u"</template></div>");
  ExpectOrder(document, {u"i0", u"x-foo/j1", u"i1", u"i2", u"i3", u"x-foo/j2",
                         u"x-foo/x-bar", u"x-foo/x-bar/k1", u"i4", u"i5"});
}

// shadow-dom/focus-navigation/focus-with-negative-index.html.
TEST(FocusTest, OrderPastNegativeTabIndexes) {
  const BoxedDocument document(
      u"<!DOCTYPE html><body><input id=i0 tabindex=0>"
      u"<div id=x-foo>"
      u"<input id=i2 slot=s1 tabindex=2><input id=i1 slot=s1 tabindex=1>"
      u"<template shadowrootmode=open>"
      u"<div id=x-bar tabindex=4>"
      u"<input id=j1 slot=s2 tabindex=1><slot id=s1 name=s1 slot=s2></slot>"
      u"<input id=j0 slot=s2 tabindex=0><input id=j3 slot=s2 tabindex=2>"
      u"<div id=j4 slot=s2 tabindex=3><input id=j2 tabindex=1></div>"
      u"<template shadowrootmode=open>"
      u"<input id=k0 tabindex=0><slot id=s2 name=s2 tabindex=-1></slot>"
      u"<input id=k1 tabindex=1>"
      u"</template></div>"
      u"<div id=to-be-ignored-host tabindex=-1>"
      u"<template shadowrootmode=open>"
      u"<input id=ignored1 tabindex=1><input id=ignored2 tabindex=2>"
      u"</template></div>"
      u"<input id=j6 tabindex=4><input id=j5 tabindex=3>"
      u"</template></div>");
  // A slot of a negative tabindex keeps what it takes out of the order.
  ExpectOrder(document, {u"i0", u"x-foo/j5", u"x-foo/x-bar", u"x-foo/x-bar/k1",
                         u"x-foo/x-bar/k0", u"x-foo/j6"});
  // From inside a host of a negative tabindex, it goes on in tree order.
  Element& ignored1 = ByPath(document, u"x-foo/to-be-ignored-host/ignored1");
  Element& ignored2 = ByPath(document, u"x-foo/to-be-ignored-host/ignored2");
  EXPECT_EQ(Next(ignored1), &ignored2);
  EXPECT_EQ(Next(ignored2), &ByPath(document, u"x-foo/j6"));
  EXPECT_EQ(Previous(ignored2), &ignored1);
  EXPECT_EQ(Previous(ignored1), &ByPath(document, u"x-foo/x-bar/k0"));
}

// shadow-dom/focus-navigation/reading-flow/tentative/flex-flow.html and
// flex-visual-order.html.
TEST(FocusTest, OrderOfAFlexbox) {
  const BoxedDocument document(
      u"<!DOCTYPE html><style>"
      u"div { display: flex } p { margin: 0; width: 60px }"
      u"#flow { flex-wrap: wrap; width: 200px; reading-flow: flex-flow }"
      u"#flow :nth-child(3) { order: -1 }"
      u"#flow :nth-child(5) { reading-order: -1 }"
      u"#visual { flex-direction: row-reverse; reading-flow: flex-visual }"
      u"#normal { flex-direction: row-reverse }"
      u"</style><body><div id=flow>"
      u"<p id=a tabindex=0><p id=b tabindex=0><p id=c tabindex=0>"
      u"<p id=d tabindex=0><p id=e tabindex=0></div>"
      u"<div id=visual><p id=a1 tabindex=0><p id=b1 tabindex=0>"
      u"<p id=c1 tabindex=0></div>"
      u"<div id=normal><p id=a2 tabindex=0><p id=b2 tabindex=0></div>");
  document.Layout();
  ExpectOrder(document, {u"e", u"c", u"a", u"b", u"d", u"c1", u"b1", u"a1",
                         u"a2", u"b2"});
  EXPECT_EQ(Previous(document.ById(u"e")), nullptr);
  EXPECT_EQ(Next(document.ById(u"b2")), nullptr);
}

// grid-rows.html, grid-columns.html and grid-order.html there. The rows are
// those of the grid, whatever its writing mode.
TEST(FocusTest, OrderOfAGrid) {
  const BoxedDocument document(
      u"<!DOCTYPE html><style>"
      u"div { display: grid; grid-template-columns: repeat(3, 150px);"
      u" grid-template-areas: 'd b b' 'c c a' }"
      u".a { grid-area: a } .b { grid-area: b }"
      u".c { grid-area: c } .d { grid-area: d }"
      u"#rows { reading-flow: grid-rows; writing-mode: vertical-lr }"
      u"#columns { reading-flow: grid-columns }"
      u"#order { reading-flow: grid-order } #order .c { order: -1 }"
      u"</style><body><div id=rows>"
      u"<p id=a1 class=a tabindex=0><p id=b1 class=b tabindex=0>"
      u"<p id=c1 class=c tabindex=0><p id=d1 class=d tabindex=0></div>"
      u"<div id=columns>"
      u"<p id=a2 class=a tabindex=0><p id=b2 class=b tabindex=0>"
      u"<p id=c2 class=c tabindex=0><p id=d2 class=d tabindex=0></div>"
      u"<div id=order>"
      u"<p id=a3 class=a tabindex=0><p id=b3 class=b tabindex=0>"
      u"<p id=c3 class=c tabindex=0><p id=d3 class=d tabindex=0></div>");
  document.Layout();
  ExpectOrder(document, {u"d1", u"b1", u"c1", u"a1", u"d2", u"c2", u"b2", u"a2",
                         u"c3", u"a3", u"b3", u"d3"});
}

// source-order-valid.html and source-order-invalid.html there: `reading-order`
// sorts what a block or a flexbox holds, and not what an inline does.
TEST(FocusTest, OrderByReadingOrder) {
  const BoxedDocument document(
      u"<!DOCTYPE html><style>"
      u".wrapper { reading-flow: source-order }"
      u".first { reading-order: -1 } .last { reading-order: 1; order: -1 }"
      u"</style><body><div class=wrapper>"
      u"<span id=a1 tabindex=0 class=last></span>"
      u"<span id=b1 tabindex=0 class=first></span>"
      u"<span id=c1 tabindex=0></span></div>"
      u"<div class=wrapper style=display:flex>"
      u"<span id=a2 tabindex=0 class=last></span>"
      u"<span id=b2 tabindex=0 class=first></span>"
      u"<span id=c2 tabindex=0></span></div>"
      u"<div class=wrapper style=display:flow-root>"
      u"<span id=a3 tabindex=0 class=last></span>"
      u"<span id=b3 tabindex=0 class=first></span>"
      u"<span id=c3 tabindex=0></span></div>"
      u"<div class=wrapper style=display:inline>"
      u"<span id=a4 tabindex=0 class=last></span>"
      u"<span id=b4 tabindex=0 class=first></span>"
      u"<span id=c4 tabindex=0></span></div>");
  document.Layout();
  ExpectOrder(document, {u"b1", u"c1", u"a1", u"b2", u"c2", u"a2", u"b3", u"c3",
                         u"a3", u"a4", u"b4", u"c4"});
}

// The tests from here to OrderOfAFocusgroupInAFlexbox are grid-order.html and
// others beside it, with a flexbox in `flex-flow` for their grid in
// `grid-order`, which puts the items in the same order, by their `order`.
//
// A positive tabindex moves no item, but orders what is in one.
TEST(FocusTest, OrderOfReadingFlowItemsWithTabIndexes) {
  const BoxedDocument document(
      u"<!DOCTYPE html><style>"
      u".wrapper { display: flex; reading-flow: flex-flow }"
      u"</style><body><div class=wrapper>"
      u"<div id=a style=order:-1 tabindex=0></div>"
      u"<div id=b style=order:0 tabindex=0></div>"
      u"<div id=c style=order:-1 tabindex=1></div></div>"
      u"<div class=wrapper>"
      u"<div id=d style=order:1 tabindex=1></div>"
      u"<div id=e style=order:0 tabindex=2></div>"
      u"<div id=f style=order:-1 tabindex=2></div></div>"
      u"<div class=wrapper>"
      u"<div id=g style=order:2 tabindex=0><div id=g1 tabindex=1></div>"
      u"<div id=g2 tabindex=2></div></div>"
      u"<div id=h style=order:1 tabindex=0><div id=h1 tabindex=0></div>"
      u"<div id=h2 tabindex=1></div></div></div>"
      u"<div class=wrapper>"
      u"<div id=i style=order:3 tabindex=0></div>"
      u"<div style=order:1><div id=j style=order:2 tabindex=0></div>"
      u"<div id=k style=order:-1 tabindex=0></div></div>"
      u"<div id=l tabindex=0></div></div>");
  document.Layout();
  ExpectOrder(document, {u"a", u"c", u"b", u"f", u"e", u"d", u"h", u"h2", u"h1",
                         u"g", u"g1", u"g2", u"l", u"j", u"k", u"i"});
}

// grid-order-with-display-contents.html and grid-order-with-nested-grids.html.
TEST(FocusTest, OrderOfNestedReadingFlows) {
  const BoxedDocument document(
      u"<!DOCTYPE html><style>"
      u".wrapper { display: flex; reading-flow: flex-flow }"
      u".contents { display: contents }"
      u"</style><body><div class=wrapper><div class=contents>"
      u"<div id=order3 style=order:3 tabindex=0></div>"
      u"<div id=order1 style=order:1 tabindex=0></div><div class=contents>"
      u"<div id=order4 style=order:4 tabindex=0></div>"
      u"<div id=order2 style=order:2 tabindex=0></div></div></div></div>"
      u"<div class=wrapper id=w tabindex=0>"
      u"<div id=d1 class=wrapper style=order:2 tabindex=0>"
      u"<div id=b1a style=order:3 tabindex=0></div>"
      u"<div id=b1b tabindex=0></div></div>"
      u"<div id=d2 tabindex=0><div id=b2 tabindex=0></div></div>"
      u"<div id=d3 style=order:-1 tabindex=0>"
      u"<div id=b3a style=order:2 tabindex=0></div>"
      u"<div id=b3b tabindex=0></div></div></div>");
  document.Layout();
  ExpectOrder(document,
              {u"order1", u"order2", u"order4", u"order3", u"w", u"d3", u"b3a",
               u"b3b", u"d2", u"b2", u"d1", u"b1b", u"b1a"});
}

// grid-order-with-slots.html: a slot with a box orders what it takes, and one
// without leaves that to the container around it.
TEST(FocusTest, OrderOfReadingFlowThroughSlots) {
  const BoxedDocument document(
      u"<!DOCTYPE html><style>"
      u".wrapper { display: flex; reading-flow: flex-flow }"
      u"</style><body><div id=host2><template shadowrootmode=open>"
      u"<slot style='display: flex; reading-flow: flex-flow'></slot></template>"
      u"<div id=a2 style=order:2 tabindex=0></div>"
      u"<div id=b2 style=order:1 tabindex=0></div>"
      u"<div id=c2 style=order:3 tabindex=0></div></div>"
      u"<div id=host4><template shadowrootmode=open>"
      u"<div style='display: flex; reading-flow: flex-flow'>"
      u"<div id=before style=order:4 tabindex=0></div>"
      u"<slot style=order:10></slot>"
      u"<div id=after style=order:2 tabindex=0></div></div></template>"
      u"<div id=a4 style=order:3 tabindex=0></div>"
      u"<div id=b4 style=order:1 tabindex=0></div>"
      u"<div id=c4 style=order:6 tabindex=0></div>"
      u"<div class=wrapper style=order:5>"
      u"<div id=d41 style=order:2 tabindex=0></div>"
      u"<div id=d42 style=order:1 tabindex=0></div>"
      u"<div id=d43 style=order:3 tabindex=0></div></div></div>"
      u"<div id=host7><template shadowrootmode=open>"
      u"<div style='display: flex; reading-flow: flex-flow'>"
      u"<div id=before style=order:5 tabindex=0></div>"
      u"<slot style='display: block; order: 4'></slot>"
      u"<div id=after style=order:3 tabindex=0></div></div></template>"
      u"<div id=a7 style=order:7 tabindex=0></div>"
      u"<div id=b7 style=order:2 tabindex=0></div></div>");
  document.Layout();
  ExpectOrder(document, {u"b2", u"a2", u"c2", u"b4", u"host4/after", u"a4",
                         u"host4/before", u"d42", u"d41", u"d43", u"c4",
                         u"host7/after", u"a7", u"b7", u"host7/before"});
}

// grid-order-on-shadow-host.html.
TEST(FocusTest, OrderOfAReadingFlowInAShadowHost) {
  const BoxedDocument document(
      u"<!DOCTYPE html><style>"
      u".wrapper { display: flex; reading-flow: flex-flow }"
      u"</style><body><div id=delegates class=wrapper tabindex=0>"
      u"<template shadowrootmode=open shadowrootdelegatesfocus>"
      u"<div id=a style=order:2 tabindex=0></div>"
      u"<div id=b style=order:1 tabindex=0></div></template></div>"
      u"<div id=host class=wrapper tabindex=0><template shadowrootmode=open>"
      u"<div id=a style=order:2 tabindex=0></div>"
      u"<div id=b style=order:1 tabindex=0></div></template></div>");
  document.Layout();
  ExpectOrder(document,
              {u"delegates/b", u"delegates/a", u"host", u"host/b", u"host/a"});
}

// An item of a reading-flow container owns a scope, and Blink's walk passes
// over no owner of one, as the entry of the focusgroup may be in it: each item
// is a stop there, where the group is one elsewhere. Tab and Shift+Tab in
// Chrome 157 go through this order and those of the next test.
TEST(FocusTest, OrderOfAFocusgroupInAFlexbox) {
  const BoxedDocument document(
      u"<!DOCTYPE html><style>"
      u".toolbar { display: flex; flex-direction: row-reverse }"
      u"#visual { reading-flow: flex-visual }"
      u"</style><body><div id=before tabindex=0></div>"
      u"<div id=visual class=toolbar focusgroup='toolbar nomemory'>"
      u"<div id=item1 tabindex=0></div><div id=item2 tabindex=0></div>"
      u"<div id=item3 tabindex=0></div></div>"
      u"<div id=between tabindex=0></div>"
      u"<div class=toolbar focusgroup='toolbar nomemory'>"
      u"<div id=item4 tabindex=0></div><div id=item5 tabindex=0></div></div>"
      u"<div id=after tabindex=0></div>");
  document.Layout();
  ExpectOrder(document, {u"before", u"item3", u"item2", u"item1", u"between",
                         u"item4", u"after"});
}

// A group that leaves the tree forgets its item that last had the focus, and is
// what its attribute says once it is back: Element::RemovedFrom().
TEST(FocusTest, FocusgroupLeavesWithItsElement) {
  const BoxedDocument document(
      u"<!DOCTYPE html><body><div id=before tabindex=0></div>"
      u"<div id=group focusgroup=toolbar><div id=item1 tabindex=0></div>"
      u"<div id=item2 tabindex=0></div></div><div id=after tabindex=0></div>");
  const cppgc::Persistent<Element> group(document.ById(u"group"));
  const auto take_out = [&group] {
    bindings::ExceptionState exception_state(v8::Isolate::GetCurrent());
    group->Remove(exception_state);
  };
  const auto put_back = [&document, &group] {
    Element& after = document.ById(u"after");
    bindings::ExceptionState exception_state(v8::Isolate::GetCurrent());
    after.ParentNode()->InsertBefore(group.Get(), &after, exception_state);
  };
  ExpectOrder(document, {u"before", u"item1", u"after"});
  focusgroup::UpdateLastFocused(document.ById(u"item2"));
  ExpectOrder(document, {u"before", u"item2", u"after"});
  take_out();
  put_back();
  ExpectOrder(document, {u"before", u"item1", u"after"});
  take_out();
  group->RemoveAttribute(std::u16string(u"focusgroup"));
  put_back();
  ExpectOrder(document, {u"before", u"item1", u"item2", u"after"});
}

TEST(FocusTest, OrderOfFocusgroupsAroundReadingFlows) {
  static constexpr struct {
    std::u16string_view markup;
    std::u16string_view items[3];
  } kTestCases[] = {
      // With memory.
      {u"<div class=visual focusgroup=toolbar>"
       u"<div id=item1 tabindex=0></div><div id=item2 tabindex=0></div>"
       u"<div id=item3 tabindex=0></div></div>",
       {u"item3", u"item2", u"item1"}},
      // The group is around the flexbox.
      {u"<div focusgroup='toolbar nomemory'><div class=visual>"
       u"<div id=item1 tabindex=0></div><div id=item2 tabindex=0></div>"
       u"<div id=item3 tabindex=0></div></div></div>",
       {u"item3", u"item2", u"item1"}},
      // The group's items are in the flexbox's.
      {u"<div class=visual focusgroup='toolbar nomemory'>"
       u"<p><span id=item1 tabindex=0></span></p>"
       u"<p><span id=item2 tabindex=0></span></p>"
       u"<p><span id=item3 tabindex=0></span></p></div>",
       {u"item3", u"item2", u"item1"}},
      // With a focusgroupstart.
      {u"<div class=visual focusgroup='toolbar nomemory'>"
       u"<div id=item1 tabindex=0></div>"
       u"<div id=item2 focusgroupstart tabindex=0></div>"
       u"<div id=item3 tabindex=0></div></div>",
       {u"item3", u"item2", u"item1"}},
      // In a block that `reading-order` sorts.
      {u"<div style=reading-flow:source-order focusgroup='toolbar nomemory'>"
       u"<div id=item1 style=reading-order:1 tabindex=0></div>"
       u"<div id=item2 style=reading-order:-1 tabindex=0></div>"
       u"<div id=item3 tabindex=0></div></div>",
       {u"item2", u"item3", u"item1"}},
  };
  for (const auto& test_case : kTestCases) {
    SCOPED_TRACE(base::UTF16ToUTF8(test_case.markup));
    const BoxedDocument document(base::StrCat(
        {u"<!DOCTYPE html><style>.visual { display: flex; "
         u"flex-direction: row-reverse; reading-flow: flex-visual }</style>"
         u"<body><div id=before tabindex=0></div>",
         test_case.markup, u"<div id=after tabindex=0></div>"}));
    document.Layout();
    ExpectOrder(document, {u"before", test_case.items[0], test_case.items[1],
                           test_case.items[2], u"after"});
  }
}

// A group of radio buttons is one stop: its checked button.
TEST(FocusTest, OrderOfRadioButtons) {
  const BoxedDocument document(
      u"<!DOCTYPE html><body><button id=before></button>"
      u"<input id=a type=radio name=r><input id=b type=radio name=r checked>"
      u"<input id=c type=radio name=r><button id=after></button>");
  ExpectOrder(document, {u"before", u"b", u"after"});
  const std::vector<std::u16string_view> ids = {u"a", u"b", u"c"};
  EXPECT_EQ(Holding(document, ids,
                    [](const Element& element) {
                      return element.IsKeyboardFocusable();
                    }),
            (std::vector<std::string>{"b"}));
  // Each can still have the focus, as a click gives it.
  EXPECT_EQ(Focusable(document, ids),
            (std::vector<std::string>{"a", "b", "c"}));
}

// A group of which no button is checked remembers the one that last had the
// focus, until one is checked, that one is unchecked, or it leaves the group.
// Tab in Chrome 157 gives the order after a focus, and after the focused button
// loses its checked attribute.
TEST(FocusTest, RadioGroupRemembersItsButton) {
  static constexpr std::u16string_view kButtons =
      u"<input id=a type=radio name=r><input id=b type=radio name=r>"
      u"<input id=c type=radio name=r>";
  for (const bool in_form : {false, true}) {
    SCOPED_TRACE(in_form ? "of a form" : "of a tree");
    const BoxedDocument document(base::StrCat(
        {u"<!DOCTYPE html><body><button id=before></button>",
         in_form ? u"<form>" : u"", kButtons, in_form ? u"</form>" : u"",
         u"<input id=other type=radio name=s><button id=after></button>"}));
    const auto focus = [&document](std::u16string_view id) {
      Element& button = document.ById(id);
      button.SetFocused(true, FocusType::kScript);
      button.SetFocused(false, FocusType::kScript);
    };
    const std::vector<std::u16string_view> every_stop = {
        u"before", u"a", u"b", u"c", u"other", u"after"};
    ExpectOrder(document, every_stop);
    focus(u"c");
    focus(u"other");
    ExpectOrder(document, {u"before", u"c", u"other", u"after"});
    focus(u"a");
    ExpectOrder(document, {u"before", u"a", u"other", u"after"});

    Element& b = document.ById(u"b");
    b.SetAttributeWithoutValidation(u"checked", u"");
    ExpectOrder(document, {u"before", u"b", u"other", u"after"});
    focus(u"b");
    b.RemoveAttribute(std::u16string(u"checked"));
    ExpectOrder(document, every_stop);

    focus(u"b");
    b.SetAttributeWithoutValidation(u"name", u"t");
    ExpectOrder(document, every_stop);
    focus(u"c");
    bindings::ExceptionState exception_state(v8::Isolate::GetCurrent());
    document.ById(u"c").Remove(exception_state);
    ExpectOrder(document, {u"before", u"a", u"b", u"other", u"after"});
  }
}

TEST(FocusTest, FocusgroupBehaviorsAndTheirAxes) {
  using focusgroup::FocusgroupBehavior;
  const StyledDocument document(u"<!DOCTYPE html><body><div id=div></div>");
  const Element& div = document.ById(u"div");
  const auto parse = [&div](std::u16string_view value) {
    return focusgroup::ParseFocusgroup(div, value);
  };
  EXPECT_EQ(parse(u"toolbar"), (FocusgroupData{FocusgroupBehavior::kToolbar,
                                               FocusgroupFlags::kInline}));
  EXPECT_EQ(
      parse(u"toolbar block"),
      (FocusgroupData{FocusgroupBehavior::kToolbar, FocusgroupFlags::kBlock}));
  EXPECT_EQ(parse(u"tablist"),
            (FocusgroupData{
                FocusgroupBehavior::kTablist,
                FocusgroupFlags::kInline | FocusgroupFlags::kWrapInline}));
  EXPECT_EQ(
      parse(u"tablist block"),
      (FocusgroupData{FocusgroupBehavior::kTablist,
                      FocusgroupFlags::kBlock | FocusgroupFlags::kWrapBlock}));
  EXPECT_EQ(
      parse(u"tablist nowrap"),
      (FocusgroupData{FocusgroupBehavior::kTablist, FocusgroupFlags::kInline}));
  EXPECT_EQ(parse(u"menu"), (FocusgroupData{FocusgroupBehavior::kMenu,
                                            FocusgroupFlags::kBlock |
                                                FocusgroupFlags::kWrapBlock}));
  EXPECT_EQ(parse(u"menu inline"),
            (FocusgroupData{
                FocusgroupBehavior::kMenu,
                FocusgroupFlags::kInline | FocusgroupFlags::kWrapInline}));
  EXPECT_EQ(parse(u"menubar"),
            (FocusgroupData{
                FocusgroupBehavior::kMenubar,
                FocusgroupFlags::kInline | FocusgroupFlags::kWrapInline}));
  EXPECT_EQ(parse(u"radiogroup"),
            (FocusgroupData{FocusgroupBehavior::kRadiogroup,
                            FocusgroupFlags::kInline | FocusgroupFlags::kBlock |
                                FocusgroupFlags::kWrapInline |
                                FocusgroupFlags::kWrapBlock}));
  EXPECT_EQ(parse(u"listbox"), (FocusgroupData{FocusgroupBehavior::kListbox,
                                               FocusgroupFlags::kBlock}));
  // The behaviour may come anywhere, after a modifier or a token that is not
  // one, and "none" anywhere opts out.
  EXPECT_EQ(parse(u"wrap toolbar"),
            (FocusgroupData{
                FocusgroupBehavior::kToolbar,
                FocusgroupFlags::kInline | FocusgroupFlags::kWrapInline}));
  EXPECT_EQ(
      parse(u"invalid toolbar"),
      (FocusgroupData{FocusgroupBehavior::kToolbar, FocusgroupFlags::kInline}));
  EXPECT_EQ(
      parse(u"toolbar nomemory"),
      (FocusgroupData{FocusgroupBehavior::kToolbar,
                      FocusgroupFlags::kInline | FocusgroupFlags::kNoMemory}));
  EXPECT_EQ(parse(u"toolbar none"), (FocusgroupData{FocusgroupBehavior::kOptOut,
                                                    FocusgroupFlags::kNone}));
  // No behaviour, or one of FocusgroupV2, which Chrome has off: no group.
  for (const std::u16string_view value :
       {u"", u"wrap block", u"nomemory", u"grid", u"feed"}) {
    EXPECT_EQ(parse(value), FocusgroupData()) << base::UTF16ToUTF8(value);
  }
  EXPECT_TRUE(focusgroup::IsValidFocusgroupToken(u"toolbar"));
  EXPECT_TRUE(focusgroup::IsValidFocusgroupToken(u"nomemory"));
  EXPECT_FALSE(focusgroup::IsValidFocusgroupToken(u"grid"));
  EXPECT_FALSE(focusgroup::IsValidFocusgroupToken(u"rowwrap"));
  EXPECT_FALSE(focusgroup::IsValidFocusgroupToken(u"feed"));
}

// html/interaction/focus/focusgroup/tentative/sequential-navigation/
// basic-tab-behavior.html: a group is one stop, its first item.
TEST(FocusTest, FocusgroupIsOneStop) {
  const BoxedDocument document(
      u"<!DOCTYPE html><body><div id=before tabindex=0>b</div>"
      u"<div focusgroup='toolbar nomemory'>"
      u"<span id=item1 tabindex=0>1</span><span id=item2 tabindex=0>2</span>"
      u"<span id=item3 tabindex=0>3</span></div>"
      u"<div id=after tabindex=0>a</div>");
  ExpectOrder(document, {u"before", u"item1", u"after"});
  EXPECT_EQ(Next(document.ById(u"item2")), &document.ById(u"after"));
}

// focusgroup-segments.html: what focusgroup="none" takes out keeps its own
// stops, and splits the group into segments, each a stop.
TEST(FocusTest, FocusgroupSegments) {
  const BoxedDocument document(
      u"<!DOCTYPE html><body><div id=before tabindex=0>b</div>"
      u"<div focusgroup='toolbar inline block wrap'>"
      u"<button tabindex=0 id=bold focusgroupstart>B</button>"
      u"<button tabindex=0 id=italic>I</button>"
      u"<span focusgroup=none><button tabindex=0 id=help>H</button>"
      u"<button tabindex=0 id=shortcuts>S</button></span>"
      u"<button tabindex=0 id=underline focusgroupstart>U</button></div>"
      u"<div id=after tabindex=0>a</div>");
  ExpectOrder(document, {u"before", u"bold", u"help", u"shortcuts",
                         u"underline", u"after"});
}

// memory-behavior.html: a group goes back to the item that had the focus,
// but for nomemory, and else to its focusgroupstart.
TEST(FocusTest, FocusgroupMemory) {
  const BoxedDocument document(
      u"<!DOCTYPE html><body><div id=before tabindex=0>b</div>"
      u"<div focusgroup=toolbar><button tabindex=0 id=m1>1</button>"
      u"<button tabindex=0 id=m2 focusgroupstart>2</button>"
      u"<button tabindex=0 id=m3>3</button></div>"
      u"<div id=between tabindex=0>b</div>"
      u"<div focusgroup='toolbar nomemory'><button tabindex=0 id=n1>1</button>"
      u"<button tabindex=0 id=n2 focusgroupstart>2</button>"
      u"<button tabindex=0 id=n3>3</button></div>"
      u"<div id=after tabindex=0>a</div>");
  ExpectOrder(document, {u"before", u"m2", u"between", u"n2", u"after"});
  focusgroup::UpdateLastFocused(document.ById(u"m3"));
  focusgroup::UpdateLastFocused(document.ById(u"n3"));
  ExpectOrder(document, {u"before", u"m3", u"between", u"n2", u"after"});
}

}  // namespace

}  // namespace mitto
