// Copyright 2021 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The tests of ConsumeContainerQuerySet(), which are Blink's of
// ContainerQueryParser. Left out: ParseFeatureQuery, which gives its own set of
// features to the parser of what style() holds.
//
// Upstream: third_party/blink/renderer/core/css/parser/container_query_parser_test.cc

#include "mitto/css/container_query_parser.h"

#include <memory>
#include <string>

#include "mitto/css/container_query.h"
#include "mitto/css/css_token_stream.h"
#include "mitto/css/media_query.h"
#include "mitto/test/css/css_test_helpers.h"
#include "mitto/test/unit_test.h"

namespace mitto {

namespace {

// The text of the only query, or "<unknown>" if it holds what Blink does not
// know, or nothing if there is none.
std::u16string ParseQuery(const char16_t* text) {
  CssTokenStream stream(text);
  const scoped_refptr<const ContainerQuerySet> queries =
      ConsumeContainerQuerySet(stream, *MakeTestParserContext());
  if (!queries || queries->Queries().size() != 1) {
    return {};
  }
  const ConditionalExpNode* const condition =
      queries->Queries().front()->Condition();
  if (condition && condition->ContainsUnknown()) {
    return u"<unknown>";
  }
  return queries->CssText();
}

TEST(ContainerQueryParserTest, ParseQuery) {
  constexpr const char16_t* kQueries[] = {
      u"(width)",
      u"(min-width: 100px)",
      u"(width > 100px)",
      u"(width: 100px)",
      u"(not (width))",
      u"((not (width)) and (width))",
      u"((width) and (width))",
      u"((width) or ((width) and (not (width))))",
      u"((width > 100px) and (width > 200px))",
      u"((width) and (width) and (width))",
      u"((width) or (width) or (width))",
      u"not (width)",
      u"(width) and (height)",
      u"(width) or (height)",
  };
  for (const char16_t* text : kQueries) {
    SCOPED_TRACE(text);
    EXPECT_EQ(text, ParseQuery(text));
  }
}

// Characters that are escaped without need.
TEST(ContainerQueryParserTest, ParseQueryWithEscapes) {
  EXPECT_EQ(u"(width)", ParseQuery(u"(\\77 idth)"));
  EXPECT_EQ(u"(min-width: 100px)", ParseQuery(u"(min\\2d width: 100px)"));
}

TEST(ContainerQueryParserTest, ParseUnknownQuery) {
  constexpr const char16_t* kQueries[] = {
      u"(min-width)",
      u"((width) or (width) and (width))",
      u"((width) and (width) or (width))",
      u"((width) or (height) and (width))",
      u"((width) and (height) or (width))",
      u"((width) and (height) 50px)",
      u"((width) and (height 50px))",
      u"((width) and 50px (height))",
      u"foo(width)",
      u"size(width)",
  };
  for (const char16_t* text : kQueries) {
    SCOPED_TRACE(text);
    EXPECT_EQ(u"<unknown>", ParseQuery(text));
  }
}

}  // namespace

}  // namespace mitto
