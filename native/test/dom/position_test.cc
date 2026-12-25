// Copyright 2015 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Editing's positions in the DOM's tree: the boundary point that each kind of
// anchor stands for, the nodes of a range at one, and what editing passes
// over. A document that no window shows has nothing editable, so most of what
// happens at an edge of what can be edited is the Page tests'. Two tests give
// theirs a window: that of a pseudo-element, which no script reaches, and that
// of a position that a hit test found.
//
// Upstream: third_party/blink/renderer/core/editing/position_test.cc

#include "mitto/dom/position.h"

#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "base/strings/utf_string_conversions.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/dom/box_tree.h"
#include "mitto/dom/document.h"
#include "mitto/dom/dom_timer.h"
#include "mitto/dom/editing_utilities.h"
#include "mitto/dom/element.h"
#include "mitto/dom/html_names.h"
#include "mitto/dom/node.h"
#include "mitto/dom/pseudo_element.h"
#include "mitto/dom/style_engine.h"
#include "mitto/dom/text.h"
#include "mitto/dom/window.h"
#include "mitto/style/computed_style_constants.h"
#include "mitto/test/dom/styled_document.h"
#include "mitto/test/unit_test.h"
#include "v8/include/cppgc/persistent.h"
#include "v8/include/v8-context.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-local-handle.h"

namespace mitto {

namespace {

// A document whose elements have boxes too, which a table and a meter are
// asked for.
class BoxedDocument {
 public:
  explicit BoxedDocument(std::u16string_view markup)
      : document_(markup),
        tree_(bindings::MakeGarbageCollected<BoxTree>(*document_,
                                                      document_.Engine())) {
    Update();
  }

  Document& operator*() const { return *document_; }
  Element& ById(std::u16string_view id) const { return document_.ById(id); }
  void Update() const { tree_->Update(); }

 private:
  const StyledDocument document_;
  const cppgc::Persistent<BoxTree> tree_;
};

// A window with a context that shows the document, while it lasts.
class ShowingWindow {
 public:
  explicit ShowingWindow(Document& document)
      : timers_(v8::Isolate::GetCurrent(), v8::Local<v8::Context>()),
        window_(Window::Create()) {
    window_->SetTimers(&timers_);
    window_->SetDocument(&document);
  }
  ShowingWindow(const ShowingWindow&) = delete;
  ShowingWindow& operator=(const ShowingWindow&) = delete;
  ~ShowingWindow() { window_->SetTimers(nullptr); }

