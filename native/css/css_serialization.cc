// Copyright (C) 2003 Lars Knoll (knoll@kde.org)
// Copyright (C) 2005 Allan Sandfeld Jensen (kde@carewolf.com)
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009, 2010, 2011, 2012 Apple Inc.
// All rights reserved.
// Copyright (C) 2007 Nicholas Shanks <webkit@nickshanks.com>
// Copyright (C) 2008 Eric Seidel <eric@webkit.org>
// Copyright (C) 2009 Torch Mobile Inc. All rights reserved.
// (http://www.torchmobile.com/)
// Copyright (C) 2012 Adobe Systems Incorporated. All rights reserved.
// Copyright (C) 2012 Intel Corporation. All rights reserved.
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
// Copyright 2019 The Chromium Authors
// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The author of this software is David M. Gay.
//
// Copyright (c) 1991, 2000, 2001 by Lucent Technologies.
// Copyright (C) 2002, 2005, 2006, 2007, 2008, 2010, 2012 Apple Inc.
// All rights reserved.
//
// Permission to use, copy, modify, and distribute this software for any
// purpose without fee is hereby granted, provided that this entire notice
// is included in all copies of any software which is or includes a copy
// or modification of this software and in all copies of the supporting
// documentation for such software.
//
// THIS SOFTWARE IS BEING PROVIDED "AS IS", WITHOUT ANY EXPRESS OR IMPLIED
// WARRANTY.  IN PARTICULAR, NEITHER THE AUTHOR NOR LUCENT MAKES ANY
// REPRESENTATION OR WARRANTY OF ANY KIND CONCERNING THE MERCHANTABILITY
// OF THIS SOFTWARE OR ITS FITNESS FOR ANY PARTICULAR PURPOSE.

#include "mitto/css/css_serialization.h"

#include <stdint.h>

#include <algorithm>
#include <cmath>
#include <initializer_list>

#include "base/notreached.h"
#include "base/numerics/safe_conversions.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/stringprintf.h"
#include "base/strings/utf_string_conversion_utils.h"
#include "base/strings/utf_string_conversions.h"
#include "base/third_party/double_conversion/double-conversion/double-conversion.h"
#include "base/third_party/icu/icu_utf.h"
#include "mitto/css/css_parser_idioms.h"

