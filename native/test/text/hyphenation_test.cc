// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The tests of Hyphenation that go by no dictionary, with a word's places told
// by the test.
//
// Upstream: third_party/blink/renderer/platform/text/hyphenation_test.cc

#include "mitto/text/hyphenation.h"

#include <stdint.h>

#include <algorithm>
#include <ranges>
#include <string_view>
#include <vector>

#include "base/numerics/safe_conversions.h"
#include "mitto/test/unit_test.h"

namespace mitto::text {

namespace {

using Offsets = std::vector<uint32_t>;

// Hyphenates every word as the dictionary of American English does "example":
// to "ex-am-ple".
class ExampleHyphenation : public Hyphenation {
 public:
  using Hyphenation::Hyphenation;

  uint32_t LastHyphenLocation(std::u16string_view text,
                              uint32_t before_index) const override {
    if (!ShouldHyphenateWord(text)) {
      return 0;
    }
    const uint32_t end =
        std::min(before_index, base::checked_cast<uint32_t>(text.size()) -
                                   MinSuffixLength() + 1);
    for (const uint32_t location : {4u, 2u}) {
      if (location < end && location >= MinPrefixLength()) {
        return location;
      }
    }
    return 0;
  }
};

Offsets FirstHyphenLocations(std::u16string_view word,
                             const Hyphenation& hyphenation) {
  Offsets indexes;
  for (uint32_t i = 0; i < word.size(); ++i) {
    indexes.push_back(hyphenation.FirstHyphenLocation(word, i));
  }
  return indexes;
}

Offsets LastHyphenLocations(std::u16string_view word,
                            const Hyphenation& hyphenation) {
  Offsets indexes;
  for (uint32_t i = 0; i < word.size(); ++i) {
    indexes.push_back(hyphenation.LastHyphenLocation(word, i));
  }
  return indexes;
}

TEST(HyphenationTest, CapitalizedWords) {
  // Avoid hyphenating capitalized words for "en".
  EXPECT_EQ(ExampleHyphenation("en-us").HyphenLocations(u"Example"), Offsets());
  // Hyphenate capitalized words if German.
  EXPECT_EQ(ExampleHyphenation("de-1996").HyphenLocations(u"Example"),
            Offsets({4, 2}));
}

// Test the used values of the `hyphenate-limit-chars` property.
// https://w3c.github.io/csswg-drafts/css-text-4/#propdef-hyphenate-limit-chars
TEST(HyphenationTest, SetLimits) {
  ExampleHyphenation en("en-us");
  const auto limits = [&en] {
    return Offsets(
        {en.MinPrefixLength(), en.MinSuffixLength(), en.MinWordLength()});
  };
  EXPECT_EQ(limits(), Offsets({2, 2, 5}));

  en.SetLimits(0, 0, 0);
  EXPECT_EQ(limits(), Offsets({2, 2, 5}));

  en.SetLimits(0, 0, 6);
  EXPECT_EQ(limits(), Offsets({2, 2, 6}));

  en.SetLimits(3, 12, 0);
  EXPECT_EQ(limits(), Offsets({3, 12, 15}));

  // If the `suffix` is missing, it is the same as the `prefix`.
  en.SetLimits(3, 0, 0);
  EXPECT_EQ(limits(), Offsets({3, 3, 6}));

  // If the `prefix` is missing, it is `auto`.
  en.SetLimits(0, 12, 0);
  EXPECT_EQ(limits(), Offsets({2, 12, 14}));

  en.ResetLimits();
  EXPECT_EQ(limits(), Offsets({2, 2, 5}));
}

// Test the limitation with all the 3 public APIs.
TEST(HyphenationTest, Limits) {
  static constexpr std::u16string_view kWord = u"example";
  ExampleHyphenation en("en-us");
  const struct {
    uint32_t prefix;
    uint32_t suffix;
    uint32_t word;
    Offsets all;
    Offsets first;
    Offsets last;
  } kCases[] = {
      // "example" hyphenates to "ex-am-ple".
      {0, 0, 0, {4, 2}, {2, 2, 4, 4, 0, 0, 0}, {0, 0, 0, 2, 2, 4, 4}},
      // Limiting prefix >= 2 and suffix >= 3 doesn't affect results.
      {2, 3, 0, {4, 2}, {2, 2, 4, 4, 0, 0, 0}, {0, 0, 0, 2, 2, 4, 4}},
      // Limiting the prefix >= 3 disables the first hyphenation point.
      {3, 0, 0, {4}, {4, 4, 4, 4, 0, 0, 0}, {0, 0, 0, 0, 0, 4, 4}},
      // Limiting the suffix >= 4 disables the last hyphenation point.
      {0, 4, 0, {2}, {2, 2, 0, 0, 0, 0, 0}, {0, 0, 0, 2, 2, 2, 2}},
      // Applying both limitations results in no hyphenation points.
      {3, 4, 0, {}, {0, 0, 0, 0, 0, 0, 0}, {0, 0, 0, 0, 0, 0, 0}},
      // Limiting the word length >= 7 doesn't affect the results.
      {0, 0, 7, {4, 2}, {2, 2, 4, 4, 0, 0, 0}, {0, 0, 0, 2, 2, 4, 4}},
      // Limiting the word length >= 8 disables hyphenating "example".
      {0, 0, 8, {}, {0, 0, 0, 0, 0, 0, 0}, {0, 0, 0, 0, 0, 0, 0}},
  };
  for (const auto& each : kCases) {
    en.SetLimits(each.prefix, each.suffix, each.word);
    EXPECT_EQ(en.HyphenLocations(kWord), each.all);
    EXPECT_EQ(FirstHyphenLocations(kWord, en), each.first);
    EXPECT_EQ(LastHyphenLocations(kWord, en), each.last);
  }
}

}  // namespace

}  // namespace mitto::text
