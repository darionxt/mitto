// Copyright 2014 Google Inc.
// Use of this source code is governed by a BSD-style license that can be
// found in the file third_party/skia/LICENSE of Chromium's source tree.
//
// The Machine's fonts as DirectWrite's collection and Skia's font manager give
// them: a family by its name, and the font of it that fits a style best.
//
// Upstream: third_party/skia/src/ports/SkFontMgr_win_dw.cpp

#ifndef MITTO_FONTS_MACHINE_FONTS_H_
#define MITTO_FONTS_MACHINE_FONTS_H_

#include <stdint.h>

#include <optional>
#include <string>
#include <string_view>

#include "mitto/fonts/font_description.h"
#include "mitto/fonts/font_table.h"

namespace mitto::fonts {

// A font of the Machine: a face with the numbers that DirectWrite has for it,
// which for a made-up font are those that it makes up.
struct Typeface {
  bool IsBold() const { return style.weight >= 600; }
  bool IsItalic() const { return style.style != 0; }

  uint32_t face = 0;
  // Its place in the table's families.
  uint32_t family = 0;
  FontStyle style;
  bool made_up_bold = false;
};

// A name as the table has it: in UTF-8, with its case folded.
std::string FoldName(std::u16string_view name);

// The font of a family that fits a style best, or nullopt if the Machine has no
// family of that name. `family` is folded.
std::optional<Typeface> MatchFamilyStyle(const FontTable& table,
                                         std::string_view family,
                                         const FontStyle& style);

// The font that `local()` finds by its PostScript name or its full name, which
// `name` is, folded.
std::optional<Typeface> MatchUniqueName(const FontTable& table,
                                        std::string_view name);

// The font that DirectWrite's own fallback gives for a character and a style.
std::optional<Typeface> MatchCharacter(const FontTable& table,
                                       uint32_t character,
                                       const FontStyle& style);

}  // namespace mitto::fonts

#endif  // MITTO_FONTS_MACHINE_FONTS_H_
