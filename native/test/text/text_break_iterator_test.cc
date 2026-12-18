// Copyright 2015 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/platform/text/text_break_iterator_test.cc

#include "mitto/text/text_break_iterator.h"

#include <stdint.h>

#include <string>
#include <string_view>
#include <vector>

#include "mitto/test/unit_test.h"
#include "mitto/text/break_iterators.h"
#include "mitto/text/character_break_iterator.h"

namespace mitto::text {

namespace {

using Offsets = std::vector<uint32_t>;

constexpr LineBreakType kAllBreakTypes[] = {
    LineBreakType::kNormal, LineBreakType::kBreakAll,
    LineBreakType::kBreakCharacter, LineBreakType::kKeepAll,
    LineBreakType::kPhrase};

// Test IsBreakable() by iterating all positions.
void TestIsBreakable(const Offsets& expected_break_positions,
                     const LazyLineBreakIterator& break_iterator) {
  Offsets break_positions;
  for (uint32_t i = 0; i <= break_iterator.Text().size(); ++i) {
    if (break_iterator.IsBreakable(i)) {
      break_positions.push_back(i);
    }
  }
  EXPECT_EQ(break_positions, expected_break_positions)
      << break_iterator.Text() << break_iterator.BreakType();
}

// Test NextBreakOpportunity() by iterating break opportunities.
// ShapingLineBreaker uses this interface.
void TestNextBreakOpportunity(const Offsets& expected_break_positions,
                              const LazyLineBreakIterator& break_iterator) {
  Offsets break_positions;
  for (uint32_t i = 0; i <= break_iterator.Text().size(); ++i) {
    i = break_iterator.NextBreakOpportunity(i);
    break_positions.push_back(i);
  }
  EXPECT_EQ(break_positions, expected_break_positions)
      << break_iterator.Text() << break_iterator.BreakType();
}

// The expected break positions must be specified UTF-16 character boundaries.
void MatchLineBreaks(std::u16string_view text,
                     const Offsets& expected_break_positions,
                     LineBreakType line_break_type = LineBreakType::kNormal,
                     std::string_view locale = {}) {
  LazyLineBreakIterator lazy_break_iterator(text, locale);
  lazy_break_iterator.SetBreakType(line_break_type);
  lazy_break_iterator.SetBreakSpace(BreakSpaceType::kAfterSpaceRun);
  TestIsBreakable(expected_break_positions, lazy_break_iterator);
  TestNextBreakOpportunity(expected_break_positions, lazy_break_iterator);
}

TEST(TextBreakIteratorTest, PooledBreakIterator) {
  const std::string locale = "en";
  const PooledLineBreakIterator it1 = AcquireLineBreakIterator(u"a", locale);

  // Get another and release. It should be a different instance than `it1`.
  const icu::BreakIterator* ptr2;
  {
    const PooledLineBreakIterator it2 = AcquireLineBreakIterator(u"a", locale);
    EXPECT_NE(it2.get(), it1.get());
    ptr2 = it2.get();
  }

  // Because `it2` is released, `it3` should be the same instance as `it2`.
  const PooledLineBreakIterator it3 = AcquireLineBreakIterator(u"a", locale);
  EXPECT_EQ(it3.get(), ptr2);
}

TEST(TextBreakIteratorTest, PooledCharacterBreakIterator) {
  const PooledCharacterBreakIterator it1 = AcquireCharacterBreakIterator(u"a");

  // Get another and release. It should be a different instance than `it1`.
  const icu::BreakIterator* ptr2;
  {
    const PooledCharacterBreakIterator it2 =
        AcquireCharacterBreakIterator(u"a");
    EXPECT_NE(it2.get(), it1.get());
    ptr2 = it2.get();
  }

  // Because `it2` is released, `it3` should be the same instance as `it2`.
  const PooledCharacterBreakIterator it3 = AcquireCharacterBreakIterator(u"a");
  EXPECT_EQ(it3.get(), ptr2);
}

TEST(TextBreakIteratorTest, EmptyString) {
  for (const LineBreakType break_type : kAllBreakTypes) {
    LazyLineBreakIterator iterator(u"");
    iterator.SetBreakType(break_type);
    EXPECT_TRUE(iterator.IsBreakable(0));
  }
}

TEST(TextBreakIteratorTest, Strictness) {
  LazyLineBreakIterator iterator(u"\u3042\u30FC\u3042", "ja");
  EXPECT_EQ(iterator.NextBreakOpportunity(0), 1u);

  iterator.SetStrictness(LineBreakStrictness::kStrict);
  EXPECT_EQ(iterator.NextBreakOpportunity(0), 2u);

  iterator.SetLocale("");
  EXPECT_EQ(iterator.NextBreakOpportunity(0), 2u);

  iterator.SetStrictness(LineBreakStrictness::kDefault);
  EXPECT_EQ(iterator.NextBreakOpportunity(0), 1u);
}

TEST(TextBreakIteratorTest, LocaleWithBreakKeyword) {
  static constexpr auto kDefault = LineBreakStrictness::kDefault;
  static constexpr auto kStrict = LineBreakStrictness::kStrict;
  EXPECT_EQ(LocaleWithBreakKeyword("ja", kDefault, false), "ja");
  EXPECT_EQ(LocaleWithBreakKeyword("ja", kStrict, false), "ja@lb=strict");
  EXPECT_EQ(LocaleWithBreakKeyword("", kStrict, false), "@lb=strict");
  EXPECT_EQ(LocaleWithBreakKeyword("", kDefault, false), "");
}

TEST(TextBreakIteratorTest, LengthOfGraphemeCluster) {
  static constexpr struct {
    std::u16string_view text;
    uint32_t expected;
  } kCases[] = {
      {u"", 0},
      {u"a", 1},
      {u"\n", 1},
      {u"\r", 1},
      {u"abc", 1},
      {u"\r\n", 2},
      {u"\n\r", 1},
      {u"\r\n\r", 2},
      {u"g\u0308", 2},
      {u"\u1100\u1161\u11A8", 3},
      {u"\u0BA8\u0BBF", 2},
      {u"\u0308g", 1},
      {u"\r\nbc", 2},
      {u"g\u0308bc", 2},
  };
  for (const auto& each : kCases) {
    SCOPED_TRACE(each.text);
    EXPECT_EQ(each.expected, LengthOfGraphemeCluster(each.text));
  }
}

TEST(TextBreakIteratorTest, GraphemesClusterListTest) {
  EXPECT_EQ(GraphemesClusterList(u"hello"), Offsets({0, 1, 2, 3, 4}));
  EXPECT_EQ(GraphemesClusterList(u"ll"), Offsets({0, 1}));
  EXPECT_EQ(GraphemesClusterList(u"voila\u0300!"),
            Offsets({0, 1, 2, 3, 4, 4, 5}));
  EXPECT_EQ(GraphemesClusterList(u"di\u0303\u031c\u0337!"),
            Offsets({0, 1, 1, 1, 1, 2}));
  EXPECT_EQ(GraphemesClusterList(u"\U0001F1E8\U0001F1E6"),
            Offsets({0, 0, 0, 0}));

  EXPECT_EQ(GraphemesClusterList(u"\U0001F3F3\uFE0F\u200D\U0001F308"),
            Offsets({0, 0, 0, 0, 0, 0}));
  // NO ZWJ on this sequence.
  EXPECT_EQ(GraphemesClusterList(u"\U0001F3F3\U0001F308"),
            Offsets({0, 0, 1, 1}));

  // ARABIC LETTER MEEM + ARABIC FATHA
  EXPECT_EQ(GraphemesClusterList(u"\u0645\u064E"), Offsets({0, 0}));
}

TEST(TextBreakIteratorTest, Basic) {
  constexpr std::u16string_view kText = u"a b  c";
  MatchLineBreaks(kText, {2, 5, 6});
}

TEST(TextBreakIteratorTest, Newline) {
  constexpr std::u16string_view kText = u"a\nb\n\nc\n d";
  MatchLineBreaks(kText, {2, 5, 8, 9});
}

TEST(TextBreakIteratorTest, Tab) {
  constexpr std::u16string_view kText = u"a\tb\t\tc";
  MatchLineBreaks(kText, {2, 5, 6}, LineBreakType::kNormal);
}

TEST(TextBreakIteratorTest, LatinPunctuation) {
  constexpr std::u16string_view kText = u"(ab) cd.";
  MatchLineBreaks(kText, {5, 8}, LineBreakType::kNormal);
  MatchLineBreaks(kText, {2, 5, 6, 8}, LineBreakType::kBreakAll);
  MatchLineBreaks(kText, {1, 2, 3, 4, 5, 6, 7, 8},
                  LineBreakType::kBreakCharacter);
  MatchLineBreaks(kText, {5, 8}, LineBreakType::kKeepAll);
}

TEST(TextBreakIteratorTest, Chinese) {
  constexpr std::u16string_view kText = u"\u6A19\u6E96\u842C\u570B\u78BC";
  MatchLineBreaks(kText, {1, 2, 3, 4, 5}, LineBreakType::kNormal);
  MatchLineBreaks(kText, {1, 2, 3, 4, 5}, LineBreakType::kBreakAll);
  MatchLineBreaks(kText, {1, 2, 3, 4, 5}, LineBreakType::kBreakCharacter);
  MatchLineBreaks(kText, {5}, LineBreakType::kKeepAll);
}

TEST(TextBreakIteratorTest, ChineseMixed) {
  constexpr std::u16string_view kText =
      u"\u6A19\uFF08\u6E96\uFF09\u842Cab\u570B.\u78BC";
  MatchLineBreaks(kText, {1, 4, 5, 7, 9, 10}, LineBreakType::kNormal);
  MatchLineBreaks(kText, {1, 4, 5, 6, 7, 9, 10}, LineBreakType::kBreakAll);
  MatchLineBreaks(kText, {1, 2, 3, 4, 5, 6, 7, 8, 9, 10},
                  LineBreakType::kBreakCharacter);
  MatchLineBreaks(kText, {1, 4, 9, 10}, LineBreakType::kKeepAll);
}

TEST(TextBreakIteratorTest, ChineseSpaces) {
  constexpr std::u16string_view kText = u"\u6A19  \u842C  a  \u570B";
  MatchLineBreaks(kText, {3, 6, 9, 10}, LineBreakType::kNormal);
  MatchLineBreaks(kText, {3, 6, 9, 10}, LineBreakType::kBreakAll);
  MatchLineBreaks(kText, {1, 2, 3, 4, 5, 6, 7, 8, 9, 10},
                  LineBreakType::kBreakCharacter);
  MatchLineBreaks(kText, {3, 6, 9, 10}, LineBreakType::kKeepAll);
}

TEST(TextBreakIteratorTest, KeepEmojiZwjFamilyIsolate) {
  constexpr std::u16string_view kText =
      u"\U0001F468\u200D\U0001F469\u200D\U0001F467\u200D\U0001F466";
  MatchLineBreaks(kText, {11}, LineBreakType::kNormal);
  MatchLineBreaks(kText, {11}, LineBreakType::kBreakAll);
  MatchLineBreaks(kText, {11}, LineBreakType::kBreakCharacter);
  MatchLineBreaks(kText, {11}, LineBreakType::kKeepAll);
}

TEST(TextBreakIteratorTest, KeepEmojiModifierSequenceIsolate) {
  constexpr std::u16string_view kText = u"\u261D\U0001F3FB";
  MatchLineBreaks(kText, {3}, LineBreakType::kNormal);
  MatchLineBreaks(kText, {3}, LineBreakType::kBreakAll);
  MatchLineBreaks(kText, {3}, LineBreakType::kBreakCharacter);
  MatchLineBreaks(kText, {3}, LineBreakType::kKeepAll);
}

TEST(TextBreakIteratorTest, KeepEmojiZwjSequence) {
  constexpr std::u16string_view kText =
      u"abc \U0001F469\u200D\U0001F469\u200D\U0001F467\u200D\U0001F467 def";
  MatchLineBreaks(kText, {4, 16, 19}, LineBreakType::kNormal);
  MatchLineBreaks(kText, {1, 2, 4, 16, 17, 18, 19}, LineBreakType::kBreakAll);
  MatchLineBreaks(kText, {1, 2, 3, 4, 15, 16, 17, 18, 19},
                  LineBreakType::kBreakCharacter);
  MatchLineBreaks(kText, {4, 16, 19}, LineBreakType::kKeepAll);
}

TEST(TextBreakIteratorTest, KeepEmojiModifierSequence) {
  constexpr std::u16string_view kText = u"abc \u261D\U0001F3FB def";
  MatchLineBreaks(kText, {4, 8, 11}, LineBreakType::kNormal);
  MatchLineBreaks(kText, {1, 2, 4, 8, 9, 10, 11}, LineBreakType::kBreakAll);
  MatchLineBreaks(kText, {1, 2, 3, 4, 7, 8, 9, 10, 11},
                  LineBreakType::kBreakCharacter);
  MatchLineBreaks(kText, {4, 8, 11}, LineBreakType::kKeepAll);
}

TEST(TextBreakIteratorTest, NextBreakOpportunityAtEnd) {
  for (const LineBreakType break_type : kAllBreakTypes) {
    LazyLineBreakIterator break_iterator(u"1");
    break_iterator.SetBreakType(break_type);
    EXPECT_EQ(1u, break_iterator.NextBreakOpportunity(1));
  }
}

TEST(TextBreakIteratorTest, Phrase) {
  std::u16string_view text =
      u"\u4ECA\u65E5\u306F\u3088\u3044\u5929\u6C17\u3067\u3059\u3002";
  MatchLineBreaks(text, {3, 5, 10}, LineBreakType::kPhrase, "ja");
  text =
      u"\u3042\u306A\u305F\u306B\u5BC4\u308A\u6DFB\u3046\u6700\u5148\u7AEF"
      u"\u306E\u30C6\u30AF\u30CE\u30ED\u30B8\u30FC\u3002";
  MatchLineBreaks(text, {4, 8, 12, 19}, LineBreakType::kPhrase, "ja");
}

// word-break:break-all should NOT break before BA-class characters (LB21).
// U+1361 ETHIOPIC WORDSPACE is line break class BA (Break After).
// Breaks should occur AFTER U+1361, not before it.
TEST(TextBreakIteratorTest, BreakAllEthiopic) {
  // Text: U+1260 U+1361 U+1260 U+1361 U+1260
  // (Ethiopic syllable BA, Ethiopic wordspace, repeated)
  // AL     BA     AL     BA     AL
  // LB21 prohibits breaking before BA, so the only break-all opportunities
  // are after the BA characters (positions 2 and 4).
  constexpr std::u16string_view kText = u"\u1260\u1361\u1260\u1361\u1260";
  MatchLineBreaks(kText, {2, 4, 5}, LineBreakType::kBreakAll);
}

// word-break:break-all + line-break:loose should allow break before BA-class
// hyphens (U+2010, U+2013), relaxing LB21.
TEST(TextBreakIteratorTest, BreakAllLooseHyphen) {
  // Text: a a U+2010 a
  // AL AL BA    AL
  // With break-all + loose, break before BA is allowed.
  constexpr std::u16string_view kText = u"aa\u2010a";
  LazyLineBreakIterator iterator(kText);
  iterator.SetBreakType(LineBreakType::kBreakAll);
  iterator.SetStrictness(LineBreakStrictness::kLoose);
  TestIsBreakable({1, 2, 3, 4}, iterator);
  TestNextBreakOpportunity({1, 2, 3, 4}, iterator);
}

TEST(TextBreakIteratorTest, SoftHyphen) {
  constexpr std::u16string_view kText = u"xy\u00ADxy\u00ADxy xy\u00ADxy";
  LazyLineBreakIterator break_iterator(kText);
  break_iterator.SetBreakSpace(BreakSpaceType::kAfterSpaceRun);
  TestNextBreakOpportunity({3, 6, 9, 12, 14}, break_iterator);
  break_iterator.EnableSoftHyphen(false);
  TestNextBreakOpportunity({9, 14}, break_iterator);
}

TEST(TextBreakIteratorTest, HyphenMinusBeforeHighLatin) {
  std::u16string_view text = u"Lorem-\u00FApsum";
  MatchLineBreaks(text, {6, 11});
  text = u"Lorem-\u00E8psum";
  MatchLineBreaks(text, {6, 11});
}

}  // namespace

}  // namespace mitto::text
