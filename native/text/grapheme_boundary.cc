// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/text/grapheme_boundary.h"

#include <stdint.h>

#include <algorithm>
#include <array>
#include <optional>

#include "base/check_op.h"
#include "third_party/icu/source/common/unicode/uchar.h"
#include "third_party/icu/source/common/unicode/utf16.h"

namespace mitto::text {

namespace {

constexpr UChar32 kZeroWidthJoiner = 0x200D;

// The list of code points which has Indic_Syllabic_Category=Virama property.
// Must be sorted.
// See http://www.unicode.org/Public/9.0.0/ucd/IndicSyllabicCategory-9.0.0d2.txt
constexpr auto kIndicSyllabicCategoryViramaList = std::to_array<UChar32>({
    // Do not include 0+0BCD TAMIL SIGN VIRAMA as Tamil works differently from
    // other Indic languages. See crbug.com/693687.
    0x094D,  0x09CD,  0x0A4D,  0x0ACD,  0x0B4D,  0x0C4D,  0x0CCD,  0x0D4D,
    0x0DCA,  0x1B44,  0xA8C4,  0xA9C0,  0x11046, 0x110B9, 0x111C0, 0x11235,
    0x1134D, 0x11442, 0x114C2, 0x115BF, 0x1163F, 0x116B6, 0x11C3F,
});

// Returns true if the code point has Indic_Syllabic_Category=Virama property.
bool IsIndicSyllabicCategoryVirama(UChar32 code_point) {
  return std::ranges::binary_search(kIndicSyllabicCategoryViramaList,
                                    code_point);
}

bool IsRegionalIndicator(UChar32 code_point) {
  return code_point >= 0x1F1E6 && code_point <= 0x1F1FF;
}

// Returns `\p{Extended_Pictographic}` for UAX#29 [GB11].
// [GB11]: https://unicode.org/reports/tr29/tr29-33.html#GB11
bool IsExtendedPictographicGb11(UChar32 code_point) {
  return u_hasBinaryProperty(code_point, UCHAR_EXTENDED_PICTOGRAPHIC) ||
         u_hasBinaryProperty(code_point, UCHAR_EMOJI);
}

// Returns true if there is a grapheme boundary between `prev_code_point` and
// `next_code_point`, which are not both regional indicators: those need a
// count of the ones before them.
bool IsGraphemeBreak(UChar32 prev_code_point, UChar32 next_code_point) {
  // The following breaking rules come from Unicode Standard Annex #29 on
  // Unicode Text Segmentation. See http://www.unicode.org/reports/tr29/
  const int prev_prop =
      u_getIntPropertyValue(prev_code_point, UCHAR_GRAPHEME_CLUSTER_BREAK);
  const int next_prop =
      u_getIntPropertyValue(next_code_point, UCHAR_GRAPHEME_CLUSTER_BREAK);

  // Rule1 GB1 sot ÷
  // Rule2 GB2 ÷ eot
  // Should be handled by caller.

  // Rule GB3, CR x LF
  if (prev_prop == U_GCB_CR && next_prop == U_GCB_LF) {
    return false;
  }

  // Rule GB4, (Control | CR | LF) ÷
  if (prev_prop == U_GCB_CONTROL || prev_prop == U_GCB_CR ||
      prev_prop == U_GCB_LF) {
    return true;
  }

  // Rule GB5, ÷ (Control | CR | LF)
  if (next_prop == U_GCB_CONTROL || next_prop == U_GCB_CR ||
      next_prop == U_GCB_LF) {
    return true;
  }

  // Rule GB6, L x (L | V | LV | LVT)
  if (prev_prop == U_GCB_L &&
      (next_prop == U_GCB_L || next_prop == U_GCB_V || next_prop == U_GCB_LV ||
       next_prop == U_GCB_LVT)) {
    return false;
  }

  // Rule GB7, (LV | V) x (V | T)
  if ((prev_prop == U_GCB_LV || prev_prop == U_GCB_V) &&
      (next_prop == U_GCB_V || next_prop == U_GCB_T)) {
    return false;
  }

  // Rule GB8, (LVT | T) x T
  if ((prev_prop == U_GCB_LVT || prev_prop == U_GCB_T) &&
      next_prop == U_GCB_T) {
    return false;
  }

  // Rule GB8a
  //
  // sot   (RI RI)* RI x RI
  // [^RI] (RI RI)* RI x RI
  //                RI ÷ RI
  DCHECK(!IsRegionalIndicator(prev_code_point) ||
         !IsRegionalIndicator(next_code_point));

  // Rule GB9, x (Extend | ZWJ)
  // Rule GB9a, x SpacingMark
  if (next_prop == U_GCB_EXTEND || next_code_point == kZeroWidthJoiner ||
      next_prop == U_GCB_SPACING_MARK) {
    return false;
  }

  // Rule GB9b, Prepend x
  if (prev_prop == U_GCB_PREPEND) {
    return false;
  }

  // Cluster Indic syllables together.
  if (IsIndicSyllabicCategoryVirama(prev_code_point) &&
      u_charType(next_code_point) == U_OTHER_LETTER) {
    return false;
  }

  // GB11, ZWJ x Extended_Pictographic
  if (prev_code_point == kZeroWidthJoiner &&
      IsExtendedPictographicGb11(next_code_point)) {
    return false;
  }

  // Rule GB999 any ÷ any
  return true;
}

// The code point that starts at `offset`, or none for a lonely surrogate or at
// the end of the text.
std::optional<UChar32> CodePointAt(std::u16string_view text, size_t offset) {
  if (offset >= text.size()) {
    return std::nullopt;
  }
  if (!U16_IS_SURROGATE(text[offset])) {
    return text[offset];
  }
  if (!U16_IS_LEAD(text[offset]) || offset + 1 == text.size() ||
      !U16_IS_TRAIL(text[offset + 1])) {
    return std::nullopt;
  }
  return U16_GET_SUPPLEMENTARY(text[offset], text[offset + 1]);
}

// The same of the code point that ends at `offset`.
std::optional<UChar32> CodePointBefore(std::u16string_view text,
                                       size_t offset) {
  if (offset == 0) {
    return std::nullopt;
  }
  if (!U16_IS_SURROGATE(text[offset - 1])) {
    return text[offset - 1];
  }
  if (!U16_IS_TRAIL(text[offset - 1]) || offset == 1 ||
      !U16_IS_LEAD(text[offset - 2])) {
    return std::nullopt;
  }
  return U16_GET_SUPPLEMENTARY(text[offset - 2], text[offset - 1]);
}

// How many regional indicators in a row end at `offset`.
size_t CountRegionalIndicatorsBefore(std::u16string_view text, size_t offset) {
  size_t count = 0;
  for (std::optional<UChar32> code_point = CodePointBefore(text, offset);
       code_point && IsRegionalIndicator(*code_point);
       code_point = CodePointBefore(text, offset)) {
    ++count;
    offset -= U16_LENGTH(*code_point);
  }
  return count;
}

}  // namespace

size_t NextGraphemeBoundary(std::u16string_view text, size_t offset) {
  DCHECK_LT(offset, text.size());
  std::optional<UChar32> prev_code_point = CodePointAt(text, offset);
  if (!prev_code_point) {
    // Lonely surrogate.
    return offset + 1;
  }
  size_t boundary = offset + U16_LENGTH(*prev_code_point);
  while (const std::optional<UChar32> code_point =
             CodePointAt(text, boundary)) {
    if (IsRegionalIndicator(*prev_code_point) &&
        IsRegionalIndicator(*code_point)) {
      if (CountRegionalIndicatorsBefore(text, offset) % 2 == 0) {
        // Odd numbered RI case, note that `prev_code_point` is also RI.
        boundary += U16_LENGTH(*code_point);
      }
      return boundary;
    }
    if (IsGraphemeBreak(*prev_code_point, *code_point)) {
      return boundary;
    }
    prev_code_point = code_point;
    boundary += U16_LENGTH(*code_point);
  }
  return boundary;
}

size_t PreviousGraphemeBoundary(std::u16string_view text, size_t offset) {
  DCHECK_GT(offset, 0u);
  DCHECK_LE(offset, text.size());
  std::optional<UChar32> next_code_point = CodePointBefore(text, offset);
  if (!next_code_point) {
    // Lonely surrogate.
    return offset - 1;
  }
  size_t boundary = offset - U16_LENGTH(*next_code_point);
  while (const std::optional<UChar32> code_point =
             CodePointBefore(text, boundary)) {
    if (IsRegionalIndicator(*next_code_point) &&
        IsRegionalIndicator(*code_point)) {
      if (CountRegionalIndicatorsBefore(text, boundary) % 2 != 0) {
        boundary -= U16_LENGTH(*code_point);
      }
      return boundary;
    }
    if (IsGraphemeBreak(*code_point, *next_code_point)) {
      return boundary;
    }
    next_code_point = code_point;
    boundary -= U16_LENGTH(*code_point);
  }
  return boundary;
}

}  // namespace mitto::text
