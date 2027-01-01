// Copyright 2014 The Chromium Authors
// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The user agent's shadow trees of text fields and textareas: when they are
// made, what is in them, the places in their texts, and that nothing which a
// script can ask gives it a node of them. tests/test_page_inner_editors.py asks
// a Page the same, and what takes a frame: the selection, the focus and hits.
//
// Upstream: third_party/blink/renderer/core/html/forms/text_control_element_test.cc
// Upstream: third_party/blink/renderer/core/html/forms/html_input_element_test.cc
// Upstream: third_party/blink/renderer/core/editing/selection_adjuster_test.cc

#include "mitto/dom/text_control_element.h"

#include <stddef.h>
#include <stdint.h>

#include <algorithm>
#include <string>
#include <string_view>
#include <vector>

#include "base/check.h"
#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/utf_string_conversions.h"
#include "mitto/bindings/dictionaries.h"
#include "mitto/bindings/exception_state.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/dom/caret_position.h"
#include "mitto/dom/character_data.h"
#include "mitto/dom/document.h"
#include "mitto/dom/element.h"
#include "mitto/dom/event_path.h"
#include "mitto/dom/event_target.h"
#include "mitto/dom/heap_value_vector.h"
#include "mitto/dom/heap_vector.h"
#include "mitto/dom/html_element.h"
#include "mitto/dom/html_input_element.h"
#include "mitto/dom/markup_serializer.h"
#include "mitto/dom/mutation_observer.h"
#include "mitto/dom/node.h"
#include "mitto/dom/position.h"
#include "mitto/dom/selection_adjuster.h"
#include "mitto/dom/selection_template.h"
#include "mitto/dom/shadow_root.h"
#include "mitto/dom/text_control_inner_elements.h"
#include "mitto/layout/hit_test_location.h"
#include "mitto/layout/hit_test_request.h"
#include "mitto/layout/hit_test_result.h"
#include "mitto/layout/layout_object.h"
#include "mitto/layout/paint_layer.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/computed_style_constants.h"
#include "mitto/test/dom/editing_document.h"
#include "mitto/test/dom/styled_document.h"
#include "mitto/test/unit_test.h"
#include "ui/gfx/geometry/point_f.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/persistent.h"
#include "v8/include/v8-isolate.h"