 private:
  // A window has its context while it has timers. None is set here, so they
  // need none of V8's.
  DOMTimerCoordinator timers_;
  const cppgc::Persistent<Window> window_;
};

TEST(PositionTest, Null) {
  const Position position;
  EXPECT_TRUE(position.IsNull());
  EXPECT_FALSE(position.IsConnected());
  EXPECT_TRUE(position.ComputeContainerNode() == nullptr);
  EXPECT_EQ(position.ComputeOffsetInContainerNode(), 0u);
  EXPECT_TRUE(position.ToOffsetInAnchor().IsNull());
  EXPECT_TRUE(position.ParentAnchoredEquivalent().IsNull());
  EXPECT_TRUE(position.NodeAsRangeFirstNode() == nullptr);
  EXPECT_TRUE(position.NodeAsRangePastLastNode() == nullptr);
  EXPECT_TRUE(position.GetDocument() == nullptr);
  EXPECT_TRUE(position == Position());
  // Two null positions are the same whatever their affinities are.
  EXPECT_TRUE(PositionWithAffinity(position, TextAffinity::kUpstream) ==
              PositionWithAffinity());
}

TEST(PositionTest, ContainerAndOffset) {
  const BoxedDocument document(
      u"<!DOCTYPE html><body><div id=e>ab<b id=b>c</b>def</div>");
  const Element& e = document.ById(u"e");
  const Element& b = document.ById(u"b");
  const Node& first = *e.FirstChild();
  const Node& last = *e.LastChild();

  const Position before = Position::BeforeNode(b);
  EXPECT_TRUE(before.IsBeforeAnchor());
  EXPECT_TRUE(before.AnchorNode() == &b);
  EXPECT_TRUE(before.ComputeContainerNode() == &e);
  EXPECT_EQ(before.ComputeOffsetInContainerNode(), 1u);
  EXPECT_TRUE(before.ToOffsetInAnchor() == Position(e, 1));
  EXPECT_TRUE(before.ToOffsetInAnchor() == Position::InParentBeforeNode(b));

  const Position after = Position::AfterNode(b);
  EXPECT_TRUE(after.IsAfterAnchor());
  EXPECT_TRUE(after.ComputeContainerNode() == &e);
  EXPECT_EQ(after.ComputeOffsetInContainerNode(), 2u);
  EXPECT_TRUE(after.ToOffsetInAnchor() == Position::InParentAfterNode(b));

  const Position start = Position::FirstPositionInNode(e);
  EXPECT_TRUE(start.IsOffsetInAnchor());
  EXPECT_EQ(start.OffsetInContainerNode(), 0u);
  const Position end = Position::LastPositionInNode(e);
  EXPECT_TRUE(end.IsAfterChildren());
  EXPECT_TRUE(end.ComputeContainerNode() == &e);
  EXPECT_EQ(end.ComputeOffsetInContainerNode(), 3u);

  // A text's end is an offset in it.
  EXPECT_TRUE(Position::LastPositionInNode(last) == Position(last, 3));
  EXPECT_EQ(Position::LastOffsetInNode(first), 2u);
  EXPECT_EQ(Position::LastOffsetInNode(e), 3u);

  EXPECT_TRUE(start.GetDocument() == &*document);
  EXPECT_TRUE(start.IsConnected());
}

// The same point of the tree has positions of several anchors, which are not
// equal.
TEST(PositionTest, Equality) {
  const BoxedDocument document(
      u"<!DOCTYPE html><body><div id=e><img id=i></div>");
  const Element& e = document.ById(u"e");
  const Element& i = document.ById(u"i");
  EXPECT_TRUE(Position(e, 0) == Position::FirstPositionInNode(e));
  EXPECT_FALSE(Position(e, 0) == Position::BeforeNode(i));
  EXPECT_FALSE(Position(e, 0) == Position(e, 1));
  EXPECT_FALSE(Position(e, 1) == Position::LastPositionInNode(e));
  EXPECT_FALSE(Position::BeforeNode(i) == Position::AfterNode(i));
  EXPECT_FALSE(Position(e, 0) == Position());
  EXPECT_FALSE(Position() == Position(e, 0));

  const PositionWithAffinity downstream(Position(e, 0));
  EXPECT_TRUE(downstream.Affinity() == TextAffinity::kDownstream);
  EXPECT_TRUE(downstream == PositionWithAffinity(Position(e, 0)));
  EXPECT_FALSE(downstream ==
               PositionWithAffinity(Position(e, 0), TextAffinity::kUpstream));
}

TEST(PositionTest, NodeAsRangeNodes) {
  const BoxedDocument document(
      u"<!DOCTYPE html><body><div id=e>ab<b id=b>c</b></div><p id=p></p>");
  const Element& e = document.ById(u"e");
  const Element& b = document.ById(u"b");
  const Element& p = document.ById(u"p");
  const Node& text = *e.FirstChild();

  EXPECT_TRUE(Position(e, 0).NodeAsRangeFirstNode() == &text);
  EXPECT_TRUE(Position(e, 1).NodeAsRangeFirstNode() == &b);
  EXPECT_TRUE(Position(text, 1).NodeAsRangeFirstNode() == &text);
  // An empty node is itself the first, and past the last child the next node
  // outside is.
  EXPECT_TRUE(Position(p, 0).NodeAsRangeFirstNode() == &p);
  EXPECT_TRUE(Position(e, 2).NodeAsRangeFirstNode() == &p);
  EXPECT_TRUE(Position::BeforeNode(b).NodeAsRangeFirstNode() == &b);

  EXPECT_TRUE(Position(e, 1).NodeAsRangePastLastNode() == &b);
  EXPECT_TRUE(Position(text, 1).NodeAsRangePastLastNode() == &b);
  EXPECT_TRUE(Position(e, 2).NodeAsRangePastLastNode() == &p);
  EXPECT_TRUE(Position::AfterNode(b).NodeAsRangePastLastNode() == &p);
  EXPECT_TRUE(Position::LastPositionInNode(p).NodeAsRangePastLastNode() ==
              nullptr);
}

TEST(PositionTest, ParentAnchoredEquivalent) {
  const BoxedDocument document(
      u"<!DOCTYPE html><body><div id=e>ab<img id=i></div>"
      u"<table id=t><tr><td>c</table>");
  const Element& e = document.ById(u"e");
  const Element& i = document.ById(u"i");
  const Element& t = document.ById(u"t");
  const Node& body = *t.ParentNode();
  const Node& text = *e.FirstChild();

  EXPECT_TRUE(Position(text, 1).ParentAnchoredEquivalent() ==
              Position(text, 1));
  EXPECT_TRUE(Position::BeforeNode(i).ParentAnchoredEquivalent() ==
              Position(e, 1));
  EXPECT_TRUE(Position::AfterNode(i).ParentAnchoredEquivalent() ==
              Position(e, 2));
  // Before a node that editing goes into, it is the start of that node.
  EXPECT_TRUE(Position::BeforeNode(e).ParentAnchoredEquivalent() ==
              Position(e, 0));
  EXPECT_TRUE(Position::LastPositionInNode(e).ParentAnchoredEquivalent() ==
              Position(e, 2));
  // The start and end of a table are before and after it.
  EXPECT_TRUE(Position(t, 0).ParentAnchoredEquivalent() == Position(body, 1));
  EXPECT_TRUE(Position::LastPositionInNode(t).ParentAnchoredEquivalent() ==
              Position(body, 2));
}

TEST(PositionTest, InOrBesideNode) {
  const BoxedDocument document(
      u"<!DOCTYPE html><body><div id=e>ab<img id=i></div>");
  const Element& e = document.ById(u"e");
  const Element& i = document.ById(u"i");
  EXPECT_TRUE(Position::FirstPositionInOrBeforeNode(e) == Position(e, 0));
  EXPECT_TRUE(Position::FirstPositionInOrBeforeNode(i) ==
              Position::BeforeNode(i));
  EXPECT_TRUE(Position::LastPositionInOrAfterNode(e) ==
              Position::LastPositionInNode(e));
  EXPECT_TRUE(Position::LastPositionInOrAfterNode(i) == Position::AfterNode(i));
}

TEST(PositionTest, InOrBesideNodeOfNoTree) {
  const BoxedDocument document(u"<!DOCTYPE html><body>");
  const Element& image = *(*document).CreateElement(html_names::kXhtmlNamespace,
                                                    std::nullopt, u"img");
  const Position first = Position::FirstPositionInOrBeforeNode(image);
  EXPECT_TRUE(first == Position::BeforeNode(image));
  EXPECT_FALSE(first.ComputeContainerNode());
  EXPECT_TRUE(Position::LastPositionInOrAfterNode(image) ==
              Position::LastPositionInNode(image));
}

TEST(PositionTest, CanContainRangeEndPoint) {
  const BoxedDocument document(
      u"<!DOCTYPE html><body><div id=div></div><span id=span>s</span>"
      u"<br id=br><img id=img><input id=input><textarea id=textarea></textarea>"
      u"<select id=select><option id=option>o</option></select>"
      u"<button id=button>b</button><iframe id=iframe></iframe>"
      u"<embed id=embed><progress id=progress></progress>"
      u"<hr id=hr><hr id=hr-filled>"
      u"<meter id=meter></meter><meter id=meter-plain style=appearance:none>"
      u"</meter><output id=output>o</output>"
      u"<svg id=svg><image id=image /></svg>");
  // Only a script puts something into an hr.
  document.ById(u"hr-filled")
      .ParserAppendChild((*document).CreateTextNode(u"h"));
  document.Update();

  std::vector<std::string> containing;
  for (const std::u16string_view id :
       {u"div", u"span", u"br", u"img", u"input", u"textarea", u"select",
        u"option", u"button", u"iframe", u"embed", u"progress", u"hr",
        u"hr-filled", u"meter", u"meter-plain", u"output", u"svg", u"image"}) {
    const Element& element = document.ById(id);
    // With nothing editable around it, editing passes over what no position
    // may be in, and over nothing else.
    EXPECT_EQ(EditingIgnoresContent(element),
              !CanContainRangeEndPoint(element));
    if (CanContainRangeEndPoint(element)) {
      containing.push_back(base::UTF16ToUTF8(id));
    }
  }
  EXPECT_EQ(containing, (std::vector<std::string>{
                            "div", "span", "option", "button", "hr-filled",
                            "meter-plain", "output", "svg", "image"}));
  EXPECT_TRUE(CanContainRangeEndPoint(*document));
}

TEST(PositionTest, CanContainRangeEndPointInHiddenContent) {
  const BoxedDocument document(
      u"<!DOCTYPE html><body><div style=content-visibility:hidden>"
      u"<meter id=meter style=appearance:none></meter></div>"
      u"<meter id=hiding style='appearance:none; content-visibility:hidden'>"
      u"</meter>");
  Element& meter = document.ById(u"meter");
  EXPECT_FALSE(CanContainRangeEndPoint(meter));
  // As getComputedStyle() does.
  EXPECT_TRUE((*document).GetStyleEngine()->EnsureComputedStyle(meter));
  EXPECT_TRUE(meter.GetComputedStyle());
  EXPECT_FALSE(CanContainRangeEndPoint(meter));
  // One that hides its own content is not in what is hidden.
  EXPECT_TRUE(CanContainRangeEndPoint(document.ById(u"hiding")));
}

TEST(PositionTest, PseudoElementIsNotEditable) {
  const BoxedDocument document(
      u"<!DOCTYPE html><style>#host::before { content: 'x' }</style>"
      u"<body><div id=host contenteditable>h</div><div id=plain>p</div>");
  const Element& host = document.ById(u"host");
  // Not even the host is, before a window shows it.
  EXPECT_FALSE(IsEditable(host));

  const ShowingWindow window(*document);
  EXPECT_TRUE(IsEditable(host));
  EXPECT_TRUE(IsEditable(*host.FirstChild()));
  EXPECT_FALSE(IsEditable(document.ById(u"plain")));
  const Element* const before = host.GetPseudoElement(kPseudoIdBefore);
  ASSERT_TRUE(before != nullptr);
  EXPECT_FALSE(IsEditable(*before));
  EXPECT_FALSE(IsRootEditableElement(*before));
  EXPECT_TRUE(RootEditableElementOf(*before) == nullptr);
}

TEST(PositionTest, AdjustForEditingBoundary) {
  const BoxedDocument document(
      u"<!DOCTYPE html><body><div id=plain>a<div id=host contenteditable>b"
      u"<i id=inside>c</i></div><b id=beside>d</b></div>");
  const ShowingWindow window(*document);
  const Element& plain = document.ById(u"plain");
  const Element& host = document.ById(u"host");
  const auto adjusted = [](const Position& position) {
    return AdjustForEditingBoundary(position).GetPosition();
  };

  // Beside an editing host it goes to its offset in the parent.
  EXPECT_TRUE(adjusted(Position::BeforeNode(host)) == Position(plain, 1));
  EXPECT_TRUE(adjusted(Position::AfterNode(host)) == Position(plain, 2));
  const PositionWithAffinity upstream(Position::AfterNode(host),
                                      TextAffinity::kUpstream);
  EXPECT_TRUE(
      AdjustForEditingBoundary(upstream) ==
      PositionWithAffinity(Position(plain, 2), TextAffinity::kUpstream));

  // Inside the host, and where nothing is editable, it stays as it is.
  for (const Position& position :
       {Position(host, 0), Position(*host.FirstChild(), 1),
        Position::BeforeNode(document.ById(u"inside")),
        Position::LastPositionInNode(host), Position(*plain.FirstChild(), 1),
        Position::BeforeNode(document.ById(u"beside")), Position()}) {
    EXPECT_TRUE(adjusted(position) == position);
  }
}

TEST(PositionTest, IsDisplayInsideTable) {
  const BoxedDocument document(
      u"<!DOCTYPE html><body><table id=table></table>"
      u"<table id=block style=display:block></table>"
      u"<table id=none style=display:none></table>"
      u"<div id=div style=display:table></div>");
  EXPECT_TRUE(IsDisplayInsideTable(&document.ById(u"table")));
  // It asks for the element and a box, whatever the box is.
  EXPECT_TRUE(IsDisplayInsideTable(&document.ById(u"block")));
  EXPECT_FALSE(IsDisplayInsideTable(&document.ById(u"none")));
  EXPECT_FALSE(IsDisplayInsideTable(&document.ById(u"div")));
  EXPECT_FALSE(IsDisplayInsideTable(nullptr));
}

}  // namespace

}  // namespace mitto
