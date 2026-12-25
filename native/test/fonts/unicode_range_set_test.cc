// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/platform/fonts/unicode_range_set_test.cc

#include "mitto/fonts/unicode_range_set.h"

#include <stdint.h>

#include <string_view>
#include <utility>
#include <vector>

#include "base/memory/ref_counted.h"
#include "base/memory/scoped_refptr.h"
#include "mitto/test/unit_test.h"

namespace mitto::fonts {

namespace {

constexpr std::u16string_view kHiraganaA = u"\u3042";

scoped_refptr<const UnicodeRangeSet> SetOf(std::vector<UnicodeRange> ranges) {
  return base::MakeRefCounted<UnicodeRangeSet>(std::move(ranges));
}

TEST(UnicodeRangeSetTest, Empty) {
  const auto set = SetOf({});
  EXPECT_TRUE(set->IsEntireRange());
  EXPECT_EQ(set->ranges().size(), 0u);
  EXPECT_FALSE(set->IntersectsWith(u""));
  EXPECT_TRUE(set->IntersectsWith(u"a"));
  EXPECT_TRUE(set->IntersectsWith(kHiraganaA));
}

TEST(UnicodeRangeSetTest, SingleCharacter) {
  const auto set = SetOf({{.from = 'b', .to = 'b'}});
  EXPECT_FALSE(set->IsEntireRange());
  EXPECT_FALSE(set->IntersectsWith(u""));
  EXPECT_FALSE(set->IntersectsWith(u"a"));
  EXPECT_TRUE(set->IntersectsWith(u"b"));
  EXPECT_FALSE(set->IntersectsWith(u"c"));
  EXPECT_TRUE(set->IntersectsWith(u"abc"));
  EXPECT_FALSE(set->IntersectsWith(kHiraganaA));
  ASSERT_EQ(set->ranges().size(), 1u);
  EXPECT_EQ(set->ranges()[0].from, uint32_t{'b'});
  EXPECT_EQ(set->ranges()[0].to, uint32_t{'b'});
}

TEST(UnicodeRangeSetTest, TwoRanges) {
  const auto set = SetOf({{.from = '6', .to = '7'}, {.from = '2', .to = '4'}});
  EXPECT_FALSE(set->IsEntireRange());
  EXPECT_FALSE(set->IntersectsWith(u""));
  EXPECT_FALSE(set->IntersectsWith(u"1"));
  EXPECT_TRUE(set->IntersectsWith(u"2"));
  EXPECT_TRUE(set->IntersectsWith(u"3"));
  EXPECT_TRUE(set->IntersectsWith(u"4"));
  EXPECT_FALSE(set->IntersectsWith(u"5"));
  EXPECT_TRUE(set->IntersectsWith(u"6"));
  EXPECT_TRUE(set->IntersectsWith(u"7"));
  EXPECT_FALSE(set->IntersectsWith(u"8"));
  ASSERT_EQ(set->ranges().size(), 2u);
  EXPECT_EQ(set->ranges()[0].from, uint32_t{'2'});
  EXPECT_EQ(set->ranges()[0].to, uint32_t{'4'});
  EXPECT_EQ(set->ranges()[1].from, uint32_t{'6'});
  EXPECT_EQ(set->ranges()[1].to, uint32_t{'7'});
}

TEST(UnicodeRangeSetTest, Overlap) {
  const auto set = SetOf({{.from = '0', .to = '2'},
                          {.from = '1', .to = '1'},
                          {.from = '3', .to = '5'},
                          {.from = '4', .to = '6'}});
  ASSERT_EQ(set->ranges().size(), 1u);
  EXPECT_EQ(set->ranges()[0].from, uint32_t{'0'});
  EXPECT_EQ(set->ranges()[0].to, uint32_t{'6'});
}

TEST(UnicodeRangeSetTest, Non8Bit) {
  const auto set = SetOf({{.from = 0x3042, .to = 0x3042}});
  ASSERT_EQ(set->ranges().size(), 1u);
  EXPECT_EQ(set->ranges()[0].from, 0x3042u);
  EXPECT_EQ(set->ranges()[0].to, 0x3042u);
  EXPECT_FALSE(set->IntersectsWith(u"a"));
  EXPECT_TRUE(set->IntersectsWith(kHiraganaA));
}

// Not one of Blink's: a character of two code units.
TEST(UnicodeRangeSetTest, SupplementaryCharacter) {
  const auto set = SetOf({{.from = 0x1F600, .to = 0x1F64F}});
  EXPECT_TRUE(set->Contains(0x1F601));
  EXPECT_FALSE(set->Contains(0x1F5FF));
  EXPECT_TRUE(set->IntersectsWith(u"a\U0001F64F"));
  EXPECT_FALSE(set->IntersectsWith(u"\U0001F650"));
}

}  // namespace

}  // namespace mitto::fonts
