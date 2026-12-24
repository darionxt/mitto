// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/platform/text/character_test.cc

#include "mitto/fonts/character.h"

#include "base/strings/string_number_conversions.h"
#include "mitto/fonts/han_kerning.h"
#include "mitto/test/unit_test.h"
#include "third_party/icu/source/common/unicode/umachine.h"

namespace mitto::fonts {

namespace {

struct Range {
  UChar32 first;
  UChar32 last;
  bool before = true;
  bool after = true;
};

void TestIsCjkIdeographOrSymbol(UChar32 character, bool expected) {
  EXPECT_EQ(IsCjkIdeographOrSymbol(character), expected)
      << base::NumberToString(character);
}

// Tests both ends of a range and its middle, and the characters around it.
void TestRange(const Range& range) {
  if (range.before) {
    TestIsCjkIdeographOrSymbol(range.first - 1, false);
  }
  TestIsCjkIdeographOrSymbol(range.first, true);
  TestIsCjkIdeographOrSymbol((range.first + range.last) / 2, true);
  TestIsCjkIdeographOrSymbol(range.last, true);
  if (range.after) {
    TestIsCjkIdeographOrSymbol(range.last + 1, false);
  }
}

TEST(CharacterTest, TestIsCjkIdeograph) {
  static constexpr Range kRanges[] = {
      // The basic CJK Unified Ideographs block.
      {0x4E00, 0x9FFF, false},
      // CJK Unified Ideographs Extension A.
      {0x3400, 0x4DBF, false, false},
      // CJK Unified Ideographs Extension A and Kangxi Radicals.
      {0x2E80, 0x2FDF},
      // CJK Strokes.
      {0x31C0, 0x31EF, false},
      // CJK Compatibility Ideographs.
      {0xF900, 0xFAFF},
      // CJK Unified Ideographs Extension B.
      {0x20000, 0x2A6DF, true, false},
      // CJK Unified Ideographs Extension C.
      // CJK Unified Ideographs Extension D.
      {0x2A700, 0x2B81F, false, false},
      // CJK Compatibility Ideographs Supplement.
      {0x2F800, 0x2FA1F, false, false},
  };
  for (const Range& range : kRanges) {
    TestRange(range);
  }
}

TEST(CharacterTest, TestIsCjkIdeographOrSymbol) {
  static constexpr UChar32 kCharacters[] = {
      0x2C7,  0x2CA,  0x2CB,  0x2D9,  0x2020, 0x2021, 0x2030, 0x203B, 0x203C,
      0x2042, 0x2047, 0x2048, 0x2049, 0x2051, 0x20DD, 0x20DE, 0x2100, 0x2103,
      0x2105, 0x2109, 0x210A, 0x2113, 0x2116, 0x2121, 0x212B, 0x213B, 0x2150,
      0x2151, 0x2152, 0x217F, 0x2189, 0x2307, 0x2312, 0x23BE, 0x23C4, 0x23CC,
      0x23CE, 0x2423, 0x25A0, 0x25A1, 0x25A2, 0x25AA, 0x25AB, 0x25B1, 0x25B2,
      0x25B3, 0x25B6, 0x25B7, 0x25BC, 0x25BD, 0x25C0, 0x25C1, 0x25C6, 0x25C7,
      0x25C9, 0x25CB, 0x25CC, 0x25EF, 0x2605, 0x2606, 0x260E, 0x2616, 0x2617,
      0x2640, 0x2642, 0x26A0, 0x26BD, 0x26BE, 0x2713, 0x271A, 0x273F, 0x2740,
      0x2756, 0x2B1A, 0x3031, 0x312F, 0x3190, 0x319F, 0x31BF, 0x3200, 0x3300,
      0x33FF, 0xFE10, 0xFE11, 0xFE12, 0xFE19, 0x1F100};
  for (const UChar32 character : kCharacters) {
    TestIsCjkIdeographOrSymbol(character, true);
  }
  static constexpr UChar32 kOthers[] = {'a',    0x2C6,  0x23BD, 0x23CD,
                                        0x3130, 0x318F, 0x31FF, 0xFF0D,
                                        0xFF1B, 0xFF1C, 0xFF1E};
  for (const UChar32 character : kOthers) {
    TestIsCjkIdeographOrSymbol(character, false);
  }
  static constexpr Range kRanges[] = {
      {0x2156, 0x215A},   {0x2160, 0x216B},   {0x2170, 0x217B},
      {0x2460, 0x2492},   {0x249C, 0x24FF},   {0x25CE, 0x25D3},
      {0x25E2, 0x25E6},   {0x2600, 0x2603},   {0x2660, 0x266F},
      {0x2672, 0x267D},   {0x2763, 0x2764},   {0x2776, 0x277F},
      {0x2FF0, 0x302D},   {0xF860, 0xF862},   {0xFE30, 0xFE6F},
      {0xFF00, 0xFFEF},   {0x1F110, 0x1F129}, {0x1F130, 0x1F149},
      {0x1F150, 0x1F169}, {0x1F170, 0x1F189}, {0x1F1E6, 0x1F6FF}};
  for (const Range& range : kRanges) {
    TestRange(range);
  }
}

TEST(CharacterTest, HanKerning) {
  static constexpr struct {
    char16_t character;
    HanKerningCharType type;
  } kCases[] = {
      {0x201C, HanKerningCharType::kOpenQuote},
      {0x201D, HanKerningCharType::kCloseQuote},
      {0x00B7, HanKerningCharType::kMiddle},
      {kIdeographicSpace, HanKerningCharType::kMiddle},
      {0xFF0C, HanKerningCharType::kDot},
      {0x3008, HanKerningCharType::kOpen},
      {0xFF5F, HanKerningCharType::kOpen},
      {0x3009, HanKerningCharType::kClose},
      {0xFF60, HanKerningCharType::kClose},
      {0x0028, HanKerningCharType::kOpenNarrow},
      {0xFF62, HanKerningCharType::kOpenNarrow},
      {0x0029, HanKerningCharType::kCloseNarrow},
      {0xFF63, HanKerningCharType::kCloseNarrow},
  };
  for (const auto& [character, type] : kCases) {
    EXPECT_EQ(GetHanKerningCharType(character), type);
    EXPECT_EQ(MaybeHanKerningOpen(character),
              type == HanKerningCharType::kOpen ||
                  type == HanKerningCharType::kOpenQuote);
    EXPECT_EQ(MaybeHanKerningClose(character),
              type == HanKerningCharType::kClose ||
                  type == HanKerningCharType::kCloseQuote);
    EXPECT_EQ(MaybeHanKerningMiddle(character),
              type == HanKerningCharType::kMiddle);
  }
}

// The test data are sampled from the ground truth.
TEST(CharacterTest, TestEastAsianSpacingPropertySampling) {
  // MICRO SIGN
  EXPECT_EQ(GetEastAsianSpacingType(0x00B5), EastAsianSpacingType::kNarrow);
  // WAVY DASH
  EXPECT_EQ(GetEastAsianSpacingType(0x3030), EastAsianSpacingType::kOther);
  // KAWI DANDA
  EXPECT_EQ(GetEastAsianSpacingType(0x11F43),
            EastAsianSpacingType::kConditional);
  // KATAKANA LETTER SMALL KO
  EXPECT_EQ(GetEastAsianSpacingType(0x1B155), EastAsianSpacingType::kWide);
}

// No character that MayNeedEastAsianSpacing() leaves out is wide, as Blink's
// test of all characters checks.
TEST(CharacterTest, MayNeedEastAsianSpacing) {
  for (UChar32 character = 0; character <= 0x10FFFF; ++character) {
    if (!MayNeedEastAsianSpacing(character)) {
      EXPECT_NE(GetEastAsianSpacingType(character), EastAsianSpacingType::kWide)
          << base::NumberToString(character);
    }
  }
}

TEST(CharacterTest, TransformedIsUprightInMixedVertical) {
  // Compare
  // https://unicode.org/cldr/utility/list-unicodeset.jsp?a=%5B%3AVertical_Orientation%3DTransformed_Upright%3A%5D&g=&i=
  const UChar32 vertical_orientation_transformed_upright_category[] = {
      0x3001, 0x3002,  0x3041, 0x3043, 0x3045, 0x3047, 0x3049, 0x3063, 0x3083,
      0x3085, 0x3087,  0x308E, 0x3095, 0x3096, 0x309B, 0x309C, 0x30A1, 0x30A3,
      0x30A5, 0x30A7,  0x30A9, 0x30C3, 0x30E3, 0x30E5, 0x30E7, 0x30EE, 0x30F5,
      0x30F6, 0x3127,  0x31F0, 0x31F1, 0x31F2, 0x31F3, 0x31F4, 0x31F5, 0x31F6,
      0x31F7, 0x31F8,  0x31F9, 0x31FA, 0x31FB, 0x31FC, 0x31FD, 0x31FE, 0x31FF,
      0x3300, 0x3301,  0x3302, 0x3303, 0x3304, 0x3305, 0x3306, 0x3307, 0x3308,
      0x3309, 0x330A,  0x330B, 0x330C, 0x330D, 0x330E, 0x330F, 0x3310, 0x3311,
      0x3312, 0x3313,  0x3314, 0x3315, 0x3316, 0x3317, 0x3318, 0x3319, 0x331A,
      0x331B, 0x331C,  0x331D, 0x331E, 0x331F, 0x3320, 0x3321, 0x3322, 0x3323,
      0x3324, 0x3325,  0x3326, 0x3327, 0x3328, 0x3329, 0x332A, 0x332B, 0x332C,
      0x332D, 0x332E,  0x332F, 0x3330, 0x3331, 0x3332, 0x3333, 0x3334, 0x3335,
      0x3336, 0x3337,  0x3338, 0x3339, 0x333A, 0x333B, 0x333C, 0x333D, 0x333E,
      0x333F, 0x3340,  0x3341, 0x3342, 0x3343, 0x3344, 0x3345, 0x3346, 0x3347,
      0x3348, 0x3349,  0x334A, 0x334B, 0x334C, 0x334D, 0x334E, 0x334F, 0x3350,
      0x3351, 0x3352,  0x3353, 0x3354, 0x3355, 0x3356, 0x3357, 0x337B, 0x337C,
      0x337D, 0x337E,  0x337F, 0xFE50, 0xFE51, 0xFE52, 0xFF01, 0xFF0C, 0xFF0E,
      0xFF1F, 0x1F200, 0x1F201};

  for (UChar32 transformed_upright_character :
       vertical_orientation_transformed_upright_category) {
    EXPECT_TRUE(IsUprightInMixedVertical(transformed_upright_character));
  }
}

}  // namespace

}  // namespace mitto::fonts
