// Copyright 2025 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The tests of ConsumeIfCondition(), which are Blink's of CSSIfParser.
//
// Upstream: third_party/blink/renderer/core/css/parser/css_if_parser_test.cc

#include "mitto/css/css_if_parser.h"

#include "mitto/css/css_token_stream.h"
#include "mitto/css/media_query.h"
#include "mitto/test/css/css_test_helpers.h"
#include "mitto/test/unit_test.h"

namespace mitto {

namespace {

bool Parses(const char16_t* text) {
  CssTokenStream stream(text);
  return !!ConsumeIfCondition(stream, *MakeTestParserContext());
}

TEST(CssIfParserTest, ConsumeValidCondition) {
  constexpr const char16_t* kConditions[] = {
      // clang-format off
      u"style(--x)",
      u"style(((--x)))",
      u"style((--x) and (--y: 10))",
      u"style((--x) and ((--y) or (not (--z))))",
      u"style(not (--x))",
      u"style(--x: var(--y))",
      u"style((--y: green) and (--x: 3))",
      u"style(((--x: 3px) and (--y: 3)) or (not (--z: 6px)))",
      u"media(screen)",
      u"media(screen and (color))",
      u"media(all and (min-width:500px))",
      u"media((min-width : 500px))",
      u"media(not (min-width : -100px))",
      u"media(only screen and (color))",
      u"media((min-width: 30em) and (max-width: 50em))",
      u"supports(transform-origin: 5% 5%)",
      u"supports(not (transform-origin: 10em 10em 10em))",
      u"supports(display: table-cell)",
      u"supports((display: table-cell))",
      u"supports((display: table-cell) and (display: list-item))",
      u"media(screen) and supports(display: table-cell)",
      u"media(screen) and (supports(display: table-cell) or style(--x))",
      u"supports(general-enclosed)",
      u"not (media(screen))",
      u"(media(screen and (color))) and (style(--x))",
      u"(media(screen and (color)) and style(--x)) or (style(not (--y)))",
      u"style(style(--x))",
      u"style(var(--x))",
      u"style(attr(data-foo))",
      u"style(var(--x): green) and style(var(--x): 3)",
      u"(style(style(--x))) and (media((color)))",
      // clang-format on
  };
  for (const char16_t* text : kConditions) {
    SCOPED_TRACE(text);
    EXPECT_TRUE(Parses(text));
  }
}

TEST(CssIfParserTest, ConsumeInvalidCondition) {
  constexpr const char16_t* kConditions[] = {
      // clang-format off
      u"invalid",
      u"style(invalid) and invalid",
      u"media(invalid) or invalid",
      u"invalid or style(invalid)",
      u"invalid or supports(invalid)",
      u"supports(invalid) and invalid",
      // clang-format on
  };
  for (const char16_t* text : kConditions) {
    SCOPED_TRACE(text);
    EXPECT_FALSE(Parses(text));
  }
}

}  // namespace

}  // namespace mitto
