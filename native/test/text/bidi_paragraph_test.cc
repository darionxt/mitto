// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/platform/text/bidi_paragraph_test.cc

#include "mitto/text/bidi_paragraph.h"

#include <optional>
#include <string_view>
#include <vector>

#include "mitto/test/unit_test.h"
#include "mitto/text/text_direction.h"

namespace mitto::text {

namespace {

TEST(BidiParagraph, SetParagraphHeuristicLtr) {
  const BidiParagraph bidi(u"abc", std::nullopt);
  EXPECT_EQ(bidi.BaseDirection(), TextDirection::kLtr);
}

TEST(BidiParagraph, SetParagraphHeuristicRtl) {
  const BidiParagraph bidi(u"\u05D0\u05D1\u05D2", std::nullopt);
  EXPECT_EQ(bidi.BaseDirection(), TextDirection::kRtl);
}

TEST(BidiParagraph, GetLogicalRuns) {
  const BidiParagraph bidi(u"\u05D0\u05D1\u05D2 abc \u05D3\u05D4\u05D5",
                           TextDirection::kRtl);
  EXPECT_TRUE(bidi.GetLogicalRuns() == std::vector<BidiParagraph::Run>(
                                           {{0, 4, 1}, {4, 7, 2}, {7, 11, 1}}));
}

// Not one of Blink's tests.
TEST(BidiParagraph, GetVisualRuns) {
  const BidiParagraph bidi(u"a \u05D0\u05D1 1", TextDirection::kLtr);
  EXPECT_FALSE(bidi.IsUnidirectional());
  EXPECT_TRUE(bidi.GetLogicalRuns() == std::vector<BidiParagraph::Run>(
                                           {{0, 2, 0}, {2, 5, 1}, {5, 6, 2}}));
  EXPECT_TRUE(bidi.GetVisualRuns() == std::vector<BidiParagraph::Run>(
                                          {{0, 2, 0}, {5, 6, 2}, {2, 5, 1}}));
  const UBiDiLevel levels[] = {0, 1, 2, 1, 0};
  EXPECT_EQ(BidiParagraph::IndicesInVisualOrder(levels),
            std::vector<int32_t>({0, 3, 2, 1, 4}));
}

TEST(BidiParagraph, BaseDirectionForString) {
  const struct {
    std::u16string_view text;
    std::optional<TextDirection> direction_line_feed;
    std::optional<TextDirection> direction_no_stop;
  } kCases[] = {
      {u"A", TextDirection::kLtr, std::nullopt},
      {u"\u05D0", TextDirection::kRtl, std::nullopt},
      // "!" is a neutral character in the ASCII range.
      {u"!", std::nullopt, std::nullopt},
      // Surrogate pair, Avestan is RTL. crbug.com/488904.
      {u"\U00010B15", TextDirection::kRtl, std::nullopt},
      // Surrogate pair, Emoji is neutral. crbug.com/559932.
      {u"\U0001F62D", std::nullopt, std::nullopt},
      // Leading neutral characters should be ignored.
      {u"!A", TextDirection::kLtr, std::nullopt},
      {u"!A\u05D0", TextDirection::kLtr, std::nullopt},
      {u"!\u05D0Z", TextDirection::kRtl, std::nullopt},
      // Strong characters after a segment break should be ignored.
      {u"!\nA", std::nullopt, TextDirection::kLtr},
      {u"!\nA\u05D0", std::nullopt, TextDirection::kLtr},
      {u"!\n\u05D0Z", std::nullopt, TextDirection::kRtl},
  };
  for (const auto& test : kCases) {
    SCOPED_TRACE(test.text);
    // Test when the search stops at Line Feed.
    EXPECT_TRUE(
        BidiParagraph::BaseDirectionForString(test.text, [](UChar32 character) {
          return character == '\n';
        }) == test.direction_line_feed);
    // Test without stop characters.
    EXPECT_TRUE(BidiParagraph::BaseDirectionForString(test.text) ==
                (test.direction_no_stop ? test.direction_no_stop
                                        : test.direction_line_feed));
  }
}

}  // namespace

}  // namespace mitto::text
