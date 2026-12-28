// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
// Copyright (C) 2003, 2004, 2005, 2006, 2007, 2008 Apple Inc. All rights
// reserved.
// Copyright (C) 2006 Andrew Wellington (proton@wiretapped.net)
// Copyright (C) 2010 Daniel Bates (dbates@intudata.com)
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
// Upstream: third_party/blink/renderer/core/css/counter_style.cc
// Upstream: third_party/blink/renderer/core/css/style_rule_counter_style.cc
// Upstream: third_party/blink/renderer/platform/text/character_break_iterator.cc

#include "mitto/style/counter_style.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <set>
#include <string_view>

#include "base/check_op.h"
#include "base/containers/span.h"
#include "base/notreached.h"
#include "base/numerics/safe_conversions.h"
#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "mitto/css/css_custom_ident_value.h"
#include "mitto/css/css_identifier_value.h"
#include "mitto/css/css_length_resolver.h"
#include "mitto/css/css_primitive_value.h"
#include "mitto/css/css_property_id.h"
#include "mitto/css/css_property_value_set.h"
#include "mitto/css/css_string_value.h"
#include "mitto/css/css_text_values.h"
#include "mitto/css/css_value.h"
#include "mitto/css/css_value_id.h"
#include "mitto/css/css_value_list.h"
#include "mitto/css/css_value_pair.h"
#include "mitto/css/media_values.h"
#include "mitto/style/css_length_conversion.h"
#include "third_party/icu/source/common/unicode/ubrk.h"

