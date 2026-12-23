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
// Upstream: third_party/blink/renderer/platform/fonts/font_description.cc

#include "mitto/fonts/font_description.h"

#include <cmath>

namespace mitto::fonts {

FontStyle FontDescription::GetFontStyle() const {
  FontStyle font_style;
  if (weight >= 1 && weight <= 1000) {
    font_style.weight = static_cast<int>(weight);
  }

  // Blink asks for the condensed widths one after the other, from the narrowest
  // on, and the last that holds wins, so each of them ends here.
  if (stretch <= 87.5) {
    font_style.stretch = 4;
  }
  if (stretch >= 112.5) {
    font_style.stretch = 6;
  }
  if (stretch >= 125) {
    font_style.stretch = 7;
  }
  if (stretch >= 150) {
    font_style.stretch = 8;
  }
  if (stretch >= 200) {
    font_style.stretch = 9;
  }

  if (style > kNormalSlopeValue) {
    font_style.style = style <= kItalicSlopeValue ? 2 : 1;
  }
  return font_style;
}

bool FontDescription::IsSyntheticOblique() const {
  // Doing synthetic oblique for vertical writing mode with upright text
  // orientation when negative angle parameter of "oblique" keyword, e.g.
  // "font-style: oblique -15deg" for simulating "tts:fontShear"[1][2], we
  // need to have normal font style instead of italic/oblique.
  // [1]
  // https://www.w3.org/TR/2018/REC-ttml2-20181108/#style-attribute-fontShear
  // [2] See http://crbug.com/1112923
  return IsVerticalAnyUpright() && style < kNormalSlopeValue;
}

float FontDescription::EffectiveFontSize() const {
  // Ensure that the effective precision matches the font-cache precision. This
  // guarantees that the same precision is used regardless of cache status.
  constexpr float kPrecisionMultiplier = 100;
  return floorf(computed_size * kPrecisionMultiplier) / kPrecisionMultiplier;
}

UScriptCode FontDescription::GetScriptForFont() const {
  return locale ? locale->GetScriptForFont() : USCRIPT_COMMON;
}

}  // namespace mitto::fonts
