// Copyright 2024 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/platform/wtf/text/text_offset_map_test.cc

#include "mitto/text/text_offset_map.h"

#include <stdint.h>

#include <string>
#include <string_view>
#include <vector>

#include "base/numerics/safe_conversions.h"
#include "mitto/test/unit_test.h"
#include "mitto/text/case_map.h"

namespace mitto::text {

namespace {

TEST(TextOffsetMapTest, MergeConstructor) {
  using Entry = TextOffsetMap::Entry;
  const struct {
    uint32_t length1;
    std::vector<Entry> map12;
    uint32_t length2;
    std::vector<Entry> map23;
    uint32_t length3;
    std::vector<Entry> expected;
  } kTestData[] = {
      {3, {}, 3, {}, 3, {}},
      {3, {{1, 2}}, 4, {}, 4, {{1, 2}}},
      {7, {{1, 2}, {3, 3}, {5, 4}}, 6, {}, 6, {{1, 2}, {3, 3}, {5, 4}}},
      {3, {}, 3, {{1, 2}}, 4, {{1, 2}}},
      {7, {}, 7, {{1, 2}, {3, 3}, {5, 4}}, 6, {{1, 2}, {3, 3}, {5, 4}}},

      // "abc" -> "aabc" -> "aaabc"
      {3, {{1, 2}}, 4, {{2, 3}}, 5, {{1, 3}}},
      // "abc" -> "aabc" -> "abc"
      {3, {{1, 2}}, 4, {{2, 1}}, 3, {}},
      // "abcde" -> "aabbcdee" -> "aabbcddee"
      {5,
       {{1, 2}, {2, 4}, {4, 7}},
       8,
       {{5, 6}},
       9,
       {{1, 2}, {2, 4}, {3, 6}, {4, 8}}},
      // "abcde" -> "abde" -> "aabdde"
      {5, {{3, 2}}, 4, {{1, 2}, {3, 5}}, 6, {{1, 2}, {3, 3}, {4, 5}}},

      // crbug.com/1520775
      // "ABabCDcdE" -> "ABbCDdE" -> "ABCDE"
      {9, {{3, 2}, {7, 5}}, 7, {{3, 2}, {6, 4}}, 5, {{4, 2}, {8, 4}}},
      // "ABC" -> "AaBCc" -> "AbaBCdc"
      {3, {{1, 2}, {3, 5}}, 5, {{1, 2}, {4, 6}}, 7, {{1, 3}, {3, 7}}},

      // crbug.com/379254069
      // "A" -> "Aab" -> "Ab"
      {1, {{1, 3}}, 3, {{2, 1}}, 2, {{1, 2}}},

      // crbug.com/396666438
      // The first mapping produce two code points from one, and the latter in
      // them and the next code point are paired as a graphmeme cluster.
      // "ABcD" -> "ABbcD" -> "ABbD"
      {4, {{2, 3}}, 5, {{4, 3}}, 4, {{3, 2}, {3, 3}}},
  };

  for (const auto& data : kTestData) {
    TextOffsetMap map12;
    for (const Entry& entry : data.map12) {
      map12.Append(entry.source, entry.target);
    }
    TextOffsetMap map23;
    for (const Entry& entry : data.map23) {
      map23.Append(entry.source, entry.target);
    }

    const TextOffsetMap merged(data.length1, map12, data.length2, map23,
                               data.length3);
    EXPECT_TRUE(merged.Entries() == data.expected)
        << "the case of lengths " << data.length1 << data.length2
        << data.length3;
  }
}

TEST(TextOffsetMapTest, CreateLengthMap) {
  const struct {
    const char* locale;
    std::u16string_view source;
    std::u16string_view expected_string;
    std::vector<uint32_t> expected_map;
  } kTestData[] = {
      {"", u"", u"", {}},
      {"", u"z", u"Z", {}},
      {"lt", u"i\u0307i\u0307", u"II", {2, 2}},
      {"lt", u"zi\u0307zzi\u0307z", u"ZIZZIZ", {1, 2, 1, 1, 2, 1}},
      {"lt", u"i\u0307\u00DFi\u0307", u"ISSI", {2, 1, 0, 2}},
      {"lt", u"\u00DF\u00DF", u"SSSS", {1, 0, 1, 0}},
      {"lt", u"z\u00DFzzz\u00DFz", u"ZSSZZZSSZ", {1, 1, 0, 1, 1, 1, 1, 0, 1}},
      {"lt", u"\u00DFi\u0307\u00DF", u"SSISS", {1, 0, 2, 1, 0}},
  };

  for (const auto& data : kTestData) {
    SCOPED_TRACE(data.source);
    TextOffsetMap offset_map;
    const std::u16string transformed =
        CaseMap(data.locale).ToUpper(data.source, &offset_map);
    EXPECT_EQ(data.expected_string, transformed);
    EXPECT_EQ(data.expected_map,
              offset_map.CreateLengthMap(
                  base::checked_cast<uint32_t>(data.source.size()),
                  base::checked_cast<uint32_t>(transformed.size())));
  }
}

// crbug.com/1519398
TEST(TextOffsetMapTest, CreateLengthMapCombiningMark) {
  TextOffsetMap offset_map;
  // Unlike text-transform property, -webki-text-security property can shrink a
  // long grapheme cluster.
  offset_map.Append(1000u, 1u);
  EXPECT_EQ(offset_map.CreateLengthMap(1000u, 1u),
            std::vector<uint32_t>({1000u}));
}

TEST(TextOffsetMapTest, MapOffset) {
  TextOffsetMap map;
  EXPECT_EQ(0u, map.MapOffset(0));
  EXPECT_EQ(10u, map.MapOffset(10));

  map.Append(3, 4);
  map.Append(5, 7);
  EXPECT_EQ(0u, map.MapOffset(0));
  EXPECT_EQ(1u, map.MapOffset(1));
  EXPECT_EQ(2u, map.MapOffset(2));
  EXPECT_EQ(4u, map.MapOffset(3));
  EXPECT_EQ(5u, map.MapOffset(4));
  EXPECT_EQ(7u, map.MapOffset(5));
  EXPECT_EQ(8u, map.MapOffset(6));
}

}  // namespace

}  // namespace mitto::text
