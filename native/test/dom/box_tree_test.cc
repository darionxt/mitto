// Copyright 2016 The Chromium Authors
// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The boxes of a document: which ones its elements and texts have, and that a
// change leaves the same ones as a new tree would have.
//
// Upstream: third_party/blink/renderer/core/css/style_engine_test.cc
// Upstream: third_party/blink/renderer/core/dom/first_letter_pseudo_element_test.cc
// Upstream: third_party/blink/renderer/core/dom/layout_tree_builder_traversal_test.cc
// Upstream: third_party/blink/renderer/core/dom/whitespace_attacher_test.cc
// Upstream: third_party/blink/renderer/core/layout/column_layout_algorithm_test.cc

#include "mitto/dom/box_tree.h"

#include <optional>
#include <string>
#include <string_view>

#include "base/check.h"
#include "base/memory/scoped_refptr.h"
#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/utf_string_conversions.h"
#include "mitto/bindings/exception_state.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/css/css_property_id.h"
#include "mitto/dom/character_data.h"
#include "mitto/dom/container_query_evaluator.h"
#include "mitto/dom/document.h"
#include "mitto/dom/element.h"
#include "mitto/dom/first_letter_pseudo_element.h"
#include "mitto/dom/html_dialog_element.h"
#include "mitto/dom/html_element.h"
#include "mitto/dom/html_input_element.h"
#include "mitto/dom/node.h"
#include "mitto/dom/pseudo_element.h"
#include "mitto/dom/style_engine.h"
#include "mitto/dom/text.h"
#include "mitto/dom/text_control_element.h"
#include "mitto/dom/text_control_inner_elements.h"
#include "mitto/geometry/layout_unit.h"
#include "mitto/geometry/physical_size.h"
#include "mitto/layout/casting.h"
#include "mitto/layout/layout_box.h"
#include "mitto/layout/layout_object.h"
#include "mitto/layout/layout_ruby_as_block.h"
#include "mitto/layout/layout_text.h"
#include "mitto/layout/layout_text_fragment.h"
#include "mitto/layout/layout_view.h"
#include "mitto/layout/scrollable_area.h"
#include "mitto/layout/used_lengths.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/computed_style_constants.h"
#include "mitto/style/length.h"
#include "mitto/test/dom/boxed_document.h"
#include "mitto/test/dom/editing_document.h"
#include "mitto/test/dom/styled_document.h"
#include "mitto/test/unit_test.h"
#include "v8/include/cppgc/persistent.h"
#include "v8/include/v8-isolate.h"

