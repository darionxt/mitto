// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/platform/wtf/text/case_map_test.cc

#include "mitto/text/case_map.h"

#include <array>
#include <string>
#include <string_view>
#include <vector>

#include "base/memory/raw_span.h"
#include "base/no_destructor.h"
#include "base/strings/utf_string_conversions.h"
#include "mitto/test/unit_test.h"
#include "mitto/text/text_offset_map.h"

namespace mitto::text {

namespace {

struct CaseMapTestData {
  std::u16string_view source;
  const char* locale;
  std::u16string_view lower_expected;
  std::u16string_view upper_expected;
  std::vector<TextOffsetMap::Entry> lower_map = {};
  std::vector<TextOffsetMap::Entry> upper_map = {};
};

const std::vector<CaseMapTestData>& CaseMapCases() {
  static const base::NoDestructor<std::vector<CaseMapTestData>> cases(
      std::vector<CaseMapTestData>{
          // Empty string.
          {u"", "", u"", u""},
          // Non-letters
          {u"123", "", u"123", u"123"},
          // ASCII lower/uppercases.
          {u"xyz", "", u"xyz", u"XYZ"},
          {u"XYZ", "", u"xyz", u"XYZ"},
          {u"Xyz", "", u"xyz", u"XYZ"},
          {u"xYz", "", u"xyz", u"XYZ"},
          // No break space character.
          {u"abc\u00A0def", "", u"abc\u00A0def", u"ABC\u00A0DEF"},
          // German eszett. Uppercasing makes the string longer.
          {u"\u00DF", "", u"\u00DF", u"SS", {}, {{1, 2}}},
          {u"\u00DFz", "", u"\u00DFz", u"SSZ", {}, {{1, 2}}},
          {u"x\u00DF", "", u"x\u00DF", u"XSS", {}, {{2, 3}}},
          {u"x\u00DFz", "", u"x\u00DFz", u"XSSZ", {}, {{2, 3}}},
          // Turkish/Azeri.
          {u"\u0130", "tr", u"\u0069", u"\u0130"},
          // Turkish/Azeri. Lowercasing can make the string shorter.
          {u"I\u0307", "tr", u"i", u"I\u0307", {{2, 1}}},
          // Lithuanian. Uppercasing can make the string shorter.
          {u"i\u0307", "lt", u"i\u0307", u"I", {}, {{2, 1}}},
          {u"i\u0307z", "lt", u"i\u0307z", u"IZ", {}, {{2, 1}}},
          {u"xi\u0307", "lt", u"xi\u0307", u"XI", {}, {{3, 2}}},
          {u"xi\u0307z", "lt", u"xi\u0307z", u"XIZ", {}, {{3, 2}}},
          // Lithuanian. Lowercasing can make the string longer.
          {u"\u00CC", "lt", u"\u0069\u0307\u0300", u"\u00CC", {{1, 3}}},
          // Dutch.
          {u"ij", "nl", u"ij", u"IJ"},
          {u"ijsland", "nl", u"ijsland", u"IJSLAND"},
          {u"aij", "nl", u"aij", u"AIJ"},
          // Mix of longer ones and shorter ones.
          {u"\u00DFi\u0307",
           "lt",
           u"\u00DFi\u0307",
           u"SSI",
           {},
           {{1, 2}, {3, 3}}},
          {u"\u00DFyi\u0307z",
           "lt",
           u"\u00DFyi\u0307z",
           u"SSYIZ",
           {},
           {{1, 2}, {4, 4}}},
          {u"i\u0307\u00DF",
           "lt",
           u"i\u0307\u00DF",
           u"ISS",
           {},
           {{2, 1}, {3, 3}}},
      });
  return *cases;
}

TEST(CaseMapTest, WithoutOffset) {
  for (const CaseMapTestData& data : CaseMapCases()) {
    SCOPED_TRACE(data.source);
    const CaseMap case_map(data.locale);
    EXPECT_EQ(case_map.ToLower(data.source), data.lower_expected);
    EXPECT_EQ(case_map.ToUpper(data.source), data.upper_expected);
  }
}

TEST(CaseMapTest, ToLower) {
  for (const CaseMapTestData& data : CaseMapCases()) {
    SCOPED_TRACE(data.source);
    TextOffsetMap offset_map;
    EXPECT_EQ(CaseMap(data.locale).ToLower(data.source, &offset_map),
              data.lower_expected);
    EXPECT_TRUE(offset_map.Entries() == data.lower_map);
  }
}

TEST(CaseMapTest, ToUpper) {
  for (const CaseMapTestData& data : CaseMapCases()) {
    SCOPED_TRACE(data.source);
    TextOffsetMap offset_map;
    EXPECT_EQ(CaseMap(data.locale).ToUpper(data.source, &offset_map),
              data.upper_expected);
    EXPECT_TRUE(offset_map.Entries() == data.upper_map);
  }
}

struct CaseFoldingTestData {
  const char* source;
  base::raw_span<const char* const> locales;
  const char* expected;
};

// \xC4\xB0 = U+0130 (capital dotted I)
// \xC4\xB1 = U+0131 (lowercase dotless I)
constexpr const char* kTurkicInput = "isI\xC4\xB0 \xC4\xB1s\xC4\xB0I";
constexpr const char* kGreekInput =
    "\xCE\x9F\xCE\x94\xCE\x8C\xCE\xA3 \xCE\x9F\xCE\xB4\xCF\x8C\xCF\x82 "
    "\xCE\xA3\xCE\xBF \xCE\xA3\xCE\x9F o\xCE\xA3 \xCE\x9F\xCE\xA3 \xCF\x83 "
    "\xE1\xBC\x95\xCE\xBE";
constexpr const char* kLithuanianInput =
    "I \xC3\x8F J J\xCC\x88 \xC4\xAE \xC4\xAE\xCC\x88 \xC3\x8C \xC3\x8D "
    "\xC4\xA8 xi\xCC\x87\xCC\x88 xj\xCC\x87\xCC\x88 x\xC4\xAF\xCC\x87\xCC\x88 "
    "xi\xCC\x87\xCC\x80 xi\xCC\x87\xCC\x81 xi\xCC\x87\xCC\x83 XI X\xC3\x8F XJ "
    "XJ\xCC\x88 X\xC4\xAE X\xC4\xAE\xCC\x88";

constexpr const char* kTurkicLocales[] = {
    "tr", "tr-TR", "tr_TR", "tr@foo=bar", "tr-US", "TR", "tr-tr", "tR",
    "az", "az-AZ", "az_AZ", "az@foo=bar", "az-US", "Az", "AZ-AZ",
};
constexpr const char* kNonTurkicLocales[] = {
    "en", "en-US", "en_US", "en@foo=bar", "EN", "En",
    "ja", "el",    "fil",   "fi",         "lt",
};
constexpr const char* kGreekLocales[] = {
    "el", "el-GR", "el_GR", "el@foo=bar", "el-US", "EL", "el-gr", "eL",
};
constexpr const char* kNonGreekLocales[] = {
    "en", "en-US", "en_US", "en@foo=bar", "EN", "En",
    "ja", "tr",    "az",    "fil",        "fi", "lt",
};
constexpr const char* kLithuanianLocales[] = {
    "lt", "lt-LT", "lt_LT", "lt@foo=bar", "lt-US", "LT", "lt-lt", "lT",
};
// Should not have "tr" or "az" because "lt" and 'tr/az' rules conflict with
// each other.
constexpr const char* kNonLithuanianLocales[] = {
    "en", "en-US", "en_US", "en@foo=bar", "EN", "En", "ja", "fil", "fi", "el",
};

TEST(CaseMapTest, ToUpperLocale) {
  const auto test_data_list = std::to_array<CaseFoldingTestData>({
      {
          kTurkicInput,
          kTurkicLocales,
          "\xC4\xB0SI\xC4\xB0 IS\xC4\xB0I",
      },
      {
          kTurkicInput,
          kNonTurkicLocales,
          "ISI\xC4\xB0 IS\xC4\xB0I",
      },
      {
          kGreekInput,
          kGreekLocales,
          "\xCE\x9F\xCE\x94\xCE\x9F\xCE\xA3 \xCE\x9F\xCE\x94\xCE\x9F\xCE\xA3 "
          "\xCE\xA3\xCE\x9F \xCE\xA3\xCE\x9F \x4F\xCE\xA3 \xCE\x9F\xCE\xA3 "
          "\xCE\xA3 \xCE\x95\xCE\x9E",
      },
      {
          kGreekInput,
          kNonGreekLocales,
          "\xCE\x9F\xCE\x94\xCE\x8C\xCE\xA3 \xCE\x9F\xCE\x94\xCE\x8C\xCE\xA3 "
          "\xCE\xA3\xCE\x9F \xCE\xA3\xCE\x9F \x4F\xCE\xA3 \xCE\x9F\xCE\xA3 "
          "\xCE\xA3 \xE1\xBC\x9D\xCE\x9E",
      },
      {
          kLithuanianInput,
          kLithuanianLocales,
          "I \xC3\x8F J J\xCC\x88 \xC4\xAE \xC4\xAE\xCC\x88 \xC3\x8C \xC3\x8D "
          "\xC4\xA8 XI\xCC\x88 XJ\xCC\x88 X\xC4\xAE\xCC\x88 XI\xCC\x80 "
          "XI\xCC\x81 XI\xCC\x83 XI X\xC3\x8F XJ XJ\xCC\x88 X\xC4\xAE "
          "X\xC4\xAE\xCC\x88",
      },
      {
          kLithuanianInput,
          kNonLithuanianLocales,
          "I \xC3\x8F J J\xCC\x88 \xC4\xAE \xC4\xAE\xCC\x88 \xC3\x8C \xC3\x8D "
          "\xC4\xA8 XI\xCC\x87\xCC\x88 XJ\xCC\x87\xCC\x88 "
          "X\xC4\xAE\xCC\x87\xCC\x88 XI\xCC\x87\xCC\x80 XI\xCC\x87\xCC\x81 "
          "XI\xCC\x87\xCC\x83 XI X\xC3\x8F XJ XJ\xCC\x88 X\xC4\xAE "
          "X\xC4\xAE\xCC\x88",
      },
  });

  for (const auto& test_data : test_data_list) {
    const std::u16string source = base::UTF8ToUTF16(test_data.source);
    for (const char* locale : test_data.locales) {
      SCOPED_TRACE(locale);
      EXPECT_EQ(std::string_view(test_data.expected),
                base::UTF16ToUTF8(CaseMap(locale).ToUpper(source)));
    }
  }
}

TEST(CaseMapTest, ToLowerLocale) {
  const auto test_data_list = std::to_array<CaseFoldingTestData>({
      {
          kTurkicInput,
          kTurkicLocales,
          "is\xC4\xB1i \xC4\xB1si\xC4\xB1",
      },
      {
          kTurkicInput,
          kNonTurkicLocales,
          // U+0130 is lowercased to U+0069 followed by U+0307
          "isii\xCC\x87 \xC4\xB1si\xCC\x87i",
      },
      {
          kGreekInput,
          kGreekLocales,
          "\xCE\xBF\xCE\xB4\xCF\x8C\xCF\x82 \xCE\xBF\xCE\xB4\xCF\x8C\xCF\x82 "
          "\xCF\x83\xCE\xBF \xCF\x83\xCE\xBF \x6F\xCF\x82 \xCE\xBF\xCF\x82 "
          "\xCF\x83 \xE1\xBC\x95\xCE\xBE",
      },
      {
          kGreekInput,
          kNonGreekLocales,
          "\xCE\xBF\xCE\xB4\xCF\x8C\xCF\x82 \xCE\xBF\xCE\xB4\xCF\x8C\xCF\x82 "
          "\xCF\x83\xCE\xBF \xCF\x83\xCE\xBF \x6F\xCF\x82 \xCE\xBF\xCF\x82 "
          "\xCF\x83 \xE1\xBC\x95\xCE\xBE",
      },
      {
          kLithuanianInput,
          kLithuanianLocales,
          "i \xC3\xAF j j\xCC\x87\xCC\x88 \xC4\xAF \xC4\xAF\xCC\x87\xCC\x88 "
          "i\xCC\x87\xCC\x80 i\xCC\x87\xCC\x81 i\xCC\x87\xCC\x83 "
          "xi\xCC\x87\xCC\x88 xj\xCC\x87\xCC\x88 x\xC4\xAF\xCC\x87\xCC\x88 "
          "xi\xCC\x87\xCC\x80 xi\xCC\x87\xCC\x81 xi\xCC\x87\xCC\x83 xi "
          "x\xC3\xAF xj xj\xCC\x87\xCC\x88 x\xC4\xAF x\xC4\xAF\xCC\x87\xCC\x88",
      },
      {
          kLithuanianInput,
          kNonLithuanianLocales,
          "\x69 \xC3\xAF \x6A \x6A\xCC\x88 \xC4\xAF \xC4\xAF\xCC\x88 \xC3\xAC "
          "\xC3\xAD \xC4\xA9 \x78\x69\xCC\x87\xCC\x88 \x78\x6A\xCC\x87\xCC\x88 "
          "\x78\xC4\xAF\xCC\x87\xCC\x88 \x78\x69\xCC\x87\xCC\x80 "
          "\x78\x69\xCC\x87\xCC\x81 \x78\x69\xCC\x87\xCC\x83 \x78\x69 "
          "\x78\xC3\xAF \x78\x6A \x78\x6A\xCC\x88 \x78\xC4\xAF "
          "\x78\xC4\xAF\xCC\x88",
      },
  });

  for (const auto& test_data : test_data_list) {
    const std::u16string source = base::UTF8ToUTF16(test_data.source);
    for (const char* locale : test_data.locales) {
      SCOPED_TRACE(locale);
      EXPECT_EQ(std::string_view(test_data.expected),
                base::UTF16ToUTF8(CaseMap(locale).ToLower(source)));
    }
  }
}

}  // namespace

}  // namespace mitto::text
