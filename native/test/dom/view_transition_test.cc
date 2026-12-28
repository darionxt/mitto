// Copyright 2022 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Which elements take part in a view transition, and what a document without
// one pays, which is nothing. tests/test_page_view_transitions.py has the
// transitions themselves.

#include <string>
#include <string_view>

#include "mitto/dom/document.h"
#include "mitto/dom/document_view_transitions.h"
#include "mitto/dom/element.h"
#include "mitto/dom/view_transition_names.h"
#include "mitto/test/dom/shown_document.h"
#include "mitto/test/unit_test.h"

namespace mitto {

namespace {

// The names of those that take part in a transition of the document, or of the
// element of `scope` if that is not empty, each with a space after it. The
// user agent's style sheet names the root element.
std::u16string NamesIn(const ShownDocument& document,
                       std::u16string_view scope = {}) {
  (*document).UpdateStyleAndLayout();
  std::u16string names;
  for (const ViewTransitionParticipant& participant :
       FindViewTransitionParticipants(
           *document, scope.empty() ? nullptr : &document.ById(scope))) {
    names.append(participant.name).append(u" ");
  }
  return names;
}

}  // namespace

TEST(ViewTransitionTest, NamesInPaintOrder) {
  const ShownDocument document(
      u"<body><div id=a style='view-transition-name: a; position: relative; "
      u"z-index: 2'></div>"
      u"<div id=b style='view-transition-name: b'>"
      u"<div id=c style='view-transition-name: c'></div></div>"
      u"<div id=d style='view-transition-name: d; position: relative; "
      u"z-index: -1'></div>");
  EXPECT_TRUE(NamesIn(document) == u"root d b c a ");
  EXPECT_FALSE((*document).GetViewTransitions());

  document.SetStyle(u"b", u"view-transition-name: none");
  document.SetStyle(u"a", u"view-transition-name: a; display: none");
  EXPECT_TRUE(NamesIn(document) == u"root d c ");
}

TEST(ViewTransitionTest, NamesInScope) {
  const ShownDocument document(
      u"<body><div id=a style='view-transition-name: a; contain: layout'>"
      u"<div id=b style='view-transition-name: b'></div></div>"
      u"<div id=c style='view-transition-name: c; view-transition-scope: all'>"
      u"<div id=d style='view-transition-name: d'></div></div>");
  EXPECT_TRUE(NamesIn(document, u"a") == u"a b ");
  // Those in another scope are for its own transitions, as it is itself.
  EXPECT_TRUE(NamesIn(document) == u"root a b ");
}

// A name is one of its style sheet's tree, whoever has it.
TEST(ViewTransitionTest, NamesOfTrees) {
  const ShownDocument document(
      u"<body><style>::part(q) { view-transition-name: outer } "
      u"#a::before { content: 'x'; display: block; view-transition-name: b }"
      u"</style><div id=a><template shadowrootmode=open><style>"
      u":host { view-transition-name: host } p { view-transition-name: inner } "
      u"</style><p part=p>t</p><p part=q>t</p></template></div>");
  EXPECT_TRUE(NamesIn(document) == u"root b outer ");
}

TEST(ViewTransitionTest, NamesGivenTwice) {
  const ShownDocument document(
      u"<body><div id=a style='view-transition-name: n'></div>"
      u"<div id=b style='view-transition-name: match-element'></div>"
      u"<div id=c style='view-transition-name: match-element'></div>");
  (*document).EnsureViewTransitions();
  (*document).UpdateStyleAndLayout();
  EXPECT_TRUE(CanTakePart(*document,
                          FindViewTransitionParticipants(*document, nullptr)));
  document.SetStyle(u"b", u"view-transition-name: n");
  (*document).UpdateStyleAndLayout();
  EXPECT_FALSE(CanTakePart(*document,
                           FindViewTransitionParticipants(*document, nullptr)));
}

}  // namespace mitto