namespace mitto {

namespace {

CharacterData& TextIn(Element& element) {
  CHECK(element.FirstChild()->IsTextNode());
  return static_cast<CharacterData&>(*element.FirstChild());
}

TEST(BoxTreeTest, ElementsAndTexts) {
  const BoxedDocument document(
      u"<body><div id=a>one<b>two</b></div><p id=p>three</p>four");
  EXPECT_EQ(document.Boxes(), "div#a('one' b('two')) p#p('three') *('four')");
}

TEST(BoxTreeTest, RootAndBody) {
  const BoxedDocument document(u"<body>");
  EXPECT_EQ(document.Boxes(), "");
  EXPECT_EQ(Describe(document.View()), "*(html(body))");
}

// Blink asks a box's element whether it is the body's, so an inline body is the
// body too, and neither its pseudo-elements nor the anonymous block around a
// text in it are.
TEST(BoxTreeTest, BodyWhateverItsDisplay) {
  const BoxedDocument document(
      u"<style>body::before { content: 'a' }</style>"
      u"<body id=b><div id=d></div>text");
  EXPECT_EQ(document.Boxes(), "*(::before('a')) div#d *('text')");
  const LayoutObject& body = *document.ById(u"b").GetLayoutObject();
  EXPECT_TRUE(body.IsBody());
  const LayoutObject& anonymous = *body.SlowFirstChild();
  EXPECT_FALSE(anonymous.IsBody());
  EXPECT_FALSE(anonymous.SlowFirstChild()->IsBody());
  EXPECT_FALSE(document.ById(u"d").GetLayoutObject()->IsBody());
  EXPECT_FALSE(body.SlowLastChild()->IsBody());
  EXPECT_FALSE(document.View().IsBody());
  EXPECT_FALSE(body.Parent()->IsBody());

  document.SetStyle(u"b", u"display: inline");
  document.Update();
  const LayoutObject& inline_body = *document.ById(u"b").GetLayoutObject();
  EXPECT_TRUE(inline_body.IsLayoutInline());
  EXPECT_TRUE(inline_body.IsBody());
}

TEST(BoxTreeTest, NoBoxForDisplayNone) {
  const BoxedDocument document(
      u"<body><div id=a style='display: none'><b>x</b></div><div id=b></div>");
  EXPECT_EQ(document.Boxes(), "div#b");
  document.SetStyle(u"a", u"");
  EXPECT_EQ(document.Boxes(), "div#a(b('x')) div#b");
  document.SetStyle(u"a", u"display: none");
  EXPECT_EQ(document.Boxes(), "div#b");
  EXPECT_FALSE(document.ById(u"a").GetLayoutObject());
  EXPECT_FALSE(document.ById(u"a").FirstChild()->GetLayoutObject());
}

TEST(BoxTreeTest, RootInDisplayNone) {
  const BoxedDocument document(u"<body><div id=a></div>");
  EXPECT_EQ(document.Boxes(), "div#a");
  (*document).DocumentElement()->SetAttributeWithoutValidation(
      u"style", u"display: none");
  EXPECT_EQ(document.Boxes(), "no body");
  EXPECT_EQ(Describe(document.View()), "*");
  (*document).DocumentElement()->RemoveAttribute(u"style");
  EXPECT_EQ(document.Boxes(), "div#a");
}

TEST(BoxTreeTest, DisplayContents) {
  const BoxedDocument document(
      u"<body><div id=a>1<div id=b>2<i>3</i></div>4</div>");
  EXPECT_EQ(document.Boxes(), "div#a(*('1') div#b('2' i('3')) *('4'))");
  document.SetStyle(u"b", u"display: contents");
  EXPECT_EQ(document.Boxes(), "div#a('1' '2' i('3') '4')");
  // Its text takes a box around it for what it inherits.
  document.SetStyle(u"b", u"display: contents; color: red");
  EXPECT_EQ(document.Boxes(), "div#a('1' *('2') i('3') '4')");
  document.SetStyle(u"b", u"");
  EXPECT_EQ(document.Boxes(), "div#a(*('1') div#b('2' i('3')) *('4'))");
}

TEST(BoxTreeTest, InsertionAndRemoval) {
  const BoxedDocument document(
      u"<body><div id=a></div><div id=b></div><div id=c><i id=i>x</i></div>");
  EXPECT_EQ(document.Boxes(), "div#a div#b div#c(i#i('x'))");
  document.Move(u"i", u"a");
  EXPECT_EQ(document.Boxes(), "div#a(i#i('x')) div#b div#c");
  document.Remove(u"b");
  EXPECT_EQ(document.Boxes(), "div#a(i#i('x')) div#c");
  document.Move(u"c", u"a", &document.ById(u"i"));
  EXPECT_EQ(document.Boxes(), "div#a(div#c *(i#i('x')))");
}

TEST(BoxTreeTest, RemovedBeforeAnUpdate) {
  const BoxedDocument document(u"<body><div id=a><b>x</b></div>y");
  EXPECT_EQ(document.Boxes(), "div#a(b('x')) *('y')");
  Element& element = document.ById(u"a");
  document.Remove(u"a");
  // At once, as nothing finds it any more.
  EXPECT_FALSE(element.GetLayoutObject());
  EXPECT_FALSE(element.FirstChild()->GetLayoutObject());
  EXPECT_EQ(document.Boxes(), "'y'");
}

// White space.

TEST(BoxTreeTest, Detach) {
  const BoxedDocument document(u"<body><p id=a>x<b>y</b></p>");
  EXPECT_EQ(document.Boxes(), "p#a('x' b('y'))");
  document.Detach();
  EXPECT_FALSE((*document).DocumentElement()->GetLayoutObject());
  EXPECT_FALSE((*document).GetLayoutObject());
  EXPECT_FALSE(document.ById(u"a").GetLayoutObject());
  EXPECT_FALSE(document.ById(u"a").BoxStyle());
}

TEST(BoxTreeTest, WhitespaceBetweenBlocks) {
  const BoxedDocument document(
      u"<body><div id=a></div> <div id=b></div> <i id=i></i> <i id=j></i>");
  EXPECT_EQ(document.Boxes(), "div#a div#b *(i#i ' ' i#j)");
  document.SetStyle(u"a", u"display: inline");
  EXPECT_EQ(document.Boxes(), "*(div#a ' ') div#b *(i#i ' ' i#j)");
  document.SetStyle(u"b", u"display: inline");
  EXPECT_EQ(document.Boxes(), "div#a ' ' div#b ' ' i#i ' ' i#j");
  document.SetStyle(u"i", u"display: none");
  EXPECT_EQ(document.Boxes(), "div#a ' ' div#b ' ' i#j");
  document.SetStyle(u"b", u"float: left");
  EXPECT_EQ(document.Boxes(), "div#a ' ' div#b i#j");
  document.SetStyle(u"a", u"");
  EXPECT_EQ(document.Boxes(), "div#a *(div#b i#j)");
}

TEST(BoxTreeTest, WhitespaceAfterRemoval) {
  const BoxedDocument document(u"<body><i id=i>x</i> <b id=b>y</b>");
  EXPECT_EQ(document.Boxes(), "i#i('x') ' ' b#b('y')");
  document.Remove(u"i");
  EXPECT_EQ(document.Boxes(), "b#b('y')");
}

TEST(BoxTreeTest, WhitespaceAroundDisplayContents) {
  const BoxedDocument document(
      u"<body><div id=c style='display: contents'><i id=i></i></div> <b></b>");
  EXPECT_EQ(document.Boxes(), "i#i ' ' b");
  document.SetStyle(u"i", u"display: none");
  EXPECT_EQ(document.Boxes(), "b");
  document.SetStyle(u"i", u"");
  EXPECT_EQ(document.Boxes(), "i#i ' ' b");
  document.SetStyle(u"c", u"display: none");
  EXPECT_EQ(document.Boxes(), "b");
}

TEST(BoxTreeTest, PreservedWhitespace) {
  const BoxedDocument document(u"<body id=body><div id=a></div>\n<div></div>");
  EXPECT_EQ(document.Boxes(), "div#a div");
  document.SetStyle(u"a", u"color: red");
  document.SetStyle(u"body", u"white-space: pre");
  EXPECT_EQ(document.Boxes(), "div#a *('\n') div");
}

// Texts.

TEST(BoxTreeTest, TextData) {
  const BoxedDocument document(u"<body><div id=a>x</div>");
  EXPECT_EQ(document.Boxes(), "div#a('x')");
  CharacterData& text = TextIn(document.ById(u"a"));
  const LayoutObject* const box = text.GetLayoutObject();
  text.SetData(u"more");
  document.Update();
  EXPECT_EQ(text.GetLayoutObject(), box);
  EXPECT_EQ(document.Boxes(), "div#a('more')");
  text.SetData(u"");
  EXPECT_EQ(document.Boxes(), "div#a");
  text.SetData(u" ");
  EXPECT_EQ(document.Boxes(), "div#a");
  text.SetData(u"y");
  EXPECT_EQ(document.Boxes(), "div#a('y')");
}

// Boxes that stay.

TEST(BoxTreeTest, BoxStaysWithAnotherStyle) {
  const BoxedDocument document(
      u"<body><div id=a style='color: red'>x<b id=b>y</b></div>");
  document.Update();
  const LayoutObject* const box = document.ById(u"a").GetLayoutObject();
  const LayoutObject* const child = document.ById(u"b").GetLayoutObject();
  document.SetStyle(u"a", u"color: blue; width: 10px");
  document.Update();
  EXPECT_EQ(document.ById(u"a").GetLayoutObject(), box);
  EXPECT_EQ(document.ById(u"b").GetLayoutObject(), child);
  EXPECT_EQ(&box->Style(), document.ById(u"a").GetComputedStyle());
  EXPECT_EQ(&child->Style(), document.ById(u"b").GetComputedStyle());
  // A text has the style of the box that it is in.
  EXPECT_EQ(&document.ById(u"a").FirstChild()->GetLayoutObject()->Style(),
            &box->Style());
}

TEST(BoxTreeTest, OutOfTheFlowAndBack) {
  const BoxedDocument document(
      u"<body><div id=a>x<div id=b></div><i id=i></i></div>");
  EXPECT_EQ(document.Boxes(), "div#a(*('x') div#b *(i#i))");
  const LayoutObject* const box = document.ById(u"b").GetLayoutObject();
  document.SetStyle(u"b", u"position: absolute");
  document.Update();
  // The same box, at another place.
  EXPECT_EQ(document.ById(u"b").GetLayoutObject(), box);
  EXPECT_EQ(document.Boxes(), "div#a('x' div#b i#i)");
  document.SetStyle(u"b", u"float: left");
  EXPECT_EQ(document.Boxes(), "div#a('x' div#b i#i)");
  document.SetStyle(u"b", u"");
  EXPECT_EQ(document.Boxes(), "div#a(*('x') div#b *(i#i))");
}

TEST(BoxTreeTest, InputType) {
  const BoxedDocument document(u"<body><input id=a type=hidden>");
  EXPECT_EQ(document.Boxes(), "");
  document.ById(u"a").SetAttributeWithoutValidation(u"type", u"text");
  EXPECT_EQ(document.Boxes(), "input#a");
}

// An input of any type hides its children, as one of a type without a shadow
// tree of the user agent's gets one at its first child, and keeps it.
TEST(BoxTreeTest, InputChildren) {
  const BoxedDocument document(
      u"<body><input id=c type=checkbox><input id=t>"
      u"<b id=x>x</b><b id=y>y</b>");
  document.Move(u"x", u"c");
  document.Move(u"y", u"t");
  EXPECT_EQ(document.Boxes(), "input#c input#t");
  document.ById(u"t").SetAttributeWithoutValidation(u"type", u"radio");
  EXPECT_EQ(document.Boxes(), "input#c input#t");
}

// Shadow trees.

TEST(BoxTreeTest, Slots) {
  const BoxedDocument document(
      u"<body><div id=host><template shadowrootmode=open>"
      u"<p id=p><slot id=s name=x>none</slot></p></template>"
      u"<i id=i slot=x>1</i><b id=b>2</b></div>");
  EXPECT_EQ(document.Boxes(), "div#host(p#p(i#i('1')))");
  document.ById(u"b").SetAttributeWithoutValidation(u"slot", u"x");
  EXPECT_EQ(document.Boxes(), "div#host(p#p(i#i('1') b#b('2')))");
  document.Move(u"b", u"host", &document.ById(u"i"));
  EXPECT_EQ(document.Boxes(), "div#host(p#p(b#b('2') i#i('1')))");
  document.ById(u"b").RemoveAttribute(u"slot");
  document.ById(u"i").RemoveAttribute(u"slot");
  EXPECT_EQ(document.Boxes(), "div#host(p#p('none'))");
  EXPECT_FALSE(document.ById(u"b").GetLayoutObject());
  document.ById(u"i").SetAttributeWithoutValidation(u"slot", u"x");
  EXPECT_EQ(document.Boxes(), "div#host(p#p(i#i('1')))");
}

TEST(BoxTreeTest, ShadowTreeInDisplayNone) {
  const BoxedDocument document(
      u"<body><div id=host><template shadowrootmode=open>"
      u"<p id=p><slot></slot></p></template><i id=i>1</i></div>");
  EXPECT_EQ(document.Boxes(), "div#host(p#p(i#i('1')))");
  document.ById(u"host", u"p")
      .SetAttributeWithoutValidation(u"style", u"display: none");
  EXPECT_EQ(document.Boxes(), "div#host");
  EXPECT_FALSE(document.ById(u"i").GetLayoutObject());
  document.ById(u"host", u"p").RemoveAttribute(u"style");
  EXPECT_EQ(document.Boxes(), "div#host(p#p(i#i('1')))");
}

// Pseudo-elements.

TEST(BoxTreeTest, GeneratedText) {
  const BoxedDocument document(
      u"<style>.a::before { content: 'x' 'y' } .a::after { content: 'z' }"
      u".b::before { content: none } .c::before { display: none }</style>"
      u"<body><p id=p>1</p>");
  EXPECT_EQ(document.Boxes(), "p#p('1')");
  document.SetClass(u"p", u"a");
  EXPECT_EQ(document.Boxes(), "p#p(::before('xy') '1' ::after('z'))");
  document.SetClass(u"p", u"a b");
  EXPECT_EQ(document.Boxes(), "p#p('1' ::after('z'))");
  document.SetClass(u"p", u"a c");
  EXPECT_EQ(document.Boxes(), "p#p('1' ::after('z'))");
  document.SetClass(u"p", u"");
  EXPECT_EQ(document.Boxes(), "p#p('1')");
  EXPECT_FALSE(document.ById(u"p").GetPseudoElement(kPseudoIdAfter));
}

// The box of a pseudo-element has its node, which is none of the document's.
TEST(BoxTreeTest, NonPseudoNodes) {
  const BoxedDocument document(
      u"<style>p::before { content: 'x' }</style><body><p id=p>1</p>");
  document.Update();
  const Element& p = document.ById(u"p");
  EXPECT_EQ(p.GetLayoutObject()->NonPseudoNode(), &p);
  const LayoutObject& before = *p.GetLayoutObject()->SlowFirstChild();
  EXPECT_EQ(before.GetNode(), p.GetPseudoElement(kPseudoIdBefore));
  EXPECT_FALSE(before.NonPseudoNode());
  EXPECT_EQ(before.NextSibling()->NonPseudoNode(), p.FirstChild());
}

TEST(BoxTreeTest, GeneratedTextChanges) {
  const BoxedDocument document(
      u"<style>p::before { content: 'a' } .b::before { content: 'b' }</style>"
      u"<body><p id=p>1</p>");
  EXPECT_EQ(document.Boxes(), "p#p(::before('a') '1')");
  const LayoutObject* const box = document.ById(u"p").GetLayoutObject();
  document.SetClass(u"p", u"b");
  document.Update();
  EXPECT_EQ(document.ById(u"p").GetLayoutObject(), box);
  EXPECT_EQ(document.Boxes(), "p#p(::before('b') '1')");
}

TEST(BoxTreeTest, GeneratedBoxesAmongBlocks) {
  const BoxedDocument document(
      u"<style>div::before { content: 'x' } .b::before { display: block }"
      u".f::before { float: left }</style><body><div id=a><p>1</p></div>");
  EXPECT_EQ(document.Boxes(), "div#a(*(::before('x')) p('1'))");
  document.SetClass(u"a", u"b");
  EXPECT_EQ(document.Boxes(), "div#a(::before('x') p('1'))");
  document.SetClass(u"a", u"b f");
  EXPECT_EQ(document.Boxes(), "div#a(::before('x') p('1'))");
  document.SetClass(u"a", u"");
  EXPECT_EQ(document.Boxes(), "div#a(*(::before('x')) p('1'))");
}

TEST(BoxTreeTest, GeneratedBoxesOfDisplayContents) {
  // It has an inline box, whose text goes by the style of the pseudo-element.
  const BoxedDocument document(
      u"<style>b::before, b::after { content: 'x'; display: contents }</style>"
      u"<body><b id=a>1</b>");
  EXPECT_EQ(document.Boxes(), "b#a(::before('x') '1' ::after('x'))");
  document.SetStyle(u"a", u"display: contents");
  EXPECT_EQ(document.Boxes(), "::before('x') *('1') ::after('x')");
}

TEST(BoxTreeTest, WhitespaceBesideGeneratedBoxes) {
  const BoxedDocument document(
      u"<style>.a::before { content: 'x' }</style><body><p id=p> <i></i></p>");
  EXPECT_EQ(document.Boxes(), "p#p(i)");
  document.SetClass(u"p", u"a");
  EXPECT_EQ(document.Boxes(), "p#p(::before('x') ' ' i)");
  document.SetClass(u"p", u"");
  EXPECT_EQ(document.Boxes(), "p#p(i)");
}

TEST(BoxTreeTest, GeneratedBoxesOfShadowHost) {
  const BoxedDocument document(
      u"<style>#host::before, i::after { content: 'x' }</style>"
      u"<body><div id=host><template shadowrootmode=open>"
      u"<p id=p><slot></slot></p></template><i>1</i></div>");
  EXPECT_EQ(document.Boxes(),
            "div#host(*(::before('x')) p#p(i('1' ::after('x'))))");
  document.Remove(u"host");
  EXPECT_EQ(document.Boxes(), "");
}

TEST(BoxTreeTest, ControlsWithoutGeneratedBoxes) {
  const BoxedDocument document(
      u"<style>textarea::before, input::before { content: 'x' }</style>"
      u"<body><textarea></textarea><input type=button><input>"
      u"<input type=checkbox>");
  EXPECT_EQ(document.Boxes(),
            "textarea(div(*('\n'))) input input input(::before('x'))");
}

// The user agent's shadow trees of text controls: the placeholder has a box
// while there is no text.
TEST(BoxTreeTest, TextControls) {
  const BoxedDocument document(
      u"<body><input id=a value=abc placeholder=p><textarea id=b "
      u"placeholder=q>d&#10;e</textarea>");
  const auto control = [&document](std::u16string_view id) {
    return AsTextControl(document.ById(id));
  };
  control(u"a")->EnsureInnerEditorElement();
  EXPECT_EQ(document.Boxes(),
            "input#a(div('abc')) textarea#b(div(*('d' '\n') *('e')))");
  const auto set_value = [&control](std::u16string_view id,
                                    const std::u16string& value) {
    control(id)->SetValue(value,
                          TextControlSetValueSelection::kSetSelectionToEnd);
  };
  set_value(u"a", u"");
  set_value(u"b", u"");
  EXPECT_EQ(document.Boxes(),
            "input#a(div#placeholder('p') div) "
            "textarea#b(div#placeholder('q') div(*('\n')))");
  set_value(u"a", u"f");
  set_value(u"b", u"g\n");
  EXPECT_EQ(document.Boxes(),
            "input#a(div('f')) textarea#b(div(*('g' '\n') *('\n')))");
  document.ById(u"a").SetAttributeWithoutValidation(u"type", u"checkbox");
  EXPECT_EQ(document.Boxes(), "input#a textarea#b(div(*('g' '\n') *('\n')))");
}

// Neither a control's own ::first-letter nor that of the block around it takes
// a letter of the control's text.
TEST(BoxTreeTest, FirstLettersOfTextControls) {
  const BoxedDocument document(
      u"<style>p::first-letter, input::first-letter, textarea::first-letter { "
      u"color: red }</style><body><p id=p><input id=a value=abc></p>"
      u"<p id=q><input id=b value=def style='display: block'></p>"
      u"<p id=r><textarea id=c>ghi</textarea></p>");
  for (const std::u16string_view id : {u"a", u"b"}) {
    AsTextControl(document.ById(id))->EnsureInnerEditorElement();
  }
  EXPECT_EQ(document.Boxes(),
            "p#p(input#a(div('abc'))) p#q(input#b(div('def'))) "
            "p#r(textarea#c(div(*('ghi'))))");
}

TEST(BoxTreeTest, ImageInPlaceOfElement) {
  const BoxedDocument document(
      u"<style>.a, .a::before { content: url('data:,x') }</style>"
      u"<body><p id=p>1</p>");
  document.SetClass(u"p", u"a");
  EXPECT_EQ(document.Boxes(), "p#p");
  EXPECT_TRUE(document.ById(u"p").GetLayoutObject()->IsLayoutReplaced());
  document.SetClass(u"p", u"");
  EXPECT_EQ(document.Boxes(), "p#p('1')");
}

TEST(BoxTreeTest, ImageInPlaceOfLineBreak) {
  const BoxedDocument document(
      u"<style>.a { content: url('data:,x') } .t { content: 'x' }</style>"
      u"<body><br id=b>");
  const Element& br = document.ById(u"b");
  EXPECT_EQ(document.Boxes(), "'\n'");
  EXPECT_TRUE(br.GetLayoutObject()->IsBR());
  // Text leaves it a line break, as in Blink.
  document.SetClass(u"b", u"t");
  EXPECT_EQ(document.Boxes(), "'\n'");
  EXPECT_TRUE(br.GetLayoutObject()->IsBR());
  document.SetClass(u"b", u"a");
  EXPECT_EQ(document.Boxes(), "br#b");
  EXPECT_TRUE(br.GetLayoutObject()->IsLayoutReplaced());
  document.SetClass(u"b", u"");
  EXPECT_EQ(document.Boxes(), "'\n'");
  EXPECT_TRUE(br.GetLayoutObject()->IsBR());
}

TEST(BoxTreeTest, Quotes) {
  const BoxedDocument document(
      u"<body><q id=a>1<q id=b>2<q id=c>3</q></q></q>");
  EXPECT_EQ(document.Boxes(),
            "q#a(::before(*('\u201c')) '1' q#b(::before(*('\u2018')) '2' "
            "q#c(::before(*('\u2018')) '3' ::after(*('\u2019'))) "
            "::after(*('\u2019'))) ::after(*('\u201d')))");
  document.SetStyle(u"a", u"display: none");
  document.SetStyle(u"a", u"display: contents");
  document.Remove(u"c");
  document.Move(u"b", u"a");
  EXPECT_EQ(document.Boxes(),
            "::before(*('\u201c')) '1' q#b(::before(*('\u2018')) '2' "
            "::after(*('\u2019'))) ::after(*('\u201d'))");
  document.SetStyle(u"b", u"quotes: '<' '>' '(' ')'");
  EXPECT_EQ(document.Boxes(),
            "::before(*('\u201c')) '1' q#b(::before(*('(')) '2' "
            "::after(*(')'))) ::after(*('\u201d'))");
}

TEST(BoxTreeTest, QuotesOfLanguage) {
  const BoxedDocument document(
      u"<body><p lang=de-x-a><q>1<q>2</q></q><p lang=fr><q>3</q>"
      u"<p lang=xx><q>4</q>");
  EXPECT_EQ(document.Boxes(),
            "p(q(::before(*('\u201e')) '1' q(::before(*('\u201a')) '2' "
            "::after(*('\u2018'))) ::after(*('\u201c')))) "
            "p(q(::before(*('\u00ab')) '3' ::after(*('\u00bb')))) "
            "p(q(::before(*('\u201c')) '4' ::after(*('\u201d'))))");
}

TEST(BoxTreeTest, QuotesInFlexbox) {
  // A quote that shows nothing counts for those after it.
  const BoxedDocument document(
      u"<style>p::before { content: no-open-quote; display: flex }</style>"
      u"<body><p id=a></p><q>1</q>");
  EXPECT_EQ(document.Boxes(),
            "p#a(::before(*(*('')))) "
            "*(q(::before(*('\u2018')) '1' ::after(*('\u2019'))))");
}

TEST(BoxTreeTest, QuotesInStyleContainment) {
  const BoxedDocument document(
      u"<style>p::before { content: open-quote }"
      u"p::after { content: no-close-quote close-quote }</style>"
      u"<body><p id=a></p><p id=b></p>"
      u"<style>#a::after { content: none }</style>");
  EXPECT_EQ(document.Boxes(),
            "p#a(::before(*('\u201c'))) "
            "p#b(::before(*('\u2018')) ::after(*('') *('\u201d')))");
  document.SetStyle(u"a", u"contain: style");
  EXPECT_EQ(document.Boxes(),
            "p#a(::before(*('\u201c'))) "
            "p#b(::before(*('\u201c')) ::after(*('') *('')))");
}

TEST(BoxTreeTest, BlockRuby) {
  const BoxedDocument document(
      u"<style>#r { display: block ruby }</style>"
      u"<body><div id=r>a<rt>b</rt><span>c</span></div>");
  EXPECT_EQ(document.Boxes(), "div#r(*('a' rt('b') span('c')))");
  const LayoutObject& block = *document.ById(u"r").GetLayoutObject();
  ASSERT_TRUE(IsA<LayoutRubyAsBlock>(block));
  const LayoutObject& inline_ruby = *block.SlowFirstChild();
  EXPECT_TRUE(inline_ruby.IsInlineRuby());
  EXPECT_FALSE(IsA<LayoutRubyAsBlock>(inline_ruby));
  EXPECT_FALSE(inline_ruby.NextSibling());
  // The inline box takes the block's new style, and keeps its display.
  document.SetStyle(u"r", u"direction: rtl");
  document.Update();
  ASSERT_EQ(document.ById(u"r").GetLayoutObject(), &block);
  EXPECT_EQ(block.SlowFirstChild(), &inline_ruby);
  EXPECT_EQ(inline_ruby.Style().Direction(), TextDirection::kRtl);
  EXPECT_EQ(inline_ruby.Style().Display(), EDisplay::kRuby);
}

TEST(BoxTreeTest, InsertionIntoBlockRuby) {
  const BoxedDocument document(
      u"<style>#r { display: block ruby }</style>"
      u"<body><div id=r>a<rt>b</rt>c</div><span id=s>d</span>");
  EXPECT_EQ(document.Boxes(), "div#r(*('a' rt('b') 'c')) *(span#s('d'))");
  // A text in the anonymous inline ruby is the place for what goes before it,
  // not the inline ruby around it.
  document.Move(u"s", u"r", document.ById(u"r").LastChild());
  EXPECT_EQ(document.Boxes(), "div#r(*('a' rt('b') span#s('d') 'c'))");
}

// ::first-letter.

// Blink's FirstLetterTextTest: the text whose first letter the body's
// ::first-letter would take.
TEST(BoxTreeTest, FirstLetterText) {
  const struct {
    std::u16string_view markup;
    const char16_t* expected;
  } kCases[] = {
      {u"F", u"F"},
      {u" F", u" F"},
      {u".", nullptr},
      {u" ", nullptr},
      {u". F", u". F"},
      {u"<span> </span>", nullptr},
      {u"<span> F </span>", u" F "},
      {u" <span>.</span>.F", u"."},
      {u"..<span></span>F", u".."},
      {u"..<span> </span>F", u".."},
      {u".<span>.F</span>F", u"."},
      {u". <span>F</span>", u". "},
      {u".<span>..</span>F", u"."},
      {u".<span>..</span> F", u"."},
      {u".<span>..</span>", nullptr},
      {u"<span>..</span>F", u".."},
      {u"<span></span>F", u"F"},
      {u"<span>   </span>F", u"F"},
      {u"<span><span>.</span></span><span>F</span>", u"."},
      {u"<span> <span> </span></span> <span>F</span>", u"F"},
      {u"<span><span>.</span><span> </span></span><span>F</span>", u"."},
  };
  for (const auto& each : kCases) {
    SCOPED_TRACE(base::UTF16ToUTF8(each.markup));
    const BoxedDocument document(base::StrCat({u"<body>", each.markup}));
    document.Update();
    // Need to mark the body layout style as having ::first-letter styles.
    // Otherwise FirstLetterTextLayoutObject() will always return nullptr.
    Element& body = *(*document).Body();
    LayoutObject& layout_body = *body.GetLayoutObject();
    ComputedStyleBuilder builder(layout_body.Style());
    PseudoIdFlags flags;
    flags.Set(kPseudoIdFirstLetter);
    builder.SetPseudoElementStyles(flags.bits());
    layout_body.SetStyle(builder.BuildStyle());

    const LayoutText* const layout_text =
        FirstLetterPseudoElement::FirstLetterTextLayoutObject(body);
    EXPECT_EQ(layout_text == nullptr, each.expected == nullptr);
    if (layout_text && each.expected) {
      EXPECT_EQ(layout_text->OriginalText(), each.expected);
    }
  }
}

TEST(BoxTreeTest, FirstLetter) {
  const BoxedDocument document(
      u"<style>p::first-letter { color: red }</style>"
      u"<body><p id=p>This</p>");
  EXPECT_EQ(document.Boxes(), "p#p(::first-letter('T') 'his')");
  Element& p = document.ById(u"p");
  const Node& text = TextIn(p);
  const auto& rest = To<LayoutTextFragment>(*text.GetLayoutObject());
  EXPECT_TRUE(rest.IsRemainingTextLayoutObject());
  EXPECT_EQ(rest.Start(), 1u);
  EXPECT_EQ(rest.FragmentLength(), 3u);
  const PseudoElement* const first_letter =
      p.GetPseudoElement(kPseudoIdFirstLetter);
  ASSERT_TRUE(first_letter);
  EXPECT_EQ(rest.GetFirstLetterPseudoElement(), first_letter);
  const LayoutObject& box = *first_letter->GetLayoutObject();
  EXPECT_TRUE(box.IsLayoutInline());
  EXPECT_EQ(box.Style().StyleType(), kPseudoIdFirstLetter);
  const auto& letter = To<LayoutTextFragment>(*box.SlowFirstChild());
  EXPECT_EQ(letter.Start(), 0u);
  EXPECT_EQ(&letter.Style(), first_letter->BoxStyle());
  // The letter's part finds its text node through the pseudo-element.
  EXPECT_EQ(static_cast<const Node*>(letter.AssociatedTextNode()), &text);
  EXPECT_EQ(static_cast<const Node*>(rest.AssociatedTextNode()), &text);
}

TEST(BoxTreeTest, FirstLetterChanges) {
  const BoxedDocument document(
      u"<style>.a::first-letter { color: red }"
      u".b::first-letter { color: blue }</style>"
      u"<body><p id=p class=a>abc</p>");
  EXPECT_EQ(document.Boxes(), "p#p(::first-letter('a') 'bc')");
  Element& p = document.ById(u"p");
  const PseudoElement* const first_letter =
      p.GetPseudoElement(kPseudoIdFirstLetter);
  const LayoutObject* const box = first_letter->GetLayoutObject();
  // Another style of the pseudo-element alone keeps its boxes.
  document.SetClass(u"p", u"b");
  document.Update();
  EXPECT_EQ(p.GetPseudoElement(kPseudoIdFirstLetter), first_letter);
  EXPECT_EQ(first_letter->GetLayoutObject(), box);
  EXPECT_EQ(&box->SlowFirstChild()->Style(), first_letter->BoxStyle());
  EXPECT_EQ(document.Boxes(), "p#p(::first-letter('a') 'bc')");
  // New data cut again.
  TextIn(p).SetData(u"xyz");
  EXPECT_EQ(document.Boxes(), "p#p(::first-letter('x') 'yz')");
  TextIn(p).SetData(u" ");
  EXPECT_EQ(document.Boxes(), "p#p");
  EXPECT_FALSE(p.GetPseudoElement(kPseudoIdFirstLetter));
  TextIn(p).SetData(u"(q)r");
  EXPECT_EQ(document.Boxes(), "p#p(::first-letter('(q)') 'r')");
  // Without a rule, there is none.
  document.SetClass(u"p", u"");
  EXPECT_EQ(document.Boxes(), "p#p('(q)r')");
  EXPECT_FALSE(p.GetPseudoElement(kPseudoIdFirstLetter));
}

// http://crbug.com/1187834
TEST(BoxTreeTest, FirstLetterAppendDataToSpace) {
  const BoxedDocument document(
      u"<style>div::first-letter { color: red; }</style>"
      u"<body><div><b id=sample> <!---->xyz</b></div>");
  EXPECT_EQ(document.Boxes(), "div(b#sample(' ' ::first-letter('x') 'yz'))");
  // Change leading white space " " to " AB".
  static_cast<CharacterData&>(*document.ById(u"sample").FirstChild())
      .SetData(u" AB");
  EXPECT_EQ(document.Boxes(), "div(b#sample(::first-letter(' A') 'B' 'xyz'))");
}

// http://crbug.com/1159762
TEST(BoxTreeTest, FirstLetterOfEmptySpanOnly) {
  const BoxedDocument document(
      u"<style>p::first-letter { color: red; }</style>"
      u"<body><div><p id=sample><b></b></p>abc</div>");
  EXPECT_EQ(document.Boxes(), "div(p#sample(b) *('abc'))");
  // We should not have ::first-letter pseudo-element because <p> has no text.
  EXPECT_FALSE(document.ById(u"sample").GetPseudoElement(kPseudoIdFirstLetter));
}

TEST(BoxTreeTest, FirstLetterOfShownBlock) {
  // Element::RebuildFirstLetterLayoutTree()'s case: the ::first-letter of
  // #outer comes once #inner has its boxes.
  const BoxedDocument document(
      u"<style>#outer::first-letter { color: red }</style>"
      u"<body><div id=outer><div id=inner style='display: none'>Text</div>"
      u"</div>");
  EXPECT_EQ(document.Boxes(), "div#outer");
  document.SetStyle(u"inner", u"display: block");
  EXPECT_EQ(document.Boxes(),
            "div#outer(div#inner(::first-letter('T') 'ext'))");
  document.SetStyle(u"inner", u"display: none");
  EXPECT_EQ(document.Boxes(), "div#outer");
  EXPECT_FALSE(document.ById(u"outer").GetPseudoElement(kPseudoIdFirstLetter));
}

TEST(BoxTreeTest, FirstLetterOfRemovedText) {
  const BoxedDocument document(
      u"<style>p::first-letter { color: red }</style>"
      u"<body><p id=p><span id=s>ab</span>cd</p>");
  EXPECT_EQ(document.Boxes(), "p#p(span#s(::first-letter('a') 'b') 'cd')");
  // The box of the pseudo-element goes with the span's.
  document.Remove(u"s");
  EXPECT_EQ(document.Boxes(), "p#p(::first-letter('c') 'd')");
}

// As in Chrome, whose search for the letter ends at the box that the text has
// left behind.
TEST(BoxTreeTest, FirstLetterOfTextRemovedFromInline) {
  const BoxedDocument document(
      u"<style>p::first-letter { color: red }</style>"
      u"<body><p id=p><span id=s>ab</span>cd</p>");
  EXPECT_EQ(document.Boxes(), "p#p(span#s(::first-letter('a') 'b') 'cd')");
  Element& s = document.ById(u"s");
  bindings::ExceptionState exception_state(v8::Isolate::GetCurrent());
  s.RemoveChild(s.FirstChild(), exception_state);
  document.Update();
  EXPECT_EQ(document.InBody(), "p#p(span#s 'cd')");
  EXPECT_FALSE(document.ById(u"p").GetPseudoElement(kPseudoIdFirstLetter));
  document.SetStyle(u"p", u"color: blue");
  EXPECT_EQ(document.Boxes(), "p#p(span#s ::first-letter('c') 'd')");
}

TEST(BoxTreeTest, FirstLetterOfInnermostBlock) {
  const BoxedDocument document(
      u"<style>div::first-letter, p::first-letter { color: red }</style>"
      u"<body><div id=d><p id=p>abc</p></div>");
  EXPECT_EQ(document.Boxes(), "div#d(p#p(::first-letter('a') 'bc'))");
  EXPECT_FALSE(document.ById(u"d").GetPseudoElement(kPseudoIdFirstLetter));
}

TEST(BoxTreeTest, FirstLetterInInline) {
  const BoxedDocument document(
      u"<style>p::first-letter { color: red }</style>"
      u"<body><p id=p><span id=s>\u201Cab</span>c</p>");
  EXPECT_EQ(document.Boxes(), "p#p(span#s(::first-letter('\u201Ca') 'b') 'c')");
  // The style of the pseudo-element inherits from the box around its text.
  const PseudoElement& first_letter =
      *document.ById(u"p").GetPseudoElement(kPseudoIdFirstLetter);
  EXPECT_EQ(first_letter.GetLayoutObject()->Parent(),
            document.ById(u"s").GetLayoutObject());
}

// A marker is no text of the item's first line, neither its own nor that of a
// list item in it.
TEST(BoxTreeTest, FirstLetterOfListItem) {
  const struct {
    std::u16string_view markup;
    std::string_view boxes;
  } kCases[] = {
      {u"<ol><li>item</ol>",
       "ol(li(::marker('1. ') ::first-letter('i') 'tem'))"},
      {u"<ol class=inside><li>item</ol>",
       "ol(li(::marker('1. ') ::first-letter('i') 'tem'))"},
      {u"<ol class=inside><li><p>item</p></ol>",
       "ol(li(*(::marker('1. ')) p(::first-letter('i') 'tem')))"},
      {u"<ol class=inside><li></ol>", "ol(li(::marker('1. ')))"},
      {u"<ol class=inside><li><span>item</span></ol>",
       "ol(li(::marker('1. ') span(::marker('m ') ::first-letter('i') "
       "'tem')))"},
  };
  for (const auto& test : kCases) {
    SCOPED_TRACE(base::UTF16ToUTF8(test.markup));
    const BoxedDocument document(base::StrCat(
        {u"<style>li::first-letter { color: red }"
         u".inside { list-style-position: inside }"
         u"span { display: inline list-item; list-style-type: 'm ' }</style>"
         u"<body>",
         test.markup}));
    EXPECT_EQ(document.Boxes(), test.boxes);
  }
}

TEST(BoxTreeTest, FloatingFirstLetter) {
  const BoxedDocument document(
      u"<style>p::first-letter { float: left }</style>"
      u"<body><p id=p>This</p>");
  EXPECT_EQ(document.Boxes(), "p#p(::first-letter('T') 'his')");
  const LayoutObject& box = *document.ById(u"p")
                                 .GetPseudoElement(kPseudoIdFirstLetter)
                                 ->GetLayoutObject();
  EXPECT_TRUE(box.IsLayoutBlockFlow());
  EXPECT_TRUE(box.IsFloating());
}

TEST(BoxTreeTest, FirstLetterOfGeneratedContent) {
  const BoxedDocument document(
      u"<style>p::first-letter { color: red } p::before { content: 'ab' }"
      u"#b::before { content: open-quote 'x' }</style>"
      u"<body><p id=a>1</p><p id=b>2</p>");
  EXPECT_EQ(document.Boxes(),
            "p#a(::before(::first-letter('a') 'b') '1') "
            "p#b(::before(*(::first-letter('\u201c') '') 'x') '2')");
}

// Generated text that loses its letter to a text before it stays without it, as
// in Chrome: only a node's text comes back whole.
TEST(BoxTreeTest, FirstLetterBeforeGeneratedContent) {
  const BoxedDocument document(
      u"<style>p::first-letter { color: red } p::after { content: 'ab' }"
      u"</style><body><p id=p></p><p id=q>x</p>");
  EXPECT_EQ(document.Boxes(),
            "p#p(::after(::first-letter('a') 'b')) "
            "p#q(::first-letter('x') '' ::after('ab'))");
  Element& p = document.ById(u"p");
  Element& q = document.ById(u"q");
  bindings::ExceptionState exception_state(v8::Isolate::GetCurrent());
  p.AppendChild(q.FirstChild(), exception_state);
  document.Update();
  EXPECT_EQ(document.InBody(),
            "p#p(::first-letter('x') '' ::after('b')) "
            "p#q(::after(::first-letter('a') 'b'))");
}

// A counter gives no first letter, and does not end the search for it, as in
// Chrome 157.
TEST(BoxTreeTest, FirstLetterAfterCounter) {
  const BoxedDocument document(
      u"<style>p::first-letter { color: red } #d { counter-reset: n 1 }"
      u"#a::before, #b::before { content: counter(n) }"
      u"#c::before { content: counter(n) 'xy' }"
      u"#e::before { content: '(' counter(n) }</style>"
      u"<body><div id=d><p id=a></p><p id=b>xy</p><p id=c></p><p id=e>xy</p>"
      u"</div>");
  EXPECT_EQ(document.Boxes(),
            "div#d(p#a(::before('1')) "
            "p#b(::before('1') ::first-letter('x') 'y') "
            "p#c(::before('1' ::first-letter('x') 'y')) "
            "p#e(::before(::first-letter('(') '' '1') 'xy'))");
  // The counters still count.
  document.SetStyle(u"d", u"counter-reset: n 23");
  EXPECT_EQ(document.Boxes(),
            "div#d(p#a(::before('23')) "
            "p#b(::before('23') ::first-letter('x') 'y') "
            "p#c(::before('23' ::first-letter('x') 'y')) "
            "p#e(::before(::first-letter('(') '' '23') 'xy'))");
}

TEST(BoxTreeTest, FirstLetterOfQuotesInStyleContainment) {
  const BoxedDocument document(
      u"<style>p::first-letter { color: red }"
      u"p::before { content: open-quote 'x' }</style>"
      u"<body><p id=a></p><p id=b></p>");
  EXPECT_EQ(document.Boxes(),
            "p#a(::before(*(::first-letter('\u201c') '') 'x')) "
            "p#b(::before(*(::first-letter('\u2018') '') 'x'))");
  document.SetStyle(u"a", u"contain: style");
  EXPECT_EQ(document.Boxes(),
            "p#a(::before(*(::first-letter('\u201c') '') 'x')) "
            "p#b(::before(*(::first-letter('\u201c') '') 'x'))");
}

// Blink sizes an initial letter by its ink, which reads of the layout report.
TEST(BoxTreeTest, StandInLayoutOfInitialLetter) {
  const struct {
    std::u16string_view declarations;
    bool is_stand_in;
  } kCases[] = {
      {u"color: red", false},
      {u"float: left", false},
      {u"initial-letter: 2", true},
      {u"float: left; initial-letter: 2", true},
  };
  for (const auto& test : kCases) {
    SCOPED_TRACE(base::UTF16ToUTF8(test.declarations));
    const EditingDocument document(
        base::StrCat({u"<style>p::first-letter { ", test.declarations,
                      u" }</style><p id=p>abc</p>"}));
    EXPECT_EQ(document.ById(u"p").GetLayoutObject()->View()->HasStandInLayout(),
              test.is_stand_in);
  }
}

// Content that is not laid out.

TEST(BoxTreeTest, HiddenContent) {
  const BoxedDocument document(u"<body><div id=a>x<b>y</b></div><i id=i>z</i>");
  EXPECT_EQ(document.Boxes(), "div#a('x' b('y')) *(i#i('z'))");
  document.SetStyle(u"a", u"content-visibility: hidden");
  EXPECT_EQ(document.Boxes(), "div#a *(i#i('z'))");
  document.SetStyle(u"a", u"");
  EXPECT_EQ(document.Boxes(), "div#a('x' b('y')) *(i#i('z'))");
  // An inline box has no size to contain.
  document.SetStyle(u"i", u"content-visibility: hidden");
  EXPECT_EQ(document.Boxes(), "div#a('x' b('y')) *(i#i('z'))");
}

TEST(BoxTreeTest, HiddenContentOfTables) {
  const BoxedDocument document(
      u"<body><div id=t style=\"display: table\">"
      u"<div id=c style=\"display: table-caption\">1</div>"
      u"<div id=r style=\"display: table-row\">"
      u"<div id=d style=\"display: table-cell\">2</div></div></div>");
  const std::string boxes = document.Boxes();
  for (const std::u16string_view id : {u"t", u"c", u"r"}) {
    const std::u16string style = *document.ById(id).FindAttribute(u"style");
    document.SetStyle(id,
                      base::StrCat({style, u"; content-visibility: hidden"}));
    EXPECT_EQ(document.Boxes(), boxes);
    document.SetStyle(id, style);
  }
  document.SetStyle(u"d", u"display: table-cell; content-visibility: hidden");
  EXPECT_EQ(document.Boxes(), "div#t(div#c('1') *(div#r(div#d)))");
}

TEST(BoxTreeTest, HiddenShadowTree) {
  const BoxedDocument document(
      u"<body><div id=host><template shadowrootmode=open>"
      u"<p id=p><slot></slot></p></template><i id=i>1</i></div>");
  EXPECT_EQ(document.Boxes(), "div#host(p#p(i#i('1')))");
  document.SetStyle(u"host", u"content-visibility: hidden");
  EXPECT_EQ(document.Boxes(), "div#host");
  EXPECT_FALSE(document.ById(u"i").GetLayoutObject());
  document.SetStyle(u"host", u"");
  EXPECT_EQ(document.Boxes(), "div#host(p#p(i#i('1')))");
}

TEST(BoxTreeTest, Details) {
  const BoxedDocument document(
      u"<body><details id=d><summary>s</summary>x<b>y</b></details>");
  EXPECT_EQ(document.Boxes(),
            "details#d(summary(::marker('\u25b8 ') 's') slot)");
  document.ById(u"d").SetAttributeWithoutValidation(u"open", u"");
  EXPECT_EQ(document.Boxes(),
            "details#d(summary(::marker('\u25be ') 's') slot('x' b('y')))");
  document.ById(u"d").RemoveAttribute(u"open");
  EXPECT_EQ(document.Boxes(),
            "details#d(summary(::marker('\u25b8 ') 's') slot)");
}

// Without a summary of its own a <details> shows one of the user agent's.
TEST(BoxTreeTest, DetailsWithoutSummary) {
  const BoxedDocument document(u"<body><details id=d open>x<p>y</p></details>");
  constexpr std::string_view kWithout =
      "details#d(summary(::marker('\u25be ') 'Details') slot(*('x') p('y')))";
  EXPECT_EQ(document.Boxes(), kWithout);
  Element& details = document.ById(u"d");
  Element& summary = *HTMLElement::Create(*document, u"summary");
  details.ParserAppendChild(&summary);
  summary.ParserAppendChild((*document).CreateTextNode(u"s"));
  EXPECT_EQ(document.Boxes(),
            "details#d(summary(::marker('\u25be ') 's') slot(*('x') p('y')))");
  // A second one is content, and takes the place of the first once that goes.
  Element& second = *HTMLElement::Create(*document, u"summary");
  details.ParserAppendChild(&second);
  EXPECT_EQ(document.Boxes(),
            "details#d(summary(::marker('\u25be ') 's') slot(*('x') p('y') "
            "summary))");
  details.ParserRemoveChild(second);
  details.ParserRemoveChild(summary);
  EXPECT_EQ(document.Boxes(), kWithout);
  details.RemoveAttribute(u"open");
  EXPECT_EQ(document.Boxes(),
            "details#d(summary(::marker('\u25b8 ') 'Details') slot)");
}

TEST(BoxTreeTest, InHiddenContent) {
  const BoxedDocument document(
      u"<body><div id=a><b id=b><i id=i>x</i></b></div>"
      u"<details><u id=u>x</u></details>");
  document.Update();
  EXPECT_FALSE(IsInHiddenContent(document.ById(u"i")));
  EXPECT_FALSE(IsInHiddenContent(document.ById(u"u")));

  for (const std::u16string_view column :
       {u"display: table-column", u"display: table-column-group"}) {
    document.SetStyle(u"a", column);
    document.Update();
    EXPECT_FALSE(IsInHiddenContent(document.ById(u"a")));
    EXPECT_TRUE(IsInHiddenContent(document.ById(u"i")));
  }

  document.SetStyle(u"a", u"content-visibility: hidden");
  document.Update();
  EXPECT_FALSE(IsInHiddenContent(document.ById(u"a")));
  EXPECT_TRUE(IsInHiddenContent(document.ById(u"b")));
  EXPECT_TRUE(IsInHiddenContent(document.ById(u"i")));

  // It hides its content too, as a closed <details> does.
  document.SetStyle(u"a", u"");
  document.ById(u"a").SetAttributeWithoutValidation(u"hidden", u"until-found");
  document.Update();
  EXPECT_TRUE(document.ById(u"a").GetLayoutObject());
  EXPECT_FALSE(document.ById(u"i").GetLayoutObject());
  EXPECT_FALSE(IsInHiddenContent(document.ById(u"i")));
}

// The viewport.

TEST(BoxTreeTest, OverflowOfBody) {
  const BoxedDocument document(u"<html id=html><body id=body>");
  document.Update();
  EXPECT_EQ((*document).ViewportDefiningElement(), &document.ById(u"body"));
  EXPECT_EQ(document.View().Style().OverflowY(), EOverflow::kAuto);

  document.SetStyle(u"body", u"overflow: hidden");
  document.Update();
  EXPECT_EQ(document.View().Style().OverflowY(), EOverflow::kHidden);
  EXPECT_FALSE(document.ById(u"body").GetLayoutObject()->IsScrollContainer());

  // The root element's comes first, and the body's is its own then.
  document.SetStyle(u"html", u"overflow: scroll");
  document.Update();
  EXPECT_EQ((*document).ViewportDefiningElement(), &document.ById(u"html"));
  EXPECT_EQ(document.View().Style().OverflowY(), EOverflow::kScroll);
  EXPECT_TRUE(document.ById(u"body").GetLayoutObject()->IsScrollContainer());

  document.SetStyle(u"html", u"contain: paint");
  document.Update();
  EXPECT_EQ((*document).ViewportDefiningElement(), &document.ById(u"html"));
  EXPECT_EQ(document.View().Style().OverflowY(), EOverflow::kAuto);
  EXPECT_TRUE(document.ById(u"body").GetLayoutObject()->IsScrollContainer());
}

// How the viewport scrolls is the root element's to say, not the body's.
TEST(BoxTreeTest, ScrollingOfViewport) {
  const BoxedDocument document(u"<html id=html><body id=body>");
  document.Update();
  document.SetStyle(u"body",
                    u"overscroll-behavior: contain; scroll-padding: 5px");
  document.Update();
  EXPECT_EQ(document.View().Style().OverscrollBehaviorX(),
            EOverscrollBehavior::kAuto);
  EXPECT_TRUE(document.View().Style().ScrollPaddingTop().IsAuto());

  document.SetStyle(u"html",
                    u"overscroll-behavior: auto none;"
                    u"scroll-padding: 1px 2% 3px 4px");
  document.Update();
  EXPECT_EQ(document.View().Style().OverscrollBehaviorX(),
            EOverscrollBehavior::kAuto);
  EXPECT_EQ(document.View().Style().OverscrollBehaviorY(),
            EOverscrollBehavior::kNone);
  EXPECT_TRUE(document.View().Style().ScrollPaddingTop() == Length::Fixed(1));
  EXPECT_TRUE(document.View().Style().ScrollPaddingRight() ==
              Length::Percent(2));
  EXPECT_TRUE(document.View().Style().ScrollPaddingBottom() ==
              Length::Fixed(3));
  EXPECT_TRUE(document.View().Style().ScrollPaddingLeft() == Length::Fixed(4));

  document.SetStyle(u"html", u"");
  document.Update();
  EXPECT_EQ(document.View().Style().OverscrollBehaviorY(),
            EOverscrollBehavior::kAuto);
  EXPECT_TRUE(document.View().Style().ScrollPaddingTop().IsAuto());
}

// LayoutReplaced::RespectsCSSOverflow(): the boxes of these elements take the
// `overflow` that html.css and svg.css give them, and those of the others no
// `overflow` at all.
TEST(BoxTreeTest, ReplacedElementsThatRespectOverflow) {
  const BoxedDocument document(
      u"<!DOCTYPE html><body>"
      u"<img id=img><video id=video></video><canvas id=canvas></canvas>"
      u"<embed id=embed type=text/plain><svg id=svg></svg>"
      u"<audio id=audio controls style='overflow: hidden'></audio>"
      u"<input id=input type=image style='overflow: hidden'>"
      u"<img id=gutter style='overflow: hidden; scrollbar-gutter: stable'>"
      u"<input id=input_gutter type=image"
      u" style='overflow: hidden; scrollbar-gutter: stable'>");
  document.Update();
  const auto box = [&](std::u16string_view id) -> const LayoutBox& {
    const LayoutObject* const object = document.ById(id).GetLayoutObject();
    CHECK(object && object->IsLayoutReplaced());
    return To<LayoutBox>(*object);
  };
  for (const std::u16string_view id :
       {u"img", u"video", u"canvas", u"embed", u"svg"}) {
    SCOPED_TRACE(id);
    EXPECT_TRUE(box(id).RespectsCSSOverflow());
    EXPECT_FALSE(box(id).IsScrollContainer());
    EXPECT_TRUE(box(id).HasNonVisibleOverflow());
    EXPECT_EQ(box(id).GetOverflowClipAxes(), kOverflowClipBothAxis);
    EXPECT_TRUE(box(id).ShouldApplyOverflowClipMargin());
  }
  for (const std::u16string_view id : {u"audio", u"input"}) {
    SCOPED_TRACE(id);
    EXPECT_FALSE(box(id).RespectsCSSOverflow());
    EXPECT_FALSE(box(id).HasNonVisibleOverflow());
    EXPECT_EQ(box(id).GetOverflowClipAxes(), kNoOverflowClip);
  }

  // HasScrollbarGutters(): a box that respects it keeps room for a scrollbar
  // that it never shows.
  EXPECT_EQ(box(u"gutter").ComputeScrollbars().right, LayoutUnit(15));
  EXPECT_EQ(box(u"input_gutter").ComputeScrollbars().right, LayoutUnit());
}

TEST(BoxTreeTest, WritingModeOfBody) {
  const BoxedDocument document(
      u"<html id=html><body id=body style='writing-mode: vertical-rl; "
      u"direction: rtl'>");
  document.Update();
  const Element& root = document.ById(u"html");
  EXPECT_FALSE(root.GetLayoutObject()->Style().IsHorizontalWritingMode());
  EXPECT_EQ(root.GetLayoutObject()->Style().Direction(), TextDirection::kRtl);
  EXPECT_FALSE(document.View().Style().IsHorizontalWritingMode());
  // What getComputedStyle() gives is the element's own.
  EXPECT_TRUE(root.GetComputedStyle()->IsHorizontalWritingMode());

  document.SetStyle(u"body", u"");
  document.Update();
  EXPECT_TRUE(root.GetLayoutObject()->Style().IsHorizontalWritingMode());
  EXPECT_TRUE(document.View().Style().IsHorizontalWritingMode());
}

TEST(BoxTreeTest, WritingModeOfBodyInContainer) {
  const BoxedDocument document(
      u"<html id=html><body id=body style='writing-mode: vertical-rl'>");
  const auto is_vertical = [&document] {
    document.Update();
    return !document.ById(u"html")
                .GetLayoutObject()
                ->Style()
                .IsHorizontalWritingMode();
  };
  EXPECT_TRUE(is_vertical());
  // A root or a body that becomes a container leaves the root the writing mode
  // until it gets another style.
  for (const std::u16string_view id : {u"html", u"body"}) {
    document.SetStyle(id, id == u"html" ? u"container-type: size"
                                        : u"container-type: size; "
                                          u"writing-mode: vertical-rl");
    EXPECT_TRUE(is_vertical());
    document.SetClass(u"body", u"d");
    EXPECT_TRUE(is_vertical());
    document.SetStyle(u"html", id == u"html"
                                   ? u"container-type: size; color: red"
                                   : u"color: red");
    EXPECT_FALSE(is_vertical());
    document.SetStyle(u"html", u"");
    document.SetStyle(u"body", u"writing-mode: vertical-rl");
    EXPECT_TRUE(is_vertical());
  }
  // One that is a container as the body changes has never had it.
  document.SetStyle(u"body", u"");
  EXPECT_FALSE(is_vertical());
  document.SetStyle(u"html", u"container-type: size");
  document.SetStyle(u"body", u"writing-mode: vertical-rl");
  EXPECT_FALSE(is_vertical());
}

// Layout.

TEST(BoxTreeTest, LaysOutBlocks) {
  const BoxedDocument document(
      u"<!DOCTYPE html><html id=html><body id=body>"
      u"<div id=a style='height: 20px; margin: 10px 5%'></div>"
      u"<div id=b style='height: 50%; width: 30px'></div>");
  EXPECT_EQ(document.Place(u"html"), "800x40@0,0");
  EXPECT_EQ(document.Place(u"body"), "784x20@8,10");
  EXPECT_EQ(document.Place(u"a"), "705.625x20@39.1875,0");
  EXPECT_EQ(document.Place(u"b"), "30x0@0,30");
}

// Blink's ColumnLayoutAlgorithmTest.EmptyEditable and EmptyEditableWithFloat,
// without their multicol containers.
TEST(BoxTreeTest, EmptyEditingHosts) {
  const BoxedDocument document(
      u"<!DOCTYPE html><body style='margin: 0; font: 10px/20px sans-serif'>"
      u"<div id=plain></div><div id=host contenteditable></div>"
      u"<div id=inline contenteditable><b></b></div>"
      u"<div id=flex contenteditable style='display: flex'></div>"
      u"<div id=float contenteditable>"
      u"<i style='float: right; width: 50px; height: 50px'></i></div>");
  // A document that no window shows has nothing editable.
  const ShowingWindow window(*document);
  EXPECT_EQ(document.Place(u"plain"), "800x0@0,0");
  EXPECT_EQ(document.Place(u"host"), "800x20@0,0");
  EXPECT_EQ(document.Place(u"inline"), "800x20@0,20");
  EXPECT_EQ(document.Place(u"flex"), "800x20@0,40");
  EXPECT_EQ(document.Place(u"float"), "800x20@0,60");
}

TEST(BoxTreeTest, LaysOutWhatChanged) {
  const BoxedDocument document(
      u"<!DOCTYPE html><body style='margin: 0'>"
      u"<div id=a style='height: 20px'></div>"
      u"<div id=b style='height: 10px'></div>");
  EXPECT_EQ(document.Place(u"b"), "800x10@0,20");
  document.SetStyle(u"a", u"height: 50px");
  document.Update();
  EXPECT_TRUE(document.View().NeedsLayout());
  EXPECT_EQ(document.Place(u"b"), "800x10@0,50");
  EXPECT_FALSE(document.View().NeedsLayout());
  // What is for paint alone asks for no layout.
  document.SetStyle(u"a",
                    u"height: 50px; color: red; background-color: blue; "
                    u"border-color: green; box-shadow: 1px 1px");
  document.Update();
  EXPECT_FALSE(document.View().NeedsLayout());
  document.Remove(u"a");
  EXPECT_EQ(document.Place(u"b"), "800x10@0,0");
}

// Containers.

TEST(BoxTreeTest, SizeOfContainer) {
  const BoxedDocument document(
      u"<!DOCTYPE html><style>"
      u"@container (width > 100px) { #e { width: 10px } }"
      u"@container (height = 50px) { #e { height: 20px } }</style>"
      u"<div id=c style='container-type: size; width: 200px; height: 50px'>"
      u"<div id=e></div></div>");
  EXPECT_EQ(document.Place(u"e"), "10x20@0,0");
  EXPECT_FALSE(document.View().NeedsLayout());
  // Another size leaves the boxes as they are.
  const LayoutObject* const box = document.ById(u"e").GetLayoutObject();
  document.SetStyle(u"c", u"container-type: size; width: 90px; height: 50px");
  EXPECT_EQ(document.Place(u"e"), "90x20@0,0");
  EXPECT_EQ(document.ById(u"e").GetLayoutObject(), box);
  // One axis alone.
  document.SetStyle(u"c",
                    u"container-type: inline-size; width: 200px; height: 50px");
  EXPECT_EQ(document.Place(u"e"), "10x0@0,0");
  document.SetStyle(u"c", u"width: 200px; height: 50px");
  EXPECT_EQ(document.Place(u"e"), "200x0@0,0");
}

TEST(BoxTreeTest, SizeOfContainerWithoutBox) {
  const BoxedDocument document(
      u"<!DOCTYPE html><style>"
      u"@container (width > 100px) { #e { width: 10px } }</style>"
      u"<div id=c style='container-type: size; width: 200px'>"
      u"<div id=e style='height: 1px'></div></div>");
  EXPECT_EQ(document.Place(u"e"), "10x1@0,0");
  document.SetStyle(u"c", u"container-type: size; display: contents");
  EXPECT_EQ(document.Place(u"e"), "784x1@0,0");
  // A block in an inline box has no size yet.
  document.SetStyle(u"c", u"container-type: size; display: inline");
  document.Place(u"e");
  EXPECT_TRUE(document.ById(u"e").GetLayoutObject()->Style().Width().IsAuto());
  document.SetStyle(u"c", u"container-type: size; width: 101px");
  EXPECT_EQ(document.Place(u"e"), "10x1@0,0");
}

TEST(BoxTreeTest, BoxesOfContainerQuery) {
  const BoxedDocument document(
      u"<!DOCTYPE html><style>"
      u"@container (width > 100px) { .a { display: none } "
      u".b { display: contents } #c::after { content: 'x' } }</style>"
      u"<body><div id=c style='container-type: inline-size; width: 200px'>"
      u"<i class=a>1</i><i class=b><b>2</b></i></div>");
  EXPECT_EQ(document.Place(u"c").substr(0, 4), "200x");
  EXPECT_EQ(Describe(*document.ById(u"c").GetLayoutObject()),
            "div#c(b('2') ::after('x'))");
  document.SetStyle(u"c", u"container-type: inline-size; width: 100px");
  EXPECT_EQ(document.Place(u"c").substr(0, 4), "100x");
  EXPECT_EQ(Describe(*document.ById(u"c").GetLayoutObject()),
            "div#c(i('1') i(b('2')))");
}

TEST(BoxTreeTest, ContainersInContainer) {
  const BoxedDocument document(
      u"<!DOCTYPE html><style>"
      u"@container (width > 100px) { #i { width: 50px } }"
      u"@container (width = 50px) { #e { height: 10px } }</style>"
      u"<div id=o style='container-type: inline-size; width: 200px'>"
      u"<div id=i style='container-type: inline-size'><div id=e></div>"
      u"<div id=u style='width: 10cqw; height: 1px'></div></div></div>");
  EXPECT_EQ(document.Place(u"e"), "50x10@0,0");
  EXPECT_EQ(document.Place(u"u"), "5x1@0,10");
  document.SetStyle(u"o", u"container-type: inline-size; width: 80px");
  EXPECT_EQ(document.Place(u"e"), "80x0@0,0");
  EXPECT_EQ(document.Place(u"u"), "8x1@0,0");
}

// Another size of a container makes no new styles where its queries come to the
// same, which containers in containers would each do again.
TEST(BoxTreeTest, SizesOfContainerWithSameResults) {
  const BoxedDocument document(
      u"<!DOCTYPE html><style>body { margin: 0 }"
      u"@container (width > 100px) { #e { height: 1px } }"
      u"@container (height > 100px) { #e { height: 2px } }</style>"
      u"<div style='container-type: size; height: 50px'><div id=e></div>"
      u"</div>");
  // The view gives the container another size, and no element another style.
  const auto style_at = [&](int width) {
    document.Place(u"e", width);
    return base::WrapRefCounted(document.ById(u"e").BoxStyle());
  };
  const auto wide = style_at(200);
  EXPECT_EQ(document.Place(u"e", 200), "200x1@0,0");
  EXPECT_EQ(style_at(150), wide);
  const auto narrow = style_at(90);
  EXPECT_EQ(document.Place(u"e", 90), "90x0@0,0");
  EXPECT_NE(narrow, wide);
  EXPECT_EQ(style_at(80), narrow);
  // A unit goes by any size.
  document.SetStyle(u"e", u"height: 10cqw");
  const auto with_unit = style_at(90);
  EXPECT_EQ(document.Place(u"e", 90), "90x9@0,0");
  EXPECT_NE(style_at(80), with_unit);
  EXPECT_EQ(document.Place(u"e", 80), "80x8@0,0");
}

// A box that cannot contain its size has none for what is in it, once something
// there needs a new style, or layout comes to a table or a part of one.
TEST(BoxTreeTest, SizeOfContainerThatCannotContainIt) {
  const BoxedDocument document(
      u"<!DOCTYPE html><style>#e { top: 3px }"
      u"@container (width > 100px) { #e { top: 1px } }"
      u"@container (width <= 100px) { #e { top: 2px } }"
      u".inside #e { left: 1px } .beside #o { left: 1px }</style>"
      u"<section id=r><div id=o style='width: 200px'>"
      u"<div id=c style='container-type: inline-size'><p><b id=e></b></p></div>"
      u"</div></section>");
  const auto expect = [&](std::string_view before, std::string_view after) {
    document.Update();
    EXPECT_EQ(ValuesOf(document.StyleOf(u"e"), before), before);
    document.Place(u"o");
    EXPECT_EQ(ValuesOf(document.StyleOf(u"e"), after), after);
  };
  constexpr std::u16string_view kContainer = u"container-type: inline-size; ";
  for (const std::u16string_view display :
       {u"inline", u"table", u"table-cell", u"table-row"}) {
    SCOPED_TRACE(base::UTF16ToUTF8(display));
    const std::u16string style =
        base::StrCat({kContainer, u"display: ", display});
    const std::string_view kept =
        display == u"inline" ? "top: 1px" : "top: 3px";
    const auto start = [&] {
      document.SetStyle(u"c", kContainer);
      document.Place(u"o");
      expect("top: 1px", "top: 1px");
    };
    start();
    document.SetStyle(u"c", style);
    expect("top: 1px", kept);
    document.SetStyle(u"e", u"left: 1px");
    expect(kept, kept);

    start();
    document.SetStyle(u"c", style);
    document.SetStyle(u"e", u"");
    expect("top: 3px", "top: 3px");

    start();
    document.SetStyle(u"c", base::StrCat({style, u"; color: red"}));
    expect("top: 3px", "top: 3px");

    // A class around the container, for a rule about what is in it or not.
    start();
    document.SetStyle(u"c", style);
    document.SetClass(u"r", u"inside");
    expect("top: 3px", "top: 3px");
    document.SetClass(u"r", u"");
    start();
    document.SetStyle(u"c", style);
    document.SetClass(u"r", u"beside");
    expect("top: 1px", kept);
    document.SetClass(u"r", u"");
  }
}

// What `content-visibility` hides has no boxes, but a container in it keeps its
// size while it could have a box.
TEST(BoxTreeTest, SizeOfContainerInHiddenContent) {
  const BoxedDocument document(
      u"<!DOCTYPE html><style>"
      u"@container (width > 100px) { #e { color: red } }"
      u"#c { container-type: inline-size; width: 200px }</style><div id=o>"
      u"<div id=c><p id=e style='font-size: 10cqw'></p></div></div>");
  const auto expect = [&](std::string_view style) {
    EXPECT_EQ(ValuesOf(document.StyleOf(u"e"), style), style);
  };
  document.Place(u"e");
  expect("font-size: 20px; color: rgb(255, 0, 0)");
  document.SetStyle(u"o", u"content-visibility: hidden");
  document.Update();
  EXPECT_FALSE(document.ById(u"c").GetLayoutObject());
  expect("font-size: 20px; color: rgb(255, 0, 0)");
  for (const std::u16string_view display : {u"none", u"contents"}) {
    document.SetStyle(u"c", base::StrCat({u"display: ", display}));
    document.Update();
    expect("font-size: 80px; color: rgb(0, 0, 0)");
    document.SetStyle(u"c", u"");
    document.Update();
    expect("font-size: 20px; color: rgb(255, 0, 0)");
  }
  // One that gets another size comes back with that.
  document.SetStyle(u"c", u"width: 90px");
  document.SetStyle(u"o", u"");
  document.Place(u"e");
  expect("font-size: 9px; color: rgb(0, 0, 0)");
  // It loses the size with the box that hides it.
  document.SetStyle(u"o", u"content-visibility: hidden");
  document.Update();
  document.SetStyle(u"o", u"content-visibility: hidden; display: none");
  document.Update();
  expect("font-size: 80px; color: rgb(0, 0, 0)");
}

// A container forgets the queries of a style sheet that is gone.
TEST(BoxTreeTest, SizeOfContainerInReplacedStyleSheets) {
  const BoxedDocument document(
      u"<!DOCTYPE html><style id=s></style>"
      u"<div id=o style='container-type: inline-size; width: 200px'>"
      u"<div id=e></div></div>");
  for (const std::u16string_view width : {u"100px", u"110px", u"120px"}) {
    document.ById(u"s").SetTextContent(base::StrCat(
        {u"@container (width > ", width, u") { #e { height: 10cqw } }"}));
    EXPECT_EQ(document.Place(u"e"), "200x20@0,0");
    const ContainerSize& size = *document.ById(u"o").GetContainerSize();
    EXPECT_EQ(size.results.size(), 1u);
    EXPECT_TRUE(size.is_referenced_by_unit);
  }
  document.ById(u"s").SetTextContent(
      u"@container (width > 130px) { #e { height: 7px } }");
  EXPECT_EQ(document.Place(u"e"), "200x7@0,0");
  EXPECT_FALSE(document.ById(u"o").GetContainerSize()->is_referenced_by_unit);
}

// The boxes of some pseudo-elements stand beside that of their element, whose
// size so tells them nothing, but not those of the root element.
TEST(BoxTreeTest, SizeContainersOfPseudoElements) {
  const BoxedDocument document(
      u"<!DOCTYPE html><html id=r><style>"
      u"html, div { container-type: inline-size; color: black }"
      u"html { --a: 0 } #o { width: 400px } #i { width: 200px; --a: 1 }"
      u"::before, ::scroll-marker-group, ::scroll-button(left)"
      u"{ font-size: 10cqw }"
      u"@container (width > 300px) {"
      u"::before, ::scroll-marker-group, ::scroll-button(left)"
      u"{ color: red } }"
      u"@container style(--a: 1) {"
      u"::before, ::scroll-marker-group, ::scroll-button(left)"
      u"{ line-height: 7px } }"
      u"</style><div id=o><div id=i></div></div>");
  document.Place(u"i");
  const auto expect = [](const ComputedStyle& style, std::string_view values) {
    EXPECT_EQ(ValuesOf(style, values), values);
  };
  expect(document.StyleOf(u"i", kPseudoIdBefore),
         "font-size: 20px; color: rgb(0, 0, 0); line-height: 7px");
  // A query of style() asks the element itself all the same.
  constexpr std::string_view kBesideIt =
      "font-size: 40px; color: rgb(255, 0, 0); line-height: 7px";
  expect(document.StyleOf(u"i", kPseudoIdScrollMarkerGroup), kBesideIt);
  expect(document.StyleOf(u"i", kPseudoIdScrollButton, u"left"), kBesideIt);
  constexpr std::string_view kInRoot =
      "font-size: 80px; color: rgb(255, 0, 0); line-height: normal";
  expect(document.StyleOf(u"r", kPseudoIdBefore), kInRoot);
  expect(document.StyleOf(u"r", kPseudoIdScrollMarkerGroup), kInRoot);
  expect(document.StyleOf(u"r", kPseudoIdScrollButton, u"left"), kInRoot);
}

// An element between the container and the unit keeps its style.
TEST(BoxTreeTest, NewContainerFarAboveAUnit) {
  const BoxedDocument document(
      u"<!DOCTYPE html><style>.c { container-type: inline-size }</style>"
      u"<div class=c style='width: 200px'><div id=i style='width: 100px'>"
      u"<div><div id=e style='width: 50cqw; height: 1px'></div></div></div>"
      u"</div>");
  EXPECT_EQ(document.Place(u"e"), "100x1@0,0");
  document.SetClass(u"i", u"c");
  EXPECT_EQ(document.Place(u"e"), "50x1@0,0");
  document.SetClass(u"i", u"");
  EXPECT_EQ(document.Place(u"e"), "100x1@0,0");
}

// Positioned boxes and the top layer.

class TopLayerDocument : public BoxedDocument {
 public:
  using BoxedDocument::BoxedDocument;

