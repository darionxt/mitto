// Copyright (C) 2007 Nicholas Shanks <contact@nickshanks.com>
// Copyright (C) 2008 Apple Inc. All rights reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions
// are met:
//
// 1.  Redistributions of source code must retain the above copyright
//     notice, this list of conditions and the following disclaimer.
// 2.  Redistributions in binary form must reproduce the above copyright
//     notice, this list of conditions and the following disclaimer in the
//     documentation and/or other materials provided with the distribution.
// 3.  Neither the name of Apple Computer, Inc. ("Apple") nor the names of
//     its contributors may be used to endorse or promote products derived
//     from this software without specific prior written permission.
//
// THIS SOFTWARE IS PROVIDED BY APPLE AND ITS CONTRIBUTORS "AS IS" AND ANY
// EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED
// WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE
// DISCLAIMED. IN NO EVENT SHALL APPLE OR ITS CONTRIBUTORS BE LIABLE FOR ANY
// DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES
// (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES;
// LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND
// ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF
// THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
//
// The description of a style's font, as Blink computes with it.
//
// Upstream: third_party/blink/renderer/platform/fonts/font_description.cc

#include "mitto/style/style_font.h"

#include "base/memory/ref_counted.h"
#include "mitto/style/calculation_value.h"
#include "mitto/style/length.h"
#include "mitto/test/unit_test.h"

namespace mitto {

TEST(StyleFontDescriptionTest, Spacing) {
  StyleFontDescription description;
  description.computed_size = 16.1f;
  EXPECT_EQ(description.LetterSpacing(), 0.0f);
  EXPECT_EQ(description.WordSpacing(), 0.0f);

  description.letter_spacing = Length::Fixed(2.5f);
  description.word_spacing = Length::Percent(50);
  EXPECT_EQ(description.LetterSpacing(), 2.5f);
  EXPECT_EQ(description.WordSpacing(), 50.0f / 100 * 16.1f);

  // Only a calculation goes by the size that layout makes of the font's.
  const Length calculated(base::MakeRefCounted<CalculationValue>(
      PixelsAndPercent{.pixels = 1,
                       .percent = 50,
                       .has_explicit_pixels = true,
                       .has_explicit_percent = true},
      Length::ValueRange::kAll));
  description.letter_spacing = calculated;
  description.word_spacing = calculated;
  EXPECT_EQ(description.LetterSpacing(), 9.046875f);
  EXPECT_EQ(description.WordSpacing(), 9.046875f);
}

}  // namespace mitto
