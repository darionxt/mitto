// Copyright 2015 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/platform/fonts/orientation_iterator_test.cc

#include "mitto/fonts/orientation_iterator.h"

#include <stdint.h>

#include <initializer_list>
#include <string>
#include <string_view>
#include <vector>

#include "base/numerics/safe_conversions.h"
#include "mitto/fonts/font_orientation.h"
#include "mitto/test/unit_test.h"

namespace mitto::fonts {

namespace {

struct OrientationTestRun {
  std::u16string_view text;
  OrientationIterator::RenderOrientation code;
};

struct OrientationExpectedRun {
  uint32_t limit;
  OrientationIterator::RenderOrientation render_orientation;
};

void VerifyRuns(OrientationIterator* orientation_iterator,
                const std::vector<OrientationExpectedRun>& expect) {
  uint32_t limit;
  OrientationIterator::RenderOrientation render_orientation;
  size_t run_count = 0;
  while (orientation_iterator->Consume(&limit, &render_orientation)) {
    ASSERT_TRUE(run_count < expect.size());
    ASSERT_EQ(expect[run_count].limit, limit);
    ASSERT_EQ(expect[run_count].render_orientation, render_orientation);
    ++run_count;
  }
  ASSERT_EQ(expect.size(), run_count);
}

void CheckRuns(std::initializer_list<OrientationTestRun> runs) {
  std::u16string text;
  std::vector<OrientationExpectedRun> expect;
  for (const OrientationTestRun& run : runs) {
    text += run.text;
    expect.push_back({base::checked_cast<uint32_t>(text.size()), run.code});
  }
  SCOPED_TRACE(text);
  OrientationIterator orientation_iterator(text,
                                           FontOrientation::kVerticalMixed);
  VerifyRuns(&orientation_iterator, expect);
}

constexpr auto kKeep = OrientationIterator::kOrientationKeep;
constexpr auto kSideways = OrientationIterator::kOrientationRotateSideways;

}  // namespace

TEST(OrientationIteratorTest, Empty) {
  OrientationIterator orientation_iterator(std::u16string_view(),
                                           FontOrientation::kVerticalMixed);
  uint32_t limit = 0;
  OrientationIterator::RenderOrientation orientation =
      OrientationIterator::kOrientationInvalid;
  EXPECT_FALSE(orientation_iterator.Consume(&limit, &orientation));
  ASSERT_EQ(limit, 0u);
  ASSERT_EQ(orientation, OrientationIterator::kOrientationInvalid);
}

TEST(OrientationIteratorTest, OneCharLatin) {
  CheckRuns({{u"A", kSideways}});
}

TEST(OrientationIteratorTest, OneAceOfSpades) {
  CheckRuns({{u"\U0001F0A1", kKeep}});
}

TEST(OrientationIteratorTest, CombiningCircle) {
  CheckRuns(
      {{u"\u25CC\u0301\u25CC\u0300\u25CC\u0308\u25CC\u0302\u25CC\u0304\u25CC"
        u"\u030A",
        kKeep}});
}

TEST(OrientationIteratorTest, OneEthiopicSyllable) {
  CheckRuns({{u"\u1300", kSideways}});
}

TEST(OrientationIteratorTest, JapaneseLetterlikeEnd) {
  CheckRuns({{u"\u3044\u308D\u306F", kKeep},
             {u"\u2110\u2112\u2110\u2112\u2110\u2112\u2110\u2112\u2110\u2112"
              u"\u2110\u2112\u2110\u2112",
              kSideways}});
}

TEST(OrientationIteratorTest, LetterlikeJapaneseEnd) {
  CheckRuns({{u"\u2110", kSideways}, {u"\u3044\u308D\u306F", kKeep}});
}

TEST(OrientationIteratorTest, OneCharJapanese) {
  CheckRuns({{u"\u3044", kKeep}});
}

TEST(OrientationIteratorTest, Japanese) {
  CheckRuns({{u"\u3044\u308D\u306F\u306B\u307B\u3078\u3068", kKeep}});
}

TEST(OrientationIteratorTest, IVS) {
  CheckRuns({{u"\u6109\U000E0101", kKeep}});
}

TEST(OrientationIteratorTest, MarkAtFirstCharRotated) {
  // Unicode General Category M should be combined with the previous base
  // character, but they have their own orientation if they appear at the
  // beginning of a run.
  // http://www.unicode.org/reports/tr50/#grapheme_clusters
  // https://drafts.csswg.org/css-writing-modes-3/#vertical-orientations
  // U+0300 COMBINING GRAVE ACCENT is Mn (Mark, Nonspacing) with Rotated.
  CheckRuns({{u"\u0300", kSideways}});
}

TEST(OrientationIteratorTest, MarkAtFirstCharUpright) {
  // U+20DD COMBINING ENCLOSING CIRCLE is Me (Mark, Enclosing) with Upright.
  CheckRuns({{u"\u20DD", kKeep}});
}

TEST(OrientationIteratorTest, MarksAtFirstCharUpright) {
  // U+20DD COMBINING ENCLOSING CIRCLE is Me (Mark, Enclosing) with Upright.
  // U+0300 COMBINING GRAVE ACCENT is Mn (Mark, Nonspacing) with Rotated.
  CheckRuns({{u"\u20DD\u0300", kKeep}});
}

TEST(OrientationIteratorTest, MarksAtFirstCharUprightThenBase) {
  // U+20DD COMBINING ENCLOSING CIRCLE is Me (Mark, Enclosing) with Upright.
  // U+0300 COMBINING GRAVE ACCENT is Mn (Mark, Nonspacing) with Rotated.
  CheckRuns({{u"\u20DD\u0300", kKeep}, {u"ABC\u20DD", kSideways}});
}

TEST(OrientationIteratorTest, JapaneseLatinMixedInside) {
  CheckRuns({{u"\u3044\u308D\u306F\u306B", kKeep},
             {u"Abc", kSideways},
             {u"\u307B\u3078\u3068", kKeep}});
}

TEST(OrientationIteratorTest, PunctuationJapanese) {
  CheckRuns({{u".\u2026\u00A1", kSideways}, {u"\u307B\u3078\u3068", kKeep}});
}

TEST(OrientationIteratorTest, JapaneseLatinMixedOutside) {
  CheckRuns({{u"Abc", kSideways},
             {u"\u307B\u3078\u3068", kKeep},
             {u"Xyz", kSideways}});
}

TEST(OrientationIteratorTest, EmojiZWJSequence) {
  // U+200D ZERO WIDTH JOINER is Rotated in UAX #50, but it joins the
  // surrounding Extended_Pictographic characters into one grapheme cluster,
  // whose orientation is decided by the cluster's first character.
  CheckRuns(
      {{u"\U0001F469\u200D\U0001F469\u200D\U0001F467\u200D\U0001F466", kKeep}});
}

TEST(OrientationIteratorTest, EmojiZWJSequenceBetweenLatin) {
  CheckRuns(
      {{u"ab", kSideways},
       {u"\U0001F469\u200D\u2764\uFE0F\u200D\U0001F48B\u200D\U0001F468", kKeep},
       {u"cd", kSideways}});
}

TEST(OrientationIteratorTest, ZeroWidthJoinerBetweenLatin) {
  // A ZWJ that does not join two Extended_Pictographic characters keeps its
  // own Rotated orientation.
  CheckRuns({{u"a\u200Db", kSideways}});
}

TEST(OrientationIteratorTest, ZeroWidthJoinerAfterEmojiThenLatin) {
  // The ZWJ is part of the emoji's cluster, but the following "b" is not
  // Extended_Pictographic and therefore starts a new cluster.
  CheckRuns({{u"\U0001F469\u200D", kKeep}, {u"b", kSideways}});
}

TEST(OrientationIteratorTest, JapaneseMahjonggMixed) {
  CheckRuns({{u"\u3044\u308D\u306F\u306B\U0001F024\u307B\u3078\u3068", kKeep}});
}

// Not in Blink: a lone surrogate reads as U+FFFD, which stands upright, as in
// Blink's UTF16TextIterator.
TEST(OrientationIteratorTest, LoneSurrogate) {
  const std::u16string text = {u'a', char16_t{0xD800}, u'b'};
  OrientationIterator orientation_iterator(text,
                                           FontOrientation::kVerticalMixed);
  VerifyRuns(&orientation_iterator,
             {{1, kSideways}, {2, kKeep}, {3, kSideways}});
}

}  // namespace mitto::fonts
