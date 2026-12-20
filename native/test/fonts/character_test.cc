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

}  // namespace

}  // namespace mitto::fonts
