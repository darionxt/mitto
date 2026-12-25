// Copyright 2014 Google Inc.
// Use of this source code is governed by a BSD-style license that can be
// found in the file third_party/skia/LICENSE of Chromium's source tree.
//
// Upstream: third_party/skia/src/ports/SkFontMgr_win_dw.cpp

#include "mitto/fonts/machine_fonts.h"

#include <array>
#include <tuple>

#include "base/strings/string_util.h"
#include "base/strings/utf_string_conversion_utils.h"
#include "third_party/icu/source/common/unicode/uchar.h"

namespace mitto::fonts {

namespace {

// dwrite.h's DWRITE_FONT_SIMULATIONS.
constexpr uint32_t kBoldSimulation = 1;
constexpr uint32_t kObliqueSimulation = 2;

// Where a font stands among others, as DirectWrite weighs its stretch, its
// style and its weight against each other.
std::array<double, 3> PlaceOf(const FontStyle& style) {
  return {(style.stretch - 5) * 11.0, style.style * 7.0,
          (style.weight - 400) / 100.0 * 5};
}

FontStyle StyleOf(const FontNumbers& font) {
  return {font.weight, font.stretch, font.style};
}

// How far a font is from the style that is asked for, then whether its bold is
// made up, then how little it lies in the same direction from a regular font.
using Distance = std::tuple<double, bool, double>;

Distance DistanceOf(const FontStyle& first, const FontNumbers& font) {
  const FontStyle second = StyleOf(font);
  const std::array<double, 3> here = PlaceOf(first);
  const std::array<double, 3> there = PlaceOf(second);
  double distance = 0;
  double product = 0;
  for (size_t i = 0; i < here.size(); ++i) {
    distance += (here[i] - there[i]) * (here[i] - there[i]);
    product += here[i] * there[i];
  }
  return {distance, (font.simulations & kBoldSimulation) != 0, -product};
}

// IDWriteFontFamily::GetFirstMatchingFont().
FontNumbers GetFirstMatchingFont(const FontTable& table,
                                 const FamilyNumbers& family,
                                 const FontStyle& style) {
  FontNumbers best = table.Font(family.first_font);
  Distance best_distance = DistanceOf(style, best);
  for (uint32_t i = 1; i < family.font_count; ++i) {
    const FontNumbers font = table.Font(family.first_font + i);
    const Distance distance = DistanceOf(style, font);
    if (distance < best_distance) {
      best = font;
      best_distance = distance;
    }
  }
  return best;
}

// FirstMatchingFontWithoutSimulations(): Skia asks again for a font that
// DirectWrite has not made up, except of one with bitmaps.
FontNumbers FirstMatchingFontWithoutSimulations(const FontTable& table,
                                                const FamilyNumbers& family,
                                                FontStyle style) {
  while (true) {
    const FontNumbers font = GetFirstMatchingFont(table, family, style);
    if (font.simulations == 0 || (style.weight == 400 && style.style == 0) ||
        table.Face(font.face).bitmaps) {
      return font;
    }
    const FontStyle asked = style;
    if (font.simulations & kBoldSimulation) {
      style.weight = 400;
    } else if (font.simulations & kObliqueSimulation) {
      style.style = 0;
    }
    if (style == asked) {
      // Skia would ask for the same font for ever, which no family of the table
      // has it do.
      return font;
    }
  }
}

Typeface MatchStyle(const FontTable& table,
                    uint32_t family,
                    const FontStyle& style) {
  const FontNumbers font =
      FirstMatchingFontWithoutSimulations(table, table.Family(family), style);
  return {font.face, font.family, StyleOf(font),
          (font.simulations & kBoldSimulation) != 0};
}

}  // namespace

std::string FoldName(std::u16string_view name) {
  std::string folded;
  for (size_t i = 0; i < name.size(); ++i) {
    base_icu::UChar32 character = 0;
    if (!base::ReadUnicodeCharacter(name, &i, &character)) {
      character = 0xFFFD;
    }
    base::WriteUnicodeCharacter(u_foldCase(character, U_FOLD_CASE_DEFAULT),
                                &folded);
  }
  return folded;
}

std::optional<Typeface> MatchFamilyStyle(const FontTable& table,
                                         std::string_view family,
                                         const FontStyle& style) {
  const std::optional<uint32_t> found = table.FindFamily(family);
  if (!found) {
    return std::nullopt;
  }
  return MatchStyle(table, *found, style);
}

std::optional<Typeface> MatchUniqueName(const FontTable& table,
                                        std::string_view name) {
  const std::optional<uint32_t> found = table.FindUniqueFont(name);
  if (!found) {
    return std::nullopt;
  }
  // Chrome opens the font's file, where a variable font is as its file has it,
  // whichever of its instances has the name.
  const FontNumbers font = table.Font(*found);
  const uint32_t face = table.Face(font.face).of_face;
  FontStyle style = StyleOf(font);
  if (face != font.face) {
    style.weight = static_cast<int>(table.Face(face).weight);
  }
  return Typeface{face, font.family, style, false};
}

std::optional<Typeface> MatchCharacter(const FontTable& table,
                                       uint32_t character,
                                       const FontStyle& style) {
  // The table's font for a character is the regular one of its family.
  const std::optional<uint32_t> found = table.FindFallbackFont(character);
  if (!found) {
    return std::nullopt;
  }
  return MatchStyle(table, table.Font(*found).family, style);
}

}  // namespace mitto::fonts
