// (C) 1999 Lars Knoll (knoll@kde.org)
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2010 Apple Inc. All rights
// reserved.
// Copyright (C) 2007-2009 Torch Mobile, Inc.
// Copyright (C) 2011 Google Inc. All rights reserved.
//
// This library is free software; you can redistribute it and/or
// modify it under the terms of the GNU Library General Public
// License as published by the Free Software Foundation; either
// version 2 of the License, or (at your option) any later version.
//
// This library is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
// Library General Public License for more details.
//
// You should have received a copy of the GNU Library General Public License
// along with this library; see the file COPYING.LIB.  If not, write to
// the Free Software Foundation, Inc., 51 Franklin Street, Fifth Floor,
// Boston, MA 02110-1301, USA.
//
// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/platform/text/text_break_iterator.cc
// Upstream: third_party/blink/renderer/platform/text/layout_locale.cc

#include "mitto/text/text_break_iterator.h"

#include <stddef.h>

#include <algorithm>
#include <array>
#include <vector>

#include "base/check.h"
#include "base/check_op.h"
#include "base/containers/span.h"
#include "base/notreached.h"
#include "base/numerics/safe_conversions.h"
#include "base/strings/string_util.h"
#include "mitto/text/latin_line_breaks.h"
#include "third_party/icu/source/common/unicode/uchar.h"
#include "third_party/icu/source/common/unicode/uloc.h"
#include "third_party/icu/source/common/unicode/utf16.h"

