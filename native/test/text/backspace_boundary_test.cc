// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Blink's tests of its state machine, with a text where they feed it a code
// unit at a time.
//
// Upstream: third_party/blink/renderer/core/editing/state_machines/backspace_state_machine_test.cc

#include "mitto/text/backspace_boundary.h"

#include <stddef.h>

#include <string>
#include <string_view>

#include "mitto/test/unit_test.h"

namespace mitto::text {

namespace {

constexpr std::u16string_view kLetter = u"a";
// A letter that takes two code units.
constexpr std::u16string_view kLetterPair = u"\U00010400";

// How many code units Backspace deletes at the end of `text`.
size_t Deleted(std::u16string_view text) {
  return text.size() - PreviousBackspaceBoundary(text, text.size());
}

// The same if it deletes as many at the start of a text, after a letter and
// after one of two code units, or 0.
size_t DeletedAnywhere(std::u16string_view text) {
  const size_t deleted = Deleted(text);
  return Deleted(std::u16string(kLetter).append(text)) == deleted &&
                 Deleted(std::u16string(kLetterPair).append(text)) == deleted
             ? deleted
             : 0;
}

}  // namespace

TEST(BackspaceBoundaryTest, SingleCharacter) {
  EXPECT_EQ(DeletedAnywhere(u"a"), 1u);
  EXPECT_EQ(DeletedAnywhere(u"-"), 1u);
  EXPECT_EQ(DeletedAnywhere(u"\t"), 1u);
  EXPECT_EQ(DeletedAnywhere(u"\u3042"), 1u);
  // An accent goes without its letter.
  EXPECT_EQ(DeletedAnywhere(u"e\u0301"), 1u);
  // Only what is before the offset counts.
  EXPECT_EQ(PreviousBackspaceBoundary(u"ab\u0301", 2), 1u);
}

TEST(BackspaceBoundaryTest, SurrogatePair) {
  EXPECT_EQ(DeletedAnywhere(u"\U0001F5FA"), 2u);
  // Only the broken half goes.
  EXPECT_EQ(Deleted(u"\xDC00"), 1u);
  EXPECT_EQ(Deleted(u"a\xDC00"), 1u);
  EXPECT_EQ(Deleted(u"\xDC00\xDC00"), 1u);
  EXPECT_EQ(Deleted(u"\xD83D"), 1u);
  EXPECT_EQ(Deleted(u"a\xD83D"), 1u);
}

TEST(BackspaceBoundaryTest, CRLF) {
  EXPECT_EQ(DeletedAnywhere(u"\r"), 1u);
  EXPECT_EQ(DeletedAnywhere(u"\n"), 1u);
  EXPECT_EQ(DeletedAnywhere(u" \n"), 1u);
  EXPECT_EQ(DeletedAnywhere(u"\r\n"), 2u);
}

TEST(BackspaceBoundaryTest, KeyCap) {
  EXPECT_EQ(DeletedAnywhere(u"0\u20E3"), 2u);
  EXPECT_EQ(DeletedAnywhere(u"#\uFE0F\u20E3"), 3u);
  // Nothing that takes a keycap.
  EXPECT_EQ(DeletedAnywhere(u"a\u20E3"), 1u);
  EXPECT_EQ(DeletedAnywhere(u"a\uFE0F\u20E3"), 1u);
  EXPECT_EQ(DeletedAnywhere(u"\u20E3"), 1u);
  EXPECT_EQ(DeletedAnywhere(u"\uFE0F\u20E3"), 1u);
}

TEST(BackspaceBoundaryTest, EmojiModifier) {
  EXPECT_EQ(DeletedAnywhere(u"\u261D\U0001F3FB"), 3u);
  EXPECT_EQ(DeletedAnywhere(u"\U0001F466\U0001F3FB"), 4u);
  EXPECT_EQ(DeletedAnywhere(u"\u261D\uFE0F\U0001F3FB"), 4u);
  EXPECT_EQ(DeletedAnywhere(u"\U0001F466\uFE0F\U0001F3FB"), 5u);
  // Nothing that takes a modifier.
  EXPECT_EQ(DeletedAnywhere(u"a\U0001F3FB"), 2u);
  EXPECT_EQ(DeletedAnywhere(u"a\uFE0F\U0001F3FB"), 2u);
  EXPECT_EQ(DeletedAnywhere(u"\U0001F3FB"), 2u);
  EXPECT_EQ(DeletedAnywhere(u"\uFE0F\U0001F3FB"), 2u);
}

TEST(BackspaceBoundaryTest, RegionalIndicator) {
  const std::u16string flag = u"\U0001F1FA\U0001F1F8";
  EXPECT_EQ(DeletedAnywhere(flag), 4u);
  EXPECT_EQ(DeletedAnywhere(flag + flag), 4u);
  // The last one of an odd number goes alone.
  EXPECT_EQ(DeletedAnywhere(u"\U0001F1FA"), 2u);
  EXPECT_EQ(DeletedAnywhere(flag + u"\U0001F1FA"), 2u);
}

TEST(BackspaceBoundaryTest, VariationSequence) {
  EXPECT_EQ(DeletedAnywhere(u"\uA85E\uFE00"), 2u);
  EXPECT_EQ(DeletedAnywhere(u"\u3402\U000E0100"), 3u);
  EXPECT_EQ(DeletedAnywhere(u"\U00010AC6\uFE00"), 3u);
  EXPECT_EQ(DeletedAnywhere(u"\U0002048C\U000E0100"), 4u);
  EXPECT_EQ(DeletedAnywhere(u"\u1820\u180B"), 2u);
  // Variation selectors can't be a base of variation sequence.
  EXPECT_EQ(DeletedAnywhere(u"\uFE00\uFE00"), 1u);
  EXPECT_EQ(DeletedAnywhere(u"\uFE00\U000E0100"), 2u);
  EXPECT_EQ(DeletedAnywhere(u"\U000E0101\uFE00"), 1u);
  EXPECT_EQ(DeletedAnywhere(u"\U000E0101\U000E0100"), 2u);
  EXPECT_EQ(DeletedAnywhere(u"\uFE00\u180B"), 1u);
  EXPECT_EQ(DeletedAnywhere(u"\U000E0101\u180B"), 1u);
  EXPECT_EQ(Deleted(u"\uFE00"), 1u);
  EXPECT_EQ(Deleted(u"\U000E0100"), 2u);
  EXPECT_EQ(Deleted(u"\u180B"), 1u);
}

TEST(BackspaceBoundaryTest, ZWJSequence) {
  // The eye in the speech bubble.
  EXPECT_EQ(DeletedAnywhere(u"\U0001F441\u200D\U0001F5E8"), 5u);
  // Man, heart and man, without and with a variation selector.
  EXPECT_EQ(DeletedAnywhere(u"\U0001F468\u200D\u2764\u200D\U0001F468"), 7u);
  EXPECT_EQ(DeletedAnywhere(u"\U0001F468\u200D\u2764\uFE0F\u200D\U0001F468"),
            8u);
  // Two men and two boys, and a kiss.
  EXPECT_EQ(DeletedAnywhere(u"\U0001F468\u200D\U0001F468\u200D\U0001F466\u200D"
                            u"\U0001F466"),
            11u);
  EXPECT_EQ(DeletedAnywhere(u"\U0001F468\u200D\u2764\uFE0F\u200D\U0001F48B"
                            u"\u200D\U0001F468"),
            11u);
  // With skin tones.
  EXPECT_EQ(DeletedAnywhere(u"\U0001F468\U0001F3FB\u200D\u2764\uFE0F\u200D"
                            u"\U0001F48B\u200D\U0001F468\U0001F3FF"),
            15u);
  EXPECT_EQ(DeletedAnywhere(u"\U0001F469\U0001F3FB\u200D\U0001F4BC"), 7u);

  // Without a joiner the last one goes alone.
  EXPECT_EQ(DeletedAnywhere(u"\u2764"), 1u);
  EXPECT_EQ(DeletedAnywhere(u"\U0001F468"), 2u);
  // And a joiner without a next one, which the letters before do not join.
  EXPECT_EQ(Deleted(u"a\u200D"), 1u);
  EXPECT_EQ(Deleted(u"\U0001F468\u200D"), 1u);
}

TEST(BackspaceBoundaryTest, EmojiUnicode17) {
  EXPECT_EQ(DeletedAnywhere(u"\U0001F468\U0001F3FB\u200D\U0001FAEF\u200D"
                            u"\U0001F468\U0001F3FB"),
            12u);
}

TEST(BackspaceBoundaryTest, EmojiTagSequence) {
  const std::u16string england =
      u"\U0001F3F4\U000E0067\U000E0062\U000E0065\U000E006E\U000E0067\U000E007F";
  const std::u16string scotland =
      u"\U0001F3F4\U000E0067\U000E0062\U000E0073\U000E0063\U000E0074\U000E007F";
  EXPECT_EQ(DeletedAnywhere(england), 14u);
  EXPECT_EQ(DeletedAnywhere(england + scotland), 14u);
  // Without what starts one.
  EXPECT_EQ(DeletedAnywhere(u"\U000E007F"), 2u);
  EXPECT_EQ(DeletedAnywhere(u"\U000E0067\U000E007F"), 4u);
  // Per UTS #51 ED-14a, tag_base can also be emoji_modifier_sequence or
  // emoji_presentation_sequence, not just emoji_character.
  // https://unicode.org/reports/tr51/#def_emoji_tag_sequence
  EXPECT_EQ(DeletedAnywhere(u"\U0001F44D\U0001F3FD\U000E0061\U000E007F"), 8u);
  EXPECT_EQ(DeletedAnywhere(u"\u2764\uFE0F\U000E0061\U000E007F"), 6u);
  EXPECT_EQ(DeletedAnywhere(u"\U0001F5A4\uFE0F\U000E0061\U000E007F"), 7u);
  // No joiner goes on before it.
  EXPECT_EQ(DeletedAnywhere(u"\U0001F468\u200D\u2764\uFE0F\U000E0061"
                            u"\U000E007F"),
            6u);
}

}  // namespace mitto::text
