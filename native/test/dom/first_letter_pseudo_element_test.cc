// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/dom/first_letter_pseudo_element_test.cc

#include "mitto/dom/first_letter_pseudo_element.h"

#include <string_view>

#include "mitto/test/unit_test.h"

namespace mitto {

namespace {

using LeadingPunctuationState =
    FirstLetterPseudoElement::LeadingPunctuationState;

uint32_t FirstLetterLength(std::u16string_view text) {
  LeadingPunctuationState punctuation = LeadingPunctuationState::kNotStarted;
  return FirstLetterPseudoElement::FirstLetterLength(
      text, /*preserve_breaks=*/false, punctuation);
}

TEST(FirstLetterPseudoElementTest, DoesNotBreakEmoji) {
  const char16_t emoji[] = {0xD83D, 0xDE31, 0};
  EXPECT_EQ(2u, FirstLetterLength(emoji));
}

TEST(FirstLetterPseudoElementTest, UnicodePairBreaking) {
  const char16_t test_string[] = {0xD800, 0xDD00, 'A', 0xD800, 0xDD00,
                                  0xD800, 0xDD00, 'B', 0};
  EXPECT_EQ(7u, FirstLetterLength(test_string));
}

// The rules of FirstLetterLength() by themselves, in Blink's words of the
// spec: https://www.w3.org/TR/css-pseudo-4/#first-letter-pseudo
TEST(FirstLetterPseudoElementTest, Punctuation) {
  // Leading spaces go with the letter, as white space collapsing would leave
  // them out.
  EXPECT_EQ(3u, FirstLetterLength(u"  Ab"));
  // Punctuation before the letter, with spaces between, and closing
  // punctuation after it.
  EXPECT_EQ(2u, FirstLetterLength(u"\u201CAb"));
  EXPECT_EQ(3u, FirstLetterLength(u". b"));
  EXPECT_EQ(3u, FirstLetterLength(u"(A)"));
  EXPECT_EQ(3u, FirstLetterLength(u"(A)b"));
  // Punctuation after it, but not opening punctuation or a dash.
  EXPECT_EQ(1u, FirstLetterLength(u"A(b"));
  EXPECT_EQ(1u, FirstLetterLength(u"A-b"));
  EXPECT_EQ(2u, FirstLetterLength(u"A.b"));
  // A word separator ends the letter.
  EXPECT_EQ(1u, FirstLetterLength(u"A .b"));
  // Spaces alone, or a space that is no typographic space after punctuation,
  // give none.
  EXPECT_EQ(0u, FirstLetterLength(u"   "));
  EXPECT_EQ(0u, FirstLetterLength(u".\tb"));
  EXPECT_EQ(0u, FirstLetterLength(u""));
}

TEST(FirstLetterPseudoElementTest, PunctuationAcrossTexts) {
  // A text of punctuation alone lets the next one go on.
  LeadingPunctuationState punctuation = LeadingPunctuationState::kNotStarted;
  EXPECT_EQ(2u, FirstLetterPseudoElement::FirstLetterLength(
                    u"..", /*preserve_breaks=*/false, punctuation));
  EXPECT_EQ(punctuation, LeadingPunctuationState::kStarted);
  EXPECT_EQ(1u, FirstLetterPseudoElement::FirstLetterLength(
                    u"F", /*preserve_breaks=*/false, punctuation));
  EXPECT_EQ(punctuation, LeadingPunctuationState::kFinished);
}

TEST(FirstLetterPseudoElementTest, PreservedBreaks) {
  LeadingPunctuationState punctuation = LeadingPunctuationState::kNotStarted;
  // A line break that is kept ends the first line before any letter.
  EXPECT_EQ(0u, FirstLetterPseudoElement::FirstLetterLength(
                    u"\nA", /*preserve_breaks=*/true, punctuation));
  punctuation = LeadingPunctuationState::kNotStarted;
  EXPECT_EQ(2u, FirstLetterPseudoElement::FirstLetterLength(
                    u"\nA", /*preserve_breaks=*/false, punctuation));
}

}  // namespace

}  // namespace mitto