namespace mitto {

namespace {

TextControlElement& ControlOf(Element& element) {
  TextControlElement* const control = AsTextControl(element);
  CHECK(control);
  return *control;
}

// The control with this id, which has its tree.
TextControlElement& ControlIn(const EditingDocument& document,
                              std::u16string_view id) {
  TextControlElement& control = ControlOf(document.ById(id));
  CHECK(control.EnsureInnerEditorElement());
  return control;
}

void SetValue(TextControlElement& control, const std::u16string& value) {
  control.SetValue(value, TextControlSetValueSelection::kSetSelectionToEnd);
}

// What is in the tree of `control`, such as `DIV id="placeholder" DIV`, and
// after a colon what is in the inner editor.
std::string TreeOf(const TextControlElement& control) {
  std::string tree;
  for (const Node* child = control.UserAgentShadowRoot()->FirstChild(); child;
       child = child->NextSibling()) {
    base::StrAppend(&tree, {tree.empty() ? "" : " ", Dump(child)});
  }
  tree += ":";
  for (const Node* child = control.InnerEditorElement()->FirstChild(); child;
       child = child->NextSibling()) {
    base::StrAppend(&tree, {" ", Dump(child)});
  }
  return tree;
}

// The text of the placeholder, where it shows.
std::string PlaceholderOf(const TextControlElement& control) {
  const Element* const placeholder = control.PlaceholderElement();
  return control.PlaceholderShouldBeVisible() && placeholder
             ? base::UTF16ToUTF8(placeholder->DescendantTextContent())
             : "none";
}

TEST(TextControlElementTest, Trees) {
  const EditingDocument document(
      u"<input id=a><input id=b value=abc><textarea id=c></textarea>"
      u"<textarea id=d>a&#10;&#10;b&#10;</textarea>"
      u"<textarea id=e>a</textarea><input id=f placeholder=p>"
      u"<textarea id=g placeholder=p></textarea>");
  const auto tree = [&document](std::u16string_view id) {
    return TreeOf(ControlIn(document, id));
  };
  constexpr char kBreak[] = "BR id=\"textarea-placeholder-break\"";
  EXPECT_EQ(tree(u"a"), "DIV:");
  EXPECT_EQ(tree(u"b"), "DIV: #text \"abc\"");
  // An empty textarea is a line high, and the caret can go behind the last
  // newline of one that is not.
  EXPECT_EQ(tree(u"c"), base::StrCat({"DIV: ", kBreak}));
  EXPECT_EQ(tree(u"d"),
            base::StrCat({"DIV: #text \"a\" BR BR #text \"b\" BR ", kBreak}));
  EXPECT_EQ(tree(u"e"), "DIV: #text \"a\"");
  EXPECT_EQ(tree(u"f"), "DIV id=\"placeholder\" DIV:");
  EXPECT_EQ(tree(u"g"), base::StrCat({"DIV id=\"placeholder\" DIV: ", kBreak}));

  TextControlElement& d = ControlIn(document, u"d");
  EXPECT_EQ(d.InnerEditorValue(), u"a\n\nb\n");
  EXPECT_EQ(d.InnerEditorValueLength(), 5u);
  SetValue(d, u"\nx");
  EXPECT_EQ(tree(u"d"), "DIV: BR #text \"x\"");
  SetValue(d, u"");
  EXPECT_EQ(tree(u"d"), base::StrCat({"DIV: ", kBreak}));
  // The children of a textarea are its value until a script sets another.
  document.ById(u"e").SetTextContent(u"b\nc");
  EXPECT_EQ(tree(u"e"), "DIV: #text \"b\" BR #text \"c\"");
}

// A long text is in more than one node.
TEST(TextControlElementTest, LongText) {
  const EditingDocument document(u"<input id=a>");
  TextControlElement& control = ControlIn(document, u"a");
  const std::u16string value = std::u16string(8192, u'a') + u"xyz";
  SetValue(control, value);
  const TextControlInnerEditorElement& inner_editor =
      *control.InnerEditorElement();
  const Node& first = *inner_editor.FirstChild();
  const Node& last = *inner_editor.LastChild();
  EXPECT_TRUE(first.NextSibling() == &last);
  EXPECT_EQ(static_cast<const CharacterData&>(last).Data(), u"xyz");
  EXPECT_TRUE(control.InnerEditorValue() == value);
  EXPECT_TRUE(TextControlElement::PositionForIndex(inner_editor, 8191) ==
              Position(first, 8191));
  EXPECT_TRUE(TextControlElement::PositionForIndex(inner_editor, 8192) ==
              Position(last, 0));
  EXPECT_EQ(
      TextControlElement::IndexForPosition(&inner_editor, Position(last, 2)),
      8194u);
}

TEST(TextControlElementTest, IndexForPosition) {
  const EditingDocument document(u"<input id=a><textarea id=b></textarea>");
  TextControlElement& input = ControlIn(document, u"a");
  SetValue(input, u"Hello");
  const Element& inner_editor = *input.InnerEditorElement();
  const auto index = [&inner_editor](const Position& position) {
    return TextControlElement::IndexForPosition(&inner_editor, position);
  };
  EXPECT_EQ(index(Position::AfterNode(inner_editor)), 5u);
  EXPECT_EQ(index(Position::BeforeNode(inner_editor)), 0u);
  EXPECT_EQ(index(Position::LastPositionInNode(inner_editor)), 5u);
  EXPECT_EQ(index(Position(*inner_editor.FirstChild(), 2)), 2u);
  // What is not in it is at its start.
  EXPECT_EQ(index(Position::LastPositionInNode(*document->Body())), 0u);

  TextControlElement& textarea = ControlIn(document, u"b");
  SetValue(textarea, u"a\n\nb\n");
  const Element& lines = *textarea.InnerEditorElement();
  const std::vector<std::string> expected = {
      "#text \"a\"@offsetInAnchor[0]",
      "BR@beforeAnchor",
      "BR@beforeAnchor",
      "#text \"b\"@offsetInAnchor[0]",
      "BR@beforeAnchor",
      "BR id=\"textarea-placeholder-break\"@beforeAnchor",
  };
  for (uint32_t i = 0; i < expected.size(); ++i) {
    SCOPED_TRACE(base::NumberToString(i));
    const Position position = TextControlElement::PositionForIndex(lines, i);
    EXPECT_EQ(Dump(position), expected[i]);
    EXPECT_EQ(TextControlElement::IndexForPosition(&lines, position), i);
  }
}

// An input that nothing lays out has no tree.
TEST(TextControlElementTest, TreesComeWithBoxes) {
  const EditingDocument document(u"");
  Element& body = *document->Body();
  const HeapVector<HTMLInputElement>& waiting =
      document->InputsWaitingForShadowTrees();
  std::vector<cppgc::Persistent<HTMLInputElement>> inputs;
  constexpr size_t kCount = 200;
  for (size_t i = 0; i < kCount; ++i) {
    inputs.emplace_back(HTMLInputElement::Create(*document));
    SetValue(*inputs.back(), u"x");
    body.ParserAppendChild(inputs.back().Get());
    EXPECT_FALSE(inputs.back()->UserAgentShadowRoot());
  }
  EXPECT_EQ(waiting.size(), kCount);
  for (const cppgc::Persistent<HTMLInputElement>& input : inputs) {
    body.ParserRemoveChild(*input);
  }
  EXPECT_EQ(waiting.size(), 0u);

  // Two of them come back, one twice, with a new one and with one that is no
  // text field.
  body.ParserAppendChild(inputs[0].Get());
  body.ParserAppendChild(inputs[1].Get());
  body.ParserRemoveChild(*inputs[1]);
  body.ParserAppendChild(inputs[1].Get());
  HTMLInputElement& fresh = *HTMLInputElement::Create(*document);
  body.ParserAppendChild(&fresh);
  HTMLInputElement& checkbox = *HTMLInputElement::Create(*document);
  checkbox.SetAttributeWithoutValidation(u"type", u"checkbox");
  body.ParserAppendChild(&checkbox);
  EXPECT_EQ(waiting.size(), 3u);
  HTMLInputElement::CreateScheduledShadowTrees(*document);
  EXPECT_EQ(waiting.size(), 0u);
  EXPECT_EQ(TreeOf(*inputs[0]), "DIV: #text \"x\"");
  EXPECT_EQ(TreeOf(*inputs[1]), "DIV: #text \"x\"");
  EXPECT_EQ(TreeOf(fresh), "DIV:");
  EXPECT_FALSE(inputs[2]->UserAgentShadowRoot());
  EXPECT_FALSE(checkbox.UserAgentShadowRoot());
}

// Nor has one in a document that no window shows, until it moves out of it.
TEST(TextControlElementTest, TreesInDocumentWithoutWindow) {
  const EditingDocument document(u"");
  Element& body = *document->Body();
  const cppgc::Persistent<Document> other = Document::CreateHTML();
  HTMLInputElement& input = *HTMLInputElement::Create(*other);
  other->ParserAppendChild(&input);
  EXPECT_TRUE(input.IsConnected());
  EXPECT_EQ(other->InputsWaitingForShadowTrees().size(), 0u);
  other->ParserRemoveChild(input);
  body.ParserAppendChild(&input);
  EXPECT_EQ(document->InputsWaitingForShadowTrees().size(), 1u);
  body.ParserRemoveChild(input);
  other->ParserAppendChild(&input);
  EXPECT_EQ(document->InputsWaitingForShadowTrees().size(), 0u);
  EXPECT_EQ(other->InputsWaitingForShadowTrees().size(), 0u);
  EXPECT_FALSE(input.UserAgentShadowRoot());
  EXPECT_TRUE(input.EnsureInnerEditorElement());
}

TEST(TextControlElementTest, NewTypes) {
  const EditingDocument document(u"<input id=a placeholder=p value=abc>");
  auto& input = static_cast<HTMLInputElement&>(ControlIn(document, u"a"));
  const cppgc::Persistent<TextControlInnerEditorElement> first =
      input.InnerEditorElement();
  input.SetAttributeWithoutValidation(u"type", u"checkbox");
  EXPECT_TRUE(input.InnerEditorElement() == nullptr);
  EXPECT_FALSE(input.UserAgentShadowRoot()->HasChildren());
  EXPECT_FALSE(input.EnsureInnerEditorElement());
  input.SetAttributeWithoutValidation(u"type", u"password");
  HTMLInputElement::CreateScheduledShadowTrees(*document);
  EXPECT_EQ(TreeOf(input), "DIV id=\"placeholder\" DIV: #text \"abc\"");
  EXPECT_FALSE(input.InnerEditorElement() == first.Get());
}

TEST(TextControlElementTest, Editability) {
  const StyledDocument document(
      u"<!DOCTYPE html><input id=a style=all:initial>"
      u"<textarea id=b style=all:initial></textarea>");
  for (const std::u16string_view id : {u"a", u"b"}) {
    SCOPED_TRACE(id);
    Element& control = document.ById(id);
    Element& inner_editor = *ControlOf(control).EnsureInnerEditorElement();
    const auto modify = [&document, &inner_editor] {
      return document.StyleOf(inner_editor).UsedUserModify();
    };
    EXPECT_EQ(modify(), EUserModify::kReadWritePlaintextOnly);
    for (const std::u16string_view name : {u"readonly", u"disabled"}) {
      control.SetAttributeWithoutValidation(name, u"");
      EXPECT_EQ(modify(), EUserModify::kReadOnly);
      control.RemoveAttribute(std::u16string(name));
      EXPECT_EQ(modify(), EUserModify::kReadWritePlaintextOnly);
    }
  }
}

// The inner editor has the style of its control, but for what makes it a line
// of text, and no rule of the page reaches it.
TEST(TextControlElementTest, InnerEditorStyle) {
  const StyledDocument document(
      u"<!DOCTYPE html><style>* { margin-left: 3px } div { color: red }"
      u"input div, input > * { color: red } .a { color: rgb(1, 2, 3) }"
      u"</style><input id=a class=a style='text-align: right; white-space: "
      u"normal; border: 1px solid'><textarea id=b class=a></textarea>"
      u"<input id=c style='line-height: 40px'><input id=d style='font-size: "
      u"10000px; line-height: 2000000000%'>");
  const auto values = [&document](std::u16string_view id,
                                  std::string_view expected) {
    return ValuesOf(
        document.StyleOf(
            *ControlOf(document.ById(id)).EnsureInnerEditorElement()),
        expected);
  };
  const std::string field =
      "color: rgb(1, 2, 3); margin-left: 0px; text-align: right; "
      "display: flow-root; white-space-collapse: preserve; "
      "text-wrap-mode: nowrap; user-select: text";
  EXPECT_EQ(values(u"a", field), field);
  const std::string area =
      "color: rgb(1, 2, 3); margin-left: 0px; display: block; "
      "white-space-collapse: preserve; text-wrap-mode: wrap; user-select: text";
  EXPECT_EQ(values(u"b", area), area);
  // A line height that no int holds is as one less than the font's size.
  EXPECT_EQ(values(u"c", "line-height: 40px"), "line-height: 40px");
  EXPECT_EQ(values(u"d", "line-height: normal"), "line-height: normal");
  // It follows its control.
  document.ById(u"a").RemoveAttribute(std::u16string(u"class"));
  document.ById(u"a").SetAttributeWithoutValidation(u"style", u"color: lime");
  EXPECT_EQ(values(u"a", "color: rgb(0, 255, 0)"), "color: rgb(0, 255, 0)");
}

TEST(TextControlElementTest, PlaceholderElement) {
  const EditingDocument document(u"<input id=a><textarea id=b></textarea>");
  for (const std::u16string_view id : {u"a", u"b"}) {
    SCOPED_TRACE(id);
    TextControlElement& control = ControlIn(document, id);
    EXPECT_FALSE(control.PlaceholderElement());
    control.SetAttributeWithoutValidation(u"placeholder", u"");
    EXPECT_TRUE(control.PlaceholderElement() != nullptr);
    control.RemoveAttribute(std::u16string(u"placeholder"));
    EXPECT_FALSE(control.PlaceholderElement());

    // It has a box while the control has no text.
    control.SetAttributeWithoutValidation(u"placeholder", u"p");
    Element& placeholder = *control.PlaceholderElement();
    const auto has_box = [&document, &placeholder] {
      document.UpdateLayout();
      return placeholder.GetLayoutObject() != nullptr;
    };
    EXPECT_TRUE(has_box());
    SetValue(control, u"x");
    EXPECT_FALSE(has_box());
    EXPECT_EQ(PlaceholderOf(control), "none");
    SetValue(control, u"");
    EXPECT_TRUE(has_box());
    EXPECT_EQ(PlaceholderOf(control), "p");
  }
}

TEST(TextControlElementTest, PlaceholderNewlines) {
  const EditingDocument document(
      u"<input id=a placeholder='first line &#13;&#10;second line'>"
      u"<input id=b placeholder='&#13;'>"
      u"<textarea id=c placeholder='first line &#13;&#10;second line'>"
      u"</textarea><textarea id=d placeholder='&#10;'></textarea>"
      u"<textarea id=e placeholder='&#13;'></textarea>");
  const auto placeholder = [&document](std::u16string_view id) {
    return PlaceholderOf(ControlIn(document, id));
  };
  EXPECT_EQ(placeholder(u"a"), "first line second line");
  EXPECT_EQ(placeholder(u"b"), "");
  EXPECT_EQ(placeholder(u"c"), "first line \nsecond line");
  EXPECT_EQ(placeholder(u"d"), "\n");
  EXPECT_EQ(placeholder(u"e"), "\n");
}

TEST(TextControlElementTest, PlaceholderBreak) {
  const EditingDocument document(
      u"<textarea id=a></textarea><textarea id=b>abc&#10;</textarea>");
  const auto last = [&document](std::u16string_view id) -> const Element& {
    return static_cast<const Element&>(
        *ControlIn(document, id).InnerEditorElement()->LastChild());
  };
  EXPECT_TRUE(TextControlElement::IsPlaceholderBreakElement(&last(u"a")));
  EXPECT_TRUE(last(u"a").FindAttribute(u"aria-hidden") != nullptr);
  EXPECT_TRUE(TextControlElement::IsPlaceholderBreakElement(&last(u"b")));
  EXPECT_FALSE(last(u"b").FindAttribute(u"aria-hidden"));
}

// Without the focus, the control keeps its selection itself.
TEST(TextControlElementTest, SetSelectionRange) {
  const EditingDocument document(u"<textarea id=a></textarea>");
  TextControlElement& control = ControlIn(document, u"a");
  EXPECT_EQ(control.SelectionStart(), 0u);
  EXPECT_EQ(control.SelectionEnd(), 0u);
  control.SetValue(u"Hello, text form.",
                   TextControlSetValueSelection::kSetSelectionToStart);
  EXPECT_EQ(control.SelectionStart(), 0u);
  EXPECT_EQ(control.SelectionEnd(), 0u);
  EXPECT_TRUE(control.SetSelectionRange(1, 3));
  EXPECT_FALSE(control.SetSelectionRange(1, 3));
  EXPECT_EQ(control.SelectionStart(), 1u);
  EXPECT_EQ(control.SelectionEnd(), 3u);
}

TEST(TextControlElementTest, EnclosingTextControl) {
  const EditingDocument document(u"<input id=a value=abc>");
  TextControlElement& control = ControlIn(document, u"a");
  const Element& inner_editor = *control.InnerEditorElement();
  const Node& text = *inner_editor.FirstChild();
  EXPECT_TRUE(EnclosingTextControl(&text) == &control);
  EXPECT_TRUE(EnclosingTextControl(&inner_editor) == &control);
  EXPECT_FALSE(EnclosingTextControl(&control));
  EXPECT_TRUE(EnclosingTextControl(Position(text, 1)) == &control);
  EXPECT_FALSE(EnclosingTextControl(Position::BeforeNode(control)));
  EXPECT_TRUE(EnclosingTextControl(
                  PositionInFlatTree::BeforeNode(inner_editor)) == &control);
  EXPECT_TRUE(EnclosingTextControl(PositionInFlatTree::FirstPositionInNode(
                  control)) == &control);
  EXPECT_FALSE(EnclosingTextControl(PositionInFlatTree::AfterNode(control)));
}

// What a script asks, by each way in, about controls in the document and in a
// shadow tree of the page's.
constexpr char16_t kControls[] =
    u"<p id=p><input id=a value=abc placeholder=x><textarea id=b "
    u"placeholder=y>def</textarea></p><div id=host><template "
    u"shadowrootmode=open shadowrootserializable><input id=c value=ghi>"
    u"</template></div>";

// The nodes of the user agent's tree of `control`.
HeapValueVector<cppgc::Member<Node>> NodesInside(TextControlElement& control) {
  ShadowRoot* const root = control.UserAgentShadowRoot();
  HeapValueVector<cppgc::Member<Node>> nodes;
  for (Node* node = root->FirstChild(); node; node = node->NextInTree(root)) {
    nodes.push_back(node);
  }
  return nodes;
}

TEST(HiddenTreesTest, ShadowRoot) {
  const EditingDocument document(kControls);
  for (const std::u16string_view id : {u"a", u"b"}) {
    SCOPED_TRACE(id);
    TextControlElement& control = ControlIn(document, id);
    EXPECT_TRUE(control.UserAgentShadowRoot());
    EXPECT_FALSE(control.OpenShadowRoot());
    EXPECT_FALSE(control.AuthorShadowRoot());
  }
}

TEST(HiddenTreesTest, NodesAndText) {
  const EditingDocument document(kControls);
  bindings::ExceptionState exception_state(v8::Isolate::GetCurrent());
  for (const std::u16string_view id : {u"a", u"b"}) {
    SCOPED_TRACE(id);
    TextControlElement& control = ControlIn(document, id);
    const bool is_textarea = id == u"b";
    EXPECT_EQ(control.HasChildren(), is_textarea);
    EXPECT_EQ(control.DescendantTextContent(), is_textarea ? u"def" : u"");
    for (Node* const node : NodesInside(control)) {
      EXPECT_FALSE(control.Contains(node));
      EXPECT_FALSE(document->Contains(node));
    }
    EXPECT_TRUE(control.GetRootNode(bindings::GetRootNodeOptions()) ==
                &*document);
    EXPECT_FALSE(control.QuerySelector(u"*", exception_state));
  }
  EXPECT_EQ(document.ById(u"p").DescendantTextContent(), u"def");
  EXPECT_FALSE(document->GetElementById(u"placeholder"));
  EXPECT_FALSE(document->QuerySelector(u"br, p div", exception_state));
}

TEST(HiddenTreesTest, Serialization) {
  const EditingDocument document(kControls);
  ControlIn(document, u"a");
  ControlIn(document, u"b");
  TextControlElement& c = ControlOf(document.ById(u"host", u"c"));
  CHECK(c.EnsureInnerEditorElement());
  constexpr std::u16string_view kInside =
      u"<input id=\"a\" value=\"abc\" placeholder=\"x\"><textarea id=\"b\" "
      u"placeholder=\"y\">def</textarea>";
  const Element& p = document.ById(u"p");
  EXPECT_EQ(p.InnerHTML(), kInside);
  EXPECT_EQ(SerializeNode(p),
            base::StrCat({u"<p id=\"p\">", kInside, u"</p>"}));
  EXPECT_EQ(SerializeNodeAsXml(document.ById(u"a")),
            u"<input xmlns=\"http://www.w3.org/1999/xhtml\" id=\"a\" "
            u"value=\"abc\" placeholder=\"x\" />");

  bindings::ExceptionState exception_state(v8::Isolate::GetCurrent());
  bindings::GetHTMLOptions options;
  options.serializable_shadow_roots = true;
  EXPECT_EQ(p.GetHTML(options, exception_state), kInside);
  EXPECT_EQ(document.ById(u"host").GetHTML(options, exception_state),
            u"<template shadowrootmode=\"open\" shadowrootserializable=\"\">"
            u"<input id=\"c\" value=\"ghi\"></template>");
}

TEST(HiddenTreesTest, Clones) {
  const EditingDocument document(kControls);
  bindings::ExceptionState exception_state(v8::Isolate::GetCurrent());
  for (const std::u16string_view id : {u"a", u"b"}) {
    SCOPED_TRACE(id);
    TextControlElement& control = ControlIn(document, id);
    SetValue(control, u"new");
    const cppgc::Persistent<Node> clone =
        control.CloneNode(/*deep=*/true, exception_state);
    TextControlElement& copy = ControlOf(static_cast<Element&>(*clone));
    EXPECT_EQ(copy.HasChildren(), id == u"b");
    // An input has no tree without boxes.
    EXPECT_EQ(copy.InnerEditorElement() != nullptr, id == u"b");
    EXPECT_FALSE(copy.EnsureInnerEditorElement() ==
                 control.InnerEditorElement());
    EXPECT_EQ(copy.InnerEditorValue(), u"new");
    EXPECT_EQ(PlaceholderOf(copy), "none");
    EXPECT_TRUE(copy.PlaceholderElement() != nullptr);
  }
}

// An event inside reaches the control and the page as one of the control, whose
// path has nothing from inside.
TEST(HiddenTreesTest, EventPaths) {
  const EditingDocument document(kControls);
  const auto expect_control = [&document](TextControlElement& control,
                                          Node& in_document) {
    CHECK(control.EnsureInnerEditorElement());
    const HeapValueVector<cppgc::Member<Node>> inside = NodesInside(control);
    EXPECT_FALSE(inside.empty());
    for (Node* const node : inside) {
      SCOPED_TRACE(Dump(node));
      EventPath& path =
          *bindings::MakeGarbageCollected<EventPath>(*node, nullptr);
      bool reaches_control = false;
      for (size_t i = 0; i < path.size(); ++i) {
        const NodeEventContext& context = path.at(i);
        if (context.GetNode().IsInUserAgentShadowRoot()) {
          continue;
        }
        reaches_control |= &context.GetNode() == &control;
        EXPECT_FALSE(
            static_cast<Node*>(context.Target())->IsInUserAgentShadowRoot());
        for (EventTarget* const target :
             context.GetTreeScopeEventContext().ComposedPath(path)) {
          EXPECT_FALSE(std::ranges::contains(
              inside, target,
              [](Node* other) -> EventTarget* { return other; }));
          EXPECT_FALSE(target == control.UserAgentShadowRoot());
        }
      }
      EXPECT_TRUE(reaches_control);
      EXPECT_TRUE(path.TopNodeEventContext().Target() == &in_document);
      // As a relatedTarget, or as the element with the focus.
      EXPECT_TRUE(&EventPath::Retarget(*document, *node) == &in_document);
      EXPECT_TRUE(&EventPath::Retarget(control.TreeRoot(), *node) == &control);
    }
  };
  for (const std::u16string_view id : {u"a", u"b"}) {
    TextControlElement& control = ControlOf(document.ById(id));
    expect_control(control, control);
  }
  expect_control(ControlOf(document.ById(u"host", u"c")),
                 document.ById(u"host"));
}

class RecordKeeper final : public MutationObserver::Delegate {
 public:
  ExecutionContext* GetExecutionContext() const override { return nullptr; }
  void Deliver(const std::vector<cppgc::Persistent<MutationRecord>>& records,
               MutationObserver& observer) override {}
};

TEST(HiddenTreesTest, MutationObservers) {
  const EditingDocument document(kControls);
  const cppgc::Persistent<MutationObserver> observer =
      MutationObserver::Create(bindings::MakeGarbageCollected<RecordKeeper>());
  bindings::MutationObserverInit init;
  init.child_list = true;
  init.attributes = true;
  init.character_data = true;
  init.subtree = true;
  bindings::ExceptionState exception_state(v8::Isolate::GetCurrent());
  observer->Observe(&*document, init, exception_state);
  for (const std::u16string_view id : {u"a", u"b"}) {
    SCOPED_TRACE(id);
    observer->Observe(&document.ById(id), init, exception_state);
    // The tree of an input is made under the observer's eyes too.
    TextControlElement& control = ControlIn(document, id);
    SetValue(control, u"one\ntwo");
    SetValue(control, u"");
    EXPECT_EQ(observer->TakeRecords().size(), 0u);
    // The attribute alone, and not the text or the style of what shows it.
    control.SetAttributeWithoutValidation(u"placeholder", u"new");
    EXPECT_EQ(observer->TakeRecords().size(), 1u);
  }
}

TEST(HiddenTreesTest, CaretPositions) {
  const EditingDocument document(kControls);
  TextControlElement& control = ControlIn(document, u"b");
  SetValue(control, u"a\nbc");
  Node* const text = control.InnerEditorElement()->LastChild();
  const CaretPosition& position =
      *bindings::MakeGarbageCollected<CaretPosition>(text, 1u);
  EXPECT_TRUE(position.OffsetNode() == &control);
  EXPECT_EQ(position.Offset(), 3u);
}

// The place in the text of `control` that a hit at `x`, `y` gives.
std::string IndexAtPoint(const TextControlElement& control, float x, float y) {
  const HitTestLocation location(gfx::PointF(x, y));
  HitTestResult result(
      HitTestRequest(HitTestRequest::kReadOnly | HitTestRequest::kActive),
      location);
  HitTestView(*control.GetLayoutObject()->View(), location, result);
  const Position position = result.GetPosition().GetPosition();
  if (position.IsNull() ||
      !control.InnerEditorElement()->Contains(position.AnchorNode())) {
    return "outside of the inner editor";
  }
  return base::NumberToString(TextControlElement::IndexForPosition(
      control.InnerEditorElement(), position));
}

// A hit of a control's box, which its placeholder lets through and which its
// padding is of, is one of its inner editor.
TEST(HiddenTreesTest, HitsOfControls) {
  const EditingDocument document(
      u"<style>input, textarea { position: absolute; left: 0; width: 200px;"
      u" height: 40px; margin: 0; border: 0; padding: 20px }"
      u" #a { top: 0 } #b { top: 100px } #c { top: 200px } #d { top: 300px }"
      u"</style><input id=a placeholder=hint><textarea id=b placeholder=hint>"
      u"</textarea><input id=c value=abc><textarea id=d>abc</textarea>");
  struct Case {
    std::u16string_view id;
    float top;
    std::string end;
  };
  for (const Case& test : {Case{u"a", 0, "0"}, Case{u"b", 100, "0"},
                           Case{u"c", 200, "3"}, Case{u"d", 300, "3"}}) {
    SCOPED_TRACE(test.id);
    const TextControlElement& control = ControlIn(document, test.id);
    // In the padding, over the first letter, and right of the text.
    EXPECT_EQ(IndexAtPoint(control, 5, test.top + 25), "0");
    EXPECT_EQ(IndexAtPoint(control, 21, test.top + 25), "0");
    EXPECT_EQ(IndexAtPoint(control, 210, test.top + 25), test.end);
    EXPECT_EQ(IndexAtPoint(control, 235, test.top + 25), test.end);
  }
}

// A selection from the page into a control ends at the control.
TEST(HiddenTreesTest, Selections) {
  const EditingDocument document(kControls);
  const TextControlElement& control = ControlIn(document, u"a");
  const Node& text = *control.InnerEditorElement()->FirstChild();
  EXPECT_EQ(Dump(AdjustSelectionToAvoidCrossingShadowBoundaries(
                SelectionInFlatTree{PositionInFlatTree::AfterNode(control),
                                    PositionInFlatTree(text, 1)})),
            "INPUT id=\"a\"@afterAnchor, INPUT id=\"a\"@afterAnchor");
}

}  // namespace

}  // namespace mitto
