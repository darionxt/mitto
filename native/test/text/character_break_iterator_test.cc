// Copyright 2025 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/platform/text/character_break_iterator_test.cc

#include "mitto/text/character_break_iterator.h"

#include <ranges>
#include <string_view>
#include <vector>

#include "base/numerics/safe_conversions.h"
#include "mitto/test/unit_test.h"

namespace mitto::text {

namespace {

TEST(CharacterBreakIteratorTest, Offsets16) {
  const struct {
    std::u16string_view source;
    // Break offsets, other than 0 and the source length.
    std::vector<int> offsets;
  } kCases[] = {
      {u"", {}},
      {u"a", {}},
      {u"ab", {1}},
      // e + Combining grave accent, z
      {u"e\u0300z", {2}},
      // a, an emoji ZWJ sequence, z
      {u"a\U0001F635\u200d\U0001f4ABz", {1, 6}},
  };
  for (const auto& test_case : kCases) {
    const std::u16string_view text = test_case.source;
    SCOPED_TRACE(text);
    const int length = base::checked_cast<int>(text.size());
    CharacterBreakIterator iter(text);
    if (length == 0) {
      EXPECT_EQ(kTextBreakDone, iter.Next());
      EXPECT_EQ(kTextBreakDone, iter.Preceding(0));
      continue;
    }
    for (const int expected_offset : test_case.offsets) {
      EXPECT_EQ(expected_offset, iter.Next());
    }
    EXPECT_EQ(length, iter.Next());

    int offset = length;
    for (const int expected_offset : std::views::reverse(test_case.offsets)) {
      offset = iter.Preceding(offset);
      EXPECT_EQ(expected_offset, offset);
    }
    EXPECT_EQ(0, iter.Preceding(offset));
  }
}

}  // namespace

}  // namespace mitto::text