namespace mitto::text {

namespace {

constexpr char16_t kSoftHyphen = 0x00AD;
constexpr char16_t kHyphen = 0x2010;
constexpr char16_t kEnDash = 0x2013;
constexpr char16_t kIdeographicSpace = 0x3000;

// Line breaking table for CSS word-break: break-all. This table differs from
// the one for ASCII characters in:
// - Indices are Line Breaking Classes defined in UAX#14 Unicode Line Breaking
//   Algorithm: http://unicode.org/reports/tr14/#DescriptionOfProperties
// - 1 indicates additional break opportunities. 0 indicates to fallback to
//   normal line break, not "prohibit break."
// clang-format off
constexpr std::array<std::array<uint8_t, U_LB_COUNT / 8 + 1>, U_LB_COUNT>
    kBreakAllLineBreakClassTable = {{
  // XX AI AL B2 BA BB BK CB            SA SG SP SY ZW NL WJ H2             HH
  //            CL CM CR EX GL HY ID IN             H3 JL JT JV CP CJ HL RI
  //                        IS LF NS NU OP PO PR QU             EB EM ZWJ AK AP AS VF VI
  { 0b00000000, 0b00000000, 0b00000000, 0b00000000, 0b00000000, 0b00000000, 0b00000000 }, // XX
  { 0b01101000, 0b00000100, 0b00011010, 0b10000000, 0b00000010, 0b00000000, 0b00000000 }, // AI
  { 0b01101000, 0b00000100, 0b00011010, 0b10000000, 0b00000010, 0b00000000, 0b00000000 }, // AL
  { 0b00000000, 0b00000000, 0b00000000, 0b00000000, 0b00000000, 0b00000000, 0b00000000 }, // B2
  { 0b01101000, 0b00000100, 0b00011010, 0b10000000, 0b00000010, 0b00000000, 0b00000000 }, // BA
  { 0b00000000, 0b00000000, 0b00000000, 0b00000000, 0b00000000, 0b00000000, 0b00000000 }, // BB
  { 0b00000000, 0b00000000, 0b00000000, 0b00000000, 0b00000000, 0b00000000, 0b00000000 }, // BK
  { 0b00000000, 0b00000000, 0b00000000, 0b00000000, 0b00000000, 0b00000000, 0b00000000 }, // CB
  { 0b01101000, 0b00000100, 0b00010010, 0b00000000, 0b00000010, 0b00000000, 0b00000000 }, // CL
  { 0b00000000, 0b00000000, 0b00000000, 0b00000000, 0b00000000, 0b00000000, 0b00000000 }, // CM
  { 0b00000000, 0b00000000, 0b00000000, 0b00000000, 0b00000000, 0b00000000, 0b00000000 }, // CR
  { 0b01101000, 0b00000100, 0b00010110, 0b00000000, 0b00000010, 0b00000000, 0b00000000 }, // EX
  { 0b00000000, 0b00000000, 0b00000000, 0b00000000, 0b00000000, 0b00000000, 0b00000000 }, // GL
  { 0b00000000, 0b00000000, 0b00010000, 0b00000000, 0b00000000, 0b00000000, 0b00000000 }, // HY
  { 0b00000000, 0b00000000, 0b00000000, 0b00000000, 0b00000000, 0b00000000, 0b00000000 }, // ID
  { 0b00000000, 0b00000000, 0b00000000, 0b00000000, 0b00000000, 0b00000000, 0b00000000 }, // IN
  { 0b01101000, 0b00000100, 0b00010000, 0b00000000, 0b00000010, 0b00000000, 0b00000000 }, // IS
  { 0b00000000, 0b00000000, 0b00000000, 0b00000000, 0b00000000, 0b00000000, 0b00000000 }, // LF
  { 0b00000000, 0b00000000, 0b00000000, 0b00000000, 0b00000000, 0b00000000, 0b00000000 }, // NS
  { 0b01101000, 0b00000100, 0b00011010, 0b10000000, 0b00000010, 0b00000000, 0b00000000 }, // NUx
  { 0b00000000, 0b00000000, 0b00000000, 0b00000000, 0b00000000, 0b00000000, 0b00000000 }, // OP
  { 0b01101000, 0b00000100, 0b00010110, 0b00000000, 0b00000010, 0b00000000, 0b00000000 }, // PO
  { 0b00000000, 0b00000000, 0b00000100, 0b00000000, 0b00000000, 0b00000000, 0b00000000 }, // PR
  { 0b00000000, 0b00000000, 0b00000000, 0b00000000, 0b00000000, 0b00000000, 0b00000000 }, // QU
  { 0b01101000, 0b00000100, 0b00011010, 0b10000000, 0b00000010, 0b00000000, 0b00000000 }, // SA
  { 0b00000000, 0b00000000, 0b00000000, 0b00000000, 0b00000000, 0b00000000, 0b00000000 }, // SG
  { 0b00000000, 0b00000000, 0b00000000, 0b00000000, 0b00000000, 0b00000000, 0b00000000 }, // SP
  { 0b01101000, 0b00000100, 0b00011010, 0b10000000, 0b00000010, 0b00000000, 0b00000000 }, // SY
  { 0b00000000, 0b00000000, 0b00000000, 0b00000000, 0b00000000, 0b00000000, 0b00000000 }, // ZW
  { 0b00000000, 0b00000000, 0b00000000, 0b00000000, 0b00000000, 0b00000000, 0b00000000 }, // NL
  { 0b00000000, 0b00000000, 0b00000000, 0b00000000, 0b00000000, 0b00000000, 0b00000000 }, // WJ
  { 0b00000000, 0b00000000, 0b00000000, 0b00000000, 0b00000000, 0b00000000, 0b00000000 }, // H2
  { 0b00000000, 0b00000000, 0b00000000, 0b00000000, 0b00000000, 0b00000000, 0b00000000 }, // H3
  { 0b00000000, 0b00000000, 0b00000000, 0b00000000, 0b00000000, 0b00000000, 0b00000000 }, // JL
  { 0b00000000, 0b00000000, 0b00000000, 0b00000000, 0b00000000, 0b00000000, 0b00000000 }, // JT
  { 0b00000000, 0b00000000, 0b00000000, 0b00000000, 0b00000000, 0b00000000, 0b00000000 }, // JV
  { 0b01101000, 0b00000100, 0b00010010, 0b10000000, 0b00000010, 0b00000000, 0b00000000 }, // CP
  { 0b00000000, 0b00000000, 0b00000000, 0b00000000, 0b00000000, 0b00000000, 0b00000000 }, // CJ
  { 0b01101000, 0b00000100, 0b00011010, 0b10000000, 0b00000010, 0b00000000, 0b00000000 }, // HL
  { 0b00000000, 0b00000000, 0b00000000, 0b00000000, 0b00000000, 0b00000000, 0b00000000 }, // RI
  // Added in ICU 58.
  { 0b00000000, 0b00000000, 0b00000000, 0b00000000, 0b00000000, 0b00000000, 0b00000000 }, // EB
  { 0b00000000, 0b00000000, 0b00000000, 0b00000000, 0b00000000, 0b00000000, 0b00000000 }, // EM
  { 0b00000000, 0b00000000, 0b00000000, 0b00000000, 0b00000000, 0b00000000, 0b00000000 }, // ZWJ
  // Added in ICU 74. https://icu.unicode.org/download/74
  { 0b00000000, 0b00000000, 0b00000000, 0b00000000, 0b00000000, 0b00000000, 0b00000000 }, // AK
  { 0b00000000, 0b00000000, 0b00000000, 0b00000000, 0b00000000, 0b00000000, 0b00000000 }, // AP
  { 0b00000000, 0b00000000, 0b00000000, 0b00000000, 0b00000000, 0b00000000, 0b00000000 }, // AS
  { 0b00000000, 0b00000000, 0b00000000, 0b00000000, 0b00000000, 0b00000000, 0b00000000 }, // VF
  { 0b00000000, 0b00000000, 0b00000000, 0b00000000, 0b00000000, 0b00000000, 0b00000000 }, // VI
  // Added in ICU 78, see uchar.h and https://www.unicode.org/reports/tr14/#HH
  { 0b00000000, 0b00000000, 0b00000000, 0b00000000, 0b00000000, 0b00000000, 0b00000000 }, // HH
}};
// clang-format on

// A row that ICU adds has to be added here too.
static_assert(U_LB_COUNT == 49);

ULineBreak LineBreakPropertyValue(char16_t last, char16_t character) {
  // IE tailors '+' to AL-like class when break-all is enabled.
  if (character == '+') {
    return U_LB_ALPHABETIC;
  }
  const UChar32 code_point = U16_IS_LEAD(last) && U16_IS_TRAIL(character)
                                 ? U16_GET_SUPPLEMENTARY(last, character)
                                 : character;
  return static_cast<ULineBreak>(
      u_getIntPropertyValue(code_point, UCHAR_LINE_BREAK));
}

bool ShouldBreakAfterBreakAll(ULineBreak last_line_break,
                              ULineBreak line_break,
                              char16_t character,
                              LineBreakStrictness strictness) {
  const size_t last_index = static_cast<size_t>(last_line_break);
  const size_t index = static_cast<size_t>(line_break);
  if (last_index >= U_LB_COUNT || index >= U_LB_COUNT ||
      !(kBreakAllLineBreakClassTable[last_index][index / 8] &
        (0x80 >> (index % 8)))) {
    return false;
  }
  // LB21: Do not break before BA (Break After) class characters
  // (e.g., U+1361 Ethiopic Wordspace, U+007C Vertical Line),
  // except U+007C (Vertical Line) which is not relevant for this case.
  // Allow break only when line-break:loose relaxes LB21 for hyphens.
  return line_break != U_LB_BREAK_AFTER || character == '|' ||
         strictness == LineBreakStrictness::kLoose;
}

bool IsLetterOrNumber(char16_t character) {
  return (U_GET_GC_MASK(character) & (U_GC_L_MASK | U_GC_N_MASK)) &&
         u_getIntPropertyValue(character, UCHAR_LINE_BREAK) !=
             U_LB_COMPLEX_CONTEXT;
}

// Computes if 'word-break:keep-all' should prevent line break.
// https://drafts.csswg.org/css-text-3/#valdef-word-break-keep-all
// The spec is not very verbose on how this should work. This logic prevents L/M
// general categories and complex line breaking since the spec says "except some
// south east aisans".
// https://github.com/w3c/csswg-drafts/issues/1619
bool ShouldKeepAfterKeepAll(char16_t last, char16_t character, char16_t next) {
  return IsLetterOrNumber(U_GET_GC_MASK(character) & U_GC_M_MASK ? last
                                                                 : character) &&
         IsLetterOrNumber(next);
}

const char* LbValueFromStrictness(LineBreakStrictness strictness) {
  switch (strictness) {
    case LineBreakStrictness::kDefault:
      return nullptr;  // nullptr removes any existing values.
    case LineBreakStrictness::kNormal:
      return "normal";
    case LineBreakStrictness::kStrict:
      return "strict";
    case LineBreakStrictness::kLoose:
      return "loose";
  }
  NOTREACHED();
}

// Sets a keyword of the locale in `buffer`, which is zero-terminated and has
// room for it.
void SetLocaleKeyword(const char* name,
                      const char* value,
                      std::vector<char>& buffer) {
  UErrorCode status = U_ZERO_ERROR;
  uloc_setKeywordValue(name, value, buffer.data(),
                       base::checked_cast<int32_t>(buffer.size()), &status);
  CHECK(U_SUCCESS(status));
}

enum class FastBreakResult : uint8_t { kNoBreak, kCanBreak, kUnknown };

}  // namespace

std::string LocaleWithBreakKeyword(const std::string& locale,
                                   LineBreakStrictness strictness,
                                   bool use_phrase) {
  if (locale.empty() && strictness == LineBreakStrictness::kDefault) {
    return locale;
  }

  // uloc_setKeywordValue_58 has a problem to handle "@" in the original
  // string. crbug.com/697859
  if (locale.contains('@')) {
    return locale;
  }

  constexpr std::string_view kLongestKeywords = "@lb=strict;lw=phrase";
  std::vector<char> buffer(locale.begin(), locale.end());
  buffer.resize(locale.size() + kLongestKeywords.size() + 1);
  SetLocaleKeyword("lb", LbValueFromStrictness(strictness), buffer);
  if (use_phrase) {
    SetLocaleKeyword("lw", "phrase", buffer);
  }
  return std::string(buffer.begin(), std::ranges::find(buffer, '\0'));
}

// The two characters that a break may go between, and the one before them.
struct LazyLineBreakIterator::Context {
  Context(std::u16string_view text, uint32_t start_offset, uint32_t index) {
    DCHECK_GE(index, start_offset);
    CHECK_LE(index, text.size());
    if (index > start_offset) {
      last = text[index - 1];
      if (index > start_offset + 1) {
        last_last = text[index - 2];
      }
    }
  }