namespace mitto {

namespace {

constexpr size_t kNumberBufferSize = 128;

// The code point at `index`, whose length it sets: a lone surrogate, if it is
// one.
char32_t CodePointAt(std::u16string_view string, size_t index, size_t& length) {
  char32_t c = string[index];
  length = 1;
  if (CBU16_IS_LEAD(c) && index + 1 < string.size() &&
      CBU16_IS_TRAIL(string[index + 1])) {
    c = CBU16_GET_SUPPLEMENTARY(c, string[index + 1]);
    length = 2;
  }
  return c;
}

void SerializeCharacter(char32_t c, std::u16string& append_to) {
  append_to.push_back(u'\\');
  AppendCodePoint(c, append_to);
}

void SerializeCharacterAsCodePoint(char32_t c, std::u16string& append_to) {
  append_to +=
      base::ASCIIToUTF16(base::StringPrintf("\\%x ", static_cast<unsigned>(c)));
}

}  // namespace

void SerializeIdentifier(std::u16string_view identifier,
                         std::u16string& append_to,
                         bool skip_start_checks) {
  bool is_first = !skip_start_checks;
  bool is_second = false;
  bool is_first_char_hyphen = false;
  size_t index = 0;
  while (index < identifier.size()) {
    size_t length;
    const char32_t c = CodePointAt(identifier, index, length);
    index += length;

    if (c == 0) {
      append_to.push_back(0xFFFD);
    } else if (c <= 0x1F || c == 0x7F ||
               (0x30 <= c && c <= 0x39 &&
                (is_first || (is_second && is_first_char_hyphen)))) {
      SerializeCharacterAsCodePoint(c, append_to);
    } else if (c == 0x2D && is_first && index == identifier.size()) {
      SerializeCharacter(c, append_to);
    } else if (0x80 <= c || c == 0x2D || c == 0x5F ||
               (0x30 <= c && c <= 0x39) || (0x41 <= c && c <= 0x5A) ||
               (0x61 <= c && c <= 0x7A)) {
      AppendCodePoint(c, append_to);
    } else {
      SerializeCharacter(c, append_to);
    }

    if (is_first) {
      is_first = false;
      is_second = true;
      is_first_char_hyphen = (c == 0x2D);
    } else if (is_second) {
      is_second = false;
    }
  }
}

void SerializeString(std::u16string_view string, std::u16string& append_to) {
  append_to.push_back(u'"');
  size_t index = 0;
  while (index < string.size()) {
    size_t length;
    char32_t c = CodePointAt(string, index, length);
    index += length;
    // Blink writes a lone surrogate as it writes U+0000.
    if (CBU_IS_SURROGATE(c)) {
      c = 0;
    }
    if (c <= 0x1F || c == 0x7F) {
      SerializeCharacterAsCodePoint(c, append_to);
    } else if (c == 0x22 || c == 0x5C) {
      SerializeCharacter(c, append_to);
    } else {
      AppendCodePoint(c, append_to);
    }
  }
  append_to.push_back(u'"');
}

// As Blink's CSSNumericLiteralValue::CustomCSSText().
std::u16string NumericLiteralCssText(double value, CssUnit unit) {
  const std::string_view unit_name = CssUnitName(unit);
  if (unit == CssUnit::kInteger) {
    return base::NumberToString16(base::saturated_cast<int>(value));
  }
  // The integers that six digits write without an exponent.
  constexpr int kMinInteger = -999999;
  constexpr int kMaxInteger = 999999;
  if (value < kMinInteger || value > kMaxInteger ||
      std::trunc(value) != value) {
    if (!std::isfinite(value)) {
      std::string text = std::isnan(value) ? "NaN"
                         : value > 0       ? "infinity"
                                           : "-infinity";
      if (!unit_name.empty()) {
        text += " * 1";
        text += unit_name;
      }
      return base::ASCIIToUTF16(text);
    }
    // Blink rounds half to even here, as printf does.
    return base::ASCIIToUTF16(base::StringPrintf("%.6g", value)) +
           base::ASCIIToUTF16(unit_name);
  }
  return base::NumberToString16(static_cast<int>(value)) +
         base::ASCIIToUTF16(unit_name);
}

std::u16string ShortestNumberText(double value) {
  char buffer[kNumberBufferSize];
  double_conversion::StringBuilder builder(buffer, sizeof(buffer));
  double_conversion::DoubleToStringConverter::EcmaScriptConverter().ToShortest(
      value, &builder);
  return base::ASCIIToUTF16(builder.Finalize());
}

std::u16string PrecisionNumberText(double value, int precision) {
  char buffer[kNumberBufferSize];
  double_conversion::StringBuilder builder(buffer, sizeof(buffer));
  double_conversion::DoubleToStringConverter::EcmaScriptConverter().ToPrecision(
      value, precision, &builder);
  std::string text(builder.Finalize());
  // Blink keeps the trailing zeros of a number with an exponent.
  if (text.find('e') == std::string::npos &&
      text.find('.') != std::string::npos) {
    while (text.back() == '0') {
      text.pop_back();
    }
    if (text.back() == '.') {
      text.pop_back();
    }
  }
  return base::ASCIIToUTF16(text);
}

std::u16string SixDigitNumberText(double value) {
  return PrecisionNumberText(value, 6);
}

// As Blink's CSSParserToken::Serialize().
void SerializeToken(const CssToken& token, std::u16string& append_to) {
  switch (token.type) {
    case CssTokenType::kIdent:
      SerializeIdentifier(token.value, append_to);
      return;
    case CssTokenType::kFunction:
      SerializeIdentifier(token.value, append_to);
      append_to += u"(";
      return;
    case CssTokenType::kAtKeyword:
      append_to += u"@";
      SerializeIdentifier(token.value, append_to);
      return;
    case CssTokenType::kHash:
      append_to += u"#";
      SerializeIdentifier(
          token.value, append_to,
          /*skip_start_checks=*/token.hash_type == CssHashType::kUnrestricted);
      return;
    case CssTokenType::kUrl:
      append_to += u"url(";
      SerializeIdentifier(token.value, append_to);
      append_to += u")";
      return;
    case CssTokenType::kDelimiter:
      if (token.delimiter == U'\\') {
        append_to += u"\\\n";
      } else {
        base::WriteUnicodeCharacter(token.delimiter, &append_to);
      }
      return;
    case CssTokenType::kNumber: {
      if (token.numeric_value_type == CssNumericValueType::kInteger) {
        append_to += base::NumberToString16(
            base::saturated_cast<int64_t>(token.numeric_value));
        return;
      }
      const std::u16string number = ShortestNumberText(token.numeric_value);
      append_to += number;
      // One that was no integer must not read back as an integer.
      if (number.find_first_of(u".e") == std::u16string::npos) {
        append_to += u".0";
      }
      return;
    }
    case CssTokenType::kPercentage:
      append_to += SixDigitNumberText(token.numeric_value);
      append_to += u"%";
      return;
    case CssTokenType::kDimension:
      append_to += ShortestNumberText(token.numeric_value);
      SerializeIdentifier(token.value, append_to);
      return;
    case CssTokenType::kUnicodeRange:
      append_to += base::ASCIIToUTF16(base::StringPrintf(
          "U+%X-%X", static_cast<unsigned>(token.unicode_range_start),
          static_cast<unsigned>(token.unicode_range_end)));
      return;
    case CssTokenType::kString:
      SerializeString(token.value, append_to);
      return;
    case CssTokenType::kIncludeMatch:
      append_to += u"~=";
      return;
    case CssTokenType::kDashMatch:
      append_to += u"|=";
      return;
    case CssTokenType::kPrefixMatch:
      append_to += u"^=";
      return;
    case CssTokenType::kSuffixMatch:
      append_to += u"$=";
      return;
    case CssTokenType::kSubstringMatch:
      append_to += u"*=";
      return;
    case CssTokenType::kColumn:
      append_to += u"||";
      return;
    case CssTokenType::kCdo:
      append_to += u"<!--";
      return;
    case CssTokenType::kCdc:
      append_to += u"-->";
      return;
    case CssTokenType::kBadString:
      append_to += u"'\n";
      return;
    case CssTokenType::kBadUrl:
      append_to += u"url(()";
      return;
    case CssTokenType::kWhitespace:
      append_to += u" ";
      return;
    case CssTokenType::kColon:
      append_to += u":";
      return;
    case CssTokenType::kSemicolon:
      append_to += u";";
      return;
    case CssTokenType::kComma:
      append_to += u",";
      return;
    case CssTokenType::kLeftParenthesis:
      append_to += u"(";
      return;
    case CssTokenType::kRightParenthesis:
      append_to += u")";
      return;
    case CssTokenType::kLeftBracket:
      append_to += u"[";
      return;
    case CssTokenType::kRightBracket:
      append_to += u"]";
      return;
    case CssTokenType::kLeftBrace:
      append_to += u"{";
      return;
    case CssTokenType::kRightBrace:
      append_to += u"}";
      return;
    case CssTokenType::kEndOfFile:
      break;
  }
  NOTREACHED();
}

// As Blink's function of the same purpose, by the rows of the specification's
// table.
bool NeedsCommentBetween(const CssToken& first, const CssToken& second) {
  const auto is_delimiter = [](const CssToken& token, char32_t delimiter) {
    return token.type == CssTokenType::kDelimiter &&
           token.delimiter == delimiter;
  };
  const auto is_one_of = [&second](std::initializer_list<CssTokenType> types) {
    return std::ranges::contains(types, second.type);
  };
  using enum CssTokenType;
  switch (first.type) {
    case kIdent:
    case kAtKeyword:
    case kHash:
    case kDimension:
    case kNumber:
      break;
    case kDelimiter:
      switch (first.delimiter) {
        case U'#':
        case U'-':
          break;
        case U'@':
          return is_one_of({kIdent, kFunction, kUrl, kBadUrl, kCdc}) ||
                 is_delimiter(second, U'-');
        case U'.':
        case U'+':
          return is_one_of({kNumber, kPercentage, kDimension});
        case U'/':
          return is_delimiter(second, U'*');
        default:
          return false;
      }
      break;
    default:
      return false;
  }
  if (first.type == kIdent && second.type == kLeftParenthesis) {
    return true;
  }
  if (first.type == kNumber && second.type == kDelimiter) {
    return second.delimiter == U'%';
  }
  return is_one_of({kIdent, kFunction, kUrl, kBadUrl, kNumber, kPercentage,
                    kDimension, kCdc}) ||
         is_delimiter(second, U'-');
}

}  // namespace mitto
