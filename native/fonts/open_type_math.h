// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// What a font's `MATH` table says of the size of scripts.
//
// Upstream: third_party/blink/renderer/platform/fonts/opentype/open_type_math_support.h

#ifndef MITTO_FONTS_OPEN_TYPE_MATH_H_
#define MITTO_FONTS_OPEN_TYPE_MATH_H_

#include <optional>

#include "mitto/fonts/font_face.h"

namespace mitto::fonts {

// How large a script is beside its base, and a script of a script. 0 where the
// font says nothing.
struct MathScriptScale {
  float script = 0;
  float script_script = 0;
};

// Nullopt for a font without the table.
std::optional<MathScriptScale> GetMathScriptScale(const FontFace& face);

}  // namespace mitto::fonts

#endif  // MITTO_FONTS_OPEN_TYPE_MATH_H_