  void Advance() {
    last_last = last;
    last = current;
  }

  FastBreakResult ShouldBreakFast(bool disable_soft_hyphen) const {
    if (last < kFastLineBreakMinChar || current < kFastLineBreakMinChar)
        [[unlikely]] {
      return FastBreakResult::kNoBreak;
    }

    // U+002D HYPHEN-MINUS may depend on the context.
    static_assert('-' >= kFastLineBreakMinChar);
    if (last == '-') [[unlikely]] {
      if (current > 0x7F) {
        // Defer to the Unicode algorithm to take more context into account.
        return FastBreakResult::kUnknown;
      }
      if (base::IsAsciiDigit(current)) {
        // Don't allow line breaking between '-' and a digit if the '-' may
        // mean a minus sign in the context, while allow breaking in
        // 'ABCD-1234' and '1234-5678' which may be in long URLs.
        return base::IsAsciiAlphaNumeric(last_last) ? FastBreakResult::kCanBreak
                                                    : FastBreakResult::kNoBreak;
      }
    }

    // If both characters are in the fast line break table, use it for enhanced
    // speed. For ASCII characters, it is also for compatibility.
    if (last <= kFastLineBreakMaxChar && current <= kFastLineBreakMaxChar) {
      if (!IsFastLineBreak(last, current)) {
        return FastBreakResult::kNoBreak;
      }
      static_assert(kSoftHyphen <= kFastLineBreakMaxChar);
      if (disable_soft_hyphen && last == kSoftHyphen) [[unlikely]] {
        return FastBreakResult::kNoBreak;
      }
      return FastBreakResult::kCanBreak;
    }

    // Otherwise defer to the Unicode algorithm.
    return FastBreakResult::kUnknown;
  }

