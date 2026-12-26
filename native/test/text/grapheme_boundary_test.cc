// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Blink's tests of its two state machines, with a text where they feed one a
// code unit at a time, and of the rules both ask.
//
// Upstream: third_party/blink/renderer/core/editing/state_machines/forward_grapheme_boundary_state_machine_test.cc
// Upstream: third_party/blink/renderer/core/editing/state_machines/backward_grapheme_boundary_state_machine_test.cc
// Upstream: third_party/blink/renderer/core/editing/state_machines/state_machine_util_test.cc

#include "mitto/text/grapheme_boundary.h"

#include <stddef.h>
#include <stdint.h>

#include <string>
#include <vector>

#include "base/check_op.h"
#include "mitto/test/unit_test.h"
#include "third_party/icu/source/common/unicode/umachine.h"
#include "third_party/icu/source/common/unicode/utf16.h"

namespace mitto::text {

namespace {

// kWatch kVS16, kEye kVS16 are valid standardized variants.
constexpr UChar32 kWatch = 0x231A;
constexpr UChar32 kEye = 0x1F441;
constexpr UChar32 kVS16 = 0xFE0F;

// kHanBMP kVS17, kHanSIP kVS17 are valid IVD sequences.
constexpr UChar32 kHanBMP = 0x845B;
constexpr UChar32 kHanSIP = 0x20000;
constexpr UChar32 kVS17 = 0xE0100;

// Following lead/trail values are used for invalid surrogate pairs.
constexpr UChar32 kLead = 0xD83D;
constexpr UChar32 kTrail = 0xDC66;

// U+1F1FA is REGIONAL INDICATOR SYMBOL LETTER U
// U+1F1F8 is REGIONAL INDICATOR SYMBOL LETTER S
constexpr UChar32 kRisU = 0x1F1FA;
constexpr UChar32 kRisS = 0x1F1F8;

constexpr UChar32 kZwj = 0x200D;
constexpr UChar32 kMan = 0x1F468;
constexpr UChar32 kHeart = 0x2764;
constexpr UChar32 kKiss = 0x1F48B;

std::u16string TextOf(const std::vector<UChar32>& code_points) {
  std::u16string text;
  for (const UChar32 code_point : code_points) {
    if (U16_LENGTH(code_point) == 2) {
      text.push_back(U16_LEAD(code_point));
      text.push_back(U16_TRAIL(code_point));
    } else {
      text.push_back(static_cast<char16_t>(code_point));
    }
  }
  return text;
}

struct ForwardCase {
  std::vector<UChar32> before;
  std::vector<UChar32> after;
  // How far past the end of `before` the next boundary is.
  size_t boundary;
};

void ExpectForward(const std::vector<ForwardCase>& cases) {
  for (const ForwardCase& test_case : cases) {
    const std::u16string before = TextOf(test_case.before);
    const std::u16string text = before + TextOf(test_case.after);
    SCOPED_TRACE(text);
    EXPECT_EQ(before.size() + test_case.boundary,
              NextGraphemeBoundary(text, before.size()));
  }
}

struct BackwardCase {
  std::vector<UChar32> text;
  // How far before the end of `text` the previous boundary is.
  size_t boundary;
};

void ExpectBackward(const std::vector<BackwardCase>& cases) {
  for (const BackwardCase& test_case : cases) {
    const std::u16string text = TextOf(test_case.text);
    SCOPED_TRACE(text);
    EXPECT_EQ(text.size() - test_case.boundary,
              PreviousGraphemeBoundary(text, text.size()));
  }
}

TEST(GraphemeBoundaryTest, ForwardPrecedingText) {
  ExpectForward({
      {{}, {'a', 'a'}, 1},
      {{kRisU}, {'a', 'a'}, 1},
      {{kRisU, kRisS}, {'a', 'a'}, 1},
      {{0}, {'a', 'a'}, 1},
      {{0, kRisU}, {'a', 'a'}, 1},
      {{0, kRisU, kRisS}, {'a', 'a'}, 1},
      {{'a'}, {'a', 'a'}, 1},
      {{'a', kRisU}, {'a', 'a'}, 1},
      {{'a', kRisU, kRisS}, {'a', 'a'}, 1},
      {{kEye}, {'a', 'a'}, 1},
      {{kEye, kRisU}, {'a', 'a'}, 1},
      {{kEye, kRisU, kRisS}, {'a', 'a'}, 1},
      {{kLead}, {'a', 'a'}, 1},
      {{kLead, kRisU}, {'a', 'a'}, 1},
      {{kLead, kRisU, kRisS}, {'a', 'a'}, 1},
      {{'a', kTrail}, {'a', 'a'}, 1},
      {{'a', kTrail, kRisU}, {'a', 'a'}, 1},
      {{'a', kTrail, kRisU, kRisS}, {'a', 'a'}, 1},
      {{kTrail, kTrail}, {'a', 'a'}, 1},
      {{kTrail, kTrail, kRisU}, {'a', 'a'}, 1},
      {{kTrail, kTrail, kRisU, kRisS}, {'a', 'a'}, 1},
      {{kTrail}, {'a', 'a'}, 1},
      {{kTrail, kRisU}, {'a', 'a'}, 1},
      {{kTrail, kRisU, kRisS}, {'a', 'a'}, 1},
  });
}

TEST(GraphemeBoundaryTest, ForwardBrokenSurrogatePair) {
  ExpectForward({
      {{}, {kTrail}, 1},
      {{}, {kLead, 'a'}, 1},
      {{}, {kLead, kLead}, 1},
      {{}, {kLead}, 1},
  });
}

TEST(GraphemeBoundaryTest, ForwardBreakImmediatelyBmp) {
  ExpectForward({
      {{}, {0, 0}, 1},
      {{}, {'a', 'a'}, 1},
      {{}, {'a', kEye}, 1},
      {{}, {'a'}, 1},
      {{}, {'a', kTrail}, 1},
      {{}, {'a', kLead, 'a'}, 1},
      {{}, {'a', kLead, kLead}, 1},
      {{}, {'a', kLead}, 1},
  });
}

TEST(GraphemeBoundaryTest, ForwardBreakImmediatelySupplementary) {
  ExpectForward({
      {{}, {kEye, 'a'}, 2},
      {{}, {kEye, kEye}, 2},
      {{}, {kEye}, 2},
      {{}, {kEye, kTrail}, 2},
      {{}, {kEye, kLead, 'a'}, 2},
      {{}, {kEye, kLead, kLead}, 2},
      {{}, {kEye, kLead}, 2},
  });
}

TEST(GraphemeBoundaryTest, ForwardNotBreakImmediatelyAfterBmpBmp) {
  ExpectForward({
      {{}, {kWatch, kVS16, 'a'}, 2},
      {{}, {kWatch, kVS16, kEye}, 2},
      {{}, {kWatch, kVS16}, 2},
      {{}, {kWatch, kVS16, kTrail}, 2},
      {{}, {kWatch, kVS16, kLead, 'a'}, 2},
      {{}, {kWatch, kVS16, kLead, kLead}, 2},
      {{}, {kWatch, kVS16, kLead}, 2},
  });
}

TEST(GraphemeBoundaryTest, ForwardNotBreakImmediatelyAfterSupplementaryBmp) {
  ExpectForward({
      {{}, {kEye, kVS16, 'a'}, 3},
      {{}, {kEye, kVS16, kEye}, 3},
      {{}, {kEye, kVS16}, 3},
      {{}, {kEye, kVS16, kTrail}, 3},
      {{}, {kEye, kVS16, kLead, 'a'}, 3},
      {{}, {kEye, kVS16, kLead, kLead}, 3},
      {{}, {kEye, kVS16, kLead}, 3},
  });
}

TEST(GraphemeBoundaryTest, ForwardNotBreakImmediatelyAfterBmpSupplementary) {
  ExpectForward({
      {{}, {kHanBMP, kVS17, 'a'}, 3},
      {{}, {kHanBMP, kVS17, kEye}, 3},
      {{}, {kHanBMP, kVS17}, 3},
      {{}, {kHanBMP, kVS17, kTrail}, 3},
      {{}, {kHanBMP, kVS17, kLead, 'a'}, 3},
      {{}, {kHanBMP, kVS17, kLead, kLead}, 3},
      {{}, {kHanBMP, kVS17, kLead}, 3},
  });
}

TEST(GraphemeBoundaryTest,
     ForwardNotBreakImmediatelyAfterSupplementarySupplementary) {
  ExpectForward({
      {{}, {kHanSIP, kVS17, 'a'}, 4},
      {{}, {kHanSIP, kVS17, kEye}, 4},
      {{}, {kHanSIP, kVS17}, 4},
      {{}, {kHanSIP, kVS17, kTrail}, 4},
      {{}, {kHanSIP, kVS17, kLead, 'a'}, 4},
      {{}, {kHanSIP, kVS17, kLead, kLead}, 4},
      {{}, {kHanSIP, kVS17, kLead}, 4},
  });
}

TEST(GraphemeBoundaryTest, ForwardMuchLongerCase) {
  ExpectForward({
      {{}, {kMan, kZwj, kHeart, kVS16, kZwj, kKiss, kZwj, kMan, 'a'}, 11},
      {{}, {kMan, kZwj, kHeart, kVS16, kZwj, kKiss, kZwj, kMan, kEye}, 11},
      {{}, {kMan, kZwj, kHeart, kVS16, kZwj, kKiss, kZwj, kMan}, 11},
      {{}, {kMan, kZwj, kHeart, kVS16, kZwj, kKiss, kZwj, kMan, kTrail}, 11},
      {{},
       {kMan, kZwj, kHeart, kVS16, kZwj, kKiss, kZwj, kMan, kLead, 'a'},
       11},
      {{},
       {kMan, kZwj, kHeart, kVS16, kZwj, kKiss, kZwj, kMan, kLead, kLead},
       11},
      {{}, {kMan, kZwj, kHeart, kVS16, kZwj, kKiss, kZwj, kMan, kLead}, 11},
      {{'a'}, {kMan, kZwj, kHeart, kVS16, kZwj, kKiss, kZwj, kMan, 'a'}, 11},
      {{kEye}, {kMan, kZwj, kHeart, kVS16, kZwj, kKiss, kZwj, kMan, 'a'}, 11},
      {{kLead}, {kMan, kZwj, kHeart, kVS16, kZwj, kKiss, kZwj, kMan, 'a'}, 11},
      {{'a', kTrail},
       {kMan, kZwj, kHeart, kVS16, kZwj, kKiss, kZwj, kMan, 'a'},
       11},
      {{kTrail, kTrail},
       {kMan, kZwj, kHeart, kVS16, kZwj, kKiss, kZwj, kMan, 'a'},
       11},
      {{kTrail}, {kMan, kZwj, kHeart, kVS16, kZwj, kKiss, kZwj, kMan, 'a'}, 11},
      {{'a', kRisU},
       {kMan, kZwj, kHeart, kVS16, kZwj, kKiss, kZwj, kMan, 'a'},
       11},
      {{'a', kRisU, kRisS},
       {kMan, kZwj, kHeart, kVS16, kZwj, kKiss, kZwj, kMan, 'a'},
       11},
  });
}

TEST(GraphemeBoundaryTest, ForwardSingleFlags) {
  ExpectForward({
      {{}, {kRisU, kRisS}, 4},
      {{'a'}, {kRisU, kRisS}, 4},
      {{kEye}, {kRisU, kRisS}, 4},
      {{kLead}, {kRisU, kRisS}, 4},
      {{'a', kTrail}, {kRisU, kRisS}, 4},
      {{kTrail, kTrail}, {kRisU, kRisS}, 4},
      {{kTrail}, {kRisU, kRisS}, 4},
  });
}

TEST(GraphemeBoundaryTest, ForwardTwoFlags) {
  ExpectForward({
      {{kRisU, kRisS}, {kRisU, kRisS}, 4},
      {{'a', kRisU, kRisS}, {kRisU, kRisS}, 4},
      {{kEye, kRisU, kRisS}, {kRisU, kRisS}, 4},
      {{kLead, kRisU, kRisS}, {kRisU, kRisS}, 4},
      {{'a', kTrail, kRisU, kRisS}, {kRisU, kRisS}, 4},
      {{kTrail, kTrail, kRisU, kRisS}, {kRisU, kRisS}, 4},
      {{kTrail, kRisU, kRisS}, {kRisU, kRisS}, 4},
  });
}

TEST(GraphemeBoundaryTest, ForwardOddNumberedFlags) {
  ExpectForward({
      {{kRisU}, {kRisS, kRisU}, 2},
      {{'a', kRisU}, {kRisS, kRisU}, 2},
      {{kEye, kRisU}, {kRisS, kRisU}, 2},
      {{kLead, kRisU}, {kRisS, kRisU}, 2},
      {{'a', kTrail, kRisU}, {kRisS, kRisU}, 2},
      {{kTrail, kTrail, kRisU}, {kRisS, kRisU}, 2},
      {{kTrail, kRisU}, {kRisS, kRisU}, 2},
  });
}

TEST(GraphemeBoundaryTest, BackwardBrokenSurrogatePair) {
  ExpectBackward({
      {{kLead}, 1},
      {{'a', kTrail}, 1},
      {{kTrail, kTrail}, 1},
      {{kTrail}, 1},
  });
}

TEST(GraphemeBoundaryTest, BackwardBreakImmediatelyBmp) {
  ExpectBackward({
      {{0, 0}, 1},
      {{'a', 'a'}, 1},
      {{kEye, 'a'}, 1},
      {{'a'}, 1},
      {{kLead, 'a'}, 1},
      {{'a', kTrail, 'a'}, 1},
      {{kTrail, kTrail, 'a'}, 1},
      {{kTrail, 'a'}, 1},
  });
}

TEST(GraphemeBoundaryTest, BackwardBreakImmediatelySupplementaryPlane) {
  ExpectBackward({
      {{'a', kEye}, 2},
      {{kEye, kEye}, 2},
      {{kEye}, 2},
      {{kLead, kEye}, 2},
      {{'a', kTrail, kEye}, 2},
      {{kTrail, kTrail, kEye}, 2},
      {{kTrail, kEye}, 2},
  });
}

TEST(GraphemeBoundaryTest, BackwardNotBreakImmediatelyBeforeBmpBmp) {
  ExpectBackward({
      {{'a', kWatch, kVS16}, 2},
      {{kEye, kWatch, kVS16}, 2},
      {{kWatch, kVS16}, 2},
      {{kLead, kWatch, kVS16}, 2},
      {{'a', kTrail, kWatch, kVS16}, 2},
      {{kTrail, kTrail, kWatch, kVS16}, 2},
      {{kTrail, kWatch, kVS16}, 2},
  });
}

TEST(GraphemeBoundaryTest, BackwardNotBreakImmediatelyBeforeSupplementaryBmp) {
  ExpectBackward({
      {{'a', kEye, kVS16}, 3},
      {{kEye, kEye, kVS16}, 3},
      {{kEye, kVS16}, 3},
      {{kLead, kEye, kVS16}, 3},
      {{'a', kTrail, kEye, kVS16}, 3},
      {{kTrail, kTrail, kEye, kVS16}, 3},
      {{kTrail, kEye, kVS16}, 3},
  });
}

TEST(GraphemeBoundaryTest, BackwardNotBreakImmediatelyBeforeBmpSupplementary) {
  ExpectBackward({
      {{'a', kHanBMP, kVS17}, 3},
      {{kEye, kHanBMP, kVS17}, 3},
      {{kHanBMP, kVS17}, 3},
      {{kLead, kHanBMP, kVS17}, 3},
      {{'a', kTrail, kHanBMP, kVS17}, 3},
      {{kTrail, kTrail, kHanBMP, kVS17}, 3},
      {{kTrail, kHanBMP, kVS17}, 3},
  });
}

TEST(GraphemeBoundaryTest,
     BackwardNotBreakImmediatelyBeforeSupplementarySupplementary) {
  ExpectBackward({
      {{'a', kHanSIP, kVS17}, 4},
      {{kEye, kHanSIP, kVS17}, 4},
      {{kHanSIP, kVS17}, 4},
      {{kLead, kHanSIP, kVS17}, 4},
      {{'a', kTrail, kHanSIP, kVS17}, 4},
      {{kTrail, kTrail, kHanSIP, kVS17}, 4},
      {{kTrail, kHanSIP, kVS17}, 4},
  });
}

TEST(GraphemeBoundaryTest, BackwardMuchLongerCase) {
  ExpectBackward({
      {{'a', kMan, kZwj, kHeart, kVS16, kZwj, kKiss, kZwj, kMan}, 11},
      {{kEye, kMan, kZwj, kHeart, kVS16, kZwj, kKiss, kZwj, kMan}, 11},
      {{kMan, kZwj, kHeart, kVS16, kZwj, kKiss, kZwj, kMan}, 11},
      {{kLead, kMan, kZwj, kHeart, kVS16, kZwj, kKiss, kZwj, kMan}, 11},
      {{'a', kTrail, kMan, kZwj, kHeart, kVS16, kZwj, kKiss, kZwj, kMan}, 11},
      {{kTrail, kTrail, kMan, kZwj, kHeart, kVS16, kZwj, kKiss, kZwj, kMan},
       11},
      {{kTrail, kMan, kZwj, kHeart, kVS16, kZwj, kKiss, kZwj, kMan}, 11},
  });
}

TEST(GraphemeBoundaryTest, BackwardFlagsSingleFlag) {
  ExpectBackward({
      {{'a', kRisU, kRisS}, 4},
      {{kEye, kRisU, kRisS}, 4},
      {{kRisU, kRisS}, 4},
      {{kLead, kRisU, kRisS}, 4},
      {{'a', kTrail, kRisU, kRisS}, 4},
      {{kTrail, kTrail, kRisU, kRisS}, 4},
      {{kTrail, kRisU, kRisS}, 4},
  });
}

TEST(GraphemeBoundaryTest, BackwardFlagsTwoFlags) {
  ExpectBackward({
      {{'a', kRisU, kRisS, kRisU, kRisS}, 4},
      {{kEye, kRisU, kRisS, kRisU, kRisS}, 4},
      {{kRisU, kRisS, kRisU, kRisS}, 4},
      {{kLead, kRisU, kRisS, kRisU, kRisS}, 4},
      {{'a', kTrail, kRisU, kRisS, kRisU, kRisS}, 4},
      {{kTrail, kTrail, kRisU, kRisS, kRisU, kRisS}, 4},
      {{kTrail, kRisU, kRisS, kRisU, kRisS}, 4},
  });
}

TEST(GraphemeBoundaryTest, BackwardFlagsOddNumberedRIS) {
  ExpectBackward({
      {{'a', kRisU, kRisS, kRisU}, 2},
      {{kEye, kRisU, kRisS, kRisU}, 2},
      {{kRisU, kRisS, kRisU}, 2},
      {{kLead, kRisU, kRisS, kRisU}, 2},
      {{'a', kTrail, kRisU, kRisS, kRisU}, 2},
      {{kTrail, kTrail, kRisU, kRisS, kRisU}, 2},
      {{kTrail, kRisU, kRisS, kRisU}, 2},
  });
}

// Whether a cluster ends between two code points, which Blink asks of its
// IsGraphemeBreak().
bool IsGraphemeBreak(UChar32 previous, UChar32 next) {
  const std::u16string text = TextOf({previous, next});
  const size_t boundary = NextGraphemeBoundary(text, 0);
  const auto length = static_cast<size_t>(U16_LENGTH(previous));
  CHECK_GE(boundary, length);
  return boundary == length;
}

TEST(GraphemeBoundaryTest, LineBreak) {
  // U+000AD (SOFT HYPHEN) has Control grapheme property.
  constexpr UChar32 kControl = 0x00AD;

  // Grapheme Cluster Boundary Rule GB3: CR x LF
  EXPECT_FALSE(IsGraphemeBreak('\r', '\n'));
  EXPECT_TRUE(IsGraphemeBreak('\n', '\r'));

  // Grapheme Cluster Boundary Rule GB4: (Control | CR | LF) ÷
  EXPECT_TRUE(IsGraphemeBreak('\r', 'a'));
  EXPECT_TRUE(IsGraphemeBreak('\n', 'a'));
  EXPECT_TRUE(IsGraphemeBreak(kControl, 'a'));

  // Grapheme Cluster Boundary Rule GB5: ÷ (Control | CR | LF)
  EXPECT_TRUE(IsGraphemeBreak('a', '\r'));
  EXPECT_TRUE(IsGraphemeBreak('a', '\n'));
  EXPECT_TRUE(IsGraphemeBreak('a', kControl));
}

TEST(GraphemeBoundaryTest, Hangul) {
  // U+1100 (HANGUL CHOSEONG KIYEOK) has L grapheme property.
  constexpr UChar32 kL = 0x1100;
  // U+1160 (HANGUL JUNGSEONG FILLER) has V grapheme property.
  constexpr UChar32 kV = 0x1160;
  // U+AC00 (HANGUL SYLLABLE GA) has LV grapheme property.
  constexpr UChar32 kLV = 0xAC00;
  // U+AC01 (HANGUL SYLLABLE GAG) has LVT grapheme property.
  constexpr UChar32 kLVT = 0xAC01;
  // U+11A8 (HANGUL JONGSEONG KIYEOK) has T grapheme property.
  constexpr UChar32 kT = 0x11A8;

  // Grapheme Cluster Boundary Rule GB6: L x (L | V | LV | LVT)
  EXPECT_FALSE(IsGraphemeBreak(kL, kL));
  EXPECT_FALSE(IsGraphemeBreak(kL, kV));
  EXPECT_FALSE(IsGraphemeBreak(kL, kLV));
  EXPECT_FALSE(IsGraphemeBreak(kL, kLVT));
  EXPECT_TRUE(IsGraphemeBreak(kL, kT));

  // Grapheme Cluster Boundary Rule GB7: (LV | V) x (V | T)
  EXPECT_TRUE(IsGraphemeBreak(kV, kL));
  EXPECT_FALSE(IsGraphemeBreak(kV, kV));
  EXPECT_TRUE(IsGraphemeBreak(kV, kLV));
  EXPECT_TRUE(IsGraphemeBreak(kV, kLVT));
  EXPECT_FALSE(IsGraphemeBreak(kV, kT));

  // Grapheme Cluster Boundary Rule GB7: (LV | V) x (V | T)
  EXPECT_TRUE(IsGraphemeBreak(kLV, kL));
  EXPECT_FALSE(IsGraphemeBreak(kLV, kV));
  EXPECT_TRUE(IsGraphemeBreak(kLV, kLV));
  EXPECT_TRUE(IsGraphemeBreak(kLV, kLVT));
  EXPECT_FALSE(IsGraphemeBreak(kLV, kT));

  // Grapheme Cluster Boundary Rule GB8: (LVT | T) x T
  EXPECT_TRUE(IsGraphemeBreak(kLVT, kL));
  EXPECT_TRUE(IsGraphemeBreak(kLVT, kV));
  EXPECT_TRUE(IsGraphemeBreak(kLVT, kLV));
  EXPECT_TRUE(IsGraphemeBreak(kLVT, kLVT));
  EXPECT_FALSE(IsGraphemeBreak(kLVT, kT));

  // Grapheme Cluster Boundary Rule GB8: (LVT | T) x T
  EXPECT_TRUE(IsGraphemeBreak(kT, kL));
  EXPECT_TRUE(IsGraphemeBreak(kT, kV));
  EXPECT_TRUE(IsGraphemeBreak(kT, kLV));
  EXPECT_TRUE(IsGraphemeBreak(kT, kLVT));
  EXPECT_FALSE(IsGraphemeBreak(kT, kT));
}

TEST(GraphemeBoundaryTest, ExtendOrZWJ) {
  // U+0300 (COMBINING GRAVE ACCENT) has Extend grapheme property.
  constexpr UChar32 kExtend = 0x0300;
  // Grapheme Cluster Boundary Rule GB9: x (Extend | ZWJ)
  EXPECT_FALSE(IsGraphemeBreak('a', kExtend));
  EXPECT_FALSE(IsGraphemeBreak('a', kZwj));
  EXPECT_FALSE(IsGraphemeBreak(kExtend, kExtend));
  EXPECT_FALSE(IsGraphemeBreak(kZwj, kZwj));
  EXPECT_FALSE(IsGraphemeBreak(kExtend, kZwj));
  EXPECT_FALSE(IsGraphemeBreak(kZwj, kExtend));
}

TEST(GraphemeBoundaryTest, SpacingMark) {
  // U+0903 (DEVANAGARI SIGN VISARGA) has SpacingMark grapheme property.
  constexpr UChar32 kSpacingMark = 0x0903;

  // Grapheme Cluster Boundary Rule GB9a: x SpacingMark.
  EXPECT_FALSE(IsGraphemeBreak('a', kSpacingMark));
}

TEST(GraphemeBoundaryTest, EmojiModifier) {
  // U+261D (WHITE UP POINTING INDEX) has E_Base grapheme property.
  constexpr UChar32 kEBase = 0x261D;
  // U+1F466 (BOY) has E_Base_GAZ grapheme property.
  constexpr UChar32 kEBaseGAZ = 0x1F466;
  // U+1F3FB (EMOJI MODIFIER FITZPATRICK TYPE-1-2) has E_Modifier grapheme
  // property.
  constexpr UChar32 kEModifier = 0x1F3FB;

  // Grapheme Cluster Boundary Rule GB10: (E_Base, E_Base_GAZ) x E_Modifier
  EXPECT_FALSE(IsGraphemeBreak(kEBase, kEModifier));
  EXPECT_FALSE(IsGraphemeBreak(kEBaseGAZ, kEModifier));
  EXPECT_FALSE(IsGraphemeBreak(kEBase, kEModifier));

  EXPECT_TRUE(IsGraphemeBreak(kEBase, kEBase));
  EXPECT_TRUE(IsGraphemeBreak(kEBaseGAZ, kEBase));
  EXPECT_TRUE(IsGraphemeBreak(kEBase, kEBaseGAZ));
  EXPECT_TRUE(IsGraphemeBreak(kEBaseGAZ, kEBaseGAZ));
  // EModifier is absorbed into Extend and there is NO break
  // before Extend per GB 9.
  EXPECT_FALSE(IsGraphemeBreak(kEModifier, kEModifier));
}

TEST(GraphemeBoundaryTest, ZWJSequence) {
  // U+2764 (HEAVY BLACK HEART) has Glue_After_Zwj grapheme property.
  constexpr UChar32 kGlueAfterZwj = 0x2764;
  // U+1F466 (BOY) has E_Base_GAZ grapheme property.
  constexpr UChar32 kEBaseGAZ = 0x1F466;
  // U+1F5FA (WORLD MAP) doesn't have Glue_After_Zwj or E_Base_GAZ property
  // but has Emoji property.
  constexpr UChar32 kEmoji = 0x1F5FA;

  // Grapheme Cluster Boundary Rule GB11: ZWJ x (Glue_After_Zwj | EBG)
  EXPECT_FALSE(IsGraphemeBreak(kZwj, kGlueAfterZwj));
  EXPECT_FALSE(IsGraphemeBreak(kZwj, kEBaseGAZ));
  EXPECT_FALSE(IsGraphemeBreak(kZwj, kEmoji));

  EXPECT_TRUE(IsGraphemeBreak(kGlueAfterZwj, kEBaseGAZ));
  EXPECT_TRUE(IsGraphemeBreak(kGlueAfterZwj, kGlueAfterZwj));
  EXPECT_TRUE(IsGraphemeBreak(kEBaseGAZ, kGlueAfterZwj));

  EXPECT_TRUE(IsGraphemeBreak(kZwj, 'a'));
}

TEST(GraphemeBoundaryTest, IndicSyllabicCategoryVirama) {
  // U+094D (DEVANAGARI SIGN VIRAMA) has Indic_Syllabic_Category=Virama
  // property.
  constexpr UChar32 kVirama = 0x094D;

  // U+0915 (DEVANAGARI LETTER KA). Should not break after kVirama and before
  // this character.
  constexpr UChar32 kDevangariKa = 0x0915;

  // Do not break after character having Indic_Syllabic_Category=Virama
  // property if following character has General_Category=C(Other) property.
  EXPECT_FALSE(IsGraphemeBreak(kVirama, kDevangariKa));

  // Tamil virama is an exception (crbug.com/693697).
  constexpr UChar32 kTamilVirama = 0x0BCD;
  EXPECT_TRUE(IsGraphemeBreak(kTamilVirama, kDevangariKa));
}

}  // namespace

}  // namespace mitto::text