  // The boxes in the view, beside that of the root element.
  std::string TopLayer() const {
    Update();
    const std::string boxes = InView();
    (**this).DocumentElement()->SetNeedsNewBoxes();
    Update();
    EXPECT_EQ(boxes, InView());
    return boxes;
  }
  // What showModal() and close() do to the boxes. They themselves need a window
  // with a context.
  void ShowModal(std::u16string_view id) const {
    auto& dialog = static_cast<HTMLDialogElement&>(ById(id));
    dialog.SetAttributeWithoutValidation(u"open", std::u16string());
    dialog.SetIsModal(true);
  }
  void Close(std::u16string_view id) const {
    auto& dialog = static_cast<HTMLDialogElement&>(ById(id));
    dialog.RemoveAttribute(u"open");
    dialog.SetIsModal(false);
  }

 private:
  std::string InView() const {
    std::string boxes;
    for (const LayoutObject* child = View().FirstChild(); child;
         child = child->NextSibling()) {
      if (child->GetNode() == (**this).DocumentElement()) {
        continue;
      }
      boxes += (boxes.empty() ? "" : " ") + Describe(*child);
    }
    return boxes;
  }
};

TEST(BoxTreeTest, PositionedBoxes) {
  const BoxedDocument document(
      u"<!DOCTYPE html><body style='margin: 0'>"
      u"<div id=r style='position: relative; height: 100px; width: 50px'>"
      u"<div id=a style='position: absolute; inset: 10%'></div></div>"
      u"<div id=f style='position: fixed; bottom: 0; height: 25%'></div>");
  EXPECT_EQ(document.Place(u"a"), "40x80@5,10");
  EXPECT_EQ(document.Place(u"f"), "0x150@0,450");
  document.SetStyle(u"a", u"position: absolute; inset: 20%");
  document.Update();
  EXPECT_TRUE(document.View().NeedsLayout());
  EXPECT_EQ(document.Place(u"a"), "30x60@10,20");
  document.SetStyle(u"r", u"height: 100px; width: 50px");
  EXPECT_EQ(document.Place(u"a"), "480x360@160,120");
  document.Remove(u"a");
  EXPECT_EQ(document.Place(u"r"), "50x100@0,0");
}

// LayoutObject::ComputeIsFixedContainer() and ComputeIsAbsoluteContainer().
TEST(BoxTreeTest, StylesOfContainers) {
  const BoxedDocument document(
      u"<!DOCTYPE html><body><div id=b></div><div>a<span id=i>b</span></div>");
  const auto contains = [&](std::u16string_view id) -> std::string_view {
    const LayoutObject& box = *document.ById(id).GetLayoutObject();
    if (box.CanContainFixedPositionObjects()) {
      return box.CanContainAbsolutePositionObjects() ? "both" : "fixed";
    }
    return box.CanContainAbsolutePositionObjects() ? "absolute" : "none";
  };
  const struct {
    std::u16string_view style;
    std::string_view block;
    std::string_view inline_box;
  } kCases[] = {
      {u"", "none", "none"},
      {u"opacity: 0.5", "none", "none"},
      {u"position: relative", "absolute", "absolute"},
      // Only a box is transformed or contained.
      {u"transform: translateX(0)", "both", "none"},
      {u"translate: 0", "both", "none"},
      {u"rotate: 0deg", "both", "none"},
      {u"scale: 1", "both", "none"},
      {u"offset-path: path('M 0 0 H 1')", "both", "none"},
      {u"offset-position: left", "both", "none"},
      {u"offset-position: normal", "none", "none"},
      {u"perspective: 1px", "both", "none"},
      {u"transform-style: preserve-3d", "both", "none"},
      {u"transform-style: preserve-3d; opacity: 0.5", "both", "none"},
      {u"contain: layout", "both", "none"},
      {u"contain: paint", "both", "none"},
      {u"contain: size", "none", "none"},
      {u"filter: blur(0)", "both", "both"},
      {u"backdrop-filter: blur(0)", "both", "both"},
      {u"will-change: transform", "both", "none"},
      {u"will-change: -webkit-transform", "both", "none"},
      {u"will-change: perspective", "both", "none"},
      {u"will-change: transform-style", "both", "none"},
      {u"will-change: translate", "both", "none"},
      {u"will-change: rotate", "both", "none"},
      {u"will-change: scale", "both", "none"},
      {u"will-change: offset", "both", "none"},
      {u"will-change: offset-path", "both", "none"},
      {u"will-change: offset-position", "both", "none"},
      {u"will-change: contain", "both", "none"},
      {u"will-change: top, filter", "both", "both"},
      {u"will-change: backdrop-filter", "both", "both"},
      {u"will-change: position", "absolute", "absolute"},
      {u"will-change: opacity, contents", "none", "none"},
  };
  for (const auto& test : kCases) {
    SCOPED_TRACE(test.style);
    document.SetStyle(u"b", test.style);
    document.SetStyle(u"i", test.style);
    document.Update();
    EXPECT_EQ(contains(u"b"), test.block);
    EXPECT_EQ(contains(u"i"), test.inline_box);
  }

  // A row is transformed, but not contained.
  document.SetStyle(u"b", u"display: table-row; will-change: contain");
  document.Update();
  EXPECT_EQ(contains(u"b"), "none");
  document.SetStyle(u"b", u"display: table-row; will-change: transform");
  document.Update();
  EXPECT_EQ(contains(u"b"), "both");
}

TEST(BoxTreeTest, RootElementAsContainer) {
  const BoxedDocument document(u"<!DOCTYPE html><body>");
  Element& root = *(*document).DocumentElement();
  const auto contains_fixed = [&](std::u16string_view style) {
    root.SetAttributeWithoutValidation(u"style", std::u16string(style));
    document.Update();
    return root.GetLayoutObject()->CanContainFixedPositionObjects();
  };
  EXPECT_FALSE(contains_fixed(u"filter: blur(1px)"));
  EXPECT_FALSE(contains_fixed(u"backdrop-filter: blur(1px)"));
  EXPECT_FALSE(contains_fixed(u"will-change: filter"));
  EXPECT_TRUE(contains_fixed(u"transform: rotate(1deg)"));
}

// The box between them has a position, but contains no fixed one.
TEST(BoxTreeTest, FixedBoxInTransformedBox) {
  const BoxedDocument document(
      u"<!DOCTYPE html><body style='margin: 0'><div id=t>"
      u"<div style='position: relative; height: 30px'><div id=f style='"
      u"position: fixed; right: 0; bottom: 0; width: 50%; height: 50%'>"
      u"</div></div></div>");
  const std::u16string size = u"width: 200px; height: 100px; margin: 10px; ";
  const auto place = [&](std::u16string_view style) {
    document.SetStyle(u"t", size + std::u16string(style));
    return document.Place(u"f");
  };
  constexpr std::string_view kInView = "400x300@400,300";
  constexpr std::string_view kInBox = "100x50@100,50";
  EXPECT_EQ(place(u""), kInView);
  EXPECT_EQ(place(u"transform: translateX(0)"), kInBox);
  EXPECT_EQ(document.ById(u"f").GetLayoutObject()->ContainingBlock(),
            document.ById(u"t").GetLayoutObject());
  EXPECT_EQ(place(u"will-change: position"), kInView);
  EXPECT_EQ(place(u"filter: blur(1px)"), kInBox);
  EXPECT_EQ(place(u"will-change: transform"), kInBox);
  EXPECT_EQ(place(u""), kInView);
}

// One that comes among the items of lines is laid out with them, and what is in
// it goes by its new size.
TEST(BoxTreeTest, PositionedBoxAmongLines) {
  const BoxedDocument document(
      u"<!DOCTYPE html><body style='margin: 0'><div id=p>"
      u"<div id=a style='position: absolute; width: 20px; height: 10%'>"
      u"<div id=c style='width: 50%; padding-left: 10%'></div>"
      u"<div id=r style='position: relative; left: 50%'></div>"
      u"<div id=q style='position: relative; right: 10px'></div>"
      u"<div id=k style='position: sticky; top: 10%'></div>"
      u"<span id=s style='display: none'></span></div></div>");
  EXPECT_EQ(document.Place(u"a"), "20x60@0,0");
  EXPECT_EQ(BoxUsedLengths(*document.ById(u"c").GetLayoutObject())
                .LengthOf(CssPropertyId::kWidth),
            10);
  EXPECT_EQ(BoxUsedLengths(*document.ById(u"c").GetLayoutObject())
                .LengthOf(CssPropertyId::kPaddingLeft),
            2);
  EXPECT_EQ(BoxUsedLengths(*document.ById(u"r").GetLayoutObject())
                .LengthOf(CssPropertyId::kLeft),
            10);
  const LayoutObject& box = *document.ById(u"a").GetLayoutObject();
  EXPECT_EQ(BoxUsedLengths(box).LengthOf(CssPropertyId::kWidth), 20);
  EXPECT_FALSE(BoxUsedLengths(box).IsKnownGap(CssPropertyId::kHeight));

  bindings::ExceptionState exception_state(v8::Isolate::GetCurrent());
  document.ById(u"p").InsertBefore((*document).CreateTextNode(u"x"), nullptr,
                                   exception_state);
  document.SetStyle(u"a", u"position: absolute; width: 40px; height: 10%");
  document.SetStyle(u"s", u"position: relative");
  EXPECT_EQ(document.Place(u"a"), "40x60@0,0");
  const LayoutObject& moved = *document.ById(u"a").GetLayoutObject();
  EXPECT_EQ(BoxUsedLengths(moved).LengthOf(CssPropertyId::kWidth), 40);
  EXPECT_FALSE(BoxUsedLengths(moved).IsKnownGap(CssPropertyId::kWidth));
  EXPECT_FALSE(BoxUsedLengths(moved).IsKnownGap(CssPropertyId::kHeight));
  const BoxUsedLengths inner(*document.ById(u"c").GetLayoutObject());
  EXPECT_EQ(inner.LengthOf(CssPropertyId::kWidth), 20);
  EXPECT_FALSE(inner.IsKnownGap(CssPropertyId::kWidth));
  EXPECT_EQ(inner.LengthOf(CssPropertyId::kPaddingLeft), 4);
  EXPECT_FALSE(inner.IsKnownGap(CssPropertyId::kPaddingLeft));
  const BoxUsedLengths relative(*document.ById(u"r").GetLayoutObject());
  EXPECT_EQ(relative.LengthOf(CssPropertyId::kLeft), 20);
  EXPECT_FALSE(relative.IsKnownGap(CssPropertyId::kLeft));
  const BoxUsedLengths by_pixels(*document.ById(u"q").GetLayoutObject());
  EXPECT_EQ(by_pixels.LengthOf(CssPropertyId::kLeft), -10);
  EXPECT_FALSE(by_pixels.IsKnownGap(CssPropertyId::kLeft));
  const BoxUsedLengths span(*document.ById(u"s").GetLayoutObject());
  EXPECT_FALSE(span.IsKnownGap(CssPropertyId::kWidth));
  EXPECT_FALSE(span.IsKnownGap(CssPropertyId::kLeft));
  // A sticky inset goes by the size of the view, which scrolls.
  EXPECT_EQ(BoxUsedLengths(*document.ById(u"k").GetLayoutObject())
                .LengthOf(CssPropertyId::kTop),
            60);
}

TEST(BoxTreeTest, AtomicInlineAmongLines) {
  const BoxedDocument document(
      u"<body style='margin: 0'><div id=p style='width: 200px'>"
      u"<div id=a style='display: inline-block; width: 50%; height: 30px;"
      u"overflow: hidden'><div id=c style='padding-left: 10%'></div>"
      u"<div id=k style='position: sticky; top: 10%'></div></div></div>");
  document.Place(u"p");
  const BoxUsedLengths inner(*document.ById(u"c").GetLayoutObject());
  EXPECT_EQ(inner.LengthOf(CssPropertyId::kPaddingLeft), 10);
  EXPECT_FALSE(inner.IsKnownGap(CssPropertyId::kPaddingLeft));
  const BoxUsedLengths sticky(*document.ById(u"k").GetLayoutObject());
  EXPECT_EQ(sticky.LengthOf(CssPropertyId::kTop), 3);
  EXPECT_FALSE(sticky.IsKnownGap(CssPropertyId::kTop));
  document.SetStyle(u"k", u"position: sticky; top: calc(10% + 10px)");
  document.Place(u"p");
  EXPECT_EQ(BoxUsedLengths(*document.ById(u"k").GetLayoutObject())
                .LengthOf(CssPropertyId::kTop),
            13);
  document.SetStyle(u"k", u"position: sticky; top: 0%");
  document.Place(u"p");
  EXPECT_EQ(BoxUsedLengths(*document.ById(u"k").GetLayoutObject())
                .LengthOf(CssPropertyId::kTop),
            0);
  EXPECT_FALSE(BoxUsedLengths(*document.ById(u"k").GetLayoutObject())
                   .IsKnownGap(CssPropertyId::kTop));
  document.SetStyle(u"k", u"position: sticky; top: calc(12px + 0%)");
  document.Place(u"p");
  EXPECT_EQ(BoxUsedLengths(*document.ById(u"k").GetLayoutObject())
                .LengthOf(CssPropertyId::kTop),
            12);
}

// A float among texts has its size from its line.
TEST(BoxTreeTest, FloatAmongLines) {
  const BoxedDocument document(
      u"<body style='margin: 0'><div id=p style='width: 200px'>text "
      u"<div id=a style='float: left; width: 25%; height: 20px'>"
      u"<div id=c style='width: 50%'></div></div></div>");
  EXPECT_EQ(document.Place(u"a"), "50x20@0,0");
  const BoxUsedLengths used(*document.ById(u"a").GetLayoutObject());
  EXPECT_EQ(used.LengthOf(CssPropertyId::kWidth), 50);
  EXPECT_FALSE(used.IsKnownGap(CssPropertyId::kWidth));
  const BoxUsedLengths inner(*document.ById(u"c").GetLayoutObject());
  EXPECT_EQ(inner.LengthOf(CssPropertyId::kWidth), 25);
  EXPECT_FALSE(inner.IsKnownGap(CssPropertyId::kWidth));
}

// Percentages go by the size that the lines give an inline box.
TEST(BoxTreeTest, PositionedBoxInInlineBox) {
  const BoxedDocument document(
      u"<body style='margin: 0'><div style='width: 200px; font-size: 0'>"
      u"<span id=s style='position: relative'>"
      u"<i style='display: inline-block; width: 30px; height: 10px'></i>"
      u"<div id=a style='position: absolute; left: 10%; width: 50%'>"
      u"<div id=c style='padding-left: 10%'></div></div>"
      u"<div id=f style='position: fixed; left: 10%; width: 50%'></div>"
      u"</span></div>");
  document.Place(u"a");
  const BoxUsedLengths used(*document.ById(u"a").GetLayoutObject());
  EXPECT_EQ(used.LengthOf(CssPropertyId::kLeft), 3);
  EXPECT_EQ(used.LengthOf(CssPropertyId::kWidth), 15);
  EXPECT_FALSE(used.IsKnownGap(CssPropertyId::kLeft));
  EXPECT_FALSE(used.IsKnownGap(CssPropertyId::kWidth));
  const BoxUsedLengths inner(*document.ById(u"c").GetLayoutObject());
  EXPECT_EQ(inner.LengthOf(CssPropertyId::kPaddingLeft), 1.5);
  EXPECT_FALSE(inner.IsKnownGap(CssPropertyId::kPaddingLeft));
  // The view contains a fixed one.
  const BoxUsedLengths fixed(*document.ById(u"f").GetLayoutObject());
  EXPECT_EQ(fixed.LengthOf(CssPropertyId::kLeft), 80);
  EXPECT_EQ(fixed.LengthOf(CssPropertyId::kWidth), 400);
  EXPECT_FALSE(fixed.IsKnownGap(CssPropertyId::kLeft));
  EXPECT_FALSE(fixed.IsKnownGap(CssPropertyId::kWidth));

  // A filter makes the inline box its container too.
  document.SetStyle(u"s", u"filter: blur(0)");
  document.Place(u"f");
  const BoxUsedLengths filtered(*document.ById(u"f").GetLayoutObject());
  EXPECT_EQ(filtered.LengthOf(CssPropertyId::kLeft), 3);
  EXPECT_EQ(filtered.LengthOf(CssPropertyId::kWidth), 15);
  EXPECT_FALSE(filtered.IsKnownGap(CssPropertyId::kLeft));
  EXPECT_FALSE(filtered.IsKnownGap(CssPropertyId::kWidth));
}

// ComputeStickyConstrainingRect(): a gutter without a scrollbar in it counts,
// as the content shows there, and a scrollbar does not.
TEST(BoxTreeTest, StickyInsetsBesideScrollbars) {
  const BoxedDocument document(
      u"<body style='margin: 0'><div id=p style='width: 200px; height: 100px;"
      u"overflow: hidden; scrollbar-gutter: stable'>"
      u"<div id=k style='position: sticky; left: 10%; top: 10%'></div></div>");
  const auto inset = [&document](CssPropertyId property) {
    return BoxUsedLengths(*document.ById(u"k").GetLayoutObject())
        .LengthOf(property);
  };
  document.Place(u"p");
  EXPECT_EQ(inset(CssPropertyId::kLeft), 20);
  EXPECT_EQ(inset(CssPropertyId::kTop), 10);
  document.SetStyle(u"p", u"width: 200px; height: 100px; overflow: scroll");
  document.Place(u"p");
  EXPECT_EQ(inset(CssPropertyId::kLeft), 18.5);
  EXPECT_EQ(inset(CssPropertyId::kTop), 8.5);
}

// A layout looks for sticky boxes only while there are some.
TEST(BoxTreeTest, StickyBoxesThatComeAndGo) {
  const BoxedDocument document(
      u"<body><div id=p></div><div id=a style='display: none'></div>");
  const auto top = [&document](std::u16string_view id) {
    return BoxUsedLengths(*document.ById(id).GetLayoutObject())
        .LengthOf(CssPropertyId::kTop);
  };
  document.Place(u"p");
  EXPECT_FALSE(document.View().HasStickyBoxes());

  // A box that is there, and a new one.
  document.SetStyle(u"p", u"position: sticky; top: 10%");
  document.Place(u"p");
  EXPECT_TRUE(document.View().HasStickyBoxes());
  EXPECT_EQ(top(u"p"), 60);
  document.SetStyle(u"p", u"height: 1px");
  document.Place(u"p");
  EXPECT_FALSE(document.View().HasStickyBoxes());
  document.SetStyle(u"a", u"position: sticky; top: 5%");
  document.Place(u"a");
  EXPECT_TRUE(document.View().HasStickyBoxes());
  EXPECT_EQ(top(u"a"), 30);

  document.Remove(u"a");
  document.Place(u"p");
  EXPECT_FALSE(document.View().HasStickyBoxes());

  // One that leaves the tree while it gets its style.
  document.SetStyle(u"p", u"position: absolute; top: 10%");
  document.Place(u"p");
  EXPECT_FALSE(document.View().HasStickyBoxes());
  document.SetStyle(u"p", u"position: sticky; top: 10%");
  document.Place(u"p");
  EXPECT_TRUE(document.View().HasStickyBoxes());
  EXPECT_EQ(top(u"p"), 60);
}

// An element's next box is scrolled to where its last one was, unless it left
// the document in between.
TEST(BoxTreeTest, ScrollOffsetOfANewBox) {
  constexpr std::u16string_view kStyle = u"overflow: hidden; height: 100px";
  const BoxedDocument document(
      u"<body><div id=p style='overflow: hidden; height: 100px'>"
      u"<div id=a style='height: 500px'></div></div><div id=q></div>");
  const auto box = [&document] {
    return To<LayoutBox>(document.ById(u"p").GetLayoutObject());
  };
  const auto offset = [&box] {
    const ScrollableArea* const area = box()->GetScrollableArea();
    return area ? area->GetScrollOffset().y() : 0.f;
  };
  document.Place(u"p");
  box()->EnsureScrollableArea().SetProgrammaticScrollOffset(
      ScrollOffset(0, 120), ScrollBehavior::kInstant);
  EXPECT_EQ(offset(), 120.f);

  document.SetStyle(u"p", u"display: none");
  document.Update();
  EXPECT_TRUE(!document.ById(u"p").GetLayoutObject());
  document.SetStyle(u"p", kStyle);
  document.Place(u"p");
  EXPECT_EQ(offset(), 120.f);

  // A layout takes it back to where the content still reaches.
  document.SetStyle(u"a", u"height: 150px");
  document.Place(u"p");
  EXPECT_EQ(offset(), 50.f);

  // moveBefore() keeps the offset of a box, but none that waits for a box.
  document.MoveKeepingState(u"p", u"q");
  document.Place(u"p");
  EXPECT_EQ(offset(), 50.f);
  document.Move(u"p", u"q");
  document.Place(u"p");
  EXPECT_EQ(offset(), 0.f);

  box()->EnsureScrollableArea().SetProgrammaticScrollOffset(
      ScrollOffset(0, 30), ScrollBehavior::kInstant);
  document.SetStyle(u"p", u"display: none");
  document.Update();
  document.MoveKeepingState(u"p", u"q");
  document.SetStyle(u"p", kStyle);
  document.Place(u"p");
  EXPECT_EQ(offset(), 0.f);
}

// Chrome's sizes, which the steps of Blink give, odd as two of them are.
TEST(BoxTreeTest, PositionedSizesAsChrome) {
  const BoxedDocument document(
      u"<!DOCTYPE html><body style='margin: 0'>"
      u"<div style='position: relative; width: 200px; height: 100px'>"
      // Stretched, as far as the ratio lets the limit of the height go.
      u"<div id=a style='position: absolute; inset: 0; justify-self: stretch;"
      u"height: 40px; max-height: 50px; aspect-ratio: 1'></div>"
      // The padding counts with 10px when the content is measured and with
      // 20px when it is laid out.
      u"<div id=b style='position: absolute; writing-mode: vertical-rl;"
      u"height: max-content; padding-top: 10%'>"
      u"<div style='width: 10px; height: 30px'></div></div></div>");
  EXPECT_EQ(document.Place(u"a"), "50x40@0,0");
  EXPECT_EQ(document.Place(u"b"), "10x40@0,0");
}

TEST(BoxTreeTest, PlacesWithoutInsetsByAlignment) {
  const BoxedDocument document(
      u"<!DOCTYPE html><style>#a { position: absolute; width: 50px;"
      u"height: 20px }</style><body style='margin: 0'>"
      u"<div style='position: relative; width: 200px; height: 100px'>"
      u"<div id=a></div></div>");
  EXPECT_EQ(document.Place(u"a"), "50x20@0,0");
  document.SetStyle(u"a", u"justify-self: end");
  EXPECT_EQ(document.Place(u"a"), "50x20@150,0");
  document.SetStyle(u"a", u"justify-self: center");
  EXPECT_EQ(document.Place(u"a"), "50x20@75,0");
}

TEST(BoxTreeTest, ModalDialogs) {
  const TopLayerDocument document(
      u"<!DOCTYPE html><body><div id=p>1<dialog id=a>2</dialog></div>"
      u"<dialog id=b>3</dialog>");
  EXPECT_EQ(document.TopLayer(), "");
  EXPECT_EQ(document.Boxes(), "div#p('1')");
  document.ShowModal(u"b");
  EXPECT_EQ(document.TopLayer(), "::backdrop dialog#b('3')");
  document.ShowModal(u"a");
  EXPECT_EQ(document.TopLayer(),
            "::backdrop dialog#b('3') ::backdrop dialog#a('2')");
  EXPECT_EQ(document.Boxes(), "div#p('1')");
  document.Close(u"b");
  EXPECT_EQ(document.TopLayer(), "::backdrop dialog#a('2')");
  // It comes last when it opens again.
  document.ShowModal(u"b");
  EXPECT_EQ(document.TopLayer(),
            "::backdrop dialog#a('2') ::backdrop dialog#b('3')");
  document.Remove(u"a");
  EXPECT_EQ(document.TopLayer(), "::backdrop dialog#b('3')");
  document.Close(u"b");
  EXPECT_EQ(document.TopLayer(), "");
}

TEST(BoxTreeTest, ModalDialogInAnother) {
  const TopLayerDocument document(
      u"<!DOCTYPE html><body><dialog id=a>1<dialog id=b>2</dialog></dialog>");
  document.ShowModal(u"a");
  document.ShowModal(u"b");
  EXPECT_EQ(document.TopLayer(),
            "::backdrop dialog#a('1') ::backdrop dialog#b('2')");
  document.SetStyle(u"a", u"display: none");
  EXPECT_EQ(document.TopLayer(), "");
  document.SetStyle(u"a", u"display: block");
  EXPECT_EQ(document.TopLayer(),
            "::backdrop dialog#a('1') ::backdrop dialog#b('2')");
}

TEST(BoxTreeTest, BackdropWithoutBox) {
  const TopLayerDocument document(
      u"<!DOCTYPE html><style>.n::backdrop { display: none }</style>"
      u"<body><dialog id=a>1</dialog>");
  document.ShowModal(u"a");
  document.SetClass(u"a", u"n");
  EXPECT_EQ(document.TopLayer(), "dialog#a('1')");
  document.SetClass(u"a", u"");
  EXPECT_EQ(document.TopLayer(), "::backdrop dialog#a('1')");
}

TEST(BoxTreeTest, PlacesModalDialog) {
  const TopLayerDocument document(
      u"<!DOCTYPE html><body style='margin: 0'>"
      u"<div style='position: relative; width: 90px; height: 30px'>"
      u"<dialog id=a style='width: 100px; height: 50px; border: 0;"
      u"padding: 0'></dialog></div>");
  document.ShowModal(u"a");
  EXPECT_EQ(document.Place(u"a"), "100x50@350,275");
  const auto& backdrop = *To<LayoutBox>(document.ById(u"a")
                                            .GetPseudoElement(kPseudoIdBackdrop)
                                            ->GetLayoutObject());
  EXPECT_TRUE(backdrop.StitchedSize() ==
              PhysicalSize(LayoutUnit(800), LayoutUnit(600)));
}

}  // namespace

}  // namespace mitto
