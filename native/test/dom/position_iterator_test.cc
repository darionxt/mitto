// Copyright 2015 The Chromium Authors
// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Editing's walk over the places in a tree.
//
// Upstream: third_party/blink/renderer/core/editing/position_iterator_test.cc

#include "mitto/dom/position_iterator.h"

#include <string>
#include <vector>

#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "mitto/dom/editing_utilities.h"
#include "mitto/dom/element.h"
#include "mitto/dom/html_element.h"
#include "mitto/dom/node.h"
#include "mitto/dom/position.h"
#include "mitto/dom/text_control_element.h"
#include "mitto/dom/text_control_inner_elements.h"
#include "mitto/test/dom/editing_document.h"
#include "mitto/test/unit_test.h"

namespace mitto {

namespace {

template <typename Strategy>
std::string ToString(const PositionIteratorAlgorithm<Strategy>& it) {
  const PositionTemplate<Strategy> position1 = it.ComputePosition();
  const PositionTemplate<Strategy> position2 = it.DeprecatedComputePosition();
  std::string text =
      base::StrCat({it.AtStart() ? "S" : "-", it.AtStartOfNode() ? "S" : "-",
                    it.AtEnd() ? "E" : "-", it.AtEndOfNode() ? "E" : "-", " ",
                    Dump(it.GetNode())});
  if (it.GetNode()->IsTextNode()) {
    base::StrAppend(&text, {"@", base::NumberToString(it.OffsetInTextNode())});
  } else if (EditingIgnoresContent(*it.GetNode())) {
    base::StrAppend(&text, {"@", it.AtStartOfNode() ? "0" : "1"});
  }
  base::StrAppend(&text, {" ", Dump(position1)});
  if (position1 != position2) {
    base::StrAppend(&text, {" ", Dump(position2)});
  }
  return text;
}

template <typename Strategy>
std::vector<std::string> ScanBackward(const PositionTemplate<Strategy>& start) {
  std::vector<std::string> positions;
  for (PositionIteratorAlgorithm<Strategy> it(start); !it.AtStart();
       it.Decrement()) {
    positions.push_back(ToString(it));
  }
  return positions;
}

template <typename Strategy>
std::vector<std::string> ScanForward(const PositionTemplate<Strategy>& start) {
  std::vector<std::string> positions;
  for (PositionIteratorAlgorithm<Strategy> it(start); !it.AtEnd();
       it.Increment()) {
    positions.push_back(ToString(it));
  }
  return positions;
}

TEST(PositionIteratorTest, DecrementWithCollapsedSpace) {
  const EditingDocument document(u"<p> abc </p>|");
  const std::vector<std::string> expected = {
      "---E BODY BODY@afterChildren",
      "---E P P@afterChildren",
      "---E #text \" abc \"@5 #text \" abc \"@offsetInAnchor[5]",
      "---- #text \" abc \"@4 #text \" abc \"@offsetInAnchor[4]",
      "---- #text \" abc \"@3 #text \" abc \"@offsetInAnchor[3]",
      "---- #text \" abc \"@2 #text \" abc \"@offsetInAnchor[2]",
      "---- #text \" abc \"@1 #text \" abc \"@offsetInAnchor[1]",
      "-S-- #text \" abc \"@0 #text \" abc \"@offsetInAnchor[0]",
      "-S-- P P@offsetInAnchor[0]",
      "-S-- BODY BODY@offsetInAnchor[0]",
      "---- HTML HTML@offsetInAnchor[1]",
      "-S-E HEAD HEAD@beforeAnchor HEAD@offsetInAnchor[0]",
      "-S-- HTML HTML@offsetInAnchor[0]",
  };
  EXPECT_EQ(ScanBackward(document.Focus()), expected);
  EXPECT_EQ(ScanBackward(ToPositionInFlatTree(document.Focus())), expected);
}

TEST(PositionIteratorTest, DecrementWithCommentEmpty) {
  const EditingDocument document(u"<p>a<br>b<br><!----><br>c</p>|");
  const std::vector<std::string> expected = {
      "---E BODY BODY@afterChildren",
      "---E P P@afterChildren",
      "---E #text \"c\"@1 #text \"c\"@offsetInAnchor[1]",
      "-S-- #text \"c\"@0 #text \"c\"@offsetInAnchor[0]",
      "---- P P@offsetInAnchor[6]",
      "---E BR@1 BR@afterAnchor",
      "-S-- BR@0 BR@beforeAnchor",
      "---- P P@offsetInAnchor[5]",
      // An empty comment is at its start and at its end.
      "-S-E #comment@0 #comment@beforeAnchor",
      "---- P P@offsetInAnchor[4]",
      "---E BR@1 BR@afterAnchor",
      "-S-- BR@0 BR@beforeAnchor",
      "---- P P@offsetInAnchor[3]",
      "---E #text \"b\"@1 #text \"b\"@offsetInAnchor[1]",
      "-S-- #text \"b\"@0 #text \"b\"@offsetInAnchor[0]",
      "---- P P@offsetInAnchor[2]",
      "---E BR@1 BR@afterAnchor",
      "-S-- BR@0 BR@beforeAnchor",
      "---- P P@offsetInAnchor[1]",
      "---E #text \"a\"@1 #text \"a\"@offsetInAnchor[1]",
      "-S-- #text \"a\"@0 #text \"a\"@offsetInAnchor[0]",
      "-S-- P P@offsetInAnchor[0]",
      "-S-- BODY BODY@offsetInAnchor[0]",
      "---- HTML HTML@offsetInAnchor[1]",
      "-S-E HEAD HEAD@beforeAnchor HEAD@offsetInAnchor[0]",
      "-S-- HTML HTML@offsetInAnchor[0]",
  };
  EXPECT_EQ(ScanBackward(document.Focus()), expected);
  EXPECT_EQ(ScanBackward(ToPositionInFlatTree(document.Focus())), expected);
}

TEST(PositionIteratorTest, DecrementWithCommentNotEmpty) {
  const EditingDocument document(u"<p>a<br>b<br><!--XYZ--><br>c</p>|");
  const std::vector<std::string> expected = {
      "---E BODY BODY@afterChildren",
      "---E P P@afterChildren",
      "---E #text \"c\"@1 #text \"c\"@offsetInAnchor[1]",
      "-S-- #text \"c\"@0 #text \"c\"@offsetInAnchor[0]",
      "---- P P@offsetInAnchor[6]",
      "---E BR@1 BR@afterAnchor",
      "-S-- BR@0 BR@beforeAnchor",
      "---- P P@offsetInAnchor[5]",
      // One that is not is only at its end.
      "---E #comment@1 #comment@afterAnchor",
      "---- P P@offsetInAnchor[4]",
      "---E BR@1 BR@afterAnchor",
      "-S-- BR@0 BR@beforeAnchor",
      "---- P P@offsetInAnchor[3]",
      "---E #text \"b\"@1 #text \"b\"@offsetInAnchor[1]",
      "-S-- #text \"b\"@0 #text \"b\"@offsetInAnchor[0]",
      "---- P P@offsetInAnchor[2]",
      "---E BR@1 BR@afterAnchor",
      "-S-- BR@0 BR@beforeAnchor",
      "---- P P@offsetInAnchor[1]",
      "---E #text \"a\"@1 #text \"a\"@offsetInAnchor[1]",
      "-S-- #text \"a\"@0 #text \"a\"@offsetInAnchor[0]",
      "-S-- P P@offsetInAnchor[0]",
      "-S-- BODY BODY@offsetInAnchor[0]",
      "---- HTML HTML@offsetInAnchor[1]",
      "-S-E HEAD HEAD@beforeAnchor HEAD@offsetInAnchor[0]",
      "-S-- HTML HTML@offsetInAnchor[0]",
  };
  EXPECT_EQ(ScanBackward(document.Focus()), expected);
  EXPECT_EQ(ScanBackward(ToPositionInFlatTree(document.Focus())), expected);
}

TEST(PositionIteratorTest, DecrementWithInlineElement) {
  const EditingDocument document(u"<p><a><b>ABC</b></a><i><s>DEF</s></i></p>|");
  const std::vector<std::string> expected = {
      "---E BODY BODY@afterChildren",
      "---E P P@afterChildren",
      "---E I I@afterChildren",
      "---E S S@afterChildren",
      "---E #text \"DEF\"@3 #text \"DEF\"@offsetInAnchor[3]",
      "---- #text \"DEF\"@2 #text \"DEF\"@offsetInAnchor[2]",
      "---- #text \"DEF\"@1 #text \"DEF\"@offsetInAnchor[1]",
      "-S-- #text \"DEF\"@0 #text \"DEF\"@offsetInAnchor[0]",
      "-S-- S S@offsetInAnchor[0]",
      "-S-- I I@offsetInAnchor[0]",
      "---- P P@offsetInAnchor[1]",
      "---E A A@afterChildren",
      "---E B B@afterChildren",
      "---E #text \"ABC\"@3 #text \"ABC\"@offsetInAnchor[3]",
      "---- #text \"ABC\"@2 #text \"ABC\"@offsetInAnchor[2]",
      "---- #text \"ABC\"@1 #text \"ABC\"@offsetInAnchor[1]",
      "-S-- #text \"ABC\"@0 #text \"ABC\"@offsetInAnchor[0]",
      "-S-- B B@offsetInAnchor[0]",
      "-S-- A A@offsetInAnchor[0]",
      "-S-- P P@offsetInAnchor[0]",
      "-S-- BODY BODY@offsetInAnchor[0]",
      "---- HTML HTML@offsetInAnchor[1]",
      "-S-E HEAD HEAD@beforeAnchor HEAD@offsetInAnchor[0]",
      "-S-- HTML HTML@offsetInAnchor[0]",
  };
  EXPECT_EQ(ScanBackward(document.Focus()), expected);
  EXPECT_EQ(ScanBackward(ToPositionInFlatTree(document.Focus())), expected);
}

// What a walk back comes by before the `<input>` of `kInput`.
constexpr std::u16string_view kInput = u"ABC<input value=123>XYZ";

std::vector<std::string> WithPlacesBeforeInput(std::vector<std::string> from) {
  for (const char* const place : {
           "---- BODY BODY@offsetInAnchor[1]",
           "---E #text \"ABC\"@3 #text \"ABC\"@offsetInAnchor[3]",
           "---- #text \"ABC\"@2 #text \"ABC\"@offsetInAnchor[2]",
           "---- #text \"ABC\"@1 #text \"ABC\"@offsetInAnchor[1]",
           "-S-- #text \"ABC\"@0 #text \"ABC\"@offsetInAnchor[0]",
           "-S-- BODY BODY@offsetInAnchor[0]",
           "---- HTML HTML@offsetInAnchor[1]",
           "-S-E HEAD HEAD@beforeAnchor HEAD@offsetInAnchor[0]",
           "-S-- HTML HTML@offsetInAnchor[0]",
       }) {
    from.push_back(place);
  }
  return from;
}

// The flat tree has "ABC" <input><div>"123"</div></input> "XYZ", and a walk
// from outside does not go into the control.
TEST(PositionIteratorTest, DecrementFromInputElement) {
  const EditingDocument document(kInput);
  const Node& input = *document->Body()->FirstChild()->NextSibling();
  const std::vector<std::string> from_end = WithPlacesBeforeInput(
      {"---E INPUT@1 INPUT@afterAnchor",
       "-S-E INPUT@0 INPUT@beforeAnchor INPUT@afterAnchor"});
  EXPECT_EQ(ScanBackward(PositionInFlatTree::LastPositionInNode(input)),
            from_end);
  EXPECT_EQ(ScanBackward(PositionInFlatTree::AfterNode(input)), from_end);
  EXPECT_EQ(ScanBackward(PositionInFlatTree(input, 1)), from_end);

  const std::vector<std::string> from_start = WithPlacesBeforeInput(
      {"-S-- INPUT@0 INPUT@offsetInAnchor[0] INPUT@beforeAnchor"});
  EXPECT_EQ(ScanBackward(PositionInFlatTree::BeforeNode(input)), from_start);
  EXPECT_EQ(ScanBackward(PositionInFlatTree(input, 0)), from_start);
}

// Nor does one from inside leave it.
TEST(PositionIteratorTest, DecrementFromInnerEditor) {
  const EditingDocument document(kInput);
  auto& input =
      static_cast<Element&>(*document->Body()->FirstChild()->NextSibling());
  const std::vector<std::string> expected = {
      "---E DIV DIV@afterChildren",
      "---E #text \"123\"@3 #text \"123\"@offsetInAnchor[3]",
      "---- #text \"123\"@2 #text \"123\"@offsetInAnchor[2]",
      "---- #text \"123\"@1 #text \"123\"@offsetInAnchor[1]",
      "-S-- #text \"123\"@0 #text \"123\"@offsetInAnchor[0]",
      "-S-- DIV DIV@offsetInAnchor[0]",
  };
  EXPECT_EQ(ScanBackward(PositionInFlatTree::AfterNode(
                *AsTextControl(input)->InnerEditorElement())),
            expected);
}

TEST(PositionIteratorTest, IncrementFromInputElement) {
  const EditingDocument document(kInput);
  const Node& input = *document->Body()->FirstChild()->NextSibling();
  const std::vector<std::string> from_end = {
      "---E INPUT@1 INPUT@afterAnchor",
      "---- BODY BODY@offsetInAnchor[2]",
      "-S-- #text \"XYZ\"@0 #text \"XYZ\"@offsetInAnchor[0]",
      "---- #text \"XYZ\"@1 #text \"XYZ\"@offsetInAnchor[1]",
      "---- #text \"XYZ\"@2 #text \"XYZ\"@offsetInAnchor[2]",
      "---E #text \"XYZ\"@3 #text \"XYZ\"@offsetInAnchor[3]",
      "---E BODY BODY@afterChildren",
      "---E HTML HTML@afterChildren",
  };
  EXPECT_EQ(ScanForward(PositionInFlatTree::LastPositionInNode(input)),
            from_end);
  EXPECT_EQ(ScanForward(PositionInFlatTree::AfterNode(input)), from_end);
  EXPECT_EQ(ScanForward(PositionInFlatTree(input, 1)), from_end);

  // One from its start goes into it.
  const std::vector<std::string> from_start = {
      "-S-- INPUT@0 INPUT@offsetInAnchor[0] INPUT@beforeAnchor",
      "-S-- DIV DIV@offsetInAnchor[0]",
      "-S-- #text \"123\"@0 #text \"123\"@offsetInAnchor[0]",
      "---- #text \"123\"@1 #text \"123\"@offsetInAnchor[1]",
      "---- #text \"123\"@2 #text \"123\"@offsetInAnchor[2]",
      "---E #text \"123\"@3 #text \"123\"@offsetInAnchor[3]",
      "---E DIV DIV@afterChildren",
  };
  EXPECT_EQ(ScanForward(PositionInFlatTree::BeforeNode(input)), from_start);
  EXPECT_EQ(ScanForward(PositionInFlatTree(input, 0)), from_start);
}

// For http://crbug.com/695317
TEST(PositionIteratorTest, DecrementWithInputElement) {
  const EditingDocument document(u"123<input id=target value='abc'>|");
  const std::vector<std::string> expected = {
      "---E BODY BODY@afterChildren",
      "---E INPUT id=\"target\"@1 INPUT id=\"target\"@afterAnchor",
      "-S-- INPUT id=\"target\"@0 INPUT id=\"target\"@beforeAnchor",
      "---- BODY BODY@offsetInAnchor[1]",
      "---E #text \"123\"@3 #text \"123\"@offsetInAnchor[3]",
      "---- #text \"123\"@2 #text \"123\"@offsetInAnchor[2]",
      "---- #text \"123\"@1 #text \"123\"@offsetInAnchor[1]",
      "-S-- #text \"123\"@0 #text \"123\"@offsetInAnchor[0]",
      "-S-- BODY BODY@offsetInAnchor[0]",
      "---- HTML HTML@offsetInAnchor[1]",
      "-S-E HEAD HEAD@beforeAnchor HEAD@offsetInAnchor[0]",
      "-S-- HTML HTML@offsetInAnchor[0]",
  };
  EXPECT_EQ(ScanBackward(document.Focus()), expected);
}

TEST(PositionIteratorTest, DecrementWithNoChildren) {
  const EditingDocument document(u"abc<br>def<img><br>|");
  const std::vector<std::string> expected = {
      "---E BODY BODY@afterChildren",
      "---E BR@1 BR@afterAnchor",
      "-S-- BR@0 BR@beforeAnchor",
      "---- BODY BODY@offsetInAnchor[4]",
      "---E IMG@1 IMG@afterAnchor",
      "-S-- IMG@0 IMG@beforeAnchor",
      "---- BODY BODY@offsetInAnchor[3]",
      "---E #text \"def\"@3 #text \"def\"@offsetInAnchor[3]",
      "---- #text \"def\"@2 #text \"def\"@offsetInAnchor[2]",
      "---- #text \"def\"@1 #text \"def\"@offsetInAnchor[1]",
      "-S-- #text \"def\"@0 #text \"def\"@offsetInAnchor[0]",
      "---- BODY BODY@offsetInAnchor[2]",
      "---E BR@1 BR@afterAnchor",
      "-S-- BR@0 BR@beforeAnchor",
      "---- BODY BODY@offsetInAnchor[1]",
      "---E #text \"abc\"@3 #text \"abc\"@offsetInAnchor[3]",
      "---- #text \"abc\"@2 #text \"abc\"@offsetInAnchor[2]",
      "---- #text \"abc\"@1 #text \"abc\"@offsetInAnchor[1]",
      "-S-- #text \"abc\"@0 #text \"abc\"@offsetInAnchor[0]",
      "-S-- BODY BODY@offsetInAnchor[0]",
      "---- HTML HTML@offsetInAnchor[1]",
      "-S-E HEAD HEAD@beforeAnchor HEAD@offsetInAnchor[0]",
      "-S-- HTML HTML@offsetInAnchor[0]",
  };
  EXPECT_EQ(ScanBackward(document.Focus()), expected);
  EXPECT_EQ(ScanBackward(ToPositionInFlatTree(document.Focus())), expected);
}

TEST(PositionIteratorTest, DecrementWithSelectElement) {
  const EditingDocument document(
      u"123<select id=target><option>1</option><option>2</option></select>|");
  const std::vector<std::string> expected = {
      "---E BODY BODY@afterChildren",
      "---E SELECT id=\"target\"@1 SELECT id=\"target\"@afterAnchor",
      "-S-E SELECT id=\"target\"@0 SELECT id=\"target\"@beforeAnchor SELECT "
      "id=\"target\"@afterAnchor",
      "---- BODY BODY@offsetInAnchor[1]",
      "---E #text \"123\"@3 #text \"123\"@offsetInAnchor[3]",
      "---- #text \"123\"@2 #text \"123\"@offsetInAnchor[2]",
      "---- #text \"123\"@1 #text \"123\"@offsetInAnchor[1]",
      "-S-- #text \"123\"@0 #text \"123\"@offsetInAnchor[0]",
      "-S-- BODY BODY@offsetInAnchor[0]",
      "---- HTML HTML@offsetInAnchor[1]",
      "-S-E HEAD HEAD@beforeAnchor HEAD@offsetInAnchor[0]",
      "-S-- HTML HTML@offsetInAnchor[0]",
  };
  EXPECT_EQ(ScanBackward(document.Focus()), expected);
}

TEST(PositionIteratorTest, DecrementWithTextAreaElement) {
  const EditingDocument document(u"123<textarea id=target>456</textarea>|");
  const std::vector<std::string> expected = {
      "---E BODY BODY@afterChildren",
      "---E TEXTAREA id=\"target\"@1 TEXTAREA id=\"target\"@afterAnchor",
      "-S-E TEXTAREA id=\"target\"@0 TEXTAREA id=\"target\"@beforeAnchor "
      "TEXTAREA id=\"target\"@afterAnchor",
      "---- BODY BODY@offsetInAnchor[1]",
      "---E #text \"123\"@3 #text \"123\"@offsetInAnchor[3]",
      "---- #text \"123\"@2 #text \"123\"@offsetInAnchor[2]",
      "---- #text \"123\"@1 #text \"123\"@offsetInAnchor[1]",
      "-S-- #text \"123\"@0 #text \"123\"@offsetInAnchor[0]",
      "-S-- BODY BODY@offsetInAnchor[0]",
      "---- HTML HTML@offsetInAnchor[1]",
      "-S-E HEAD HEAD@beforeAnchor HEAD@offsetInAnchor[0]",
      "-S-- HTML HTML@offsetInAnchor[0]",
  };
  EXPECT_EQ(ScanBackward(document.Focus()), expected);
}

TEST(PositionIteratorTest, IncrementWithCollapsedSpace) {
  const EditingDocument document(u"|<p> abc </p>");
  const std::vector<std::string> expected = {
      "-S-- BODY BODY@offsetInAnchor[0]",
      "-S-- P P@offsetInAnchor[0]",
      "-S-- #text \" abc \"@0 #text \" abc \"@offsetInAnchor[0]",
      "---- #text \" abc \"@1 #text \" abc \"@offsetInAnchor[1]",
      "---- #text \" abc \"@2 #text \" abc \"@offsetInAnchor[2]",
      "---- #text \" abc \"@3 #text \" abc \"@offsetInAnchor[3]",
      "---- #text \" abc \"@4 #text \" abc \"@offsetInAnchor[4]",
      "---E #text \" abc \"@5 #text \" abc \"@offsetInAnchor[5]",
      "---E P P@afterChildren",
      "---E BODY BODY@afterChildren",
      "---E HTML HTML@afterChildren",
  };
  EXPECT_EQ(ScanForward(document.Focus()), expected);
  EXPECT_EQ(ScanForward(ToPositionInFlatTree(document.Focus())), expected);
}

TEST(PositionIteratorTest, IncrementWithCommentEmpty) {
  const EditingDocument document(u"|<p>a<br>b<!---->c</p>");
  const std::vector<std::string> expected = {
      "-S-- BODY BODY@offsetInAnchor[0]",
      "-S-- P P@offsetInAnchor[0]",
      "-S-- #text \"a\"@0 #text \"a\"@offsetInAnchor[0]",
      "---E #text \"a\"@1 #text \"a\"@offsetInAnchor[1]",
      "---- P P@offsetInAnchor[1]",
      "-S-- BR@0 BR@beforeAnchor",
      "---E BR@1 BR@afterAnchor",
      "---- P P@offsetInAnchor[2]",
      "-S-- #text \"b\"@0 #text \"b\"@offsetInAnchor[0]",
      "---E #text \"b\"@1 #text \"b\"@offsetInAnchor[1]",
      "---- P P@offsetInAnchor[3]",
      // An empty comment is at its start and at its end.
      "-S-E #comment@0 #comment@beforeAnchor",
      "---- P P@offsetInAnchor[4]",
      "-S-- #text \"c\"@0 #text \"c\"@offsetInAnchor[0]",
      "---E #text \"c\"@1 #text \"c\"@offsetInAnchor[1]",
      "---E P P@afterChildren",
      "---E BODY BODY@afterChildren",
      "---E HTML HTML@afterChildren",
  };
  EXPECT_EQ(ScanForward(document.Focus()), expected);
  EXPECT_EQ(ScanForward(ToPositionInFlatTree(document.Focus())), expected);
}

TEST(PositionIteratorTest, IncrementWithCommentNonEmpty) {
  const EditingDocument document(u"|<p>a<br>b<!--XYZ-->c</p>");
  const std::vector<std::string> expected = {
      "-S-- BODY BODY@offsetInAnchor[0]",
      "-S-- P P@offsetInAnchor[0]",
      "-S-- #text \"a\"@0 #text \"a\"@offsetInAnchor[0]",
      "---E #text \"a\"@1 #text \"a\"@offsetInAnchor[1]",
      "---- P P@offsetInAnchor[1]",
      "-S-- BR@0 BR@beforeAnchor",
      "---E BR@1 BR@afterAnchor",
      "---- P P@offsetInAnchor[2]",
      "-S-- #text \"b\"@0 #text \"b\"@offsetInAnchor[0]",
      "---E #text \"b\"@1 #text \"b\"@offsetInAnchor[1]",
      "---- P P@offsetInAnchor[3]",
      // One that is not is only at its start.
      "-S-- #comment@0 #comment@beforeAnchor",
      "---- P P@offsetInAnchor[4]",
      "-S-- #text \"c\"@0 #text \"c\"@offsetInAnchor[0]",
      "---E #text \"c\"@1 #text \"c\"@offsetInAnchor[1]",
      "---E P P@afterChildren",
      "---E BODY BODY@afterChildren",
      "---E HTML HTML@afterChildren",
  };
  EXPECT_EQ(ScanForward(document.Focus()), expected);
  EXPECT_EQ(ScanForward(ToPositionInFlatTree(document.Focus())), expected);
}

TEST(PositionIteratorTest, IncrementWithInlineElement) {
  const EditingDocument document(
      u"|<p><a><b>ABC</b></a>DEF<i><s>GHI</s></i></p>");
  const std::vector<std::string> expected = {
      "-S-- BODY BODY@offsetInAnchor[0]",
      "-S-- P P@offsetInAnchor[0]",
      "-S-- A A@offsetInAnchor[0]",
      "-S-- B B@offsetInAnchor[0]",
      "-S-- #text \"ABC\"@0 #text \"ABC\"@offsetInAnchor[0]",
      "---- #text \"ABC\"@1 #text \"ABC\"@offsetInAnchor[1]",
      "---- #text \"ABC\"@2 #text \"ABC\"@offsetInAnchor[2]",
      "---E #text \"ABC\"@3 #text \"ABC\"@offsetInAnchor[3]",
      "---E B B@afterChildren",
      "---E A A@afterChildren",
      "---- P P@offsetInAnchor[1]",
      "-S-- #text \"DEF\"@0 #text \"DEF\"@offsetInAnchor[0]",
      "---- #text \"DEF\"@1 #text \"DEF\"@offsetInAnchor[1]",
      "---- #text \"DEF\"@2 #text \"DEF\"@offsetInAnchor[2]",
      "---E #text \"DEF\"@3 #text \"DEF\"@offsetInAnchor[3]",
      "---- P P@offsetInAnchor[2]",
      "-S-- I I@offsetInAnchor[0]",
      "-S-- S S@offsetInAnchor[0]",
      "-S-- #text \"GHI\"@0 #text \"GHI\"@offsetInAnchor[0]",
      "---- #text \"GHI\"@1 #text \"GHI\"@offsetInAnchor[1]",
      "---- #text \"GHI\"@2 #text \"GHI\"@offsetInAnchor[2]",
      "---E #text \"GHI\"@3 #text \"GHI\"@offsetInAnchor[3]",
      "---E S S@afterChildren",
      "---E I I@afterChildren",
      "---E P P@afterChildren",
      "---E BODY BODY@afterChildren",
      "---E HTML HTML@afterChildren",
  };
  EXPECT_EQ(ScanForward(document.Focus()), expected);
  EXPECT_EQ(ScanForward(ToPositionInFlatTree(document.Focus())), expected);
}

// For http://crbug.com/695317
TEST(PositionIteratorTest, IncrementWithInputElement) {
  const EditingDocument document(u"|<input id=target value='abc'>123");
  const std::vector<std::string> expected = {
      "-S-- BODY BODY@offsetInAnchor[0]",
      "-S-- INPUT id=\"target\"@0 INPUT id=\"target\"@beforeAnchor",
      "---E INPUT id=\"target\"@1 INPUT id=\"target\"@afterAnchor",
      "---- BODY BODY@offsetInAnchor[1]",
      "-S-- #text \"123\"@0 #text \"123\"@offsetInAnchor[0]",
      "---- #text \"123\"@1 #text \"123\"@offsetInAnchor[1]",
      "---- #text \"123\"@2 #text \"123\"@offsetInAnchor[2]",
      "---E #text \"123\"@3 #text \"123\"@offsetInAnchor[3]",
      "---E BODY BODY@afterChildren",
      "---E HTML HTML@afterChildren",
  };
  EXPECT_EQ(ScanForward(document.Focus()), expected);
}

TEST(PositionIteratorTest, IncrementWithNoChildren) {
  const EditingDocument document(u"|abc<br>def<img><br>");
  const std::vector<std::string> expected = {
      "-S-- #text \"abc\"@0 #text \"abc\"@offsetInAnchor[0]",
      "---- #text \"abc\"@1 #text \"abc\"@offsetInAnchor[1]",
      "---- #text \"abc\"@2 #text \"abc\"@offsetInAnchor[2]",
      "---E #text \"abc\"@3 #text \"abc\"@offsetInAnchor[3]",
      "---- BODY BODY@offsetInAnchor[1]",
      "-S-- BR@0 BR@beforeAnchor",
      "---E BR@1 BR@afterAnchor",
      "---- BODY BODY@offsetInAnchor[2]",
      "-S-- #text \"def\"@0 #text \"def\"@offsetInAnchor[0]",
      "---- #text \"def\"@1 #text \"def\"@offsetInAnchor[1]",
      "---- #text \"def\"@2 #text \"def\"@offsetInAnchor[2]",
      "---E #text \"def\"@3 #text \"def\"@offsetInAnchor[3]",
      "---- BODY BODY@offsetInAnchor[3]",
      "-S-- IMG@0 IMG@beforeAnchor",
      "---E IMG@1 IMG@afterAnchor",
      "---- BODY BODY@offsetInAnchor[4]",
      "-S-- BR@0 BR@beforeAnchor",
      "---E BR@1 BR@afterAnchor",
      "---E BODY BODY@afterChildren",
      "---E HTML HTML@afterChildren",
  };
  EXPECT_EQ(ScanForward(document.Focus()), expected);
  EXPECT_EQ(ScanForward(ToPositionInFlatTree(document.Focus())), expected);
}

TEST(PositionIteratorTest, IncrementWithSelectElement) {
  const EditingDocument document(
      u"|<select id=target><option>1</option><option>2</option></select>123");
  const std::vector<std::string> expected = {
      "-S-- BODY BODY@offsetInAnchor[0]",
      "-S-E SELECT id=\"target\"@0 SELECT id=\"target\"@beforeAnchor SELECT "
      "id=\"target\"@afterAnchor",
      "---E SELECT id=\"target\"@1 SELECT id=\"target\"@afterAnchor",
      "---- BODY BODY@offsetInAnchor[1]",
      "-S-- #text \"123\"@0 #text \"123\"@offsetInAnchor[0]",
      "---- #text \"123\"@1 #text \"123\"@offsetInAnchor[1]",
      "---- #text \"123\"@2 #text \"123\"@offsetInAnchor[2]",
      "---E #text \"123\"@3 #text \"123\"@offsetInAnchor[3]",
      "---E BODY BODY@afterChildren",
      "---E HTML HTML@afterChildren",
  };
  EXPECT_EQ(ScanForward(document.Focus()), expected);
}

TEST(PositionIteratorTest, IncrementWithTextAreaElement) {
  const EditingDocument document(u"|<textarea id=target>123</textarea>456");
  const std::vector<std::string> expected = {
      "-S-- BODY BODY@offsetInAnchor[0]",
      "-S-E TEXTAREA id=\"target\"@0 TEXTAREA id=\"target\"@beforeAnchor "
      "TEXTAREA id=\"target\"@afterAnchor",
      "---E TEXTAREA id=\"target\"@1 TEXTAREA id=\"target\"@afterAnchor",
      "---- BODY BODY@offsetInAnchor[1]",
      "-S-- #text \"456\"@0 #text \"456\"@offsetInAnchor[0]",
      "---- #text \"456\"@1 #text \"456\"@offsetInAnchor[1]",
      "---- #text \"456\"@2 #text \"456\"@offsetInAnchor[2]",
      "---E #text \"456\"@3 #text \"456\"@offsetInAnchor[3]",
      "---E BODY BODY@afterChildren",
      "---E HTML HTML@afterChildren",
  };
  EXPECT_EQ(ScanForward(document.Focus()), expected);
}

// http://crbug.com/1392758
TEST(PositionIteratorTest, DecrementWithTextAreaFromAfterChildren) {
  const EditingDocument document(u"<textarea>abc</textarea>");
  const Element& body = *document->Body();
  const std::vector<std::string> expected = {
      "---E BODY BODY@afterChildren",
      "---E TEXTAREA@1 TEXTAREA@afterAnchor",
      "-S-E TEXTAREA@0 TEXTAREA@beforeAnchor TEXTAREA@afterAnchor",
      "-S-- BODY BODY@offsetInAnchor[0]",
      "---- HTML HTML@offsetInAnchor[1]",
      "-S-E HEAD HEAD@beforeAnchor HEAD@offsetInAnchor[0]",
      "-S-- HTML HTML@offsetInAnchor[0]",
  };
  EXPECT_EQ(ScanBackward(Position(body, 1)), expected);
  EXPECT_EQ(ScanBackward(Position::LastPositionInNode(body)), expected);
}

// The flat tree has a slot's nodes in the slot, and not the shadow root.
TEST(PositionIteratorTest, IncrementThroughShadowTree) {
  const EditingDocument document(
      u"|<p id=host><template shadowrootmode=open>a<slot "
      u"id=s></slot></template>"
      u"<b>c</b><i slot=x>d</i></p>");
  EXPECT_EQ(ScanForward(ToPositionInFlatTree(document.Focus())),
            (std::vector<std::string>{
                "-S-- BODY BODY@offsetInAnchor[0]",
                "-S-- P id=\"host\" P id=\"host\"@offsetInAnchor[0]",
                "-S-- #text \"a\"@0 #text \"a\"@offsetInAnchor[0]",
                "---E #text \"a\"@1 #text \"a\"@offsetInAnchor[1]",
                "---- P id=\"host\" P id=\"host\"@offsetInAnchor[1]",
                "-S-- SLOT id=\"s\" SLOT id=\"s\"@offsetInAnchor[0]",
                "-S-- B B@offsetInAnchor[0]",
                "-S-- #text \"c\"@0 #text \"c\"@offsetInAnchor[0]",
                "---E #text \"c\"@1 #text \"c\"@offsetInAnchor[1]",
                "---E B B@afterChildren",
                "---E SLOT id=\"s\" SLOT id=\"s\"@afterChildren",
                "---E P id=\"host\" P id=\"host\"@afterChildren",
                "---E BODY BODY@afterChildren",
                "---E HTML HTML@afterChildren",
            }));
}

// The walk goes by grapheme clusters, and over a text without a box at once.
TEST(PositionIteratorTest, StepsInText) {
  const EditingDocument document(
      u"<p id=p>a\u0301b</p><p id=none style=display:none>cd</p>");
  EXPECT_EQ(
      ScanForward(Position(document.ChildOf(u"p"), 0)),
      (std::vector<std::string>{
          "-S-- #text \"a\u0301b\"@0 #text \"a\u0301b\"@offsetInAnchor[0]",
          "---- #text \"a\u0301b\"@2 #text \"a\u0301b\"@offsetInAnchor[2]",
          "---E #text \"a\u0301b\"@3 #text \"a\u0301b\"@offsetInAnchor[3]",
          "---E P id=\"p\" P id=\"p\"@afterChildren",
          "---- BODY BODY@offsetInAnchor[1]",
          "-S-- P id=\"none\" P id=\"none\"@offsetInAnchor[0]",
          "-S-- #text \"cd\"@0 #text \"cd\"@offsetInAnchor[0]",
          "---E P id=\"none\" P id=\"none\"@afterChildren",
          "---E BODY BODY@afterChildren",
          "---E HTML HTML@afterChildren",
      }));
}

TEST(PositionIteratorTest, NullPosition) {
  PositionIterator dom_iterator((Position()));
  PositionIteratorInFlatTree flat_iterator((PositionInFlatTree()));
  const auto expect_null = [&] {
    EXPECT_TRUE(dom_iterator.ComputePosition().IsNull());
    EXPECT_TRUE(flat_iterator.ComputePosition().IsNull());
    EXPECT_TRUE(dom_iterator.DeprecatedComputePosition().IsNull());
    EXPECT_TRUE(flat_iterator.DeprecatedComputePosition().IsNull());
  };
  expect_null();
  dom_iterator.Increment();
  flat_iterator.Increment();
  expect_null();
  dom_iterator.Decrement();
  flat_iterator.Decrement();
  expect_null();
}

}  // namespace

}  // namespace mitto