  char16_t current = 0;
  char16_t last = 0;
  char16_t last_last = 0;
};

LazyLineBreakIterator::LazyLineBreakIterator(std::u16string_view text,
                                             std::string_view locale,
                                             LineBreakType break_type)
    : text_(text), locale_(locale), break_type_(break_type) {}

LazyLineBreakIterator::LazyLineBreakIterator(const LazyLineBreakIterator& other,
                                             std::u16string_view text)
    : text_(text),
      locale_(other.locale_),
      break_type_(other.break_type_),
      break_space_(other.break_space_),
      strictness_(other.strictness_) {}

LazyLineBreakIterator::~LazyLineBreakIterator() = default;

void LazyLineBreakIterator::ResetTextAndReleaseIterator(
    std::u16string_view text,
    std::string_view locale) {
  text_ = text;
  start_offset_ = 0;
  locale_ = locale;
  ReleaseIterator();
}

void LazyLineBreakIterator::SetStartOffset(uint32_t offset) {
  CHECK_LE(offset, text_.size());
  start_offset_ = offset;
  ReleaseIterator();
}

void LazyLineBreakIterator::SetLocale(std::string_view locale) {
  if (locale_ != locale) {
    locale_ = locale;
    ReleaseIterator();
  }
}

void LazyLineBreakIterator::SetBreakType(LineBreakType break_type) {
  if (break_type_ != break_type) {
    // The other types take the same iterator.
    if (break_type_ == LineBreakType::kPhrase ||
        break_type == LineBreakType::kPhrase) {
      ReleaseIterator();
    }
    break_type_ = break_type;
  }
}

void LazyLineBreakIterator::SetStrictness(LineBreakStrictness strictness) {
  if (strictness_ != strictness) {
    strictness_ = strictness;
    ReleaseIterator();
  }
}

void LazyLineBreakIterator::ReleaseIterator() const {
  iterator_ = nullptr;
  character_iterator_.reset();
}

icu::BreakIterator* LazyLineBreakIterator::GetIterator() const {
  if (!iterator_) {
    const bool use_phrase = break_type_ == LineBreakType::kPhrase;
    iterator_ = AcquireLineBreakIterator(
        text_.substr(start_offset_),
        strictness_ == LineBreakStrictness::kDefault && !use_phrase
            ? locale_
            : LocaleWithBreakKeyword(locale_, strictness_, use_phrase));
  }
  return iterator_.get();
}

bool LazyLineBreakIterator::IsBreakable(uint32_t offset) const {
  // No need to scan the entire string for the next breakable position when
  // all we need to determine is whether the current position is breakable.
  const uint32_t length =
      std::min(offset + 1, base::checked_cast<uint32_t>(text_.size()));
  return NextBreakablePosition(offset, length) == offset;
}

template <LineBreakType kLineBreakType, BreakSpaceType kBreakSpace>
uint32_t LazyLineBreakIterator::NextBreakablePosition(
    uint32_t pos,
    std::u16string_view text) const {
  const uint32_t length = base::checked_cast<uint32_t>(text.size());
  Context context(text, start_offset_, pos);
  uint32_t next_break = 0;
  ULineBreak last_line_break = U_LB_UNKNOWN;
  if constexpr (kLineBreakType == LineBreakType::kBreakAll) {
    last_line_break = LineBreakPropertyValue(context.last_last, context.last);
  }
  for (uint32_t i = pos; i < length; ++i, context.Advance()) {
    context.current = text[i];
    const bool is_last_space = IsBreakableSpace(context.last);
    const bool is_space = IsBreakableSpace(context.current);
    if constexpr (kBreakSpace == BreakSpaceType::kAfterSpaceRun) {
      if (is_space) {
        continue;
      }
      if (is_last_space) {
        return i;
      }
    } else {
      if (is_last_space || context.last == kIdeographicSpace) {
        return i;
      }
      if ((is_space || context.current == kIdeographicSpace) &&
          i + 1 < length) {
        return i + 1;
      }
    }

    const FastBreakResult fast_break_result =
        context.ShouldBreakFast(disable_soft_hyphen_);
    if (fast_break_result == FastBreakResult::kCanBreak) {
      return i;
    }

    if constexpr (kLineBreakType == LineBreakType::kBreakAll) {
      if (!U16_IS_LEAD(context.current)) {
        // https://drafts.csswg.org/css-text-4/#line-break-property
        // * The following breaks are allowed for 'loose' line breaking if the
        //   preceding character belongs to the Unicode line breaking class ID
        //   ...:
        //   breaks before hyphens:
        //   U+2010, U+2013
        if (strictness_ == LineBreakStrictness::kLoose &&
            (context.current == kHyphen || context.current == kEnDash) &&
            (last_line_break == U_LB_NUMERIC ||
             last_line_break == U_LB_ALPHABETIC ||
             last_line_break == U_LB_COMPLEX_CONTEXT ||
             last_line_break == U_LB_IDEOGRAPHIC)) {
          return i;
        }
        const ULineBreak line_break =
            LineBreakPropertyValue(context.last, context.current);
        if (ShouldBreakAfterBreakAll(last_line_break, line_break,
                                     context.current, strictness_)) {
          return i > pos && U16_IS_TRAIL(context.current) ? i - 1 : i;
        }
        if (line_break != U_LB_COMBINING_MARK) {
          last_line_break = line_break;
        }
      }
    } else if constexpr (kLineBreakType == LineBreakType::kKeepAll) {
      if (ShouldKeepAfterKeepAll(context.last_last, context.last,
                                 context.current)) {
        // word-break:keep-all prevents breaks between East Asian ideographic.
        continue;
      }
    }

    if (fast_break_result == FastBreakResult::kNoBreak) {
      continue;
    }

    if (next_break < i || !next_break) {
      // Don't break if positioned at start of primary context.
      if (i <= start_offset_) [[unlikely]] {
        continue;
      }
      icu::BreakIterator* const iterator = GetIterator();
      if (!iterator) [[unlikely]] {
        continue;
      }
      next_break = i - 1;
      do {
        // The iterator has the text after the start offset.
        DCHECK_GE(next_break, start_offset_);
        const int32_t following = iterator->following(
            base::checked_cast<int32_t>(next_break - start_offset_));
        if (following == icu::BreakIterator::DONE) [[unlikely]] {
          next_break = length;
          break;
        }
        next_break = static_cast<uint32_t>(following) + start_offset_;
      } while (disable_soft_hyphen_ && next_break > 0 && next_break <= length &&
               text[next_break - 1] == kSoftHyphen);
    }
    if (i == next_break && !is_last_space) {
      return i;
    }
  }

  return length;
}

template <LineBreakType kLineBreakType>
uint32_t LazyLineBreakIterator::NextBreakablePosition(
    uint32_t pos,
    std::u16string_view text) const {
  switch (break_space_) {
    case BreakSpaceType::kAfterSpaceRun:
      return NextBreakablePosition<kLineBreakType,
                                   BreakSpaceType::kAfterSpaceRun>(pos, text);
    case BreakSpaceType::kAfterEverySpace:
      return NextBreakablePosition<kLineBreakType,
                                   BreakSpaceType::kAfterEverySpace>(pos, text);
  }
  NOTREACHED();
}

uint32_t LazyLineBreakIterator::NextBreakablePositionBreakCharacter(
    uint32_t pos) const {
  if (!character_iterator_) {
    character_iterator_.emplace(text_.substr(start_offset_));
  }
  DCHECK_GE(pos, start_offset_);
  pos -= start_offset_;
  // `- 1` because the `Following()` returns the next opportunity after the
  // given `offset`.
  const int next = character_iterator_->Following(
      base::checked_cast<int>(pos > 0 ? pos - 1 : 0));
  return next == kTextBreakDone ? base::checked_cast<uint32_t>(text_.size())
                                : static_cast<uint32_t>(next) + start_offset_;
}

uint32_t LazyLineBreakIterator::NextBreakablePosition(uint32_t pos,
                                                      uint32_t length) const {
  const std::u16string_view text = text_.substr(0, length);
  switch (break_type_) {
    case LineBreakType::kNormal:
    case LineBreakType::kPhrase:
      return NextBreakablePosition<LineBreakType::kNormal>(pos, text);
    case LineBreakType::kBreakAll:
      return NextBreakablePosition<LineBreakType::kBreakAll>(pos, text);
    case LineBreakType::kKeepAll:
      return NextBreakablePosition<LineBreakType::kKeepAll>(pos, text);
    case LineBreakType::kBreakCharacter:
      return NextBreakablePositionBreakCharacter(pos);
  }
  NOTREACHED();
}

uint32_t LazyLineBreakIterator::NextBreakOpportunity(uint32_t offset) const {
  return NextBreakOpportunity(offset,
                              base::checked_cast<uint32_t>(text_.size()));
}

uint32_t LazyLineBreakIterator::NextBreakOpportunity(uint32_t offset,
                                                     uint32_t length) const {
  DCHECK_LE(offset, length);
  DCHECK_LE(length, text_.size());
  return NextBreakablePosition(offset, length);
}

uint32_t LazyLineBreakIterator::PreviousBreakOpportunity(uint32_t offset,
                                                         uint32_t min) const {
  const uint32_t length = base::checked_cast<uint32_t>(text_.size());
  uint32_t pos = std::min(offset, length);
  // +2 to ensure at least one code point is included.
  uint32_t end = std::min(pos + 2, length);
  while (pos > min) {
    if (NextBreakablePosition(pos, end) == pos) {
      return pos;
    }

    // There's no break opportunities at |pos| or after.
    end = pos;
    --pos;
    if (pos > 0 && U16_IS_TRAIL(text_[pos]) && U16_IS_LEAD(text_[pos - 1])) {
      --pos;
    }
  }
  return min;
}

}  // namespace mitto::text
