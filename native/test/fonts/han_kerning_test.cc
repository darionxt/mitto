// Copyright 2023 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The tests of what kind of punctuation a character is in a font, and of which
// two trim each other.
//
// Upstream: third_party/blink/renderer/platform/fonts/shaping/han_kerning_test.cc

#include "mitto/fonts/han_kerning.h"

#include <stdint.h>

#include <algorithm>
#include <limits>
#include <string>

#include "mitto/fonts/font.h"
#include "mitto/fonts/layout_locale.h"
#include "mitto/fonts/simple_font_data.h"
#include "mitto/test/fonts/font_test_helpers.h"
#include "mitto/test/unit_test.h"

namespace mitto::fonts {

namespace {

using CharType = HanKerning::CharType;

constexpr CharType kResolvedTypes[] = {
    CharType::kOther,  CharType::kOpen,       CharType::kClose,
    CharType::kMiddle, CharType::kOpenNarrow, CharType::kCloseNarrow,
};

// Blink goes through all code points. Those past the first 65536 are two code
// units each, which are here too.
TEST(HanKerningTest, MayApply) {
  const Font font(TestFontCache(), TestFontDescription(u"Yu Gothic"));
  const HanKerning::FontData& data =
      font.PrimaryFont().HanKerningData(LayoutLocale("ja"),
                                        /*is_horizontal=*/true);
  for (uint32_t i = 0; i <= std::numeric_limits<char16_t>::max(); ++i) {
    const char16_t character = static_cast<char16_t>(i);
    const CharType type = HanKerning::GetCharType(character, data);
    EXPECT_TRUE(std::ranges::contains(kResolvedTypes, type)) << i;
    if (type == CharType::kOpen || type == CharType::kClose) {
      const std::u16string text(1, character);
      EXPECT_TRUE(HanKerning(text, 0, 1).MayApply()) << i;
    }
  }
}

// Not one of Blink's tests.
TEST(HanKerningTest, GetCharType) {
  HanKerning::FontData data;
  data.type_for_dot = CharType::kClose;
  data.type_for_colon = CharType::kMiddle;
  data.type_for_semicolon = CharType::kOther;
  EXPECT_EQ(HanKerning::GetCharType(u'a', data), CharType::kOther);
  EXPECT_EQ(HanKerning::GetCharType(u'「', data), CharType::kOpen);
  EXPECT_EQ(HanKerning::GetCharType(u'」', data), CharType::kClose);
  EXPECT_EQ(HanKerning::GetCharType(u'・', data), CharType::kMiddle);
  EXPECT_EQ(HanKerning::GetCharType(u'(', data), CharType::kOpenNarrow);
  EXPECT_EQ(HanKerning::GetCharType(u')', data), CharType::kCloseNarrow);
  // What the font says.
  EXPECT_EQ(HanKerning::GetCharType(u'。', data), CharType::kClose);
  EXPECT_EQ(HanKerning::GetCharType(u'：', data), CharType::kMiddle);
  EXPECT_EQ(HanKerning::GetCharType(u'；', data), CharType::kOther);
  EXPECT_EQ(HanKerning::GetCharType(u'\u201C', data), CharType::kOpenNarrow);
  EXPECT_EQ(HanKerning::GetCharType(u'\u201D', data), CharType::kCloseNarrow);
  data.is_quote_fullwidth = true;
  EXPECT_EQ(HanKerning::GetCharType(u'\u201C', data), CharType::kOpen);
  EXPECT_EQ(HanKerning::GetCharType(u'\u201D', data), CharType::kClose);
}

// Not one of Blink's tests.
TEST(HanKerningTest, ShouldKern) {
  static constexpr CharType kBeforeOpen[] = {CharType::kOpen, CharType::kMiddle,
                                             CharType::kClose,
                                             CharType::kOpenNarrow};
  static constexpr CharType kAfterClose[] = {
      CharType::kClose, CharType::kMiddle, CharType::kCloseNarrow};
  for (const CharType type : kResolvedTypes) {
    for (const CharType last_type : kResolvedTypes) {
      EXPECT_EQ(HanKerning::ShouldKern(type, last_type),
                type == CharType::kOpen &&
                    std::ranges::contains(kBeforeOpen, last_type));
      EXPECT_EQ(HanKerning::ShouldKernLast(type, last_type),
                last_type == CharType::kClose &&
                    std::ranges::contains(kAfterClose, type));
    }
  }
}

}  // namespace

}  // namespace mitto::fonts
