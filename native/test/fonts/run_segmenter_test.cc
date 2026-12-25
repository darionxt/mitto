// Copyright 2015 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The cases of Blink's that cut text in `text-orientation: mixed`. Those of
// horizontal text are in fonts_test.cc's CheckSegments().
//
// Upstream: third_party/blink/renderer/platform/fonts/shaping/run_segmenter_test.cc

#include "mitto/fonts/run_segmenter.h"

#include <stdint.h>

#include <initializer_list>
#include <string>
#include <string_view>
#include <vector>

#include "base/numerics/safe_conversions.h"
#include "mitto/fonts/font_fallback_priority.h"
#include "mitto/fonts/font_orientation.h"
#include "mitto/fonts/orientation_iterator.h"
#include "mitto/test/unit_test.h"
#include "third_party/icu/source/common/unicode/uscript.h"

namespace mitto::fonts {

namespace {

struct SegmenterTestRun {
  std::u16string_view text;
  UScriptCode script;
  OrientationIterator::RenderOrientation render_orientation;
  FontFallbackPriority font_fallback_priority;
};

void VerifyRuns(RunSegmenter* run_segmenter,
                const std::vector<RunSegmenter::Range>& expect) {
  RunSegmenter::Range segmenter_range;
  size_t run_count = 0;
  while (run_segmenter->Consume(&segmenter_range)) {
    ASSERT_TRUE(run_count < expect.size());
    ASSERT_EQ(expect[run_count].start, segmenter_range.start);
    ASSERT_EQ(expect[run_count].end, segmenter_range.end);
    ASSERT_EQ(expect[run_count].script, segmenter_range.script);
    ASSERT_EQ(expect[run_count].render_orientation,
              segmenter_range.render_orientation);
    ASSERT_EQ(expect[run_count].font_fallback_priority,
              segmenter_range.font_fallback_priority);
    ++run_count;
  }
  ASSERT_EQ(expect.size(), run_count);
}

void CheckRunsMixed(std::initializer_list<SegmenterTestRun> runs) {
  std::u16string text;
  std::vector<RunSegmenter::Range> expect;
  for (const SegmenterTestRun& run : runs) {
    const uint32_t length_before = base::checked_cast<uint32_t>(text.size());
    text += run.text;
    expect.push_back({.start = length_before,
                      .end = base::checked_cast<uint32_t>(text.size()),
                      .script = run.script,
                      .render_orientation = run.render_orientation,
                      .font_fallback_priority = run.font_fallback_priority});
  }
  SCOPED_TRACE(text);
  RunSegmenter run_segmenter(text, FontOrientation::kVerticalMixed);
  VerifyRuns(&run_segmenter, expect);
}

constexpr auto kKeep = OrientationIterator::kOrientationKeep;
constexpr auto kSideways = OrientationIterator::kOrientationRotateSideways;
constexpr auto kText = FontFallbackPriority::kText;
constexpr auto kEmoji = FontFallbackPriority::kEmojiEmoji;

}  // namespace

TEST(RunSegmenterTest, LatinPunctuationSideways) {
  CheckRunsMixed({{u"Abc.;?Xyz", USCRIPT_LATIN, kSideways, kText}});
}

TEST(RunSegmenterTest, OneSpace) {
  CheckRunsMixed({{u" ", USCRIPT_COMMON, kSideways, kText}});
}

TEST(RunSegmenterTest, ArabicHangul) {
  CheckRunsMixed({{u"\u0646\u0635", USCRIPT_ARABIC, kSideways, kText},
                  {u"\uD0A4\uC2A4\uC758", USCRIPT_HANGUL, kKeep, kText}});
}

TEST(RunSegmenterTest, JapaneseHindiEmojiMix) {
  CheckRunsMixed({{u"\u767E\u5BB6\u59D3", USCRIPT_HAN, kKeep, kText},
                  {u"\u090B\u0937\u093F\u092F\u094B\u0902", USCRIPT_DEVANAGARI,
                   kSideways, kText},
                  {u"\U0001F331\U0001F332\U0001F333\U0001F334",
                   USCRIPT_DEVANAGARI, kKeep, kEmoji},
                  {u"\u767E\u5BB6\u59D3", USCRIPT_HAN, kKeep, kText},
                  {u"\U0001F331\U0001F332", USCRIPT_HAN, kKeep, kEmoji}});
}

TEST(RunSegmenterTest, HangulSpace) {
  CheckRunsMixed(
      {{u"\uD0A4\uC2A4\uC758", USCRIPT_HANGUL, kKeep, kText},
       {u" ", USCRIPT_HANGUL, kSideways, kText},
       {u"\uACE0\uC720\uC870\uAC74\uC740", USCRIPT_HANGUL, kKeep, kText}});
}

TEST(RunSegmenterTest, TechnicalCommonUpright) {
  CheckRunsMixed({{u"\u2300\u2301\u2302", USCRIPT_COMMON, kKeep, kText}});
}

TEST(RunSegmenterTest, PunctuationCommonSideways) {
  CheckRunsMixed({{u".\u2026\u00A1", USCRIPT_COMMON, kSideways, kText}});
}

TEST(RunSegmenterTest, JapanesePunctuationMixedInside) {
  CheckRunsMixed({{u"\u3044\u308D\u306F\u306B", USCRIPT_HIRAGANA, kKeep, kText},
                  {u".\u2026\u00A1", USCRIPT_HIRAGANA, kSideways, kText},
                  {u"\u307B\u3078\u3068", USCRIPT_HIRAGANA, kKeep, kText}});
}

TEST(RunSegmenterTest, EmojiZWJSequencesVerticalMixed) {
  CheckRunsMixed(
      {{u"\U0001F469\u200D\U0001F469\u200D\U0001F467\u200D\U0001F466\U0001F469"
        u"\u200D\u2764\uFE0F\u200D\U0001F48B\u200D\U0001F468",
        USCRIPT_COMMON, kKeep, kEmoji}});
}

TEST(RunSegmenterTest, JapaneseLetterlikeEnd) {
  CheckRunsMixed(
      {{u"\u3044\u308D\u306F", USCRIPT_HIRAGANA, kKeep, kText},
       {u"\u2110\u2112\u2110\u2112\u2110\u2112\u2110\u2112\u2110\u2112\u2110"
        u"\u2112\u2110\u2112",
        USCRIPT_HIRAGANA, kSideways, kText}});
}

TEST(RunSegmenterTest, JapaneseCase) {
  CheckRunsMixed({{u"\u3044\u308D\u306F", USCRIPT_HIRAGANA, kKeep, kText},
                  {u"aaAA", USCRIPT_LATIN, kSideways, kText},
                  {u"\u3044\u308D\u306F", USCRIPT_HIRAGANA, kKeep, kText}});
}

// The danda belongs to many scripts. A character fills the list of the one two
// places before it, and none of the danda's scripts stays there.
TEST(RunSegmenterTest, ManyScriptsBeforeOne) {
  CheckRunsMixed({{u"\u0964\u0964", USCRIPT_BENGALI, kSideways, kText},
                  {u"a", USCRIPT_LATIN, kSideways, kText},
                  {u"\u0964\u0964", USCRIPT_BENGALI, kSideways, kText},
                  {u"\u3042", USCRIPT_HIRAGANA, kKeep, kText},
                  {u"\u0964\u0964", USCRIPT_BENGALI, kSideways, kText},
                  {u"\u0431", USCRIPT_CYRILLIC, kSideways, kText}});
}

}  // namespace mitto::fonts