namespace mitto {

namespace {

using Indexes = std::vector<size_t>;

// User agents must support representations at least 60 Unicode codepoints long,
// but they may choose to instead use the fallback style for representations
// that would be longer than 60 codepoints. Since strings are in UTF-16, we
// limit string length at 120.
constexpr size_t kCounterLengthLimit = 120;

constexpr char16_t kEthiopicNumberHundred = 0x137B;
constexpr char16_t kEthiopicNumberTenThousand = 0x137C;

// The value of one of the descriptors of `rule`, or null.
const CssValue* DescriptorOf(const StyleRuleCounterStyle& rule,
                             CssPropertyId id) {
  return rule.Descriptors().GetPropertyCssValue(CssPropertyName(id));
}

const std::u16string& SymbolToString(const CssValue& value) {
  if (const auto* const string = DynamicTo<CssStringValue>(&value)) {
    return string->Value();
  }
  return To<CssCustomIdentValue>(value).Value();
}

// No element decides an integer of a rule, and the window's size has no part
// in it either: Blink reads the defaults of the media's values, such as 16px
// for 1cap, and an empty viewport.
int IntegerOf(const CssValue& value) {
  return ComputeInteger(To<CssPrimitiveValue>(value),
                        CssFixedLengthResolver(MediaValues().LengthSizes()));
}

// A bound of `range`, where `infinite` stands for the keyword.
int BoundOf(const CssValue& value, int infinite) {
  if (const auto* const keyword = DynamicTo<CssIdentifierValue>(&value)) {
    DCHECK(keyword->value_id() == CssValueId::kInfinite);
    return infinite;
  }
  return IntegerOf(value);
}

size_t NumGraphemeClusters(std::u16string_view text) {
  UErrorCode status = U_ZERO_ERROR;
  UBreakIterator* const iterator =
      ubrk_open(UBRK_CHARACTER, "", text.data(),
                base::checked_cast<int32_t>(text.size()), &status);
  if (U_FAILURE(status)) {
    return text.size();
  }
  size_t count = 0;
  while (ubrk_next(iterator) != UBRK_DONE) {
    ++count;
  }
  ubrk_close(iterator);
  return count;
}

// https://drafts.csswg.org/css-counter-styles/#cyclic-system
Indexes CyclicAlgorithm(int value, size_t num_symbols) {
  DCHECK(num_symbols);
  value %= static_cast<int>(num_symbols);
  value -= 1;
  if (value < 0) {
    value += num_symbols;
  }
  return {static_cast<size_t>(value)};
}

// https://drafts.csswg.org/css-counter-styles/#fixed-system
Indexes FixedAlgorithm(int value, int first_symbol_value, size_t num_symbols) {
  if (value < first_symbol_value) {
    return Indexes();
  }
  // As signed numbers, two far enough apart would overflow.
  const unsigned index =
      static_cast<unsigned>(value) - static_cast<unsigned>(first_symbol_value);
  if (index >= num_symbols) {
    return Indexes();
  }
  return {index};
}

// https://drafts.csswg.org/css-counter-styles/#symbolic-system
Indexes SymbolicAlgorithm(unsigned value, size_t num_symbols) {
  DCHECK(num_symbols);
  if (!value) {
    return Indexes();
  }
  size_t index = (value - 1) % num_symbols;
  size_t repetitions = (value + num_symbols - 1) / num_symbols;
  if (repetitions > kCounterLengthLimit) {
    return Indexes();
  }
  return Indexes(repetitions, index);
}

// https://drafts.csswg.org/css-counter-styles/#alphabetic-system
Indexes AlphabeticAlgorithm(unsigned value, size_t num_symbols) {
  DCHECK(num_symbols);
  if (!value) {
    return Indexes();
  }
  Indexes result;
  while (value) {
    value -= 1;
    result.push_back(value % num_symbols);
    value /= num_symbols;

    // Since length is logarithmic to value, we won't exceed the length limit.
    DCHECK_LE(result.size(), kCounterLengthLimit);
  }
  std::ranges::reverse(result);
  return result;
}

// https://drafts.csswg.org/css-counter-styles/#numeric-system
Indexes NumericAlgorithm(unsigned value, size_t num_symbols) {
  DCHECK_GT(num_symbols, 1u);
  if (!value) {
    return {0};
  }

  Indexes result;
  while (value) {
    result.push_back(value % num_symbols);
    value /= num_symbols;

    // Since length is logarithmic to value, we won't exceed the length limit.
    DCHECK_LE(result.size(), kCounterLengthLimit);
  }
  std::ranges::reverse(result);
  return result;
}

// https://drafts.csswg.org/css-counter-styles/#additive-system
Indexes AdditiveAlgorithm(unsigned value, base::span<const unsigned> weights) {
  DCHECK(weights.size());
  if (!value) {
    if (weights.back() == 0u) {
      return {weights.size() - 1};
    }
    return Indexes();
  }

  Indexes result;
  for (size_t index = 0; value && index < weights.size() && weights[index];
       ++index) {
    size_t repetitions = value / weights[index];
    if (repetitions) {
      if (result.size() + repetitions > kCounterLengthLimit) {
        return Indexes();
      }
      result.insert(result.end(), repetitions, index);
    }
    value %= weights[index];
  }
  if (value) {
    return Indexes();
  }
  return result;
}

enum CJKLang { kChinese = 1, kKorean };

enum CJKStyle { kFormal, kInformal };

// The table uses the order from the CSS3 specification:
// first 3 group markers, then 3 digit markers, then ten digits.
std::u16string CJKIdeoGraphicAlgorithm(unsigned number,
                                       const std::array<char16_t, 21>& table,
                                       CJKStyle cjk_style) {
  enum AbstractCJKChar {
    kNoChar = 0,
    kLang = 0,
    // FourthGroupMarker for simplified chinese has two codepoints, to simplify
    // the main algorithm below use two codepoints for all group markers.
    kSecondGroupMarker = 1,
    kThirdGroupMarker = 3,
    kFourthGroupMarker = 5,
    kSecondDigitMarker = 7,
    kThirdDigitMarker,
    kFourthDigitMarker,
    kDigit0,
    kDigit1,
    kDigit2,
    kDigit3,
    kDigit4,
    kDigit5,
    kDigit6,
    kDigit7,
    kDigit8,
    kDigit9
  };

  if (number == 0) {
    return std::u16string(1, table[kDigit0]);
  }

  constexpr unsigned kGroupLength =
      9;  // 4 digits, 3 digit markers, group marker of size 2.
  constexpr unsigned kBufferLength = 4 * kGroupLength;
  std::array<AbstractCJKChar, kBufferLength> buffer = {kNoChar};

  for (unsigned i = 0; i < 4; ++i) {
    unsigned group_value = number % 10000;
    number /= 10000;

    // Process least-significant group first, but put it in the buffer last.
    base::span<AbstractCJKChar> group =
        base::span(buffer).subspan((3 - i) * kGroupLength);

    if (group_value && i) {
      group[8] = static_cast<AbstractCJKChar>(kSecondGroupMarker + i);
      group[7] = static_cast<AbstractCJKChar>(kSecondGroupMarker - 1 + i);
    }

    // Put in the four digits and digit markers for any non-zero digits.
    unsigned digit_value = (group_value % 10);
    bool trailing_zero = table[kLang] == kChinese && !digit_value;
    if (digit_value) {
      bool drop_one = table[kLang] == kKorean && cjk_style == kInformal &&
                      digit_value == 1 && i > 0;
      if (!drop_one) {
        group[6] = static_cast<AbstractCJKChar>(kDigit0 + (group_value % 10));
      }
    }
    if (number != 0 || group_value > 9) {
      digit_value = ((group_value / 10) % 10);
      bool drop_one =
          table[kLang] == kKorean && cjk_style == kInformal && digit_value == 1;
      if ((digit_value && !drop_one) || (!digit_value && !trailing_zero)) {
        group[4] = static_cast<AbstractCJKChar>(kDigit0 + digit_value);
      }
      trailing_zero &= !digit_value;
      if (digit_value) {
        group[5] = kSecondDigitMarker;
      }
    }
    if (number != 0 || group_value > 99) {
      digit_value = ((group_value / 100) % 10);
      bool drop_one =
          table[kLang] == kKorean && cjk_style == kInformal && digit_value == 1;
      if ((digit_value && !drop_one) || (!digit_value && !trailing_zero)) {
        group[2] = static_cast<AbstractCJKChar>(kDigit0 + digit_value);
      }
      trailing_zero &= !digit_value;
      if (digit_value) {
        group[3] = kThirdDigitMarker;
      }
    }
    if (number != 0 || group_value > 999) {
      digit_value = group_value / 1000;
      bool drop_one =
          table[kLang] == kKorean && cjk_style == kInformal && digit_value == 1;
      if ((digit_value && !drop_one) || (!digit_value && !trailing_zero)) {
        group[0] = static_cast<AbstractCJKChar>(kDigit0 + digit_value);
      }
      if (digit_value) {
        group[1] = kFourthDigitMarker;
      }
    }

    if (trailing_zero && i > 0) {
      group[6] = group[7];
      group[7] = group[8];
      group[8] = kDigit0;
    }

    // Remove the tens digit, but leave the marker, for any group that has
    // a value of less than 20.
    if (table[kLang] == kChinese && cjk_style == kInformal &&
        group_value < 20) {
      DCHECK(group[4] == kNoChar || group[4] == kDigit0 || group[4] == kDigit1);
      group[4] = kNoChar;
    }

    if (number == 0) {
      break;
    }
  }

  // Convert into characters, omitting consecutive runs of Digit0 and
  // any trailing Digit0.
  unsigned length = 0;
  std::array<char16_t, kBufferLength> characters;
  AbstractCJKChar last = kNoChar;
  for (unsigned i = 0; i < kBufferLength; ++i) {
    AbstractCJKChar a = buffer[i];
    if (a != kNoChar) {
      if (a != kDigit0 || (table[kLang] == kChinese && last != kDigit0)) {
        char16_t new_char = table[a];
        if (new_char != kNoChar) {
          characters[length++] = table[a];
          if (table[kLang] == kKorean &&
              (a == kSecondGroupMarker || a == kThirdGroupMarker ||
               a == kFourthGroupMarker)) {
            characters[length++] = ' ';
          }
        }
      }
      last = a;
    }
  }
  if ((table[kLang] == kChinese && last == kDigit0) ||
      characters[length - 1] == ' ') {
    --length;
  }

  return std::u16string(characters.data(), length);
}

std::u16string SimpChineseInformalAlgorithm(unsigned value) {
  constexpr std::array<char16_t, 21> kSimpleChineseInformalTable = {
      kChinese, 0x4E07, 0x0000, 0x4EBF, 0x0000, 0x4E07, 0x4EBF,
      0x5341,   0x767E, 0x5343, 0x96F6, 0x4E00, 0x4E8C, 0x4E09,
      0x56DB,   0x4E94, 0x516D, 0x4E03, 0x516B, 0x4E5D, 0x0000};
  return CJKIdeoGraphicAlgorithm(value, kSimpleChineseInformalTable, kInformal);
}

std::u16string SimpChineseFormalAlgorithm(unsigned value) {
  constexpr std::array<char16_t, 21> kSimpleChineseFormalTable = {
      kChinese, 0x4E07, 0x0000, 0x4EBF, 0x0000, 0x4E07, 0x4EBF,
      0x62FE,   0x4F70, 0x4EDF, 0x96F6, 0x58F9, 0x8D30, 0x53C1,
      0x8086,   0x4F0D, 0x9646, 0x67D2, 0x634C, 0x7396, 0x0000};
  return CJKIdeoGraphicAlgorithm(value, kSimpleChineseFormalTable, kFormal);
}

std::u16string TradChineseInformalAlgorithm(unsigned value) {
  constexpr std::array<char16_t, 21> kTraditionalChineseInformalTable = {
      kChinese, 0x842C, 0x0000, 0x5104, 0x0000, 0x5146, 0x0000,
      0x5341,   0x767E, 0x5343, 0x96F6, 0x4E00, 0x4E8C, 0x4E09,
      0x56DB,   0x4E94, 0x516D, 0x4E03, 0x516B, 0x4E5D, 0x0000};
  return CJKIdeoGraphicAlgorithm(value, kTraditionalChineseInformalTable,
                                 kInformal);
}

std::u16string TradChineseFormalAlgorithm(unsigned value) {
  constexpr std::array<char16_t, 21> kTraditionalChineseFormalTable = {
      kChinese, 0x842C, 0x0000, 0x5104, 0x0000, 0x5146, 0x0000,
      0x62FE,   0x4F70, 0x4EDF, 0x96F6, 0x58F9, 0x8CB3, 0x53C3,
      0x8086,   0x4F0D, 0x9678, 0x67D2, 0x634C, 0x7396, 0x0000};
  return CJKIdeoGraphicAlgorithm(value, kTraditionalChineseFormalTable,
                                 kFormal);
}

std::u16string KoreanHangulFormalAlgorithm(unsigned value) {
  constexpr std::array<char16_t, 21> kKoreanHangulFormalTable = {
      kKorean, 0xB9CC, 0x0000, 0xC5B5, 0x0000, 0xC870, 0x0000,
      0xC2ED,  0xBC31, 0xCC9C, 0xC601, 0xC77C, 0xC774, 0xC0BC,
      0xC0AC,  0xC624, 0xC721, 0xCE60, 0xD314, 0xAD6C, 0x0000};
  return CJKIdeoGraphicAlgorithm(value, kKoreanHangulFormalTable, kFormal);
}

std::u16string KoreanHanjaInformalAlgorithm(unsigned value) {
  constexpr std::array<char16_t, 21> kKoreanHanjaInformalTable = {
      kKorean, 0x842C, 0x0000, 0x5104, 0x0000, 0x5146, 0x0000,
      0x5341,  0x767E, 0x5343, 0x96F6, 0x4E00, 0x4E8C, 0x4E09,
      0x56DB,  0x4E94, 0x516D, 0x4E03, 0x516B, 0x4E5D, 0x0000};
  return CJKIdeoGraphicAlgorithm(value, kKoreanHanjaInformalTable, kInformal);
}

std::u16string KoreanHanjaFormalAlgorithm(unsigned value) {
  constexpr std::array<char16_t, 21> kKoreanHanjaFormalTable = {
      kKorean, 0x842C, 0x0000, 0x5104, 0x0000, 0x5146, 0x0000,
      0x62FE,  0x767E, 0x4EDF, 0x96F6, 0x58F9, 0x8CB3, 0x53C3,
      0x56DB,  0x4E94, 0x516D, 0x4E03, 0x516B, 0x4E5D, 0x0000};
  return CJKIdeoGraphicAlgorithm(value, kKoreanHanjaFormalTable, kFormal);
}

std::u16string HebrewAlgorithmUnder1000(unsigned number) {
  DCHECK_LT(number, 1000u);
  std::u16string letters;
  unsigned four_hundreds = number / 400;
  for (unsigned i = 0; i < four_hundreds; i++) {
    letters.push_back(static_cast<char16_t>(1511 + 3));
  }
  number %= 400;
  if (number / 100) {
    letters.push_back(static_cast<char16_t>(1511 + (number / 100) - 1));
  }
  number %= 100;
  if (number == 15 || number == 16) {
    letters.push_back(static_cast<char16_t>(1487 + 9));
    letters.push_back(static_cast<char16_t>(1487 + number - 9));
  } else {
    if (unsigned tens = number / 10) {
      constexpr std::array<char16_t, 9> kHebrewTens = {
          1497, 1499, 1500, 1502, 1504, 1505, 1506, 1508, 1510};
      letters.push_back(kHebrewTens[tens - 1]);
    }
    if (unsigned ones = number % 10) {
      letters.push_back(static_cast<char16_t>(1487 + ones));
    }
  }
  return letters;
}

std::optional<std::u16string> HebrewAlgorithm(unsigned number) {
  if (number > 999999) {
    return std::nullopt;
  }

  if (number == 0) {
    return u"\x05D0\x05E4\x05E1";
  }

  if (number <= 999) {
    return HebrewAlgorithmUnder1000(number);
  }

  return base::StrCat({HebrewAlgorithmUnder1000(number / 1000),
                       // HEBREW PUNCTUATION GERESH
                       u"\x05F3", HebrewAlgorithmUnder1000(number % 1000)});
}

std::u16string ArmenianAlgorithmUnder10000(unsigned number,
                                           bool upper,
                                           bool add_circumflex) {
  DCHECK_LT(number, 10000u);
  std::u16string letters;

  unsigned lower_offset = upper ? 0 : 0x0030;

  if (unsigned thousands = number / 1000) {
    if (thousands == 7) {
      letters.push_back(static_cast<char16_t>(0x0552 + lower_offset));
      if (add_circumflex) {
        letters.push_back(static_cast<char16_t>(0x0302));
      }
    } else {
      letters.push_back(
          static_cast<char16_t>((0x054C - 1 + lower_offset) + thousands));
      if (add_circumflex) {
        letters.push_back(static_cast<char16_t>(0x0302));
      }
    }
  }

  if (unsigned hundreds = (number / 100) % 10) {
    letters.push_back(
        static_cast<char16_t>((0x0543 - 1 + lower_offset) + hundreds));
    if (add_circumflex) {
      letters.push_back(static_cast<char16_t>(0x0302));
    }
  }

  if (unsigned tens = (number / 10) % 10) {
    letters.push_back(
        static_cast<char16_t>((0x053A - 1 + lower_offset) + tens));
    if (add_circumflex) {
      letters.push_back(static_cast<char16_t>(0x0302));
    }
  }

  if (unsigned ones = number % 10) {
    letters.push_back(static_cast<char16_t>((0x531 - 1 + lower_offset) + ones));
    if (add_circumflex) {
      letters.push_back(static_cast<char16_t>(0x0302));
    }
  }

  return letters;
}

std::optional<std::u16string> ArmenianAlgorithm(unsigned number, bool upper) {
  if (!number || number > 99999999) {
    return std::nullopt;
  }
  return base::StrCat(
      {ArmenianAlgorithmUnder10000(number / 10000, upper, true),
       ArmenianAlgorithmUnder10000(number % 10000, upper, false)});
}

// https://drafts.csswg.org/css-counter-styles-3/#ethiopic-numeric-counter-style
std::optional<std::u16string> EthiopicNumericAlgorithm(unsigned value) {
  // Ethiopic characters for 1-9
  constexpr std::array<char16_t, 9> units = {
      0x1369, 0x136A, 0x136B, 0x136C, 0x136D, 0x136E, 0x136F, 0x1370, 0x1371};
  // Ethiopic characters for 10, 20, ..., 90
  constexpr std::array<char16_t, 9> tens = {
      0x1372, 0x1373, 0x1374, 0x1375, 0x1376, 0x1377, 0x1378, 0x1379, 0x137A};
  if (!value) {
    return std::nullopt;
  }
  if (value < 10u) {
    return std::u16string(1, units[value - 1]);
  }

  // Generate characters in the reversed ordering
  std::u16string result;
  for (bool odd_group = false; value; odd_group = !odd_group) {
    unsigned group_value = value % 100;
    value /= 100;
    if (!odd_group) {
      // This adds an extra character for group 0. We'll remove it in the end.
      result.push_back(kEthiopicNumberTenThousand);
    } else {
      if (group_value) {
        result.push_back(kEthiopicNumberHundred);
      }
    }
    bool most_significant_group = !value;
    bool remove_digits = !group_value ||
                         (group_value == 1 && most_significant_group) ||
                         (group_value == 1 && odd_group);
    if (!remove_digits) {
      if (unsigned unit = group_value % 10) {
        result.push_back(units[unit - 1]);
      }
      if (unsigned ten = group_value / 10) {
        result.push_back(tens[ten - 1]);
      }
    }
  }

  std::ranges::reverse(result);
  // Remove the extra character from group 0
  result.pop_back();
  return result;
}

}  // namespace

// static
CounterStyle::System CounterStyle::ToSystem(const CssValue* value) {
  if (!value) {
    return System::kSymbolic;
  }
  // `fixed` and `extends` come with something of their own.
  const auto* const pair = DynamicTo<CssValuePair>(value);
  switch (To<CssIdentifierValue>(pair ? pair->First() : *value).value_id()) {
    case CssValueId::kCyclic:
      return System::kCyclic;
    case CssValueId::kFixed:
      return System::kFixed;
    case CssValueId::kSymbolic:
      return System::kSymbolic;
    case CssValueId::kAlphabetic:
      return System::kAlphabetic;
    case CssValueId::kNumeric:
      return System::kNumeric;
    case CssValueId::kAdditive:
      return System::kAdditive;
    case CssValueId::kInternalHebrew:
      return System::kHebrew;
    case CssValueId::kInternalSimpChineseInformal:
      return System::kSimpChineseInformal;
    case CssValueId::kInternalSimpChineseFormal:
      return System::kSimpChineseFormal;
    case CssValueId::kInternalTradChineseInformal:
      return System::kTradChineseInformal;
    case CssValueId::kInternalTradChineseFormal:
      return System::kTradChineseFormal;
    case CssValueId::kInternalKoreanHangulFormal:
      return System::kKoreanHangulFormal;
    case CssValueId::kInternalKoreanHanjaInformal:
      return System::kKoreanHanjaInformal;
    case CssValueId::kInternalKoreanHanjaFormal:
      return System::kKoreanHanjaFormal;
    case CssValueId::kInternalLowerArmenian:
      return System::kLowerArmenian;
    case CssValueId::kInternalUpperArmenian:
      return System::kUpperArmenian;
    case CssValueId::kInternalEthiopicNumeric:
      return System::kEthiopicNumeric;
    case CssValueId::kExtends:
      return System::kUnresolvedExtends;
    default:
      NOTREACHED();
  }
}

// static
bool CounterStyle::HasSymbols(System system) {
  switch (system) {
    case System::kCyclic:
    case System::kFixed:
    case System::kSymbolic:
    case System::kAlphabetic:
    case System::kNumeric:
    case System::kAdditive:
      return true;
    case System::kUnresolvedExtends:
    case System::kHebrew:
    case System::kSimpChineseInformal:
    case System::kSimpChineseFormal:
    case System::kTradChineseInformal:
    case System::kTradChineseFormal:
    case System::kKoreanHangulFormal:
    case System::kKoreanHanjaInformal:
    case System::kKoreanHanjaFormal:
    case System::kLowerArmenian:
    case System::kUpperArmenian:
    case System::kEthiopicNumeric:
      return false;
  }
}

// static
bool CounterStyle::HasValidSymbols(const StyleRuleCounterStyle& rule) {
  const auto* const symbols =
      DynamicTo<CssValueList>(DescriptorOf(rule, CssPropertyId::kSymbols));
  const auto* const additive_symbols = DynamicTo<CssValueList>(
      DescriptorOf(rule, CssPropertyId::kAdditiveSymbols));
  switch (ToSystem(DescriptorOf(rule, CssPropertyId::kSystem))) {
    case System::kCyclic:
    case System::kFixed:
    case System::kSymbolic:
      return symbols && symbols->size();
    case System::kAlphabetic:
    case System::kNumeric:
      return symbols && symbols->size() > 1u;
    case System::kAdditive:
      return additive_symbols && additive_symbols->size();
    case System::kUnresolvedExtends:
      return !symbols && !additive_symbols;
    case System::kHebrew:
    case System::kSimpChineseInformal:
    case System::kSimpChineseFormal:
    case System::kTradChineseInformal:
    case System::kTradChineseFormal:
    case System::kKoreanHangulFormal:
    case System::kKoreanHanjaInformal:
    case System::kKoreanHanjaFormal:
    case System::kLowerArmenian:
    case System::kUpperArmenian:
    case System::kEthiopicNumeric:
      return true;
  }
}

// static
std::unique_ptr<const CounterStyle> CounterStyle::CreateAnonymous(
    const CssSymbolsValue& symbols) {
  std::vector<CssPropertyValue> descriptors;
  descriptors.emplace_back(
      CssPropertyName(CssPropertyId::kSystem),
      base::MakeRefCounted<CssIdentifierValue>(symbols.System()));
  descriptors.emplace_back(CssPropertyName(CssPropertyId::kSymbols),
                           base::WrapRefCounted(&symbols.Symbols()));
  // Unlike an @counter-style rule (whose `suffix` descriptor is author-settable
  // and defaults to ". "), symbols() has no suffix descriptor, so per spec its
  // suffix is always a single space.
  descriptors.emplace_back(CssPropertyName(CssPropertyId::kSuffix),
                           base::MakeRefCounted<CssStringValue>(u" "));
  auto rule = base::MakeRefCounted<StyleRuleCounterStyle>(
      std::u16string(),
      base::MakeRefCounted<CssPropertyValueSet>(
          std::move(descriptors), CssParserMode::kCssCounterStyleRuleMode));
  // symbols() is parsed only after its symbol list is validated (>= 1 symbol,
  // and >= 2 for the 'alphabetic' and 'numeric' systems).
  CHECK(HasValidSymbols(*rule));
  return std::make_unique<const CounterStyle>(std::move(rule));
}

CounterStyle::CounterStyle(scoped_refptr<const StyleRuleCounterStyle> rule)
    : rule_(std::move(rule)) {
  if (const CssValue* const system = Descriptor(CssPropertyId::kSystem)) {
    system_ = ToSystem(system);
    if (system_ == System::kUnresolvedExtends) {
      extends_name_ =
          To<CssCustomIdentValue>(To<CssValuePair>(*system).Second()).Value();
    } else if (system_ == System::kFixed) {
      // symbols() has no number there.
      if (const auto* const pair = DynamicTo<CssValuePair>(system)) {
        first_symbol_value_ = IntegerOf(pair->Second());
      }
    }
  }
  if (const CssValue* const fallback = Descriptor(CssPropertyId::kFallback)) {
    fallback_name_ = To<CssCustomIdentValue>(*fallback).Value();
  }
  if (system_ == System::kAdditive) {
    for (const auto& symbol :
         To<CssValueList>(*Descriptor(CssPropertyId::kAdditiveSymbols))) {
      const auto& pair = To<CssValuePair>(*symbol);
      additive_weights_.push_back(IntegerOf(pair.First()));
      symbols_.push_back(SymbolToString(pair.Second()));
    }
  } else if (HasSymbols(system_)) {
    for (const auto& symbol :
         To<CssValueList>(*Descriptor(CssPropertyId::kSymbols))) {
      symbols_.push_back(SymbolToString(*symbol));
    }
  }
  if (const CssValue* const negative = Descriptor(CssPropertyId::kNegative)) {
    if (const auto* const pair = DynamicTo<CssValuePair>(negative)) {
      negative_prefix_ = SymbolToString(pair->First());
      negative_suffix_ = SymbolToString(pair->Second());
    } else {
      negative_prefix_ = SymbolToString(*negative);
    }
  }
  if (const CssValue* const prefix = Descriptor(CssPropertyId::kPrefix)) {
    prefix_ = SymbolToString(*prefix);
  }
  if (const CssValue* const suffix = Descriptor(CssPropertyId::kSuffix)) {
    suffix_ = SymbolToString(*suffix);
  }
  if (const CssValue* const pad = Descriptor(CssPropertyId::kPad)) {
    const auto& pair = To<CssValuePair>(*pad);
    pad_length_ = IntegerOf(pair.First());
    pad_symbol_ = SymbolToString(pair.Second());
  }
  // The other one is `auto`.
  if (const auto* const range =
          DynamicTo<CssValueList>(Descriptor(CssPropertyId::kRange))) {
    for (const auto& bounds : *range) {
      const auto& pair = To<CssValuePair>(*bounds);
      range_.emplace_back(
          BoundOf(pair.First(), std::numeric_limits<int>::min()),
          BoundOf(pair.Second(), std::numeric_limits<int>::max()));
    }
  }
}

CounterStyle::~CounterStyle() = default;

const CssValue* CounterStyle::Descriptor(CssPropertyId id) const {
  return DescriptorOf(*rule_, id);
}

void CounterStyle::ResolveExtends(const CounterStyle& extended) {
  DCHECK(!extended.HasUnresolvedExtends());
  extended_style_ = &extended;
  system_ = extended.system_;
  first_symbol_value_ = extended.first_symbol_value_;
  if (!Descriptor(CssPropertyId::kFallback)) {
    fallback_name_ = extended.fallback_name_;
  }
  symbols_ = extended.symbols_;
  additive_weights_ = extended.additive_weights_;
  if (!Descriptor(CssPropertyId::kNegative)) {
    negative_prefix_ = extended.negative_prefix_;
    negative_suffix_ = extended.negative_suffix_;
  }
  if (!Descriptor(CssPropertyId::kPrefix)) {
    prefix_ = extended.prefix_;
  }
  if (!Descriptor(CssPropertyId::kSuffix)) {
    suffix_ = extended.suffix_;
  }
  if (!Descriptor(CssPropertyId::kPad)) {
    pad_length_ = extended.pad_length_;
    pad_symbol_ = extended.pad_symbol_;
  }
  if (!Descriptor(CssPropertyId::kRange)) {
    range_ = extended.range_;
  }
}

SymbolMarker CounterStyle::Symbol() const {
  // GetEffectiveSymbolMarkerName(): the predefined symbol marker that the
  // `extends` chain reaches.
  for (const CounterStyle* style = this; style;
       style = style->extended_style_) {
    if (!style->is_predefined_symbol_marker_) {
      continue;
    }
    if (style->Name() == u"disclosure-open" ||
        style->Name() == u"disclosure-closed") {
      return SymbolMarker::kDisclosure;
    }
    return style == this ? SymbolMarker::kBullet : SymbolMarker::kNone;
  }
  return SymbolMarker::kNone;
}

bool CounterStyle::RangeContains(int value) const {
  if (!range_.empty()) {
    return std::ranges::any_of(range_, [value](const auto& bounds) {
      return value >= bounds.first && value <= bounds.second;
    });
  }

  // 'range' value is auto
  switch (system_) {
    case System::kCyclic:
    case System::kNumeric:
    case System::kFixed:
    case System::kSimpChineseInformal:
    case System::kSimpChineseFormal:
    case System::kTradChineseInformal:
    case System::kTradChineseFormal:
    case System::kKoreanHangulFormal:
    case System::kKoreanHanjaInformal:
    case System::kKoreanHanjaFormal:
      return true;
    case System::kSymbolic:
    case System::kAlphabetic:
    case System::kEthiopicNumeric:
      return value >= 1;
    case System::kAdditive:
      return value >= 0;
    case System::kHebrew:
      return value >= 0 && value <= 999999;
    case System::kLowerArmenian:
    case System::kUpperArmenian:
      return value >= 1 && value <= 99999999;
    case System::kUnresolvedExtends:
      NOTREACHED();
  }
}

bool CounterStyle::NeedsNegativeSign(int value) const {
  return value < 0 && system_ != System::kCyclic && system_ != System::kFixed;
}

std::u16string CounterStyle::GenerateRepresentation(int value) const {
  std::set<const CounterStyle*> tried;
  for (const CounterStyle* style = this; style && tried.insert(style).second;
       style = style->fallback_) {
    if (std::optional<std::u16string> representation =
            style->GenerateOwnRepresentation(value)) {
      return *std::move(representation);
    }
  }
  // `decimal`, as for a cycle of fallbacks.
  return base::NumberToString16(value);
}

std::u16string CounterStyle::GenerateRepresentationWithPrefixAndSuffix(
    int value) const {
  return base::StrCat({prefix_, GenerateRepresentation(value), suffix_});
}

std::optional<std::u16string> CounterStyle::GenerateOwnRepresentation(
    int value) const {
  if (pad_length_ > kCounterLengthLimit) {
    return std::nullopt;
  }
  std::optional<std::u16string> initial_representation =
      GenerateInitialRepresentation(value);
  if (!initial_representation) {
    return std::nullopt;
  }

  const bool needs_negative_sign = NeedsNegativeSign(value);
  size_t initial_length = NumGraphemeClusters(*initial_representation);
  if (needs_negative_sign) {
    initial_length += NumGraphemeClusters(negative_prefix_);
    initial_length += NumGraphemeClusters(negative_suffix_);
  }

  std::u16string result;
  if (needs_negative_sign) {
    result += negative_prefix_;
  }
  for (size_t length = initial_length; length < pad_length_; ++length) {
    result += pad_symbol_;
  }
  result += *initial_representation;
  if (needs_negative_sign) {
    result += negative_suffix_;
  }
  return result;
}

std::optional<std::u16string> CounterStyle::GenerateInitialRepresentation(
    int value) const {
  if (!RangeContains(value)) {
    return std::nullopt;
  }

  const unsigned abs_value = base::SafeUnsignedAbs(value);
  switch (system_) {
    case System::kCyclic:
      return IndexesToString(CyclicAlgorithm(value, symbols_.size()));
    case System::kFixed:
      return IndexesToString(
          FixedAlgorithm(value, first_symbol_value_, symbols_.size()));
    case System::kNumeric:
      return IndexesToString(NumericAlgorithm(abs_value, symbols_.size()));
    case System::kSymbolic:
      return IndexesToString(SymbolicAlgorithm(abs_value, symbols_.size()));
    case System::kAlphabetic:
      return IndexesToString(AlphabeticAlgorithm(abs_value, symbols_.size()));
    case System::kAdditive:
      return IndexesToString(AdditiveAlgorithm(abs_value, additive_weights_));
    case System::kHebrew:
      return HebrewAlgorithm(abs_value);
    case System::kSimpChineseInformal:
      return SimpChineseInformalAlgorithm(abs_value);
    case System::kSimpChineseFormal:
      return SimpChineseFormalAlgorithm(abs_value);
    case System::kTradChineseInformal:
      return TradChineseInformalAlgorithm(abs_value);
    case System::kTradChineseFormal:
      return TradChineseFormalAlgorithm(abs_value);
    case System::kKoreanHangulFormal:
      return KoreanHangulFormalAlgorithm(abs_value);
    case System::kKoreanHanjaInformal:
      return KoreanHanjaInformalAlgorithm(abs_value);
    case System::kKoreanHanjaFormal:
      return KoreanHanjaFormalAlgorithm(abs_value);
    case System::kLowerArmenian:
      return ArmenianAlgorithm(abs_value, /*upper=*/false);
    case System::kUpperArmenian:
      return ArmenianAlgorithm(abs_value, /*upper=*/true);
    case System::kEthiopicNumeric:
      return EthiopicNumericAlgorithm(abs_value);
    case System::kUnresolvedExtends:
      NOTREACHED();
  }
}

std::optional<std::u16string> CounterStyle::IndexesToString(
    const std::vector<size_t>& indexes) const {
  if (indexes.empty()) {
    return std::nullopt;
  }
  std::u16string result;
  for (const size_t index : indexes) {
    result += symbols_[index];
  }
  return result;
}

}  // namespace mitto
